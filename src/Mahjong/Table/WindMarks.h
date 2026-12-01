#pragma once

#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /**
     * The wind tiles of the viewer's hand whose pung doubles for it under the table's rules by the rows of the own seat wind and of
     * the round wind (`WindDoublesOf`; pair points alone mark nothing). Plain C++, no scene: the two winds of the viewer's view
     * (`TableView::seatWind`, `roundWind`) and the public rules go in, so it knows no more than the viewer sees. Drawn
     * (`kSeatWindMark`, `kRoundWindMark`) whatever the `Hints` switch says.
     */
    CORE_ENUM(WindMark, uint8_t, None, Seat, Round, Both)

    /// `Seat` for a wind tile of `doubles.seat`, `Round` for one of `doubles.round`, `Both` for one of both, `None` for every other
    /// tile.
    [[nodiscard]] WindMark WindMarkOf(Tile tile, const WindDoubles& doubles) noexcept;

    /// The same for one asker, who has not asked the rules yet.
    [[nodiscard]] WindMark WindMarkOf(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
