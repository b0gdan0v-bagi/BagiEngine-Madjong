#include "ArenaRun.h"

#include <Mahjong/Arena/ArenaNetSearch.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>

namespace BECore::Mahjong::Arena {

    namespace {

        /// Other seats won and the seat is none of them.
        bool IsLost(const HandRecord& record, Seat seat) {
            return IsSeat(record.winner) && !record.HasWon(seat);
        }

        /// Another seat won on the seat's discard or by robbing its kong.
        bool IsGaveWin(const HandRecord& record, Seat seat) {
            return IsLost(record, seat) && record.source != WinSource::SelfDraw && record.from == seat;
        }

        void AddSeat(ArenaTally& tally, const HandRecord& record, Seat seat) {
            ++tally.hands;
            tally.points += record.deltas[seat];
            tally.declared += record.declared[seat] ? 1 : 0;
            tally.drawn += record.kind == ResultKind::Drawn ? 1 : 0;
            tally.decisions += record.decisions[seat];
            tally.nanoseconds += record.nanoseconds[seat];
            tally.slowestNanoseconds = eastl::max(tally.slowestNanoseconds, record.slowestNanoseconds[seat]);
            if (record.HasWon(seat)) {
                ++tally.wins;
                tally.winScore += record.scores[seat];
                for (const ScoreKind kind : record.winner == seat ? record.winKinds : record.alsoWonKinds[seat]) {
                    ++tally.winsByKind[static_cast<size_t>(kind)];
                }
                tally.selfDraws += record.source == WinSource::SelfDraw ? 1 : 0;
            } else if (IsLost(record, seat)) {
                ++tally.lost;
                tally.lostPoints += record.deltas[seat];
                tally.standingScore += record.scores[seat];
                tally.gaveWin += IsGaveWin(record, seat) ? 1 : 0;
            }
        }

        /// What one seed gives one focus player: its row and the tallies of its four hands. Each seed writes only its own slots.
        struct SeedPlay {
            SeedRow row;
            ArenaTally focus;
            ArenaTally others;
            Array<int64_t, kSeatCount> winsBySeat{};
        };

        void AddTally(ArenaTally& total, const ArenaTally& part) {
            total.hands += part.hands;
            total.wins += part.wins;
            total.points += part.points;
            total.drawn += part.drawn;
            total.declared += part.declared;
            total.winScore += part.winScore;
            total.selfDraws += part.selfDraws;
            total.lost += part.lost;
            total.gaveWin += part.gaveWin;
            total.lostPoints += part.lostPoints;
            total.standingScore += part.standingScore;
            for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
                total.winsByKind[kind] += part.winsByKind[kind];
            }
            total.decisions += part.decisions;
            total.nanoseconds += part.nanoseconds;
            total.slowestNanoseconds = eastl::max(total.slowestNanoseconds, part.slowestNanoseconds);
        }

