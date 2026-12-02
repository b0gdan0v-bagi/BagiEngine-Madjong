#pragma once

#include <Mahjong/Arena/ArenaPlanFailures.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>

namespace BECore::Mahjong::Arena {

    /*
     * The tables of the plan failures (`docs/bot-search.md`, "Where the plan hands end"), pure functions of the traces. The bins, the
     * grids and the ceiling rule were fixed before any run: a change of one after a run makes it a different study.
     *
     * Every difference is paired within the hand (the plan run minus the comparator on the same wall) and clustered by seed
     * (`ClusteredMean`). The traces of one seed are adjacent, as `RunPlanFailures` makes them.
     */

    /// How a hand ended for the focus seat.
    enum class PlanEnd : uint8_t {
        /// The seat won with a one-suit breakdown.
        WonOneSuit,
        WonOther,
        /// Another seat won on the seat's discard (a robbed kong the seat owned included).
        LostOwnDiscard,
        /// Another seat won otherwise: its self-draw, or another seat's discard.
        LostOther,
        Drawn,
    };

    inline constexpr size_t kPlanEndCount = 5;

    [[nodiscard]] PlanEnd EndOf(const PlanHandEnd& end, Seat seat) noexcept;

    [[nodiscard]] StringView NameOf(PlanEnd end) noexcept;

    /// The three groups of the course: won (both won ends), lost (both lost ends), drawn.
    enum class PlanGroup : uint8_t { Won, Lost, Drawn };

    inline constexpr size_t kPlanGroupCount = 3;

    [[nodiscard]] PlanGroup GroupOf(PlanEnd end) noexcept;

    [[nodiscard]] StringView NameOf(PlanGroup group) noexcept;

    /// The hands of a set, paired with their comparator.
    struct PlanCell {
        int64_t hands = 0;
        /// The seeds with a hand in the set.
        int seeds = 0;
        int64_t planPoints = 0;
        int64_t comparatorPoints = 0;
        /// The hands by the plan run's end, indexed by `PlanEnd`.
        Array<int64_t, kPlanEndCount> ends{};
        /// The plan run minus the comparator, points a hand.
        MeanInterval points;
        /// The plan run minus the comparator: wins, in percent of the hands.
        MeanInterval wins;
        /// The plan run minus the comparator: hands lost by the seat's own discard, in percent of the hands.
        MeanInterval gaveWin;

        /// Too little to judge: shown, marked, never significant (`kFewRows`, `kFewSeeds`).
        [[nodiscard]] bool IsFew() const noexcept;
    };

    /// One feature of the state at the first active decision, cut into bins whose upper edges are named constants.
    struct PlanStateTable {
        StringView name;
        /// The bins in the order they are printed.
        Span<const StringView> bins;
        /// The bin of a plan hand, an index into `bins`.
        size_t (*binOf)(const PlanFirstActive& first) noexcept = nullptr;
    };

    [[nodiscard]] Span<const PlanStateTable> PlanStateTables() noexcept;

    /// The discards made: 0, 1-2, 3-5, 6-8, 9+.
    [[nodiscard]] size_t DiscardBinOf(int discard) noexcept;
    /// The plan shanten: <=1, 2, 3, 4, 5+.
    [[nodiscard]] size_t PlanShantenBinOf(int planShanten) noexcept;
    /// The plan shanten minus the whole hand's: 0, 1, 2, 3+ (a negative value reads as 0).
    [[nodiscard]] size_t PlanMinusWholeBinOf(int difference) noexcept;
    /// The honour tiles: <=3, 4, 5, 6, 7+.
    [[nodiscard]] size_t HonoursBinOf(int honours) noexcept;
    /// The longest suit and the honours: <=9, 10, 11, 12, 13+.
    [[nodiscard]] size_t SuitAndHonoursBinOf(int suitAndHonours) noexcept;

    /// A cross table of two features of `PlanStateTables()`: the cell of a row bin and a column bin, the same bins as part 2.
    struct PlanCrossSpec {
        /// Indexes into `PlanStateTables()`.
        size_t row = 0;
        size_t column = 0;
    };

    /// Plan minus whole x discards, x honours, x suit + honours; then discards x honours.
    [[nodiscard]] Span<const PlanCrossSpec> PlanCrossSpecs() noexcept;

    /// A cut of the plan hands that could be exempt from a refusal of a late or a far plan: a named test of the first active state.
    struct PlanExceptionCandidate {
        StringView name;
        bool (*holds)(const PlanFirstActive& first) noexcept = nullptr;
    };

    /// `honours >= 5`, `honours >= 6`, `longestSuit + honours >= 11`, `>= 12`.
    [[nodiscard]] Span<const PlanExceptionCandidate> PlanExceptionCandidates() noexcept;

    /// A plan hand whose plan is two or more shanten above the whole hand's (`PlanMinusWholeBinOf` 2 or 3+): the set `planDecideGap = 2` refuses.
    [[nodiscard]] bool IsInGapSet(const PlanFirstActive& first) noexcept;

    /// The share of the plan hands, in percent, a cut must hold to qualify as an exception.
    inline constexpr double kExceptionMinShare = 3.0;

    /// A cut of the gap set qualifies as an exception when the plan run beats the comparator on it with an interval above 0, it holds at least `kExceptionMinShare` of the plan hands and
    /// it is not `few`.
    [[nodiscard]] bool QualifiesAsException(const PlanCell& cell, int64_t planHands) noexcept;

    /// The plan hands that reached one own-turn discard number, in one group.
    struct PlanCourseRow {
        int64_t reached = 0;
        /// Of them, the hands with the plan active there.
        int64_t active = 0;
        /// The sum of the plan shanten of the reached hands' own-turn views.
        int64_t shantenSum = 0;
        /// The reached hands whose plan shanten is 0 or less: ready on the plan.
        int64_t ready = 0;
    };

