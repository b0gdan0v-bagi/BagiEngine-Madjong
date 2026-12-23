#include "ComputerRatings.h"

#include <Mahjong/Online/OnlineWire.h>

namespace BECore::Mahjong {

    namespace {

        constexpr double kNoUnit = 0.0;

        /// By preset code (`kRulesByCode`): the points a hand that are worth one level, `|x(1)| / 7` of the new level 1 against three
        /// level-8 computers over 16 hands (`docs/rating-by-points.md`, "The pair measured on the new levels", `ArenaPointRatingTest`
        /// `DISABLED_TheUnitOfEveryPreset`, seeds 13000000, 2000)
        constexpr double kUnits[] = {
            kClassicRatingUnit,  // classic
            14.07,               // classic-flowers
            1.21,                // hong-kong
            5.42,                // no-one-suit
            4.77,                // no-east-factor
            6.08,                // no-calling
            kNoUnit,             // riichi: no room plays it, so it is unrated
        };
        static_assert(std::size(kUnits) == std::size(kRulesByCode), "a new preset needs its unit: docs/rating-by-points.md");

    }  // namespace

    Optional<double> RatingUnitOf(int rulesCode) noexcept {
        if (rulesCode < 0 || static_cast<size_t>(rulesCode) >= std::size(kUnits) || kUnits[rulesCode] == kNoUnit) {
            return std::nullopt;
        }
        return kUnits[rulesCode];
    }

}  // namespace BECore::Mahjong
