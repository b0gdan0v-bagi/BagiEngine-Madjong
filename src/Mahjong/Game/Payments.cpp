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

}  // namespace BECore::Mahjong
