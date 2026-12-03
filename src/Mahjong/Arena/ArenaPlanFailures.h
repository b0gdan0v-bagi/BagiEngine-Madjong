#pragma once

#include <Mahjong/Arena/ArenaPlanClasses.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/Game/ComputerPlans.h>

namespace BECore::Mahjong::Arena {

    /*
     * Where the plan hands of the one-suit plan end (`docs/bot-search.md`, "Where the plan hands end"): one focus player plays every
     * seed on each of the four seats, once as it is and once as its comparator (the same weights, no plan) on the same wall. One hand
     * is a (seed, focus seat); the seed is the independent unit of every interval. A plan hand is one in which the plan was active at
     * some own decision of the seat (`ActiveHandPlan`, the test of `tests/ArenaHandPlanShareTest.cpp`).
     */

    /// How a hand ended, as much of `HandRecord` as the tables read.
    struct PlanHandEnd {
        /// `kNoSeat` for a drawn hand.
        Seat winner = kNoSeat;
        /// The discarder of the winning tile, the owner of a robbed kong, the winner for a self-draw, `kNoSeat` for a drawn hand.
        Seat from = kNoSeat;
        /// The winner's breakdown holds `ScoreKind::OneSuitWithHonours` or `OneSuitNoHonours`.
        bool oneSuit = false;

        bool operator==(const PlanHandEnd&) const = default;
    };

    [[nodiscard]] PlanHandEnd EndOfRecord(const HandRecord& record);

    /// The own turn (`Phase::Discard`) of a seat that has made `discard` discards, the first one of that number. The plan shanten is
    /// `PlanShantenOfView` of the view: that of the 3n + 2 tiles, the best discard's.
    struct PlanTurnPoint {
        bool seen = false;
        /// The plan was active at this decision.
        bool active = false;
        int8_t planShanten = 0;

        bool operator==(const PlanTurnPoint&) const = default;
    };

    /// The state of the seat at the first own decision with the plan active.
    struct PlanFirstActive {
        /// The discards the seat has made.
        int discard = 0;
        /// `PlanShantenOfView`: of 3n + 2 tiles on an own turn, of 3n + 1 in a claim window (`ownTurn` tells which).
        int planShanten = 0;
        /// `Shanten` of the whole concealed hand with the melds, read the same way.
        int wholeShanten = 0;
        /// The honour tiles of the concealed hand and the melds.
        int honours = 0;
        /// The longest suit and the honours together, the concealed hand and the melds.
        int suitAndHonours = 0;
        bool ownTurn = false;

        bool operator==(const PlanFirstActive&) const = default;
    };

    /// One own-turn point for each discard number 0..`kPlanFromDiscardMax`; a larger number is read as the last.
    inline constexpr size_t kPlanTurnPoints = static_cast<size_t>(kPlanFromDiscardMax) + 1;

    /// One hand of the focus player on one seat, with its comparator.
    struct PlanHandTrace {
        uint32_t seed = 0;
        Seat seat = 0;

        /// The plan run: what the seat got and how the hand ended.
        int points = 0;
        PlanHandEnd end;
        /// The comparator on the same wall.
        int comparatorPoints = 0;
        PlanHandEnd comparatorEnd;

        /// The plan was active at some own decision (a plan hand).
        bool active = false;
        /// Valid when `active`.
        PlanFirstActive first;
        Array<PlanTurnPoint, kPlanTurnPoints> turns{};
        /// Between consecutive own decisions: the plan on and then off, off and then on (the first turn-on counts), and the turns-on
        /// that came after an off.
        int offSwitches = 0;
        int onSwitches = 0;
        int reactivations = 0;
        /// The own claim windows in which the active plan refused a legal chow, pung or kong (`PlanAllowsClaim`).
        int refusedClaims = 0;

        bool operator==(const PlanHandTrace&) const = default;

        [[nodiscard]] bool Won() const noexcept {
            return end.winner == seat;
        }
        [[nodiscard]] bool ComparatorWon() const noexcept {
            return comparatorEnd.winner == seat;
        }
    };

    struct PlanFailuresConfig {
        /// The seeds, the one focus player, the others, the rules and the threads, as in the arena. The threads play whole seeds only,
        /// and `timing` is not read.
        ArenaConfig arena;
    };

    struct PlanFailuresResult {
        PlanFailuresConfig config;
        /// By seed, then seat: `4 x count` of them.
        Vector<PlanHandTrace> traces;
        /// Hands in which the plan was never active and the comparator got other points or another end: the contract of the plan's
        /// knobs ("a knob that is off draws nothing from the rng") says there are none.
        int64_t neverActiveDifferent = 0;
    };

    /// The focus player's profile as the comparator plays it: the same weights and knobs, no plan (`handPlan`, `planFromDiscard`,
    /// `planByHand`, `planMemory`, the two leave knobs, the two decide knobs, `planDecideUnlessLifted` and `planWorthMin` cleared).
    [[nodiscard]] ArenaPlayer ComparatorOf(const ArenaPlayer& focus);

    /**
     * @brief Writes what the focus seat's own decisions say of its plan into a trace.
     *
     * Read only (`HandObserver`): the hand and its record are those without it. It reads `MakeTableView(hand, seat)` at the seat's own
     * decisions (`actor == seat`) and nothing else, so it sees what the computer player sees. Fills `active`, `first`, `turns`,
     * the switches and `refusedClaims`; the player's `profile` is the one `ActiveHandPlan` is asked with, once the rules have paid for
     * the plan: where `planWorthMin` is above 0 and `PlanWorthGate` says the rules do not pay, no hand of the seat is a plan hand
     * (the player plays its profile without the plan there).
     */
    class PlanTraceObserver {
    public:
        PlanTraceObserver(Seat seat, const LevelProfile& profile, PlanHandTrace& trace) noexcept : _seat(seat), _profile(profile), _trace(trace) {}

        void operator()(const HandModel& hand, Seat actor);

    private:
        Seat _seat;
        const LevelProfile& _profile;
        PlanHandTrace& _trace;
        bool _seenDecision = false;
        bool _wasActive = false;
        bool _hasOff = false;
        PlanWorthGate _worth;
    };

    /**
     * @brief Empty when `config` can be played, else the reason.
     *
     * The bounds of `ValidateArenaConfig`; exactly one focus player, a computer player (not random, not an oracle) that plays the
     * one-suit plan (`handPlan` is `kHandPlanOneSuit`) without `planMemory` and without a decide knob
     * (`planDecideGap`, `planDecideFrom`): the activity is read from the view alone, so a plan that a memory turns on would be missed
     * and a hand the player refuses once would be counted as a plan hand with no difference; the plan shanten is the one-suit plan's.
     * For the same reason none with a plan search (`planSearchWorlds`).
     */
    [[nodiscard]] String ValidatePlanFailuresConfig(const PlanFailuresConfig& config);

    /**
     * @brief Plays every seed for the focus player on each seat, with the plan and with its comparator, and traces the plan run.
     *
     * The same config gives the same result at any `jobs`. An invalid config and a refused action of the model are an error text;
     * that of a played seed names the lowest seed that failed.
     */
    [[nodiscard]] std::expected<PlanFailuresResult, String> RunPlanFailures(const PlanFailuresConfig& config);

}  // namespace BECore::Mahjong::Arena
