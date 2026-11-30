#pragma once

#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /**
     * The wind tiles of the viewer's hand whose pung doubles for it under the table's rules: the own seat wind and the round wind (the
     * rule of the computer player's `IsValueTile`; pair points alone mark nothing). Plain C++, no scene: the two winds of the viewer's
     * view (`TableView::seatWind`, `roundWind`) and the public rules go in, so it knows no more than the viewer sees. Drawn
     * (`kSeatWindMark`, `kRoundWindMark`) whatever the `Hints` switch says.
     */
    CORE_ENUM(WindMark, uint8_t, None, Seat, Round, Both)

    /// `Seat` for the wind tile of `seatWind` while `rules` double its set, `Round` for that of `roundWind` likewise, `Both` when both
    /// hold of one tile, `None` for every other tile.
    [[nodiscard]] WindMark WindMarkOf(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
