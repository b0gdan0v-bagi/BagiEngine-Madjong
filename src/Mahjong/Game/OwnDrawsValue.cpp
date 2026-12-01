#include "OwnDrawsValue.h"

#include <EASTL/algorithm.h>

namespace BECore::Mahjong {

    namespace {

        /// Where the seat whose value is asked sits at the made-up table, and East when that is another seat.
        constexpr Seat kOwnSeat = 0;
        constexpr Seat kOtherEast = 1;
        constexpr int64_t kOtherSeats = kSeatCount - 1;
        /// The survival of one round in `kOwnDrawsProbBase` per thousandth of the win chance.
        constexpr int64_t kProbPerPermille = kOwnDrawsProbBase / kPermilleBase;

    }  // namespace

    int64_t RoundedDiv(int64_t numerator, int64_t denominator) noexcept {
        return (numerator + denominator / 2) / denominator;
    }

    int64_t RoundedDivSigned(int64_t numerator, int64_t denominator) noexcept {
        return numerator < 0 ? -RoundedDiv(-numerator, denominator) : RoundedDiv(numerator, denominator);
    }

    int64_t WinPayoff(int score, bool seatIsEast, WinSource source, const RuleSet& rules) {
        SeatScores scores;
        scores.fill(kTypicalScores.loser);
        scores[kOwnSeat] = score;
        HandEnding ending{.winner = kOwnSeat, .east = seatIsEast ? kOwnSeat : kOtherEast, .from = kOwnSeat, .source = source};
        if (source == WinSource::SelfDraw) {
            return Settle(scores, ending, rules)[kOwnSeat] * kMilliPerPoint;
        }
        int64_t sum = 0;
        for (Seat giver = 0; giver < kSeatCount; ++giver) {
            if (giver != kOwnSeat) {
                ending.from = giver;
                sum += Settle(scores, ending, rules)[kOwnSeat];
            }
        }
        return RoundedDivSigned(sum * kMilliPerPoint, kOtherSeats);
    }

    int64_t NotWinningValue(int standingScore, bool seatIsEast, const TypicalScores& typical, const RuleSet& rules) {
        const Seat east = seatIsEast ? kOwnSeat : kOtherEast;
        int64_t sum = 0;
        for (Seat winner = 0; winner < kSeatCount; ++winner) {
            if (winner == kOwnSeat) {
                continue;
            }
            SeatScores scores;
            scores.fill(typical.loser);
            scores[kOwnSeat] = standingScore;
            scores[winner] = typical.winner;
            sum += Settle(scores, {.winner = winner, .east = east, .from = winner, .source = WinSource::SelfDraw}, rules)[kOwnSeat];
        }
        return RoundedDivSigned(sum * kMilliPerPoint, kOtherSeats);
    }

    int64_t NotWinningValue(int standingScore, bool seatIsEast, const RuleSet& rules) {
        return NotWinningValue(standingScore, seatIsEast, kTypicalScores, rules);
    }

    int64_t DiscardRoundChance(int64_t share) noexcept {
        const int64_t hit = eastl::clamp<int64_t>(RoundedDiv(share * kDiscardHitPermille, kPermilleBase), 0, kOwnDrawsProbBase);
        int64_t missAll = kOwnDrawsProbBase;
        for (int discard = 0; discard < kOpponentDiscardsPerRound; ++discard) {
            missAll = RoundedDiv(missAll * (kOwnDrawsProbBase - hit), kOwnDrawsProbBase);
        }
        return kOwnDrawsProbBase - missAll;
    }

    int64_t Alive(int draws, int declaredOpponents) noexcept {
        const int opponents = eastl::clamp(declaredOpponents, 0, kMaxDeclaredOpponents);
        const int64_t survival = kOwnDrawsProbBase - kOpponentWinPerRoundPermille[opponents] * kProbPerPermille;
        int64_t alive = kOwnDrawsProbBase;
        for (int draw = 0; draw < draws; ++draw) {
            alive = RoundedDiv(alive * survival, kOwnDrawsProbBase);
        }
        return alive;
    }

}  // namespace BECore::Mahjong
