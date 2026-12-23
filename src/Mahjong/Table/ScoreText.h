#pragma once

#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/SeatName.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /// The most lines of the winner's score the table shows; the rest is summed up as "+n more" in the last line.
    inline constexpr int kMaxScoreLines = 16;

    /// The most tiles the plate of the winner shows: four kongs and the pair.
    inline constexpr int kMaxWinningTiles = kMaxMeldTiles + 2;

    /// The cells of one seat's row in the score table.
    struct ScoreRow {
        /// The seat's name without its wind: the wind has a column of its own.
        String name;
        /// The seat's wind in this hand, as on the plates.
        String wind;
        /// Its score in the hand, under a table in han the points the hand alone pays a winner; for a drawn hand the word that the
        /// seat waits. `-` where there is nothing to say.
        String hand;
        /// The change of its points with the sign; `-` for a drawn hand that moved nothing and in which no seat waits.
        String change;
        /// Its points after the hand.
        String total;
    };

    /// What the screen at the end of a hand says, as plain text (the component only puts it into variables).
    struct ScoreTable {
        /// Who won and how ("Seat 2 (South) wins by self-draw"), or the kind of a drawn hand.
        String headline;
        /// The winner's sum and the winning tile; for a drawn hand what it paid, "No payments" when no points moved.
        String summary;
        /// The captions of the five columns of `rows`: seat, wind, hand, change, total.
        Array<String, 5> columns;
        /// One row per seat, by seat.
        Array<ScoreRow, kSeatCount> rows;
        /// The winning seat the plate is about, `kNoSeat` for a drawn hand: its row is the one that is lit.
        Seat winner = kNoSeat;
        /// The winning hand as the plate shows it: melds as laid, then the concealed tiles, the winning tile last; at most `kMaxWinningTiles`.
        /// Empty for a drawn hand; only `result.winningTile` when the caller passes no hand. It, `summary` and `lines` are `winner`'s.
        Vector<Tile> winningTiles;
        /// The winner's lines in the order of the breakdown, at most `kMaxScoreLines`; empty for a drawn hand.
        Vector<String> lines;
    };

    /// One seat of the standings.
    struct StandingRow {
        /// 1..4; seats with equal points share a place.
        int place = 0;
        /// The seat's name without a wind (the match is over).
        String name;
        String score;
        /// A first place: a tie lights more than one row.
        bool first = false;
    };

    /// The screen at the end of a match: the winner (or the tied seats) and the seats by points, best first.
    struct StandingsTable {
        String headline;
        Array<StandingRow, kSeatCount> rows;
    };

    /// "5 Dots", "East Wind", "Flower 1"; "No tile" for an invalid one. The words are the keys `tile.*`, `suit.*`, `wind.*`.
    [[nodiscard]] String TileName(const UIStrings& strings, Tile tile);

    /// The name of the limit number `tier` of a table in han (`LimitTiersOf`: 0 is mangan); past the last one, yakuman.
    [[nodiscard]] String LimitTierName(const UIStrings& strings, size_t tier);

    /// A readable name for every kind of line, the key `score.kind.<ScoreKind>`; never empty.
    [[nodiscard]] String ScoreKindName(const UIStrings& strings, ScoreKind kind);

    /// One line of a score: "Pung of 5 Dots: 8", "One suit, no honours: x8", and "Limit: Thirteen orphans" for a line that scored the
    /// limit (`isLimit`: the rules say it, not the kind, so a hand a preset counts as doubles reads as doubles). In a table of
    /// `ScoreUnit::Fan` the doubles of a line are its fan: "Mixed one suit: 3 fan"; under `ScoreUnit::Han` its han.
    [[nodiscard]] String ScoreLineText(const UIStrings& strings, const ScoreLine& line, bool isLimit, ScoreUnit unit = ScoreUnit::Points);

    /// The winners of a hand in the order the screen shows them: `winner`, then `alsoWon` in turn order. Empty for a drawn hand.
    [[nodiscard]] FixedVector<Seat, kSeatCount> WinnersOf(const HandSettlement& settlement);

    /**
     * @brief The rows of the screen that follows a finished hand.
     *
     * `result` is `Hand().Result()` (the settlement carries neither the winning tile nor the source), `totalsAfter` the points once the
     * settlement is applied (`Match::ScoresOnceSettled`). The winds are those of the hand (`settlement.east`). `shown` is the one of
     * `WinnersOf` the plate is about (`kNoSeat`: the first); the headline names them all. `winnerHand` is
     * `Hand().GetHand(shown)` when the caller has it (all hands are face up once a hand is over); tiles the hand does not know (a
     * display hand in a room) are left out of `winningTiles`. The rules and the limit of `settings` say what the screen counts
     * (`Table/CLAUDE.md`, "Words"); the classic's text is the one it always was.
     */
    [[nodiscard]] ScoreTable FormatScoreTable(const UIStrings& strings, const HandSettlement& settlement, const HandResult& result, const SeatScores& totalsAfter, const SeatWho& who,
                                              const PlayerHand* winnerHand = nullptr, const MahjongSettings& settings = MahjongSettings{}, Seat shown = kNoSeat);

    /**
     * @brief The winning hand as it is shown: the melds as laid, then the concealed tiles, the winning tile last; at most `kMaxWinningTiles`.
     *
     * Tiles @p hand does not know (a display hand in a room) are left out; with no hand only `result.winningTile`.
     * @p holdsWinningTile: false for a seat of `HandResult::alsoWon`, whose hand is the tiles it waited with.
     */
    [[nodiscard]] Vector<Tile> WinningTilesOf(const HandResult& result, const PlayerHand* hand, bool holdsWinningTile = true);

    /// The standings of a match: equal points share a place and keep the seat order. The seats carry no wind (the match is over).
    [[nodiscard]] StandingsTable FormatStandings(const UIStrings& strings, const Match& match, const SeatWho& who);

    /// The line of both end screens that names the rules of `settings`, the classic's too ("Rules: Classic"; the key `endscreen.rules`) by the preset's word (`RulePresetName`).
    [[nodiscard]] String FormatRulesInForce(const UIStrings& strings, const MahjongSettings& settings);

    /// The line of the coach's tally under a score table ("Moves like the computer's: 3 of 5 this hand, 9 of 12 in the match"):
    /// `CoachTallyText` with the keys `coach.tally.*`. The standings pass an empty `hand`.
    [[nodiscard]] String FormatCoachTally(const UIStrings& strings, const CoachTally& hand, const CoachTally& match);

    /**
     * @brief A tally of the coach in the sentence of `handKey` (`{agreed}` and `{moves}` of the hand, `{matchAgreed}` and `{matchMoves}`) or,
     *        for a hand with no move of its own, of `matchKey` (`{agreed}` and `{moves}` of the match).
     *
     * Empty when the match tally has no move.
     */
    [[nodiscard]] String CoachTallyText(const UIStrings& strings, const CoachTally& hand, const CoachTally& match, StringView handKey, StringView matchKey);

}  // namespace BECore::Mahjong
