#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/Wall.h>

namespace BECore::Mahjong {

    /// What a line of a score is about: a name only, what the line is worth and where it stands is the score table's (its row order, not
    /// the order here, is the priority of the limit hands). Only the dora kinds mean something to the scorer: their doubles are no
    /// yaku (`ScoreTotalFacts::dora`). A test tells a winner's line by the order: `Win`, `WinTileFromWall`,
    /// `OnlyWinningTile` and everything from `OnlyPungs` on. A kind is appended at the end (the lines are written and read by name, and
    /// `RulesText` walks the ranges `OnlyPungs`..`CallingFirstHand` and `ConcealedPungsOneSuit`..`LooseTileFiveDots`); the kinds
    /// after `LooseTileFiveDots` are the rows of presets with tables of their own, in the winner's groups or among the limit hands as
    /// each table puts them.
    CORE_ENUM(ScoreKind, uint8_t,
              // points
              Win,              // the winner
              WinTileFromWall,  // a self-draw (a loose tile too)
              OnlyWinningTile,  // the hand waits on exactly one kind
              Pung,             // a pung, per set (`tile` is the pung)
              Kong,             // a kong, per set
              Pair,             // a pair of dragons, of the own wind, of the round wind
              Bonus,            // a flower or a season, per tile
              // doubles for everyone
              DragonSet,           // a pung or kong of dragons, per set
              OwnWindSet,          // a pung or kong of the own wind
              RoundWindSet,        // a pung or kong of the round wind
              OneSuitWithHonours,  // one suit and at least one honour
              OneSuitNoHonours,    // one suit, no honours
              OwnBonus,            // a flower or a season of the own wind's number, per tile
              RoundBonus,          // a flower or a season of the round wind's number, per tile
              // doubles for the winner
              OnlyPungs, NoPoints, LooseTile, LastTile, RobbedKong, LittleFourWinds, LittleThreeDragons, TerminalsOrHonoursEverywhere, FullyConcealed, SeveralKongs, ObviouslyLast, CallingFirstHand,
              // limit hands (the winner only)
              ConcealedPungsOneSuit, HonoursOnly, TerminalsOnly, AllGreen, SevenPairsHonours, SevenPairsOneSuit, BigThreeDragons, BigFourWinds, FourKongs, ThirteenOrphans, LastTileOneDot,
              LooseTileFiveDots,
              // kinds of the preset `hong-kong`, appended so no range above moves
              CommonHand, MixedOrphans, NineGates, FourConcealedPungs, FlowerSet, NoBonus,
              // kinds of riichi: fu, then yaku, dora and limit hands
              ClosedRon, WaitFu, OpenNoFu, Riichi, DoubleRiichi, Ippatsu, ConcealedSelfDraw, Pinfu, AllSimples, TwinChows, DoubleTwinChows, LastDiscard, SevenPairs, ThreeSuitChows, ThreeSuitPungs,
              FullStraight, OutsideHand, TerminalOutsideHand, ThreeConcealedPungs, ThreeKongs, Dora, UraDora, HeavenlyHand, EarthlyHand,
              // the red fives a hand holds: a dora line, appended so that no kind above moves
              RedDora)

    /// What a seat's hand is scored from. Scoring is a pure function of this, so a test builds a hand from notation, no `HandModel`.
    struct ScoreInput {
        /// The seat's hand; for the winner the concealed tiles include the winning tile.
        PlayerHand hand;
        Wind seatWind = Wind::East;
        Wind roundWind = Wind::East;
        /// The most a hand scores, used rounded down (`LimitCap`).
        int limit = kDefaultLimit;
        /// The points, the doubles and the rounding.
        RuleSet rules;
        bool won = false;
        /// Read only when `won`: `winningTile`, `source`, `loose`, `lastLiveTile`.
        HandResult result;
        /// Copies of the winning kind lying open on the table (discards and open sets), not counting the winning tile itself.
        int visibleWinningTileCopies = 0;
        /// Each points at the next tile, its dora. Whether the seat may count the hidden ones (`uraIndicators`) is a row's question.
        DoraIndicators doraIndicators;
        DoraIndicators uraIndicators;
        /// Read only when `won`: what the play before the win says of it, as the facts of these names (`ScoreHandFacts`).
        bool ippatsu = false;
        bool doubleCalling = false;
        bool firstTurn = false;
        bool lastDiscard = false;
    };

    /// One line of a score. `tile` is the set, pair or bonus tile the line is about, invalid for a line that is about the whole hand.
    struct ScoreLine {
        /// Every line is made with its kind; `Win` is only the zero value of the enum.
        ScoreKind kind = ScoreKind::Win;
        Tile tile;
        int points = 0;
        int doubles = 0;
    };

