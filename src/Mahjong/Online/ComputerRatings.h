#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * The ratings the computer players have as opponents in a rated room. Measured, not chosen: whole matches of one seat of a level
     * against three of Normal (`tests/ArenaMatchRatingsTest.cpp`; the method, the command and the numbers: docs/online-rating.md,
     * "Computers"). A change of how any level plays, or of a preset, means measuring again.
     */

    /// The anchor of the table: what it is worth is given, every other level is measured against it. **The table is the one of the
    /// levels before the scale of even steps** (`docs/bot-levels.md`): the number is that of the old Normal, and the rows are the old
    /// levels' until the rating by points replaces them (`docs/rating-by-points.md`).
    inline constexpr ComputerLevel kAnchorComputerLevel{5};
    inline constexpr int kAnchorComputerRating = kStartRating;

    /// The rating of a computer of `level` under the preset of `rulesCode` (its index in `kRulesByCode`) over a match of `hands`
    /// (`kShortMatchHands` or `kFullMatchHands`). None for a level, a code or a length that was not measured. Allocates nothing
    [[nodiscard]] Optional<int> ComputerRatingOf(ComputerLevel level, int rulesCode, int hands) noexcept;

}  // namespace BECore::Mahjong
