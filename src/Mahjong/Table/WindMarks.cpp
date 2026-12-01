#include "WindMarks.h"

namespace BECore::Mahjong {

    WindMark WindMarkOf(Tile tile, const WindDoubles& doubles) noexcept {
        const bool seat = doubles.seat.Contains(tile);
        const bool round = doubles.round.Contains(tile);
        if (seat && round) {
            return WindMark::Both;
        }
        return seat ? WindMark::Seat : (round ? WindMark::Round : WindMark::None);
    }

    WindMark WindMarkOf(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept {
        return tile.IsWind() ? WindMarkOf(tile, WindDoublesOf(rules, seatWind, roundWind)) : WindMark::None;
    }

}  // namespace BECore::Mahjong
