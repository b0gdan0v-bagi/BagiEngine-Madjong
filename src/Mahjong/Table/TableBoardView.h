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

    /// What one tile of the viewer's hand is marked with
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
        PoolString stick;                    ///< the riichi stick, over the ring
        Array<PoolString, kMaxMelds> melds;  ///< by the index of the meld
    };

    /// The zones of the node `TileBoard` (`config/nodes/MahjongTable.xml`)
    struct TableBoardZones {
        /// The sides of the wall ring, a row at the top and at the bottom and a column at each side. A stack's index in its side is its
        /// cell counted left to right or top to bottom; a corner belongs to the side that leads to it clockwise
        static constexpr auto wallTop = "WallTop"_intern;
        static constexpr auto wallRight = "WallRight"_intern;
        static constexpr auto wallBottom = "WallBottom"_intern;
        static constexpr auto wallLeft = "WallLeft"_intern;
        /// The viewer's hand and its margin (`HandStripOf`): no item is ever in it, it is where the board takes a tap
        static constexpr auto handStrip = "HandStrip"_intern;
        /// The dora indicators: a row and under it the ura, the index of a slot counted row by row
        static constexpr auto indicators = "Indicators"_intern;

        /// The zones at a screen position (`SeatPosition`)
        [[nodiscard]] static const TableBoardSideZones& Side(int position);
    };

    /// The action of the board's tap rule (`config/nodes/MahjongTable.xml`): a tap in `TableBoardZones::handStrip`
    inline constexpr StringView kTapHandAction = "MahjongTapHand";

    /// The mark the board's hover rule puts on the item under the pointer: a state of every item prefab, with no look of its own
    inline constexpr auto kHoverState = "hover"_intern;

    /// Where the item of a slot lies on the board
    struct TableBoardSlot {
        PoolString zone;
        int32_t index = 0;
    };

    /// The zone and index of the item of the slot @p key of @p layout (a discard is counted by its cell in the seat's own pile); none when the
    /// layout has no such slot
    [[nodiscard]] Optional<TableBoardSlot> TableBoardSlotOf(const TableLayout& layout, const SlotKey& key);

    /// The other way round: the slot of @p layout whose item lies at @p index of @p zone; null when no slot does
    [[nodiscard]] const TileSlot* TableSlotAt(const TableLayout& layout, PoolString zone, int32_t index);

    /// The table as the board is to show it. It refers to what its caller holds
    struct TableBoardInput {
        const TableLayout& layout;                     ///< what lies where, and the viewer
        const HandModel& hand;                         ///< what each slot holds
        Array<bool, kSeatCount> faceUp{};              ///< by seat: whose concealed tiles are seen
        Span<const HandTileMarks> marks;               ///< of the viewer's hand, by index; a tile past the end has none
        const TileBackSet* backs = &kTileBackSets[0];  ///< an element of `kTileBackSets`
        Span<const TileFlight> flights;                ///< the tiles in the air: the slots they are bound for and leave
        const TableLayout* sources = nullptr;          ///< the layout the flights start from; null: they are not looked at
        int pendingDiscard = -1;                       ///< the entry of the pile the viewer may claim; -1: none
        int lastDiscard = -1;                          ///< the entry of the pile that was the last move; -1: none
    };

    /**
     * @brief Makes @p view the items of the slots of @p table; true when it changed. Written in place: an unchanged table
     * allocates nothing
     *
     * A slot shows the face `TileOfSlot` gives, as an item of `nodes/MahjongTile`; a wall stack is one of
     * `nodes/MahjongStack` and the viewer's hand has the board's own prefab. A face-up tile is named by its face (a red five is one of its own) and which copy of it this is:
     * it keeps the key while it keeps its slot and face, and a face that comes up in another slot takes the key of the same face that
     * left, which the board moves. So @p view has to be the one written last. A face-down tile, a wall stack and a
     * stick are named by their place, in ranges of their own, so hidden tiles are named by nothing.
     *
     * An indicator never moves, so it is keyed by its place whatever it shows: it turns where it lies. A seat with a riichi stick
     * (`HasRiichiStick`) has one more item, of `nodes/MahjongRiichiStick` with no face, in the stick zone of its screen position.
     *
     * A slot a flight is bound for has an item that names the flight's source slot in `from` and `fromIndex`, where the board starts an item of
     * a key new to it. Its key is taken after those of the tiles no flight is bound for, so a tile that only shifts keeps its own. Every other
     * item has an empty `from`.
     */
    bool WriteTableBoardView(const TableBoardInput& table, BoardView& view);

    /// Whether @p view shows @p table already: writing it would change nothing that is seen. Where an item comes from is not looked at
    [[nodiscard]] bool TableBoardViewShows(const TableBoardInput& table, const BoardView& view);

}  // namespace BECore::Mahjong
