#include "Payments.h"

#include <Mahjong/Game/ScoreTable.h>

namespace BECore::Mahjong {

    SeatScores Settle(const SeatScores& rounded, const HandEnding& end, const RuleSet& rules) {
        SeatScores change{};
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (!IsSeat(end.winner) || table == nullptr) {
            return change;
        }
        ScorePayFacts pay;
        pay.selfDraw = end.source == WinSource::SelfDraw;
        const Context context = MakeScorePaymentContext(rules, pay);
        for (Seat payer = 0; payer < kSeatCount; ++payer) {
            for (Seat payee = 0; payee < kSeatCount; ++payee) {
                if (payer == payee) {
                    continue;
                }
                pay.payerScore = eastl::clamp(rounded[payer], 0, kMaxLimit);
                pay.payeeScore = eastl::clamp(rounded[payee], 0, kMaxLimit);
                pay.payerEast = payer == end.east;
                pay.payeeEast = payee == end.east;
                pay.payerWins = payer == end.winner;
                pay.payeeWins = payee == end.winner;
                pay.payerGaveWin = !pay.selfDraw && payer == end.from;
                const int due = eastl::clamp(table->payment.value.Evaluate(context), 0, kMaxPayment);
                change[payer] -= due;
                change[payee] += due;
            }
        }
        return change;
    }

    int SettleTableMoney(const TableMoney& money, const HandEnding& end, const RuleSet& rules, SeatScores& change) noexcept {
        const bool won = IsSeat(end.winner);
        int stakes = 0;
        if (rules.callingStake > 0) {
            stakes = money.tableStakes;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (money.paysStake[seat]) {
                    change[seat] -= rules.callingStake;
                    ++stakes;
                }
            }
        }
        if (!won) {
            return stakes;
        }
        change[end.winner] += stakes * rules.callingStake;
        const int perPayer = money.honba * rules.honbaPayment;
        const int payers = kSeatCount - 1;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == end.winner) {
                continue;
            }
            int due = 0;
            if (end.source == WinSource::SelfDraw) {
                due = perPayer;
            } else if (seat == end.from) {
                due = payers * perPayer;
            }
            change[seat] -= due;
            change[end.winner] += due;
        }
        return 0;
    }

}  // namespace BECore::Mahjong
