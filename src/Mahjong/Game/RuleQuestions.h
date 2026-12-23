#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /*
     * The questions about a rule set that its score table answers. This is the one place that evaluates the conditions of a win and
     * of claims, so the model and whoever foresees it agree, and the one place that asks the rows what they value, for the computer
     * player, the marks and the rules page. A question knows the winds, the set or the declaration it is about; every other fact of
     * its formulas is the default one. Rules with no table answer no, or 0. Nothing allocates, except `OneSuitPayoffsOf` and
     * `OneSuitPaysAtLeast`, which score two made-up hands: ask them once per rule set, never per decision.
     */

    /// A set of playable tile kinds as one small value: the answer about every kind, asked once and read per tile.
    struct ValueTiles {
        /// Bit `Tile::Id()` of each kind held
        uint64_t kinds = 0;
        static_assert(kKindCount <= 64);

        /// `tile` has to be playable.
        void Add(Tile tile) noexcept {
            kinds |= uint64_t{1} << tile.Id();
        }
        [[nodiscard]] bool Contains(Tile tile) const noexcept {
            return tile.IsPlayable() && (kinds >> tile.Id() & 1) != 0;
        }

        bool operator==(const ValueTiles&) const noexcept = default;
    };

    /// The tiles whose open pung some row of `setDoubles` gives a double, for a seat of these winds. It evaluates every row for every
    /// kind: ask once per decision or hand, never per rated discard.
    [[nodiscard]] ValueTiles ValueTilesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept;

    /// Whether `ValueTilesOf` holds `tile`, asked about that tile alone.
    [[nodiscard]] bool IsValueTile(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept;

    /// The wind tiles whose open pung the rows of `setDoubles` of the kind `OwnWindSet` (`seat`) and `RoundWindSet` (`round`) double.
    struct WindDoubles {
        ValueTiles seat;
        ValueTiles round;

        bool operator==(const WindDoubles&) const noexcept = default;
    };

    [[nodiscard]] WindDoubles WindDoublesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept;

    /// The points the rows of `setPoints` give one such set, as the lines of a score add up: `tile` is the lowest tile of a chow, the
    /// tile of a pung or kong.
    [[nodiscard]] int SetPointsOf(const RuleSet& rules, MeldKind kind, bool concealed, Tile tile) noexcept;

    /// The most fan `CapFanOf` and `FanOfScore` look at: past it a table of fan holds no more than its last entry.
    inline constexpr int kMostFan = 40;

    /// For a table in fan: the least fan whose points (`TotalsOf` with no points of its own) reach `score` under the setting `limit`;
    /// `CapFanOf` when none does. A limit hand's fan on the end screen is its score read back through the table.
    [[nodiscard]] int FanOfScore(const RuleSet& rules, int limit, int score) noexcept;

    /// For a table in fan: the least fan from which the table gives no more under the setting `limit` (a hand of more fan counts as this
    /// many).
    [[nodiscard]] int CapFanOf(const RuleSet& rules, int limit = kDefaultLimit) noexcept;

    /// A row of a table in fan, as the rules pages list it.
    struct FanRow {
        ScoreGroup group = ScoreGroup::Winner;
        ScoreKind kind = ScoreKind::Win;
        /// A limit row: `group` is `Shape` and `fan` is `FanOfScore` of its score.
        bool limit = false;
        int fan = 0;
    };

    /// Whether the limit hand of `kind` is switched on in `limitHands`; false for a kind that is no limit hand.
    [[nodiscard]] bool IsLimitHandOn(const LimitHandRules& limitHands, ScoreKind kind) noexcept;

    /// For a table in fan: every row worth fan, the groups in their order and the rows in the table's, then the limit rows whose switch
    /// is on. A row's fan is its `doubles` with the default facts and its `when` is not asked (the page says what a row is worth, not
    /// when), a limit row's `score` read the same way under the setting `limit`; a row worth nothing is left out. Allocates the result.
    [[nodiscard]] Vector<FanRow> FanRowsOf(const RuleSet& rules, int limit = kDefaultLimit);

    /// A yaku of a table in han, as the rules pages list it.
    struct YakuRow {
        ScoreKind kind = ScoreKind::Win;
        /// What its row counts with no claimed set
        int closed = 0;
        /// And with one. A row whose `when` alone asks for a closed hand reads as `closed` here
        int open = 0;
    };

    /// For a table in han: every row worth han with no claimed set, the groups in their order and the rows in the table's. As in
    /// `FanRowsOf` the `when` of a row is not asked; the dora rows count nothing without a hand, so they are no yaku. Allocates.
    [[nodiscard]] Vector<YakuRow> YakuOf(const RuleSet& rules);

    /// Whether some row counts an ura dora for a declared winner.
    [[nodiscard]] bool CountsUraDora(const RuleSet& rules) noexcept;

    /// The ura indicators that are public: those under the open ones once the hand is finished and a winner who had declared takes it,
    /// under rules that count them; else none.
    [[nodiscard]] DoraIndicators RevealedUraIndicators(const HandModel& hand) noexcept;

    /// The tile of the concealed kong `move` (an entry of `hand.Moves()`, which never names it) where the rules lay it open
    /// (`RuleSet::shownConcealedKong`); invalid for any other move, under rules that keep it face down and in a hand that does not
    /// hold the tile (a room's).
    [[nodiscard]] Tile ShownKongTile(const HandModel& hand, const HandMove& move) noexcept;

    /// The limit rows a hand may score, in the table's order: those whose switch is on and those that have none. Allocates.
    [[nodiscard]] Vector<ScoreKind> LimitRowsOf(const RuleSet& rules);

    /// What the `points` of the first row of `kind` worth any come to with the default facts; 0 when the table has none.
    [[nodiscard]] int LinePointsOf(const RuleSet& rules, ScoreKind kind) noexcept;

    /// The step the totals of the shipped table in han round fu up to; seven pairs keep theirs.
    inline constexpr int kFuStep = 10;

    /// A limit of a table in han: from `han` han up to the next limit every hand has the base points `base`, whatever its fu.
    struct LimitTier {
        int han = 0;
        int base = 0;
    };

    /// For a table in han under the setting `limit`: its limits in rising order, from the first number of han whose base points no
    /// longer depend on the fu. Allocates.
    [[nodiscard]] Vector<LimitTier> LimitTiersOf(const RuleSet& rules, int limit);

    /// For a table in fan: the least fan whose points reach `play.minimumScore`; 0 where no win is asked to reach one (`AsksMinimum`).
    [[nodiscard]] int MinimumFanOf(const RuleSet& rules, int limit = kDefaultLimit) noexcept;

    /// What the seats of a won hand pay, in multiples of the points of the table's value for the winner (`Settle` of a made-up hand,
    /// East's factor taken out).
    struct PaymentMultiples {
        /// Each of the other seats after a self-draw
        int selfDraw = 0;
        /// The discarder (or the owner of the robbed kong) after a win on a discard
        int discarder = 0;
        /// Each of the two other seats after a win on a discard
        int discardOthers = 0;
    };

    /// The multiples the payments of `rules` come to, none where they are not whole multiples or the table is no table in fan.
    [[nodiscard]] Optional<PaymentMultiples> PaymentMultiplesOf(const RuleSet& rules, int limit = kDefaultLimit);

    /// What the screen calls the declaration of a calling hand, and with it a declared hand.
    CORE_ENUM(CallingName, uint8_t, ReadyHand, Riichi)

    /// Riichi where a declaration is paid with a stake (`RuleSet::callingStake`), else a ready hand.
    [[nodiscard]] CallingName CallingNameOf(const RuleSet& rules) noexcept;

    /// Whether a seat that has not declared its calling hand may win by every source, so no win asks for the declaration.
    [[nodiscard]] bool IsCallingOptional(const RuleSet& rules) noexcept;

    /// Whether a seat that has not declared may win by some source, so a waiting hand may be worth keeping undeclared.
    [[nodiscard]] bool MayWinUndeclared(const RuleSet& rules) noexcept;

    /// Whether declaring the calling hand with the discard that follows `discardCount` own discards gains anything: some win asks for
    /// it, or a row of `circumstances` of the kind `CallingFirstHand` doubles such a declaration.
    [[nodiscard]] bool DeclarationPays(const RuleSet& rules, Wind seatWind, Wind roundWind, int discardCount) noexcept;

    /// Whether a seat may win by `source`, `callingDeclared` when it has declared its calling hand. The shape and the minimum are
    /// asked apart.
    [[nodiscard]] bool MaySeatWin(const RuleSet& rules, bool callingDeclared, WinSource source) noexcept;

    /// Whether a win has to be scored to be allowed.
    [[nodiscard]] bool AsksMinimum(const RuleSet& rules) noexcept;

    /// Whether a win of this breakdown reaches the minimum: yes where none is asked (`AsksMinimum`). A limit hand has no points and
    /// no doubles, its `score` alone.
    [[nodiscard]] bool ReachesMinimum(const RuleSet& rules, const ScoreBreakdown& win) noexcept;

    /// What a win of the typical one-suit hand pays, in milli-points (`WinPayoff`): with the lines of the kinds `OneSuitWithHonours`
    /// and `OneSuitNoHonours` the table writes, and the same hand with those lines taken out. Whether each wins at all
    /// (`ReachesMinimum`) is told apart, since a minimum may be what the line lifts the hand to. Rules that score nothing
    /// (`kEmptyRules`) give zeros.
    struct OneSuitPayoffs {
        int64_t withLine = 0;
        int64_t withoutLine = 0;
        bool withLineWins = false;
        bool withoutLineWins = false;

        /// The answer of `OneSuitPaysAtLeast` over payoffs already scored.
        [[nodiscard]] bool PaysAtLeast(int minPermille) const noexcept;

        /// Whether the one-suit line is what lifts the typical hand to the minimum: the hand with it wins and its twin without it does
        /// not. Never where no minimum is asked, where the twin reaches it too or where neither hand does.
        [[nodiscard]] bool LineLiftsToWin() const noexcept {
            return withLineWins && !withoutLineWins;
        }

        bool operator==(const OneSuitPayoffs&) const noexcept = default;
    };

    /**
     * @brief What the one-suit lines of `rules` are worth on a typical hand, the question the one-suit plan of the computer player asks.
     *
     * The hand: South, round East, an open pung of North taken on a discard, bamboo 1..9 and 5 5 concealed, won on a discard of 6s,
     * no bonus tile, no visible copy of the winning kind; the limit is `AssumedLimit`. Under the classic it scores `Win` 20, `Pung` 4
     * and one double of `OneSuitWithHonours`. Both payoffs go through the table's own totals and payment (a fan table, an East factor
     * and a rounding are read, never copied). The lines are found by their kind in the scored hand, not by the group they stand in, so a
     * row a preset moved is still seen; a row under another kind is not. Allocates.
     */
    [[nodiscard]] OneSuitPayoffs OneSuitPayoffsOf(const RuleSet& rules);

    /**
     * @brief Whether playing for one suit pays under `rules`: the typical hand with the line pays at least `minPermille` thousandths of
     *        what the hand without it pays (`with * 1000 >= minPermille * without`, integers).
     *
     * A ratio and not a gain, since points of one table are not points of another. No: where the line changes nothing (a table without
     * it, a row that is off, rules that score nothing) or the hand with it does not win, whatever `minPermille`. Yes whatever the ratio
     * where a minimum is asked and the line is what lifts the hand to it. Allocates (`OneSuitPayoffsOf`).
     */
    [[nodiscard]] bool OneSuitPaysAtLeast(const RuleSet& rules, int minPermille);

    /// Whether a seat may take a discard for a chow; `fromPrevious`: it is the next seat after the discarder.
    [[nodiscard]] bool MayChow(const RuleSet& rules, bool fromPrevious) noexcept;

    /// Whether a seat may win with the tile added to a kong; `fromPrevious`: it is the next seat after the kong's owner.
    [[nodiscard]] bool MayRobKong(const RuleSet& rules, bool fromPrevious) noexcept;

    /// Whether some seat may chow at all.
    [[nodiscard]] bool HasChows(const RuleSet& rules) noexcept;

    /// Whether some seat may rob a kong at all.
    [[nodiscard]] bool HasKongRobbing(const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
