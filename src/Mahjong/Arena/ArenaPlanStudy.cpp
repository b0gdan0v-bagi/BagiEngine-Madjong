#include "ArenaPlanStudy.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Arena/ArenaChartsClasses.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>

namespace BECore::Mahjong::Arena {

    namespace {

        /// A seat of a seed at the classification point.
        struct SeatPoint {
            PlanHandFeatures features;
            bool reached = false;

            bool operator==(const SeatPoint&) const = default;
        };

        /// What the focus seat got from one hand.
        struct HandOutcome {
            int points = 0;
            bool won = false;
        };

        /// The slots of a run: a seed writes only its own.
        struct StudyHands {
            size_t players = 0;
            /// By seed, then seat.
            Vector<SeatPoint> seats;
            /// By seed, then focus player, then seat.
            Vector<HandOutcome> outcomes;

            [[nodiscard]] SeatPoint& SeatOf(size_t seed, Seat seat) {
                return seats[seed * kSeatCount + static_cast<size_t>(seat)];
            }

            [[nodiscard]] const SeatPoint& SeatOf(size_t seed, Seat seat) const {
                return seats[seed * kSeatCount + static_cast<size_t>(seat)];
            }

            [[nodiscard]] HandOutcome& OutcomeOf(size_t seed, size_t player, Seat seat) {
                return outcomes[(seed * players + player) * kSeatCount + static_cast<size_t>(seat)];
            }

            [[nodiscard]] const HandOutcome& OutcomeOf(size_t seed, size_t player, Seat seat) const {
                return outcomes[(seed * players + player) * kSeatCount + static_cast<size_t>(seat)];
            }
        };

        /// The dealt hands of the seed as the points of the four seats.
        void ReadDealtSeats(uint32_t seed, const MahjongSettings& settings, size_t index, StudyHands& hands) {
            ArenaDeal deal = MakeArenaDeal(seed, settings);
            const Array<PlayerHand, kSeatCount> dealt = DealHands(deal.wall, deal.east, settings.flowers);
            const SeatWinds winds = MakeSeatWinds(deal.east);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                hands.SeatOf(index, seat) = {ClassifyPlanHand(dealt[seat], winds[seat], kArenaRoundWind, settings.rules), true};
            }
        }

        /// Plays the seed `first + index` for every focus player on every seat. An empty string is done.
        String PlayStudySeed(const PlanStudyConfig& config, int index, StudyHands& hands) {
            BE_PROFILE_SCOPE("Arena::PlanStudySeed");
            const ArenaConfig& arena = config.arena;
            const uint32_t seed = arena.first + static_cast<uint32_t>(index);
            const size_t slot = static_cast<size_t>(index);
            if (config.classesAt == 0) {
                ReadDealtSeats(seed, arena.settings, slot, hands);
            }
            ArenaPlayers players;
            players.fill(arena.others);
            for (size_t f = 0; f < arena.focus.size(); ++f) {
                const ArenaPlayer& focus = arena.focus[f];
                for (Seat focusSeat = 0; focusSeat < kSeatCount; ++focusSeat) {
                    SeatPoint point;
                    const HandObserver observer = [&config, &point, focusSeat](const HandModel& hand, Seat) {
                        const PlayerHand& held = hand.GetHand(focusSeat);
                        if (!point.reached && held.discardCount >= config.classesAt) {
                            point = {ClassifyPlanHand(held, hand.SeatWind(focusSeat), hand.RoundWind(), config.arena.settings.rules), true};
                        }
                    };
                    players[focusSeat] = focus;
                    const std::expected<HandRecord, String> record = PlayArenaHand(seed, arena.settings, players, false, nullptr, config.classesAt > 0 ? &observer : nullptr);
                    players[focusSeat] = arena.others;
                    if (!record.has_value()) {
                        return Format("focus {}: {}", focus.name.c_str(), record.error().c_str());
                    }
                    if (config.classesAt > 0) {
                        if (f == 0) {
                            hands.SeatOf(slot, focusSeat) = point;
                        } else if (!(hands.SeatOf(slot, focusSeat) == point)) {
                            return Format("seed {} seat {}: focus {} does not have the hand of {} after discard {}", seed, static_cast<int>(focusSeat), focus.name.c_str(),
                                          arena.focus.front().name.c_str(), config.classesAt);
                        }
                    }
                    hands.OutcomeOf(slot, f, focusSeat) = {record->deltas[focusSeat], record->winner == focusSeat};
                }
            }
            return {};
        }

