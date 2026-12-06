#include "ArenaNetRows.h"

#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <bit>
#include <cmath>

namespace BECore::Mahjong::Arena {

    namespace {

        static_assert(std::endian::native == std::endian::little, "the rows are written as the machine holds them");

        /// The seeds played before their rows go to the sink: bounds the memory of a run of any length.
        constexpr int kSeedsPerPortion = 2000;
        /// Keeps the numbers a sampling seat draws apart from those of the walls and the seats.
        constexpr uint32_t kSampleSeedFactor = 4;
        constexpr uint32_t kSampleSeedOffset = 0x5A17'0000;
        constexpr uint32_t kDrawSteps = 1U << 30;

        struct SeedRows {
            Vector<uint8_t> bytes;
            int64_t hands = 0;
            int64_t points = 0;
        };

        template <typename T>
        void Append(Vector<uint8_t>& bytes, const T& value) {
            const uint8_t* const begin = reinterpret_cast<const uint8_t*>(&value);
            bytes.insert(bytes.end(), begin, begin + sizeof(T));
        }

        struct NetDraw {
            HandAction action;
            float logChance = 0.0F;
        };

        /// Draws one of the listed actions by the chances `output` gives them.
        NetDraw DrawAction(const TableView& view, const NetOutput& output, MahjongRng& rng) {
            double best = -std::numeric_limits<double>::infinity();
            Vector<double> logits;
            logits.reserve(view.legal.size());
            for (const HandAction& action : view.legal) {
                logits.push_back(static_cast<double>(output[static_cast<size_t>(NetActionIndex(view, action))]) / kNetOutputOne);
                best = eastl::max(best, logits.back());
            }
            double total = 0.0;
            for (const double logit : logits) {
                total += std::exp(logit - best);
            }
            double left = total * rng.Below(kDrawSteps) / kDrawSteps;
            size_t drawn = 0;
            while (drawn + 1 < logits.size() && left >= std::exp(logits[drawn] - best)) {
                left -= std::exp(logits[drawn] - best);
                ++drawn;
            }
            return {view.legal[drawn], static_cast<float>(logits[drawn] - best - std::log(total))};
        }

        HandAction Answer(const ArenaPlayer& player, ComputerPlayer& computer, const TableView& view) {
            return player.net ? ChooseByNet(view, *player.net) : computer.Choose(view);
        }

        /// One hand of `seed` with `player` on the seats of `written`; the rows of those seats go to `rows`, seat by seat.
        String PlayHand(const NetRowsConfig& config, uint32_t seed, const Array<bool, kSeatCount>& written, SeedRows& rows) {
            ArenaDeal deal = MakeArenaDeal(seed, config.settings);
            HandModel hand;
            if (!hand.Begin(config.settings, eastl::move(deal.wall), MakeSeatWinds(deal.east), kArenaRoundWind).has_value()) {
                return Format("seed {}: the hand did not begin", seed);
            }
            const auto players = [&](const ArenaPlayer& onWritten) {
                const auto make = [&](Seat seat) { return ComputerPlayer(SeatSeed(seed, seat), written[seat] ? onWritten.profile : config.others.profile); };
                return Array<ComputerPlayer, kSeatCount>{make(0), make(1), make(2), make(3)};
            };
            Array<ComputerPlayer, kSeatCount> computers = players(config.player);
            Array<ComputerPlayer, kSeatCount> teachers = players(config.teacher.value_or(config.player));
            MahjongRng drawRng(seed * kSampleSeedFactor + kSampleSeedOffset + static_cast<uint32_t>(eastl::find(written.begin(), written.end(), true) - written.begin()));
            Array<Vector<uint8_t>, kSeatCount> seatRows;

            int steps = 0;
            while (hand.GetPhase() != Phase::Finished) {
                const Seat actor = ComputerTable::NextActor(hand);
                if (!IsSeat(actor) || ++steps > kArenaStepLimit) {
                    return Format("seed {}: the hand does not end", seed);
                }
                const TableView view = MakeTableView(hand, actor);
                if (view.legal.empty()) {
                    return Format("seed {} seat {}: no legal action", seed, static_cast<int>(actor));
                }
                const ArenaPlayer& player = written[actor] ? config.player : config.others;
                NetDraw drawn;
                if (!written[actor]) {
                    drawn.action = Answer(player, computers[actor], view);
                } else {
                    const bool draws = config.sample && view.legal.size() > 1;
                    drawn = draws ? DrawAction(view, player.net->Evaluate(MakeNetInput(view)), drawRng) : NetDraw{Answer(player, computers[actor], view), 0.0F};
                    // The teacher sees every decision of its seat, the forced ones too, so what it remembers is right.
                    const Optional<HandAction> taught = config.teacher.has_value() ? Optional<HandAction>(Answer(*config.teacher, teachers[actor], view)) : std::nullopt;
                    if (view.legal.size() > 1) {
                        Vector<uint8_t>& bytes = seatRows[actor];
                        const NetInput input = MakeNetInput(view);
                        bytes.insert(bytes.end(), input.planes.begin(), input.planes.end());
                        bytes.insert(bytes.end(), input.scalars.begin(), input.scalars.end());
                        Array<uint8_t, kNetMaskSize> mask{};
                        for (const HandAction& action : view.legal) {
                            const int index = NetActionIndex(view, action);
                            mask[static_cast<size_t>(index / 8)] |= static_cast<uint8_t>(1U << (index % 8));
                        }
                        bytes.insert(bytes.end(), mask.begin(), mask.end());
                        bytes.push_back(taught.has_value() ? static_cast<uint8_t>(NetActionIndex(view, *taught)) : kNetNoTeacher);
                        bytes.push_back(static_cast<uint8_t>(NetActionIndex(view, drawn.action)));
                        bytes.push_back(actor);
                        Append(bytes, drawn.logChance);
                        Append(bytes, int32_t{0});
                        Append(bytes, seed);
                    }
                }
                if (const HandStatus applied = hand.Apply(actor, drawn.action); !applied.has_value()) {
                    return Format("seed {} seat {}: the model refused the action ({})", seed, static_cast<int>(actor), EnumUtils<HandError>::ToString(applied.error()));
                }
            }

            const HandSettlement settlement = SettleHand(hand);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (!written[seat]) {
                    continue;
                }
                const int32_t points = settlement.deltas[seat];
                ++rows.hands;
                rows.points += points;
                Vector<uint8_t>& bytes = seatRows[seat];
                for (size_t row = 0; row < bytes.size(); row += kNetRowSize) {
                    std::memcpy(bytes.data() + row + kNetRowNumbers + sizeof(float), &points, sizeof(points));
                }
                rows.bytes.insert(rows.bytes.end(), bytes.begin(), bytes.end());
            }
            return {};
        }

