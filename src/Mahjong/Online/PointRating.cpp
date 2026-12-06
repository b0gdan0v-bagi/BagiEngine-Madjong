#include "PointRating.h"

#include <cmath>

namespace BECore::Mahjong {

    namespace {

        /// The divisor of the step, whatever the number of pairs that count: a match against fewer opponents moves less
        constexpr int kPairsOfSeat = kSeatCount - 1;

        /// Against three equal opponents the difference of a pair is 4/3 of what the seat stands above the mean of its table (its
        /// points over that mean are minus those of the three others): this brings a pair back to the seat's own margin
        constexpr double kMarginOfPairDifference = static_cast<double>(kSeatCount - 1) / kSeatCount;

        int HeldHands(const PointRatingMatch& match) {
            ASSERT(match.hands >= 1, "a rated match of no hands");
            return std::max(match.hands, 1);
        }

        double HeldUnit(const PointRatingMatch& match) {
            ASSERT(match.unit > 0.0, "a rating unit that is not above 0");
            return match.unit > 0.0 ? match.unit : kClassicRatingUnit;
        }

        /// A computer so far below the seat that the points against it say little: the pair is left out
        bool IsFarBelow(const RatingSeat& seat, const RatingSeat& other, const PointRatingTuning& tuning) {
            return tuning.farOpponentGap > 0.0 && !other.moves && static_cast<double>(seat.rating - other.rating) >= tuning.farOpponentGap;
        }

    }  // namespace

    double SeenDifference(int points, int otherPoints, const PointRatingMatch& match) {
        const double difference = static_cast<double>(points) - static_cast<double>(otherPoints);
        return kRatingPerLevel * kMarginOfPairDifference * difference / HeldHands(match) / HeldUnit(match);
    }

    double PairCorrection(const RatingSeat& seat, const RatingSeat& other, const PointRatingMatch& match, const PointRatingTuning& tuning) {
        const double expected = static_cast<double>(seat.rating) - static_cast<double>(other.rating);
        const double stayed = std::clamp(SeenDifference(seat.standing.points, other.standing.points, match) - expected, -tuning.maxCorrection, tuning.maxCorrection);
        // With a cap wider than the loss a plain `-deserterLoss` would be better than finishing for a seat that lost by more
        return seat.standing.deserted ? std::min(-tuning.deserterLoss, stayed) : stayed;
    }

    RatingChanges RateMatchByPoints(const RatingSeats& seats, const PointRatingMatch& match, const PointRatingTuning& tuning) {
        const double weight = static_cast<double>(HeldHands(match)) / kFullMatchHands;
        RatingChanges changes;
        for (size_t index = 0; index < seats.size(); ++index) {
            const RatingSeat& seat = seats[index];
            RatingChange& result = changes[index];
            result.rating = seat.rating;
            if (!seat.counted || !seat.moves) {
                continue;
            }
            double corrections = 0.0;
            for (size_t other = 0; other < seats.size(); ++other) {
                if (other == index || !seats[other].counted || IsFarBelow(seat, seats[other], tuning)) {
                    continue;
                }
                result.rated = true;
                corrections += PairCorrection(seat, seats[other], match, tuning);
            }
            if (!result.rated) {
                continue;
            }
            const double k = seat.matchHalves < tuning.newAccountMatches * kHalvesPerFullMatch ? tuning.newAccountK : tuning.settledK;
            result.step = k * weight * corrections / kPairsOfSeat;
            // `lround` takes a half away from zero, so a gain and a loss of the same size round alike
            result.rating = std::clamp(seat.rating + static_cast<int>(std::lround(result.step)), kMinRating, kMaxRating);
            result.change = result.rating - seat.rating;
        }
        return changes;
    }

}  // namespace BECore::Mahjong
