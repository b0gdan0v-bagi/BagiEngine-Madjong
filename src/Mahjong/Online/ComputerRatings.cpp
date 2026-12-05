#include "ComputerRatings.h"

#include <Mahjong/Online/OnlineWire.h>

namespace BECore::Mahjong {

    namespace {

        /// By preset code (`kRulesByCode`). **Provisional**, except the classic's: the units of `docs/rating-by-points.md` ("Other presets")
        /// that were read from the levels before the even steps. They are replaced by the measurement on the new levels
        constexpr double kUnits[] = {
            kClassicRatingUnit,  // classic
            14.6,                // classic-flowers
            0.86,                // hong-kong
            5.7,                 // no-one-suit
            4.9,                 // no-east-factor
            3.9,                 // no-calling
        };
        static_assert(std::size(kUnits) == std::size(kRulesByCode), "a new preset needs its unit: docs/rating-by-points.md");

    }  // namespace

    Optional<double> RatingUnitOf(int rulesCode) noexcept {
        if (rulesCode < 0 || static_cast<size_t>(rulesCode) >= std::size(kUnits)) {
            return std::nullopt;
        }
        return kUnits[rulesCode];
    }

}  // namespace BECore::Mahjong
