#pragma once

#include <BECore/Board/BoardView.h>
#include <BECore/PoolString/PoolString.h>
#include <BECore/Types/Types.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/TileFlights.h>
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

    /// The zones of the node `TileBoard` that belong to one screen position
    struct TableBoardSideZones {
        PoolString hand;
        PoolString discards;
        PoolString bonus;
        Array<PoolString, kMaxMelds> melds;  ///< by the index of the meld
    };

    /// The zones of the node `TileBoard` (`config/nodes/MahjongTable.xml`)
    struct TableBoardZones {
        static constexpr auto source = "Source"_intern;  ///< where a tile that flies into the hand starts
        /// The sides of the wall ring, a row at the top and at the bottom and a column at each side. A stack's index in its side is its
        /// cell counted left to right or top to bottom; a corner belongs to the side that leads to it clockwise
        static constexpr auto wallTop = "WallTop"_intern;
        static constexpr auto wallRight = "WallRight"_intern;
        static constexpr auto wallBottom = "WallBottom"_intern;
        static constexpr auto wallLeft = "WallLeft"_intern;

        /// The zones at a screen position (`SeatPosition`)
        [[nodiscard]] static const TableBoardSideZones& Side(int position);
    };

    /// Whether the board holds the tile of @p slot for @p viewer; the table draws the others itself
    [[nodiscard]] bool IsBoardSlot(const TileSlot& slot, Seat viewer);

    /// The table as the board is to show it. It refers to what its caller holds
    struct TableBoardInput {
        const TableLayout& layout;                                        ///< what lies where, and the viewer
        const HandModel& hand;                                            ///< what each slot holds
        Array<bool, kSeatCount> faceUp{};                                 ///< by seat: whose concealed tiles are seen
        Span<const HandTileMarks> marks;                                  ///< of the viewer's hand, by index; a tile past the end has none
        const TileBackSet* backs = &kTileBackSets[0];                     ///< an element of `kTileBackSets`
        Span<const TileFlight> flights;                                   ///< a slot one of them is bound for has no item: the table draws the tile in the air
        int pendingDiscard = -1;                                          ///< the entry of the pile the viewer may claim; -1: none
        int lastDiscard = -1;                                             ///< the entry of the pile that was the last move; -1: none
        bool (*holds)(const TileSlot& slot, Seat viewer) = &IsBoardSlot;  ///< which slots the view has
    };

    /**
     * @brief Makes @p view the items of the slots of @p table that it holds; true when it changed. Written in place: an unchanged table
     * allocates nothing
     *
     * A slot shows what the table's own draw shows there (`TileOfSlot`), as an item of `nodes/MahjongTile`; a wall stack is one of
     * `nodes/MahjongStack` and the viewer's hand has the board's own prefab. A face-up tile is named by its tile and which copy of it this is:
     * it keeps the key while it keeps its slot and face, and a face that comes up in another slot takes the key of the same face that
     * left, which the board moves. So @p view has to be the one written last. A face-down tile and a wall stack are named by their place,
     * in ranges of their own, so hidden tiles are named by nothing.
     */
    bool WriteTableBoardView(const TableBoardInput& table, BoardView& view);

    /// Whether @p view shows @p table already: writing it would change nothing
    [[nodiscard]] bool TableBoardViewShows(const TableBoardInput& table, const BoardView& view);

}  // namespace BECore::Mahjong
