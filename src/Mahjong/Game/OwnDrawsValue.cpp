#include "OwnDrawsValue.h"

#include <EASTL/algorithm.h>

namespace BECore::Mahjong {

    namespace {

        /// The other losers a standing hand settles with when one seat wins.
        constexpr int64_t kOtherLosers = kSeatCount - 2;
        /// The survival of one round in `kOwnDrawsProbBase` per thousandth of the win chance.
        constexpr int64_t kProbPerPermille = kOwnDrawsProbBase / kPermilleBase;

    }  // namespace

    int64_t RoundedDiv(int64_t numerator, int64_t denominator) noexcept {
        return (numerator + denominator / 2) / denominator;
    }

    int64_t RoundedDivSigned(int64_t numerator, int64_t denominator) noexcept {
        return numerator < 0 ? -RoundedDiv(-numerator, denominator) : RoundedDiv(numerator, denominator);
    }

    int64_t WinPayoff(int score, bool seatIsEast, int eastFactor) noexcept {
        // East: all kSeatCount - 1 payments carry the factor. Another seat: East's payment does, the other kSeatCount - 2 do not.
        const int64_t payments = seatIsEast ? (kSeatCount - 1) * eastFactor : eastFactor + kOtherLosers;
        return payments * score * kMilliPerPoint;
    }

    int64_t NotWinningValue(int standingScore, bool seatIsEast, int eastFactor, const TypicalScores& typical) noexcept {
        const int64_t points = kOtherLosers * (static_cast<int64_t>(standingScore) - typical.loser) - typical.winner;
        // The factor of every payment as numerator / denominator: East has `eastFactor` on all of them. Another seat has it on the
        // payment with East only, which is the winner with chance 1/(kSeatCount - 1) and one of the losers otherwise, so each of its
        // payments has the expected factor (eastFactor + kSeatCount - 2) / (kSeatCount - 1).
        const int64_t numerator = seatIsEast ? eastFactor : eastFactor + kOtherLosers;
        const int64_t denominator = seatIsEast ? 1 : kSeatCount - 1;
        return RoundedDivSigned(numerator * points * kMilliPerPoint, denominator);
    }

    int64_t NotWinningValue(int standingScore, bool seatIsEast, int eastFactor) noexcept {
        return NotWinningValue(standingScore, seatIsEast, eastFactor, TypicalScoresOf(seatIsEast));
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