        String PlaySeed(const NetRowsConfig& config, uint32_t seed, SeedRows& rows) {
            if (config.allSeats) {
                return PlayHand(config, seed, {true, true, true, true}, rows);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                Array<bool, kSeatCount> written{};
                written[seat] = true;
                if (String error = PlayHand(config, seed, written, rows); !error.empty()) {
                    return error;
                }
            }
            return {};
        }

        /// Plays no search and no oracle: a row needs an answer at once (and the `netsearch` player searches).
        bool AnswersAtOnce(const ArenaPlayer& player) {
            return !player.random && player.oracle == OracleKind::None && !player.netSearch.has_value();
        }

    }  // namespace

    String ValidateNetRowsConfig(const NetRowsConfig& config) {
        ArenaConfig arena;
        arena.first = config.first;
        arena.count = config.count;
        arena.focus.push_back(config.player);
        arena.others = config.others;
        arena.settings = config.settings;
        arena.jobs = config.jobs;
        if (String problem = ValidateArenaConfig(arena); !problem.empty()) {
            return problem;
        }
        for (const ArenaPlayer* player : {&config.player, &config.others, config.teacher.has_value() ? &*config.teacher : &config.player}) {
            if (!AnswersAtOnce(*player)) {
                return Format("\"{}\" writes no rows: the players of the rows are levels and networks", player->name);
            }
        }
        if (config.sample && !config.player.net) {
            return Format("\"{}\" has no chances to draw by: only a network is sampled", config.player.name);
        }
        return {};
    }

    std::expected<NetRowsResult, String> WriteNetRows(const NetRowsConfig& config, NetRowsSink sink) {
        if (String problem = ValidateNetRowsConfig(config); !problem.empty()) {
            return std::unexpected(eastl::move(problem));
        }
        Vector<uint8_t> header(kNetRowsMagic.begin(), kNetRowsMagic.end());
        for (const size_t number : {static_cast<size_t>(kNetInputVersion), kNetPlaneCount, static_cast<size_t>(kKindCount), kNetScalarCount, static_cast<size_t>(kNetActionCount), kNetRowSize}) {
            Append(header, static_cast<uint32_t>(number));
        }
        if (String error = sink(header); !error.empty()) {
            return std::unexpected(eastl::move(error));
        }
        NetRowsResult result;
        for (int begin = 0; begin < config.count; begin += kSeedsPerPortion) {
            const int count = eastl::min(kSeedsPerPortion, config.count - begin);
            Vector<SeedRows> portion(static_cast<size_t>(count));
            String error = Tools::PlaySeeds(count, config.jobs,
                                            [&] { return [&](int index) { return PlaySeed(config, config.first + static_cast<uint32_t>(begin + index), portion[static_cast<size_t>(index)]); }; });
            if (!error.empty()) {
                return std::unexpected(eastl::move(error));
            }
            for (const SeedRows& rows : portion) {
                if (String failed = sink(rows.bytes); !failed.empty()) {
                    return std::unexpected(eastl::move(failed));
                }
                result.hands += rows.hands;
                result.points += rows.points;
                result.rows += static_cast<int64_t>(rows.bytes.size() / kNetRowSize);
            }
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
