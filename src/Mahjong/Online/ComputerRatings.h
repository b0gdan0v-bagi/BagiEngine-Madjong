#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Online/PointRating.h>

namespace BECore::Mahjong {

    /*
     * What the computer players are as opponents in a rated room, on the one scale of computers and people: a level is worth a number,
     * and a preset has the unit that turns its points into rating. Both are inputs of `RateMatchByPoints` (docs/rating-by-points.md,
     * docs/online-rating.md).
     */

    /// The rating of a computer of `level`: level 8 is the anchor `kPointAnchorRating` and one level is `kRatingPerLevel` (1300 for
    /// level 1 to 2000), the same under every preset and for both lengths of a match. None for a number that is no level
    [[nodiscard]] constexpr Optional<int> ComputerRatingOf(ComputerLevel level) noexcept {
        const int number = LevelNumber(level);
        if (number < kMinLevel || number > kMaxLevel) {
            return std::nullopt;
        }
        return kPointAnchorRating + kRatingPerLevel * (number - kPointAnchorLevel.number);
    }

    /// `PointRatingMatch::unit` under the preset of `rulesCode` (its index in `kRulesByCode`): the points a hand that are worth one level.
    /// None for a code that is none and for a preset that is unrated. Allocates nothing
    [[nodiscard]] Optional<double> RatingUnitOf(int rulesCode) noexcept;

}  // namespace BECore::Mahjong
