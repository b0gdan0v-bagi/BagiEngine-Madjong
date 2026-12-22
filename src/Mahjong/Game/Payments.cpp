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
            if (IsSeat(money.liable)) {
                due = seat == money.liable ? payers * perPayer : 0;
            } else if (end.source == WinSource::SelfDraw) {
                due = perPayer;
            } else if (seat == end.from) {
                due = payers * perPayer;
            }
            change[seat] -= due;
            change[end.winner] += due;
        }
        return 0;
    }

    void SettleLiability(Seat liable, const HandEnding& end, SeatScores& change) noexcept {
        if (!IsSeat(liable) || !IsSeat(end.winner)) {
            return;
        }
        const int paid = change[end.winner];
        change = {};
        change[end.winner] = paid;
        if (end.source == WinSource::SelfDraw) {
            change[liable] -= paid;
        } else {
            // The liable seat may be the giver, which then pays both halves.
            const int half = paid / 2;
            change[liable] -= half;
            change[end.from] -= paid - half;
        }
    }

    void SettleDrawPool(const Array<bool, kSeatCount>& waiting, const RuleSet& rules, SeatScores& change) noexcept {
        const int waitingSeats = static_cast<int>(eastl::count(waiting.begin(), waiting.end(), true));
        if (waitingSeats == 0 || waitingSeats == kSeatCount) {
            return;
        }
        const int share = rules.drawPool / (waitingSeats * (kSeatCount - waitingSeats));
        for (Seat payer = 0; payer < kSeatCount; ++payer) {
            for (Seat payee = 0; payee < kSeatCount; ++payee) {
                if (!waiting[payer] && waiting[payee]) {
                    change[payer] -= share;
                    change[payee] += share;
                }
            }
        }
    }

    void SettleNagashi(const Array<bool, kSeatCount>& nagashi, Seat east, const RuleSet& rules, SeatScores& change) {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (!nagashi[seat]) {
                continue;
            }
            SeatScores scores{};
            scores[seat] = rules.nagashiScore;
            const SeatScores paid = Settle(scores, {.winner = seat, .east = east, .from = seat, .source = WinSource::SelfDraw}, rules);
            for (Seat other = 0; other < kSeatCount; ++other) {
                change[other] += paid[other];
            }
        }
    }

}  // namespace BECore::Mahjong