        /// The row of the hands whose features `inClass` takes.
        template <typename TInClass>
        PlanStudyRow RowOf(const StudyHands& hands, size_t seedCount, const TInClass& inClass) {
            const size_t others = hands.players - 1;
            Vector<Vector<SeedShare>> points(others);
            Vector<Vector<SeedShare>> wins(others);
            PlanStudyRow row;
            for (size_t seed = 0; seed < seedCount; ++seed) {
                Array<bool, kSeatCount> in{};
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const SeatPoint& point = hands.SeatOf(seed, seat);
                    in[seat] = point.reached && inClass(point.features);
                }
                const int count = static_cast<int>(eastl::count(in.begin(), in.end(), true));
                if (count == 0) {
                    continue;
                }
                row.hands += count;
                ++row.seeds;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (in[seat]) {
                        const HandOutcome& base = hands.OutcomeOf(seed, 0, seat);
                        row.baselineWins += base.won ? 1 : 0;
                        row.baselinePoints += base.points;
                    }
                }
                for (size_t other = 0; other < others; ++other) {
                    SeedShare pointShare{count, 0.0};
                    SeedShare winShare{count, 0.0};
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        if (in[seat]) {
                            const HandOutcome& base = hands.OutcomeOf(seed, 0, seat);
                            const HandOutcome& own = hands.OutcomeOf(seed, other + 1, seat);
                            pointShare.sum += own.points - base.points;
                            winShare.sum += Tools::kPercent * (static_cast<int>(own.won) - static_cast<int>(base.won));
                        }
                    }
                    points[other].push_back(pointShare);
                    wins[other].push_back(winShare);
                }
            }
            row.differences.reserve(others);
            for (size_t other = 0; other < others; ++other) {
                row.differences.push_back({ClusteredMean(points[other]), ClusteredMean(wins[other])});
            }
            return row;
        }

        LevelProfile WithoutPlan(LevelProfile profile) noexcept {
            profile.handPlan = kHandPlanSpeed;
            profile.planFromDiscard = 0;
            profile.planByHand = false;
            profile.planMemory = false;
            profile.planLeaveFrom = 0;
            profile.planLeaveAbove = 0;
            profile.planDecideGap = 0;
            profile.planDecideFrom = 0;
            profile.planDecideUnlessLifted = false;
            profile.planWorthMin = 0;
            return profile;
        }

    }  // namespace

    bool PlanStudyRow::IsFew() const noexcept {
        return hands < kFewRows || seeds < kFewSeeds;
    }

    MeanInterval ClusteredMean(const Vector<SeedShare>& seeds) {
        double sum = 0.0;
        int64_t hands = 0;
        size_t counted = 0;
        for (const SeedShare& seed : seeds) {
            if (seed.hands > 0) {
                sum += seed.sum;
                hands += seed.hands;
                ++counted;
            }
        }
        if (counted == 0) {
            return {};
        }
        const double ratio = sum / static_cast<double>(hands);
        const double meanHands = static_cast<double>(hands) / static_cast<double>(counted);
        Vector<double> values;
        values.reserve(counted);
        for (const SeedShare& seed : seeds) {
            if (seed.hands > 0) {
                values.push_back(ratio + (seed.sum - ratio * seed.hands) / meanHands);
            }
        }
        return Tools::MeanCi(values);
    }

    String ValidatePlanStudyConfig(const PlanStudyConfig& config) {
        const ArenaConfig& arena = config.arena;
        if (String problem = ValidateArenaConfig(arena); !problem.empty()) {
            return problem;
        }
        if (arena.focus.size() < kMinPlanStudyPlayers) {
            return Format("the study compares the focus players with the first one, so it takes at least {}, not {}", kMinPlanStudyPlayers, arena.focus.size());
        }
        if (config.classesAt < 0 || config.classesAt > kPlanFromDiscardMax) {
            return Format("the classes are read after discard {}, it must be from 0 to {}", config.classesAt, kPlanFromDiscardMax);
        }
        const LevelProfile& baseline = arena.focus.front().profile;
        for (const ArenaPlayer& player : arena.focus) {
            if (player.random || player.net || player.netSearch.has_value() || player.oracle != OracleKind::None) {
                return Format("the study plays computer players only, not {}", player.name.c_str());
            }
            if (player.profile.classicNet) {
                return Format("the study plays computer players of knobs, and {} is the network under the classic rules (classicNet): set classicNet=0", player.name.c_str());
            }
            if (config.classesAt == 0) {
                continue;
            }
            if (player.profile.planSearchWorlds > 0) {
                return Format("with the classes read after discard {} no focus player has a plan search (planSearchWorlds), which chooses its plan from the first decision on, and {} has one",
                              config.classesAt, player.name.c_str());
            }
            if (!(WithoutPlan(player.profile) == WithoutPlan(baseline))) {
                return Format("with the classes read after discard {} every focus player is the first one apart from its plan, and {} is not", config.classesAt, player.name.c_str());
            }
            if (player.profile.handPlan != kHandPlanSpeed && player.profile.planFromDiscard < config.classesAt) {
                return Format("{} starts its plan after discard {}, before the classes are read after discard {}", player.name.c_str(), player.profile.planFromDiscard, config.classesAt);
            }
        }
        return {};
    }

    std::expected<PlanStudyResult, String> RunPlanStudy(const PlanStudyConfig& config) {
        if (String problem = ValidatePlanStudyConfig(config); !problem.empty()) {
            return std::unexpected(eastl::move(problem));
        }
        const size_t seedCount = static_cast<size_t>(config.arena.count);
        StudyHands hands;
        hands.players = config.arena.focus.size();
        hands.seats.resize(seedCount * kSeatCount);
        hands.outcomes.resize(seedCount * hands.players * kSeatCount);
        const String error = Tools::PlaySeeds(config.arena.count, config.arena.jobs, [&] { return [&](int index) { return PlayStudySeed(config, index, hands); }; });
        if (!error.empty()) {
            return std::unexpected(error);
        }

        PlanStudyResult result;
        result.config = config;
        result.unreached = eastl::count_if(hands.seats.begin(), hands.seats.end(), [](const SeatPoint& point) { return !point.reached; });
        result.all = RowOf(hands, seedCount, [](const PlanHandFeatures&) { return true; });
        for (const PlanClassTable& table : PlanClassTables()) {
            Vector<PlanStudyRow> rows;
            rows.reserve(table.classes.size());
            for (size_t index = 0; index < table.classes.size(); ++index) {
                rows.push_back(RowOf(hands, seedCount, [&table, index](const PlanHandFeatures& features) { return table.classOf(features) == index; }));
            }
            result.tables.push_back(eastl::move(rows));
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
