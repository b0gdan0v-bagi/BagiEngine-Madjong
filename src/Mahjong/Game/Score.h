#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// Sets (besides the pair) that make the little four winds and the little three dragons.
    inline constexpr int kLittleFourWindsSets = 3;
    inline constexpr int kLittleThreeDragonsSets = 2;

    /// What a line of a score is about. Order matters: the kinds only a winner has are `Win`, `WinTileFromWall`, `OnlyWinningTile` and
    /// everything from `OnlyPungs` on; a test tells a winner's line from the others by it, and `FindLimitHand` takes the first match.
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
              LooseTileFiveDots)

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
        /// The lines of the best reading, in the order `ScoreReading` (`Score.cpp`) adds them, family by family: the winner's points; the
        /// points of the pungs and kongs in the reading's set order, then of the pair, then of the bonus tiles; the doubles of the sets,
        /// of one suit, of the bonus tiles; the winner's doubles. The score table prints them as they are.
        Vector<ScoreLine> lines;
        int points = 0;
        int doubles = 0;
        /// `points` x 2^`doubles`, saturating at the largest `int`.
        int raw = 0;
        /// The limit hand the winner holds, if any (its single line is in `lines`).
        Optional<ScoreKind> limitHand;
        /// `min(raw, LimitCap(limit))` rounded up, by the rounding of the rules; a limit hand scores the `LimitCap`.
        int score = 0;

        /// Back to a seat that did not win, keeping the capacity of `lines` (a steady frame allocates nothing).
        void ClearKeepingCapacity() {
            won = false;
            lines.clear();
            points = doubles = raw = score = 0;
            limitHand.reset();
        }
    };

    // The rounding of a score: `step` is `RuleSet::rounding`, positive.

    [[nodiscard]] constexpr int RoundDownTo(int value, int step = kScoreRounding) noexcept {
        return value - value % step;
    }

    /// The most a score can be for the setting `limit`: the limit rounded down to a multiple of `step`, 0 for a negative one.
    /// Every score is at most this and a multiple of `step`, whatever the limit is (also `INT_MAX`); what the sums of scores do is
    /// bounded by `kMaxLimit` (`IsPlayable`), not here.
    [[nodiscard]] constexpr int LimitCap(int limit, int step = kScoreRounding) noexcept {
        return limit > 0 ? RoundDownTo(limit, step) : 0;
    }

    /// `value` rounded up to a multiple of `step`; the result has to fit an `int` (a value below a `LimitCap` of the same step does).
    [[nodiscard]] constexpr int RoundUpTo(int value, int step = kScoreRounding) noexcept {
        const int rest = value % step;
        return rest == 0 ? value : value + step - rest;
    }

    /// What the points and doubles of the lines of a reading come to: `ScoreBreakdown::raw` and `score`.
    struct ScoreTotals {
        int raw = 0;
        int score = 0;
    };

    /// `raw` is `points` x 2^`doubles`, saturating at the largest `int`; `score` is `min(raw, LimitCap(limit, rounding))` rounded up to a
    /// multiple of `rounding` (positive). A limit hand is not scored this way.
    [[nodiscard]] ScoreTotals TotalsOf(int points, int doubles, int limit, int rounding) noexcept;

    /**
     * @brief The score of one seat: every reading of its hand is scored and the best one (the largest `raw`; a tie keeps the first) is
     *        returned with all its lines.
     *
     * Every number comes from `input.rules`; a line worth no points and no doubles under them is not written.
     * A seat that does not win has no winning lines and no winner doubles. A winner who holds a limit hand (`ScoreLimit.h`) scores
     * the `LimitCap` with the one line of the hand and no reading is scored.
     * Readings and the lines of a reading: `ScoreReading.h`, `Game/CLAUDE.md` ("Scoring" and "Scoring readings decided by the owner").
     */
    [[nodiscard]] ScoreBreakdown ScoreSeat(const ScoreInput& input);

}  // namespace BECore::Mahjong
