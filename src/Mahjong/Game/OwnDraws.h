#pragma once

#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/OwnDrawsValue.h>

namespace BECore::Mahjong {

    /// The most draws the search looks ahead (`ValueDiscards`' `depth` is clamped to it).
    inline constexpr int kOwnDrawsMaxDepth = 4;
    /// The most root candidates `ValueDiscards` rates, in the order of `RateDiscards`.
    inline constexpr int kOwnDrawsMaxCandidates = 6;

    /// What the value counts. The default counts the seat's own draws only.
    struct OwnDrawsModel {
        /// The draws the search looks ahead (`ValueDiscards`), clamped to `kOwnDrawsMaxDepth`; the closed-form functions have none.
        int depth = 0;
        /// A discard of another seat can win too (`LevelProfile::ownDrawsDiscardWins`): in each round of the closed form of a hand that
        /// waits, the three opponents discard before the seat draws, and a discard of a winning kind wins with the chance
        /// `kDiscardHitPermille` of the share of the unseen copies; the win is scored as a win on a discard (the set that holds the tile
        /// is open, no self-draw lines). Off: only the draw wins.
        bool discardWins = false;
        /// `ValueWaits` lists only the discards that leave a tile whose win the rules accept (`WaitingDiscards`' `waitsReachMinimum`,
        /// `LevelProfile::waitsReachMinimum`): the chooser's own wait, so the declaration it values is the one it would make. Off: the
        /// shape's wait.
        bool waitsReachMinimum = false;
    };

    /// What one discard is worth from the seat's own draws, as plain data (the hints and the analyzer may show it later).
    struct DiscardValue {
        Tile tile;
        /// The chance, over `kOwnDrawsProbBase`, that the seat wins within the horizon.
        int winChance = 0;
        /// The score of a win, in points (the mean over the winning kinds and the lines, rounded).
        int meanWinScore = 0;
        /// In milli-points, given the seat does not win: another seat wins (the standing hand pays and settles) or the hand is drawn (0).
        int64_t valueWhenNotWinning = 0;
        /// In milli-points: the win payoffs and the not-winning outcomes together. What the discards are ordered by.
        int64_t expected = 0;
    };

    /**
     * @brief Each candidate discard of a seat on its turn, rated in points from the seat's own draws, best expected value first.
     *
     * A pure function of the `TableView` (so no peeking) and of `OwnDrawsValue.h`; no rng, no static state, so the answer does not
     * depend on call order. The scores and payments are those of `view.rules`, and a win they do not allow (the declared hand may not
     * win that way, or it does not reach their minimum) counts as none.
     * Empty for `depth` below 1, for a view that is not `Phase::Discard` with the seat to act, and when no plain discard is listed.
     * `depth` is clamped to `kOwnDrawsMaxDepth`.
     *
     * **The candidates** are the listed plain (non-declaring) discards whose hand left has a shanten at most `kSearchShantenSlack` above
     * the best, at most `kOwnDrawsMaxCandidates` of them in the order of `RateDiscards`. Ties of `expected` keep that order.
     *
     * **The search** is an expectimax over the seat's next `depth` draws. A draw of a kind that lowers the shanten (`ImprovingTiles`)
     * branches with the probability `unseen copies / unseen total` and is followed by the discard of the best value among the discards
     * that leave the lowest shanten; every other draw is one branch "the hand is unchanged" that takes the rest of the probability and
     * spends a draw. Lines meeting again are valued once, and so are the improving and the winning kinds of one hand (tables of the call). A hand that waits is taken as declared (Normal
     * always declares) and is valued in closed form over all the draws the wall leaves (`liveCount / kSeatCount`): each draw wins with
     * the chance of the unseen winning copies, every win is `ScoreSeat` of the hand with that tile, and the rest is the standing hand
     * (`NotWinningValue`) or a drawn hand (0). Where the search stops with a hand that does not wait, it does not win any more.
     *
     * **What it leaves out**, all on purpose: the opponents are the table `Alive` (their number of declarations, no hand is modelled);
     * a win on a discard only with `OwnDrawsModel::discardWins` (and then without the priority between claims or the discards after
     * the seat's last draw), else only the own draws; the limit is `AssumedLimit` (the view has none; a lower setting only
     * caps a score); a draw is taken from the whole unseen pool, the opponents' concealed tiles included, as every unseen copy is;
     * the tile of an unchanged draw is not counted as seen or as discarded; a win on the last live tile is not marked.
     */
    [[nodiscard]] Vector<DiscardValue> ValueDiscards(const TableView& view, int depth);

