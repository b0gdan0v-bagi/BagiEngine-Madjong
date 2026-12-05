#include "Rating.h"

#include <cmath>

namespace BECore::Mahjong {

    namespace {

        constexpr double kPairWon = 1.0;
        constexpr double kPairDrawn = 0.5;
        constexpr double kPairLost = 0.0;
        constexpr double kEloBase = 10.0;

        /// The divisor of the step, whatever the number of pairs that count: a match against fewer opponents moves less
        constexpr int kPairsOfSeat = kSeatCount - 1;

        double PairResult(const RatingStanding& own, const RatingStanding& other) {
            if (own.deserted || other.deserted) {
                if (own.deserted == other.deserted) {
                    return kPairDrawn;
                }
                return own.deserted ? kPairLost : kPairWon;
            }
            if (own.points == other.points) {
                return kPairDrawn;
            }
            return own.points > other.points ? kPairWon : kPairLost;
        }

        double ExpectedResult(int own, int other) {
            return kPairWon / (kPairWon + std::pow(kEloBase, (other - own) / kRatingScale));
        }

    }  // namespace

    RatingChanges RateMatch(const RatingSeats& seats) {
        RatingChanges changes;
        for (size_t index = 0; index < seats.size(); ++index) {
            const RatingSeat& seat = seats[index];
            RatingChange& result = changes[index];
            result.rating = seat.rating;
            if (!seat.counted || !seat.moves) {
                continue;
            }
            double surplus = 0.0;
            for (size_t other = 0; other < seats.size(); ++other) {
                if (other == index || !seats[other].counted) {
                    continue;
                }
                result.rated = true;
                surplus += PairResult(seat.standing, seats[other].standing) - ExpectedResult(seat.rating, seats[other].rating);
            }
            if (!result.rated) {
                continue;
            }
            const int k = seat.matchHalves < 2 * kNewAccountMatches ? kNewAccountK : kSettledAccountK;
            result.step = k * surplus / kPairsOfSeat;
            // `lround` takes a half away from zero, so a gain and a loss of the same size round alike
            result.rating = std::clamp(seat.rating + static_cast<int>(std::lround(result.step)), kMinRating, kMaxRating);
            result.change = result.rating - seat.rating;
        }
        return changes;
    }

    double RatingOfPairShare(double share, double opponentRating) {
        const double held = std::clamp(share, kPairShareMargin, kPairWon - kPairShareMargin);
        return opponentRating + kRatingScale * std::log10(held / (kPairWon - held));
    }

}  // namespace BECore::Mahjong
