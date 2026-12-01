#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>

namespace BECore::Mahjong {

    /// A number per seat (indexed by seat): the rounded scores of a hand, or the change of each seat's points.
    using SeatScores = Array<int, kSeatCount>;

    /// How a hand ended, as far as the payments ask.
    struct HandEnding {
        /// `kNoSeat` for a drawn hand.
        Seat winner = kNoSeat;
        Seat east = 0;
        /// `HandResult::from`: the discarder of the winning tile or the owner of the robbed kong, the winner itself for a self-draw.
        Seat from = kNoSeat;
        WinSource source = WinSource::SelfDraw;
    };

    /// The most one payment of one seat to another comes to, whatever the formula answers. Of a pair of seats each pays the other at
    /// most this, so it bounds the net between them too (`Match.cpp` proves its sums from it).
    inline constexpr int kMaxPayment = kMaxLimit * kMaxEastPaymentFactor;

    /**
     * @brief The change of every seat's points after a hand that ended as `end` says.
     *
     * `rounded` are the scores of the four seats (`ScoreBreakdown::score`). After a won hand the `payment` formula of the score table
     * of `rules` is asked about every ordered pair of seats and its answer moves from the payer to the payee, so the result is
     * zero-sum. The formula reads the scores held to `0..kMaxLimit`; an answer is held to `0..kMaxPayment`. A `winner` that is no
     * seat (a drawn hand) and rules with no table give all zeros.
     */
    [[nodiscard]] SeatScores Settle(const SeatScores& rounded, const HandEnding& end, const RuleSet& rules);

}  // namespace BECore::Mahjong
