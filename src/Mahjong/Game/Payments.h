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

    /// What a hand moves beside the scores, as the facts of its end.
    struct TableMoney {
        /// The seats that owe `RuleSet::callingStake` for this hand (indexed by seat).
        Array<bool, kSeatCount> paysStake{};
        /// The stakes earlier hands left on the table.
        int tableStakes = 0;
        int honba = 0;
        /// The seat liable for the winner's hand (`SettleLiability`), which pays the honba alone; `kNoSeat` for none.
        Seat liable = kNoSeat;
    };

    /**
     * @brief Adds to `change` what the stakes and the honba move when the hand ends as `end` says, and returns the stakes that stay
     *        on the table.
     *
     * Every seat of `paysStake` pays `callingStake`. A winner takes these and the table's stakes, and `honbaPayment` per honba from
     * each other seat after a self-draw, or from the giver for all of them; a `liable` seat pays the honba for all of them instead.
     * Without a winner the stakes stay. A number the rules do not have moves nothing and leaves no stake.
     */
    [[nodiscard]] int SettleTableMoney(const TableMoney& money, const HandEnding& end, const RuleSet& rules, SeatScores& change) noexcept;

    /**
     * @brief Turns `change`, what `Settle` made of a won hand, into what it is when the seat `liable` answers for the hand.
     *
     * The winner is paid the same. After a self-draw `liable` pays all of it, after another seat's tile it and the giver pay
     * halves. A `liable` that is no seat changes nothing.
     */
    void SettleLiability(Seat liable, const HandEnding& end, SeatScores& change) noexcept;

    /**
     * @brief Adds to `change` the tenpai payments of a drawn wall: every seat that does not wait gives every waiting one
     *        `drawPool / (waiting * others)`. Nobody or everybody waiting moves nothing.
     */
    void SettleDrawPool(const Array<bool, kSeatCount>& waiting, const RuleSet& rules, SeatScores& change) noexcept;

    /// Adds to `change` what each seat of `nagashi` is paid: `Settle` of a self-draw by it with the score `nagashiScore` and no
    /// score of the others.
    void SettleNagashi(const Array<bool, kSeatCount>& nagashi, Seat east, const RuleSet& rules, SeatScores& change);

}  // namespace BECore::Mahjong