    /// How the plan turned off and on, per plan hands of one end.
    struct PlanSwitchRow {
        int64_t hands = 0;
        /// Hands with at least one off-switch.
        int64_t withOff = 0;
        /// Hands with a turn-on after an off.
        int64_t withReactivation = 0;
        /// The off-switches and the turn-ons after an off, together.
        int64_t switches = 0;
        /// Hands with at least one refused legal claim.
        int64_t withRefusal = 0;
        int64_t refusals = 0;
    };

    /**
     * @brief The most a change could win: the paired loss of the hands it touches, in points a hand over all hands.
     *
     * The change makes the set S play as the comparator; the gain of a hand is what that hand loses against its comparator (or, for
     * the raw danger number, its plan points). `interval` is the clustered mean over all hands of the gain, `value` its `max(0, mean)`.
     * An upper estimate: the later discards and claims of a real probe are not in it. The turn-on rows (`late`, and the gap set of part
     * 5) are the exception: a refusal at the first active decision reproduces them exactly, so they are measured values on their seeds
     * (`docs/bot-search.md`, "Decide once").
     */
    struct PlanCeiling {
        /// The hands in S.
        int64_t hands = 0;
        /// The seeds with a hand in S.
        int seeds = 0;
        double value = 0.0;
        MeanInterval interval;

        [[nodiscard]] bool IsFew() const noexcept;
    };

    /// The leave grid: the plan is off from the own turn at discard number N while its plan shanten is above K.
    inline constexpr int kLeaveFirstDiscard = 2;
    inline constexpr int kLeaveLastDiscard = 10;
    inline constexpr int kLeaveFirstShanten = 0;
    inline constexpr int kLeaveLastShanten = 4;
    inline constexpr size_t kLeaveDiscards = static_cast<size_t>(kLeaveLastDiscard - kLeaveFirstDiscard) + 1;
    inline constexpr size_t kLeaveShantens = static_cast<size_t>(kLeaveLastShanten - kLeaveFirstShanten) + 1;
    /// The late-on rows: the plan does not turn on before discard number N.
    inline constexpr int kLateFirstDiscard = 1;
    inline constexpr int kLateLastDiscard = 8;
    inline constexpr size_t kLateDiscards = static_cast<size_t>(kLateLastDiscard - kLateFirstDiscard) + 1;
    /// The entry's threshold: points a hand over all hands against the plan as it is.
    inline constexpr double kCeilingThreshold = 1.0;

    /// The tables of part 4 that hold ceilings, in the report's order.
    enum class PlanCeilingSet : uint8_t { Leave, Late, Danger, DangerRaw, Claims };

    /// Where one ceiling of part 4 stands.
    struct PlanCeilingRow {
        PlanCeilingSet set = PlanCeilingSet::Leave;
        /// The discard number N of a `Leave` or `Late` row, else 0.
        int discard = 0;
        /// The shanten K of a `Leave` row, else 0.
        int shanten = 0;
        double value = 0.0;
    };

    struct PlanFailuresTables {
        /// Every hand and the hands in which the plan was active at some own decision.
        PlanCell all;
        PlanCell plan;
        int64_t neverActive = 0;
        /// From the result: never-active hands whose points or end differ from the comparator's (expected 0).
        int64_t neverActiveDifferent = 0;

        /// By the plan run's end: the plan hands, then all hands.
        Array<PlanCell, kPlanEndCount> endsOfPlanHands;
        Array<PlanCell, kPlanEndCount> endsOfAllHands;
        /// The plan hands by the plan run's end (rows) and the comparator's (columns).
        Array<Array<int64_t, kPlanEndCount>, kPlanEndCount> cross{};

        /// One list per table of `PlanStateTables()`, one cell per bin.
        Vector<Vector<PlanCell>> states;

        /// One table per `PlanCrossSpecs()`: `[row bin][column bin]`. A row's cells add up to the row's cell of the one-dimensional table.
        Vector<Vector<Vector<PlanCell>>> crosses;
        /// The plan hands in the gap set, and the cut of them by each of `PlanExceptionCandidates()`.
        PlanCell gapSet;
        Vector<PlanCell> gapCuts;

        /// By group, then own-turn discard number 0..`kPlanFromDiscardMax`.
        Array<Array<PlanCourseRow, kPlanTurnPoints>, kPlanGroupCount> course{};
        /// By the plan run's end, then the plan hands together as the last row.
        Array<PlanSwitchRow, kPlanEndCount + 1> switches{};

        /// By discard number `kLeaveFirstDiscard`.. then shanten `kLeaveFirstShanten`..
        Array<Array<PlanCeiling, kLeaveShantens>, kLeaveDiscards> leave;
        /// By discard number `kLateFirstDiscard`..
        Array<PlanCeiling, kLateDiscards> late;
        /// The plan hands lost by the seat's own discard, by the rule and with their plan points taken to 0.
        PlanCeiling danger;
        PlanCeiling dangerRaw;
        /// The plan hands that refused a legal claim.
        PlanCeiling claims;

        /// The largest value of every ceiling above.
        [[nodiscard]] double LargestCeiling() const noexcept;

        /// The row that holds `LargestCeiling()`; of equal ones the first in the report's order.
        [[nodiscard]] PlanCeilingRow LargestCeilingRow() const noexcept;
    };

    [[nodiscard]] PlanFailuresTables TablesOf(const PlanFailuresResult& result);

}  // namespace BECore::Mahjong::Arena
