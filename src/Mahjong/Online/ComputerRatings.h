#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * The ratings the computer players have as opponents in a rated room. Measured, not chosen: whole matches of one seat of a level
     * against three of Normal (`tests/ArenaMatchRatingsTest.cpp`; the method, the command and the numbers: docs/online-rating.md,
     * "Computers"). A change of how any level plays, or of a preset, means measuring again.
     */

    /// Normal is the anchor of the scale: what it is worth is given, every other level is measured against it
    inline constexpr ComputerLevel kAnchorComputerLevel = ComputerLevel::Normal;
    inline constexpr int kAnchorComputerRating = kStartRating;

    /// The rating of a computer of `level` under the preset of `rulesCode` (its index in `kRulesByCode`) over a match of `hands`
    /// (`kShortMatchHands` or `kFullMatchHands`). None for a level, a code or a length that was not measured. Allocates nothing
    [[nodiscard]] Optional<int> ComputerRatingOf(ComputerLevel level, int rulesCode, int hands) noexcept;

}  // namespace BECore::Mahjong