    /// The score of one seat: the lines of the best reading and what they add up to.
    struct ScoreBreakdown {
        bool won = false;
        /// The lines of the best reading: the groups of the score table in the order of `ScoreGroup`, inside a group the sets in the
        /// reading's order or the bonus tiles in the hand's, and for each the rows in the table's order. The end screen prints them as
        /// they are.
        Vector<ScoreLine> lines;
        int points = 0;
        int doubles = 0;
        /// What the table's totals make of the points and doubles, under the classic `points` x 2^`doubles` saturating at the largest
        /// `int`; never negative. A limit hand: its `score`.
        int raw = 0;
        /// The limit hand the winner holds, if any: its line is in `lines`, followed by those of the further ones a stacking table
        /// adds.
        Optional<ScoreKind> limitHand;
        /// What the seat is paid by: a multiple of the rounding of the rules in `0..LimitCap`.
        int score = 0;

        /// Back to a seat that did not win, keeping the capacity of `lines` (a steady frame allocates nothing).
        void ClearKeepingCapacity() {
            won = false;
            lines.clear();
            points = doubles = raw = score = 0;
            limitHand.reset();
        }
    };

    // The rounding of a score: `step` is `RuleSet::rounding`. A step that is not positive (empty rules) gives 0.

    [[nodiscard]] constexpr int RoundDownTo(int value, int step) noexcept {
        return step > 0 ? value - value % step : 0;
    }

    /// The most a score can be for the setting `limit`: the limit rounded down to a multiple of `step`, 0 for a negative one.
    /// Every score is at most this and a multiple of `step`, whatever the limit is (also `INT_MAX`); what the sums of scores do is
    /// bounded by `kMaxLimit` (`IsPlayable`), not here.
    [[nodiscard]] constexpr int LimitCap(int limit, int step) noexcept {
        return limit > 0 ? RoundDownTo(limit, step) : 0;
    }

    // What a formula of a score table answers is not bounded by its data, so whoever sums its answers holds it to these. The sums of
    // the lines saturate at the largest `int`.

    /// The most points one line is worth: those of a concealed kong of honours at the bounds of the rules (`IsPlayable`).
    inline constexpr int kMaxLinePoints = kMaxRulePoints * kMaxRuleFactor * kMaxRuleFactor * kMaxRuleFactor;

    /// The points a line is worth for what its formula answered.
    [[nodiscard]] constexpr int ClampLinePoints(int points) noexcept {
        return eastl::clamp(points, 0, kMaxLinePoints);
    }

    /// Both are not negative.
    [[nodiscard]] constexpr int AddSaturating(int sum, int more) noexcept {
        return more > std::numeric_limits<int>::max() - sum ? std::numeric_limits<int>::max() : sum + more;
    }

    /// The most lines the score of a hand of the tile set holds, whatever its table would write: further ones are neither written nor
    /// counted. No hand of the classic table reaches it, and the room's view takes no more. An input with more bonus tiles than the set
    /// has is no hand of a play and keeps every line.
    inline constexpr int kMaxHandScoreLines = 53;

    /// What the points and doubles of the lines of a reading come to: `ScoreBreakdown::raw` and `score`.
    struct ScoreTotals {
        int raw = 0;
        int score = 0;
    };

    /// Whether the doubles of a line of this kind are dora: no yaku, so `TotalsOf` is told of them apart.
    [[nodiscard]] constexpr bool IsDoraLine(ScoreKind kind) noexcept {
        return kind == ScoreKind::Dora || kind == ScoreKind::UraDora || kind == ScoreKind::RedDora;
    }

    /// The totals of `rules`' score table for these points and doubles under the setting `limit`, clamped as `ScoreBreakdown` says;
    /// zeros for rules with no table, `cap` and `score` 0 under a rounding that is not positive. A limit hand is not scored this way.
    /// `dora` is how many of the `doubles` the dora lines gave.
    [[nodiscard]] ScoreTotals TotalsOf(int points, int doubles, int limit, const RuleSet& rules, int dora = 0) noexcept;

    /**
     * @brief The score of one seat by the score table of `input.rules` (`ScoreTableOf`).
     *
     * A winner for whom a limit row of the table holds scores the first such row's number with its one line, or under
     * `ScoreRuleTable::limitsStack` the numbers of all that hold added up, a line each, and no reading is scored. Otherwise every
     * reading of the hand (`ScoreReading.h`) is scored and the best one (the largest `raw`; a tie keeps the first) is returned with
     * all its lines. A seat that does not win has no lines of the winner's groups; a line worth no points and no doubles is not
     * written. Rules with no table give no line and a score of 0.
     * See `Game/CLAUDE.md` ("Scoring" and "Scoring readings decided by the owner").
     */
    [[nodiscard]] ScoreBreakdown ScoreSeat(const ScoreInput& input);

}  // namespace BECore::Mahjong
