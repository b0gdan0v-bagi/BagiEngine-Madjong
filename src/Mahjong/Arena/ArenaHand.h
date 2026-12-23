#pragma once

#include <EASTL/array.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>

namespace BECore::Mahjong::Arena {

    /// The seeding of the random seats' shared rng, as in `ComputerStrengthTest`; changing either moves every random seat and with it
    /// the reference numbers.
    inline constexpr uint32_t kRandomSeatSeedFactor = 13;
    inline constexpr uint32_t kRandomSeatSeedOffset = 5;

    /// The round wind of every hand of the arena.
    inline constexpr Wind kArenaRoundWind = Wind::East;

    /// The four players of a hand, by seat.
    using ArenaPlayers = Array<ArenaPlayer, kSeatCount>;

    /// What the plan search of one seat chose in a hand (`LevelProfile::planSearchWorlds`): nothing for a seat that never thought, so
    /// for every seat without it.
    struct SearchedPlans {
        /// The plan of the seat's first thinking decision.
        Optional<int> first;
        /// Indexed by the plan (`kHandPlan...`): chosen at some thinking decision.
        Array<bool, kHandPlanMax + 1> chosen{};
    };

    /// What happened in one hand of the arena.
    struct HandRecord {
        ResultKind kind = ResultKind::Drawn;
        /// `kNoSeat` for a drawn hand.
        Seat winner = kNoSeat;
        /// The further winners of the same tile (`HandSettlement::alsoWon`); `source` and `from` are theirs too.
        Array<bool, kSeatCount> alsoWon{};
        /// The rounded score of each seat (`HandSettlement::scores`).
        SeatScores scores{};
        /// The change of each seat's points (`HandSettlement::deltas`).
        SeatScores deltas{};
        Seat east = 0;
        /// How the hand was won (meaningful when `winner` is a seat).
        WinSource source = WinSource::SelfDraw;
        /// Who discarded the winning tile (`HandResult::from`): the owner of the kong for a robbed kong, the winner for a self-draw,
        /// `kNoSeat` for a drawn hand.
        Seat from = kNoSeat;
        /// The kinds of the lines of the winner's breakdown, each once, in the order of the breakdown (empty for a drawn hand; a limit
        /// hand is its one line).
        Vector<ScoreKind> winKinds;
        /// `winKinds` of each seat of `alsoWon`, empty for every other seat.
        Array<Vector<ScoreKind>, kSeatCount> alsoWonKinds{};
        /// Whether the seat declared the calling hand in this hand.
        Array<bool, kSeatCount> declared{};
        /// The actions each seat chose.
        Array<int, kSeatCount> decisions{};
        /// The plans of each seat's plan search; no report prints them.
        Array<SearchedPlans, kSeatCount> searchedPlans{};
        /// Wall-clock time spent choosing; filled only when timing was asked for, the one field that is not a function of the arguments.
        Array<int64_t, kSeatCount> nanoseconds{};
        /// The slowest single decision of each seat, measured the same way (0 without timing).
        Array<int64_t, kSeatCount> slowestNanoseconds{};

        [[nodiscard]] bool HasWon(Seat seat) const {
            return winner == seat || alsoWon[seat];
        }
    };

    /// What the hand of a seed starts from: its wall, before the deal, and its East.
    struct ArenaDeal {
        Wall wall;
        Seat east = 0;
    };

    /// The wall `PlayArenaHand` begins the hand of `seed` with, so whoever deals from it (`DealHands`) sees the hands of that play.
    [[nodiscard]] ArenaDeal MakeArenaDeal(uint32_t seed, const MahjongSettings& settings);

    /// Called before each action with the model as it stands, and once more with the hand finished (`actor` is `kNoSeat`); it reads
    /// only, so the hand and its record are the same with or without one.
    using HandObserver = MoveOnlyFunction<void(const HandModel& hand, Seat actor)>;

    /**
     * @brief Plays the hand of `seed` under `settings` with `players` on the four seats and says what happened.
     *
     * Follows the conventions of `ComputerStrengthTest` (the wall, `east = seed % 4`, `kArenaRoundWind`, `ComputerTable::NextActor`, the
     * seat seeds, one shared rng and `ChooseSeekWin` for the random seats), so the old numbers come out: do not "tidy" any of them.
     * The wall is made by `settings` and the hand plays by its rules; the players read them from their views.
     * Deterministic: the same arguments give the same record (the nanoseconds apart, which are measured only with `timing`).
     *
     * `worlds` plays the worlds of a search or plan search decision (`RunWorlds`): null on the calling thread, a loop possibly on
     * several. The record is the same either way; the time of a decision is its wall time, its worlds included. The `observer` is
     * outside the timed decision.
     *
     * A refused action, a computer seat with nothing to choose from or a hand that does not end is a defect and comes back as an error
     * text naming the seed and the seat; it is never swallowed.
     */
    [[nodiscard]] std::expected<HandRecord, String> PlayArenaHand(uint32_t seed, const MahjongSettings& settings, const ArenaPlayers& players, bool timing = false, const WorldLoop* worlds = nullptr,
                                                                  const HandObserver* observer = nullptr);

    /**
     * @brief The action of a `decision` of `player`: an `action` as it is, a run (`run` or `planRun`) played to its end through
     *        `worlds` (null: one world after another on the calling thread, which gives the same answer) and its `Result()`. The
     *        caller applies the action, so `player` absorbs the decision here.
     *
     * With a non-empty `source` a search run takes its worlds from it first (an oracle's: `MakeTrueWorlds`); with a `rolloutNet` it
     * plays its rollouts by that network (`SearchRun::UseRolloutNet`: a `netsearch` player's).
     */
    [[nodiscard]] HandAction FinishDecision(ComputerPlayer& player, PlayerDecision decision, const WorldLoop* worlds, WorldSource source = {}, IntrusivePtr<const ComputerNet> rolloutNet = {});

    /// A run (a `SearchRun` or a `PlanRun`) played to its end: its worlds through `worlds` (null: one after another on the calling
    /// thread, the same answer) and its `Result()`.
    template <typename TRun>
    [[nodiscard]] HandAction PlayRun(TRun& run, const WorldLoop* worlds) {
        if (worlds != nullptr) {
            run.RunWorlds(*worlds);
        } else {
            run.RunWorlds(Tools::SerialWorldLoop);
        }
        return run.Result();
    }

    /// The most actions one hand may take before it counts as stuck.
    inline constexpr int kArenaStepLimit = 2000;

}  // namespace BECore::Mahjong::Arena
