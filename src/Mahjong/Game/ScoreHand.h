#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>

namespace BECore::Mahjong {

    /// What a finished hand comes to: the score of every seat and the change of points. Plain data, kept by the match as a history.
    struct HandSettlement {
        ResultKind kind = ResultKind::Drawn;
        /// `kNoSeat` for a drawn hand.
        Seat winner = kNoSeat;
        /// `HandResult::alsoWon`: each of them is scored and paid as a winner; the stakes and the honba are `winner`'s alone.
        Array<bool, kSeatCount> alsoWon{};
        Seat east = 0;
        Wind roundWind = Wind::East;
        /// Every seat's score, also in a drawn hand (a seat that does not win scores the sets and the pair that stand).
        Array<ScoreBreakdown, kSeatCount> breakdowns;
        SeatScores scores{};
        /// How a drawn hand ended; `Exhaustive` for a win too. An abortive draw makes no tenpai payments and no nagashi.
        DrawnKind draw = DrawnKind::Exhaustive;
        /// The change of each seat's points: what `Settle` makes of `scores` and what the end of the hand moves beside it
        /// (`Payments.h`). All zeros for a drawn hand under rules that move nothing then; they sum to zero only when no stake is left
        /// or taken.
        SeatScores deltas{};
        /// The stakes that stay on the table for the next hand: those of a drawn hand, 0 after a win.
        int stakesLeft = 0;
        /// The seats that waited at a drawn wall; all false in an abortive draw and under rules with neither `RuleSet::drawPool` nor
        /// `RuleSet::dealerRepeats`.
        Array<bool, kSeatCount> waiting{};
        /// The seats paid nagashi mangan (`RuleSet::nagashiScore`).
        Array<bool, kSeatCount> nagashi{};
    };

    /**
     * @brief The copies of the winning kind `winningTile` that lie open on the table: in the shared pile and in the open melds of all
     *        four seats, the winner's too.
     *
     * The winning tile itself is not counted: a win on a discard has taken it out of the pile (`MakeWinInput` leaves out one that is
     * still pending), a robbed kong has taken it out of the kong (so the owner's pung of three counts three), a self-draw holds it
     * among the concealed tiles. Concealed kongs and tiles are not visible. This is the one place of the reading "obviously last of
     * four" (`Game/CLAUDE.md`, "Scoring readings decided by the owner").
     */
    [[nodiscard]] int CountVisibleCopies(const HandModel& model, Tile winningTile) noexcept;

    /**
     * @brief What a win is scored from, for the settlement of a finished hand and for the minimum score of one not yet made, so the
     *        two cannot differ.
     *
     * `win` is the result of `model`, the same with a seat of `alsoWon` as its winner, or a win `model` is only asked about: a
     * self-draw by the current seat, or a claim in an open window. A winner that does not hold the tile yet is given it here.
     */
    [[nodiscard]] ScoreInput MakeWinInput(const HandModel& model, const HandResult& win);

    /// Whether the declaration of `seat` is void, so it pays no stake: the discard it was declared with is the one the hand is won on, or
    /// the one of the three wins that abort it.
    [[nodiscard]] bool IsStakeVoided(const HandModel& model, Seat seat) noexcept;

    /// The number a won hand counts as, on the end screen and in the statistics: the seat's own score of `scores`, and under a table in
    /// han what the hand alone pays `winner` (no stake and no honba, and all of it whoever is liable). `result` is the win.
    [[nodiscard]] int HandScoreOf(const SeatScores& scores, Seat east, const HandResult& result, Seat winner, const RuleSet& rules);

    /**
     * @brief Scores the four seats of a finished hand and settles the payments.
     *
     * Several winners are paid one `Settle` each, so their payment formula has to pay the winner alone.
     *
     * Precondition: `finished.GetPhase() == Phase::Finished`. A hand that is not finished is settled like a drawn one: scores for
     * everyone, no payments.
     */
    [[nodiscard]] HandSettlement SettleHand(const HandModel& finished);

}  // namespace BECore::Mahjong