        /// Plays the seed `config.first + index` for every focus player into `plays[f]` (`f` the place in the focus list). An empty
        /// string is done; else the error of the first focus player whose hand failed.
        String PlaySeed(const ArenaConfig& config, const ArenaHandPlayer& playHand, int index, const WorldLoop& worlds, Span<SeedPlay> plays) {
            BE_PROFILE_SCOPE("Arena::Seed");
            ArenaPlayers players;
            players.fill(config.others);
            const uint32_t seed = config.first + static_cast<uint32_t>(index);
            for (size_t f = 0; f < config.focus.size(); ++f) {
                const ArenaPlayer& focus = config.focus[f];
                SeedPlay& play = plays[f];
                play.row.seed = seed;
                for (Seat focusSeat = 0; focusSeat < kSeatCount; ++focusSeat) {
                    players[focusSeat] = focus;
                    const std::expected<HandRecord, String> record = playHand(seed, players, config.timing, worlds);
                    players[focusSeat] = config.others;
                    if (!record.has_value()) {
                        return Format("focus {}: {}", focus.name.c_str(), record.error().c_str());
                    }
                    AddSeat(play.focus, *record, focusSeat);
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        if (seat != focusSeat) {
                            AddSeat(play.others, *record, seat);
                        }
                    }
                    const bool won = record->HasWon(focusSeat);
                    play.row.pointsOfFocus += record->deltas[focusSeat];
                    play.row.winsOfFocus += won ? 1 : 0;
                    play.row.drawn += record->kind == ResultKind::Drawn ? 1 : 0;
                    play.row.declared += record->declared[focusSeat] ? 1 : 0;
                    play.row.winScore += won ? record->scores[focusSeat] : 0;
                    const bool lost = IsLost(*record, focusSeat);
                    play.row.lostHands += lost ? 1 : 0;
                    play.row.standingScore += lost ? record->scores[focusSeat] : 0;
                    play.row.gaveWin += IsGaveWin(*record, focusSeat) ? 1 : 0;
                    play.winsBySeat[focusSeat] += won ? 1 : 0;
                }
            }
            return {};
        }

        int ThreadsFor(const ArenaConfig& config) {
            return std::min(config.jobs, config.count);
        }

        /// Counts the seed thread itself, so the seed threads together never use more than `jobs`.
        int WorldThreadsFor(const ArenaConfig& config) {
            return std::max(1, config.jobs / ThreadsFor(config));
        }

        /// The state of one seed thread for `Tools::PlaySeeds`: its own pool for the worlds of a search decision, and the seeds it takes.
        class SeedWorker {
        public:
            SeedWorker(const ArenaConfig& config, const ArenaHandPlayer& playHand, Vector<SeedPlay>& plays, int worldThreads)
                : _config(config), _playHand(playHand), _plays(plays), _pool(worldThreads), _worlds(_pool.AsLoop()) {}

            String operator()(int index) {
                const size_t focusCount = _config.focus.size();
                return PlaySeed(_config, _playHand, index, _worlds, Span<SeedPlay>(_plays.data() + static_cast<size_t>(index) * focusCount, focusCount));
            }

        private:
            const ArenaConfig& _config;
            const ArenaHandPlayer& _playHand;
            Vector<SeedPlay>& _plays;
            Tools::WorldThreads _pool;
            WorldLoop _worlds;
        };

    }  // namespace

    String ValidateArenaConfig(const ArenaConfig& config) {
        if (config.focus.empty()) {
            return "no focus player to play";
        }
        if (config.count < 1) {
            return Format("the number of seeds is {}, it must be at least 1", config.count);
        }
        if (config.count > kMaxSeeds) {
            return Format("the number of seeds is {}, it must be from 1 to {}", config.count, kMaxSeeds);
        }
        if (static_cast<int64_t>(config.count) * static_cast<int64_t>(config.focus.size()) > kMaxSeeds) {
            return Format("{} seeds for {} focus players are {} results to keep, at most {} (the seeds times the focus players)", config.count, config.focus.size(),
                          static_cast<int64_t>(config.count) * static_cast<int64_t>(config.focus.size()), kMaxSeeds);
        }
        if (!IsPlayable(config.settings)) {
            return Format("no match can be played with these settings: a number of the rules '{}' or of the limit is outside its bound", RulesNameOf(config.settings));
        }
        const uint64_t last = static_cast<uint64_t>(config.first) + static_cast<uint64_t>(config.count) - 1;
        if (last > std::numeric_limits<uint32_t>::max()) {
            return Format("the seeds {} .. {} run past the largest seed", config.first, last);
        }
        for (const ArenaPlayer& player : config.focus) {
            if (const Optional<String> refusal = NetSearchRulesRefusal(player, config.settings)) {
                return *refusal;
            }
        }
        if (const Optional<String> refusal = NetSearchRulesRefusal(config.others, config.settings)) {
            return *refusal;
        }
        if (config.jobs < 1 || config.jobs > kMaxJobs) {
            return Format("the number of threads is {}, it must be from 1 to {}", config.jobs, kMaxJobs);
        }
        return {};
    }

    std::expected<ArenaResult, String> RunArena(const ArenaConfig& config) {
        return RunArena(config, [&config](uint32_t seed, const ArenaPlayers& players, bool timing, const WorldLoop& worlds) { return PlayArenaHand(seed, config.settings, players, timing, &worlds); });
    }

    std::expected<ArenaResult, String> RunArena(const ArenaConfig& config, const ArenaHandPlayer& playHand) {
        const String problem = ValidateArenaConfig(config);
        if (!problem.empty()) {
            return std::unexpected(problem);
        }
        const size_t focusCount = config.focus.size();
        const size_t seedCount = static_cast<size_t>(config.count);
        // A thread writes only the slots of the seeds it took.
        Vector<SeedPlay> plays(seedCount * focusCount);
        const int worldThreads = WorldThreadsFor(config);
        const String error = Tools::PlaySeeds(config.count, ThreadsFor(config), [&] { return SeedWorker{config, playHand, plays, worldThreads}; });
        if (!error.empty()) {
            return std::unexpected(error);
        }

        ArenaResult result;
        result.first = config.first;
        result.count = config.count;
        result.others = config.others;
        result.settings = config.settings;
        result.timing = config.timing;
        for (size_t f = 0; f < focusCount; ++f) {
            FocusResult focus;
            focus.player = config.focus[f];
            focus.rows.reserve(seedCount);
            for (size_t index = 0; index < seedCount; ++index) {
                const SeedPlay& play = plays[index * focusCount + f];
                focus.rows.push_back(play.row);
                AddTally(focus.focus, play.focus);
                AddTally(focus.others, play.others);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    focus.winsBySeat[seat] += play.winsBySeat[seat];
                }
            }
            result.focus.push_back(eastl::move(focus));
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
