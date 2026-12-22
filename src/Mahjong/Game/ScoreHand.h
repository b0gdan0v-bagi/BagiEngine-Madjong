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
        Seat east = 0;
        Wind roundWind = Wind::East;
        /// Every seat's score, also in a drawn hand (a seat that does not win scores the sets and the pair that stand).
        Array<ScoreBreakdown, kSeatCount> breakdowns;
        SeatScores scores{};
        /// The change of each seat's points: what `Settle` makes of `scores` and what the stakes and the honba on the table move. All
        /// zeros for a drawn hand under rules with neither; they sum to zero only when no stake is left or taken.
        SeatScores deltas{};
        /// The stakes that stay on the table for the next hand: those of a drawn hand, 0 after a win.
        int stakesLeft = 0;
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
     * `win` is the result of `model`, or a win `model` is only asked about: a self-draw by the current seat, or a claim in an open
     * window, where the winner does not hold the tile yet.
     */
    [[nodiscard]] ScoreInput MakeWinInput(const HandModel& model, const HandResult& win);

    /**
     * @brief Scores the four seats of a finished hand and settles the payments.
     *
     * Precondition: `finished.GetPhase() == Phase::Finished`. A hand that is not finished is settled like a drawn one: scores for
     * everyone, no payments.
     */
    [[nodiscard]] HandSettlement SettleHand(const HandModel& finished);

}  // namespace BECore::Mahjong
