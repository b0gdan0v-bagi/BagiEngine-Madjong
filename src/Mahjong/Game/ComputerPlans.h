#pragma once

#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    /**
     * @file
     * The whole-hand plans (`LevelProfile::handPlan`, `docs/bot-search.md`): a seat aims at one suit with honours, at pungs or at a
     * concealed hand instead of the fastest win. `kLevel6Profile` and what is built on it (levels 7 and 8) play the one-suit plan on a hand that suits it (`planByHand`); the
     * hints and the coach (`ExplainAdvice`) are never given a plan profile. Everything here is a pure function of the view and the
     * profile: the player keeps no memory unless `LevelProfile::planMemory` (`HandPlanMemory`) or a decide knob (`PlanDecision`) is on,
     * so otherwise the plan (and with `planByHand` whether to play it) is chosen again at each decision, and `rng` only breaks ties
     * (`PickOne`).
     *
     * A plan changes the kongs, the discard and the claims. Winning, declaring a waiting hand and keeping its wait are those of a
     * seat without a plan, so a plan never throws a ready hand away. The concealed plan claims nothing but a win and otherwise
     * plays as Normal.
     */

    /// The plan that decides for the seat: `profile.handPlan` once the seat has made `profile.planFromDiscard` discards, while its
    /// own melds leave the plan reachable (one suit: no suit melds of two suits; pungs: no chow; concealed: no open meld) and, with
    /// `profile.planByHand`, while `HandSuitsThePlan`, and (with `profile.planLeaveFrom`) while the plan is not far: from that many
    /// discards on, `PlanShantenOfView` above `profile.planLeaveAbove` turns it off; else `kHandPlanSpeed`, also for a number that
    /// is no plan. The leave is read the same at the own turn (3n + 2 tiles) and in a claim window (3n + 1), because the shanten of
    /// 3n + 2 tiles is that of the best discard, which is what the window reads after the seat's discard.
    [[nodiscard]] int ActiveHandPlan(const TableView& view, const LevelProfile& profile) noexcept;

    /// The honour tiles from which a hand suits the one-suit plan, and the longest suit plus the honours from which it does (fixed
    /// from the plan study's tables before the judgment: `docs/bot-search.md`, "The chooser by the hand").
    inline constexpr int kPlanHandHonours = 5;
    inline constexpr int kPlanHandSuitAndHonours = 10;

    /// The tiles of the suit a hand holds most of and its honour tiles, the concealed tiles and the melds together (a kong counts
    /// its four tiles). The one counting of `HandSuitsThePlan` and of the plan study's classes (`Arena::ClassifyPlanHand`).
    struct SuitHonourCount {
        int longestSuit = 0;
        int honours = 0;
    };

    /// The rule of the one-suit plan over a count: at least `kPlanHandHonours` honours, or at least `kPlanHandSuitAndHonours`
    /// tiles of the longest suit and honours together.
    [[nodiscard]] constexpr bool CountSuitsThePlan(const SuitHonourCount& count) noexcept {
        return count.honours >= kPlanHandHonours || count.longestSuit + count.honours >= kPlanHandSuitAndHonours;
    }

    /// `concealed` holds no bonus tiles (a hand never keeps one).
    [[nodiscard]] SuitHonourCount CountSuitsAndHonours(const Vector<Tile>& concealed, const Vector<Meld>& melds) noexcept;

    /// Whether the seat's own tiles (concealed and melded) suit the one-suit plan: `CountSuitsThePlan` of their
    /// `CountSuitsAndHonours`. The classes the plan study found the one-suit plan to gain points in, on the dealt hand and after
    /// the third discard alike.
    [[nodiscard]] bool HandSuitsThePlan(const TableView& view) noexcept;

    /// The classes of the dealt hand the plan study found the one-suit plan pays in points in at K = 0 and not at K = 3: from this many
    /// honour tiles, from this many tiles of the longest suit, from this many of the longest suit and the honours together (and a pair
    /// of a value tile, `DealtHandSuitsThePlan`). Fixed before any number of `docs/bot-search.md`, "The chooser with the memory of the
    /// deal".
    inline constexpr int kDealtPlanHonours = 4;
    inline constexpr int kDealtPlanLongestSuit = 8;
    inline constexpr int kDealtPlanSuitAndHonours = 9;

    /// Whether the tiles of the view's seat, read as the dealt hand, are of a class the one-suit plan pays in (`HandPlanMemory`): at
    /// least `kDealtPlanHonours` honours, `kDealtPlanLongestSuit` tiles of one suit, `kDealtPlanSuitAndHonours` of the longest suit and
    /// the honours, or a kind held twice or more that is a value tile of the seat. Counts the concealed tiles and the melds together.
    /// A seat that has not yet discarded holds 13 tiles, or 14 on its own first turn (the view tells no drawn tile, so the 14th is
    /// counted: an approximation of the study's 13).
    [[nodiscard]] bool DealtHandSuitsThePlan(const TableView& view) noexcept;

    /**
     * @brief What the seat remembers of its dealt hand through one hand (`LevelProfile::planMemory`).
     *
     * The first view of a hand (no discard, no meld) is read once: the answer is kept while the hand lasts, whatever the tiles become.
     * A view that is not the first one when the seat is first asked (a resume, a seat that turns computer mid-hand) cannot be read as
     * the deal, so the seat plays the stateless rule (`Late`). The memory draws nothing from the rng. `StartHand` forgets: a view
     * cannot tell one hand from the next (a win on the first discard leaves the next first view looking like the last), so the hand
     * boundary is a call.
     */
    class HandPlanMemory {
    public:
        enum class State : uint8_t { Unread, RememberedYes, RememberedNo, Late };

        /// The next view is a first view again.
        void StartHand() noexcept {
            _state = State::Unread;
        }

        /// Reads `view` when nothing is read yet in this hand (a first view: `RememberedYes` / `RememberedNo` by
        /// `DealtHandSuitsThePlan`, any other view: `Late`). Returns whether the plan is remembered as the hand's: `RememberedYes`.
        bool Observe(const TableView& view) noexcept;

        [[nodiscard]] State GetState() const noexcept {
            return _state;
        }

    private:
        State _state = State::Unread;
    };

    /// How many steps the one-suit plan is behind the whole hand: `PlanShantenOfView(view)` minus the `Shanten` of all the concealed tiles
    /// with the view's meld count. The one reading `PlanDecision` and the arena's trace share; on the own turn (3n + 2 tiles) and in a
    /// window (3n + 1) alike.
    [[nodiscard]] int PlanLagOfView(const TableView& view) noexcept;

    /**
     * @brief The answer of a seat's one decision per hand whether to play its plan (`LevelProfile::planDecideGap`, `planDecideFrom`).
     *
     * A seat asked from the start of a hand sees no discard and no meld of its own in the first view, because both come only from its
     * own earlier decisions. A first view that shows one (a resume, a seat that turns computer mid-hand) says the earlier answer is
     * lost: the state is `Late` and the seat refuses nothing in this hand, a plan it may have begun included. Otherwise the first view
     * at which `ActiveHandPlan(view, profile)` is not the speed plan is read: `Refused` when `planDecideGap` is met by `PlanLagOfView`
     * or `planDecideFrom` by `discardCount`, else `Plays`; before that view the state is `Unread`. `Late` and an answer stay until
     * `StartHand` (the hand boundary is a call, as for `HandPlanMemory`). Draws nothing from the rng.
     */
    class PlanDecision {
    public:
        enum class State : uint8_t { Unread, Plays, Refused, Late };

        void StartHand() noexcept {
            _state = State::Unread;
            _asked = false;
        }

        /// To be called with every view the seat is asked with. The first one of a hand settles whether the seat was asked from the
        /// start; while nothing is decided, a view at which the plan is active decides. Returns whether the plan is refused.
        bool Observe(const TableView& view, const LevelProfile& profile) noexcept;

        [[nodiscard]] State GetState() const noexcept {
            return _state;
        }

    private:
        State _state = State::Unread;
        bool _asked = false;
    };

    /**
     * @brief What the one-suit line is worth under the rules a player is given: whether they pay for the plan
     *        (`LevelProfile::planWorthMin`) and whether the line is what lifts a hand to the minimum
     *        (`LevelProfile::planDecideUnlessLifted`).
     *
     * `OneSuitPayoffsOf` scores two made-up hands, so its answer is kept with the rules it was asked for and asked again only when
     * they change: one scoring answers both questions at any threshold, a kept answer costs one comparison of a `RuleSet` and
     * nothing is allocated after the first, so a player that is kept (a table's, a room's for its match) scores once. Draws nothing
     * from the rng.
     */
    class PlanWorthGate {
    public:
        /// `OneSuitPayoffs::PaysAtLeast` of the rules.
        [[nodiscard]] bool Pays(const RuleSet& rules, int minPermille) {
            return PayoffsOf(rules).PaysAtLeast(minPermille);
        }

        /// `OneSuitPayoffs::LineLiftsToWin` of the rules.
        [[nodiscard]] bool Lifts(const RuleSet& rules) {
            return PayoffsOf(rules).LineLiftsToWin();
        }

    private:
        const OneSuitPayoffs& PayoffsOf(const RuleSet& rules);

        Optional<RuleSet> _rules;
        OneSuitPayoffs _payoffs;
    };

    /// The suit the one-suit plan goes for: that of a suit meld of the seat, else the suit with the most tiles in the concealed hand;
    /// among equal ones the lower `Shanten` of its plan hand (that suit and the honours), then the lower suit.
    [[nodiscard]] TileSuit PlanTargetSuit(const TableView& view) noexcept;

    /// The shanten of the tiles the one-suit plan keeps (`PlanTargetSuit(view)` and the honours of the view's concealed tiles, the
    /// others cleared) with the view's meld count: the one counting that the plan's discard and claims rate by. The value of the tiles
    /// as the view holds them, so on the own turn (3n + 2 tiles) it is that of the best discard and in a window (3n + 1) that of the
    /// hand as it stands; a caller that compares across decisions reads it on the own turn only.
    [[nodiscard]] int PlanShantenOfView(const TableView& view) noexcept;

    /**
     * @brief The shanten of the pungs plan: how many tiles `counts` with `meldCount` melds (0..4, clamped; each a set) is away from
     *        four pungs and a pair.
     *
     * A kind held three or four times is one set, one held twice is a pair; sets beyond those still needed count as pairs. -1 is a
     * complete hand. Like `Shanten` it applies no copy limit.
     */
    [[nodiscard]] int PungShanten(const TileCounts& counts, int meldCount) noexcept;

    /// Whether the active `plan` lets the seat declare a kong of `tile` on its own turn: the one-suit plan only of an honour or of its
    /// target suit.
    [[nodiscard]] bool PlanAllowsKong(const TableView& view, int plan, Tile tile);

    /// Whether the active `plan` lets the seat claim `view.pendingTile` for a set at all: the concealed plan never, the one-suit plan
    /// only an honour or its target suit. Step 2 of a window asks it before a waiting hand takes a kong.
    [[nodiscard]] bool PlanAllowsClaim(const TableView& view, int plan);

    /**
     * @brief Step 5 of the own turn with an active `plan` (not `kHandPlanSpeed`).
     *
     * The concealed plan: `BestDiscard`, with `profile.readDanger`. The others rank every kind held: a tile off the one-suit plan
     * before any on it, then the lower plan shanten after the discard, the higher plan acceptance (the unseen copies of the kinds
     * that lower it), then Normal's shanten, acceptance and `KeepValue` of the whole hand; the rest of the ties go to `rng`. They do
     * not read the danger of a tile. An empty hand gives an invalid tile.
     */
    [[nodiscard]] Tile ChoosePlanDiscard(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan);

    /**
     * @brief Steps 3 and 4 of a claim window with an active `plan` (not `kHandPlanSpeed`) for a hand that does not wait.
     *
     * A claim the plan allows (the pungs plan: no chow) is acceptable when it lowers the plan shanten, or keeps it for a pung or kong
     * of a value tile while `profile.takeValueClaimsAtEqualShanten`. A chow or pung is rated by the hand after the best plan discard,
     * a kong as the hand stands; the lower plan shanten wins, then the higher plan acceptance, then `ClaimRank`, then `rng`. With
     * nothing acceptable the answer is the pass (`ClaimStep::NoGain`).
     */
    [[nodiscard]] ClaimDecision DecidePlanClaim(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan);

}  // namespace BECore::Mahjong
