#pragma once

#include <BECore/Board/BoardView.h>
#include <BECore/PoolString/PoolString.h>
#include <BECore/Types/Types.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/WindMarks.h>

namespace BECore::Mahjong {

    /// What one tile of the viewer's hand is marked with: the table's own draw and the board read the same
    struct HandTileMarks {
        bool drawn = false;         ///< the tile just drawn
        bool chow = false;          ///< the offered chow would take it
        bool advised = false;       ///< the computer's answer to a practice position
        bool keepsWaiting = false;  ///< its discard leaves the declared hand waiting
        bool veiled = false;        ///< the next discard has to declare and this tile cannot
        bool raised = false;        ///< selected: it lies above its slot
        WindMark wind = WindMark::None;

        [[nodiscard]] bool operator==(const HandTileMarks&) const = default;
    };

    /// The zones of the node `HandBoard` (`config/nodes/MahjongTable.xml`)
    struct HandBoardZones {
        static constexpr auto hand = "Hand"_intern;
        static constexpr auto raised = "Raised"_intern;  ///< one slot for the selected tile, whose rise grows with the tile as no view state can
        static constexpr auto source = "Source"_intern;  ///< where a tile that flies into the hand starts
    };

    /// The viewer's hand as the board is to show it
    struct HandBoardInput {
        Span<const Tile> concealed;       ///< in the order of the slots
        Span<const HandTileMarks> marks;  ///< by index; a tile past the end has none
        bool faceUp = false;
        const TileBackSet* backs = &kTileBackSets[0];  ///< an element of `kTileBackSets`
    };

    /// The key of the tile at @p index: face up by its tile and which copy of it this is, face down by the index, in a range of its own,
    /// so that a hidden tile is named by nothing
    [[nodiscard]] uint32_t HandTileKey(Span<const Tile> concealed, int index, bool faceUp);

    /// Makes @p view the hand of @p hand; true when it changed. Written in place: an unchanged hand allocates nothing
    bool WriteHandBoardView(const HandBoardInput& hand, BoardView& view);

}  // namespace BECore::Mahjong