    /// As above with the model: `model.depth` is the depth.
    [[nodiscard]] Vector<DiscardValue> ValueDiscards(const TableView& view, const OwnDrawsModel& model);

    /**
     * @brief The discards that declare the calling hand (the listed ones that leave a waiting hand), rated in the same closed form,
     *        best expected value first. Ties: the most unseen winning copies, the lowest `KeepValue`, the lowest tile id.
     *
     * For step 2 of the turn: the declaration with the wait that is worth the most. Empty when the view is not a seat's own discard turn
     * or no discard declares.
     */
    [[nodiscard]] Vector<DiscardValue> ValueWaits(const TableView& view, const OwnDrawsModel& model = {});

    /**
     * @brief The listed plain (non-declaring) discards of a turn that has declaring ones, rated as "declare later", best expected value
     *        first; compared with `ValueWaits` (declare now) by `ownDrawsDeclareDepth`.
     *
     * The candidates and the search are those of `ValueDiscards` (`model.depth`), with one rule that differs: a discard that leaves a
     * hand that waits **does not declare it**, so the hand cannot win at the root (a self-draw and a mahjong claim need the
     * declaration) and the first round is lost. That root is expanded over every draw that has an unseen copy, each followed by the
     * best discard that declares; the later declaration is one own discard more in `callingAtDiscardCount`, so what the lost round
     * costs comes out of `ScoreSeat` and the shorter horizon, not out of a constant. Below the root nothing differs. Empty where
     * `ValueDiscards` is, and for a view that lists no declaring discard. Where the rules do not ask for the declaration to win,
     * no round is lost: the discards are rated as `ValueDiscards` rates them without the first-discard double.
     */
    [[nodiscard]] Vector<DiscardValue> ValueLater(const TableView& view, const OwnDrawsModel& model);

    /**
     * @brief The seat's hand as it is held (3n + 1 tiles: in a claim window, or a view made for a claim), in milli-points, in the
     *        closed form of a waiting hand (taken as declared) over the draws the wall leaves plus `extraDraws` (a kong's loose tile).
     *
     * Without `model.depth` no search (a hand that does not wait wins nothing and is worth its standing value when another seat
     * wins); with it the draws are searched as `ValueDiscards` does (the value of a pass, `ValueClaims`), and the extra draws are the
     * first of the `depth` searched ones, not added to them: after a kong a hand that does not wait is searched over `depth - 1`
     * draws from the wall. For the kong of a waiting hand (`RateWaitingKong`, `ComputerClaim.h`): the same arithmetic as
     * `ValueWaits`, so the two choices agree. 0 for a view of no seat.
     */
    [[nodiscard]] int64_t ValueOfHeldHand(const TableView& view, int extraDraws = 0, const OwnDrawsModel& model = {});

    /// What one answer to a claim window is worth: `Pass`, or a pung, kong or chow of `TableView::legal`.
    struct ClaimValue {
        HandAction action;
        /// `tile` is the discard that follows a pung or a chow (the best one) and is invalid for a pass and for a kong (the search
        /// after a kong chooses its discard inside).
        DiscardValue value;
    };

    /**
     * @brief `Pass` and every listed pung, kong and chow of a claim window, rated in the same points over the same `model.depth` draws,
     *        best first. Empty for `depth` below 1, for a view that is not `Phase::Claim` with the seat in the window (not the
     *        discarder), and for a seat without any claim to make besides the pass.
     *
     * A pure function of the `TableView`, no rng. **The pass** is the hand as it is held over `depth` draws (`ValueOfHeldHand`'s
     * evaluator). **A pung or a chow** is the view after it (`ViewAfterClaim`) valued as a discard turn (`ValueDiscards`: the best of
     * its discards). **A kong** is the view after it valued with its loose tile as an extra draw (`kKongLooseDraws`, the convention of
     * `RateWaitingKong`, so the two agree) and the best discard after it. The loose tile is the **first of the `depth` searched
     * draws**, not one added to them: a hand that does not wait after the kong is searched over `depth - 1` draws from the wall (none
     * at depth 1), one fewer than the pass, a pung or a chow. In the closed form of a waiting hand the loose tile comes on top of the
     * wall's draws and costs none of them. A claim takes the seat's turn out of the order, but its next draw still comes after three
     * other discards, as it does after a pass, so every answer is valued against the same `Alive`. Ties keep the order pass, then
     * `view.legal`'s; so a claim in front of the pass is worth strictly more than it.
     */
    [[nodiscard]] Vector<ClaimValue> ValueClaims(const TableView& view, const OwnDrawsModel& model);

}  // namespace BECore::Mahjong
