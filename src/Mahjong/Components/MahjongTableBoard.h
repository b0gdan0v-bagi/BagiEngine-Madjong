#pragma once

#include <BECore/Board/BoardView.h>
#include <BECore/Board/GridZoneComponent.h>
#include <BECore/Board/ItemBoardComponent.h>
#include <BECore/Board/ItemGesturesComponent.h>
#include <BECore/Board/RowZoneComponent.h>
#include <BECore/RefCounted/IntrusivePtr.h>
#include <BECore/Scene/Components/RectComponent.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/SceneNode.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    /// The duration scale that holds the board's moves where they are: a move then takes this many times its duration, so no frame
    /// advances it until a publication gives the board a normal scale. The board still asks for frames while a move is held
    inline constexpr float kHeldDurationScale = 1.0e30f;

    /// How the next publication of the table moves
    struct TableBoardMotion {
        float durationScale = 0.0f;  ///< of the durations of the board's move rules; 0: every item is on its slot at once
        bool settle = false;         ///< another hand: the running moves land and nothing flies
    };

    /**
     * @brief The table's tiles on the item board below the node `Table`: the zones follow the slots of the table's layout, the view is
     * `WriteTableBoardView`'s. The riichi sticks are no slots: their zones lie where `PanelRiichiStick` says
     *
     * Not to be called while the scene draws, but for `Shows()`, `Found()` and `HasTiles()`, which change nothing.
     */
    class MahjongTableBoard {
    public:
        /// Takes the board `TileBoard`, its gestures and its zones below @p table; false when the node lacks them
        bool Find(const SceneNode& table);

        [[nodiscard]] bool Found() const {
            return _board != nullptr && _board->TryGetNode() != nullptr;
        }

        /// Whether the board shows a tile
        [[nodiscard]] bool HasTiles() const {
            return !_view.items.empty();
        }

        /// Shows @p table on the slots of its layout, its flights as moves from the slots of `TableBoardInput::sources`, which has to be
        /// the layout of the publication before. A change of the viewer, the shape or the view size settles too, whatever @p motion says
        void Publish(const TableBoardInput& table, const TableBoardMotion& motion);

        /// Whether the item on the slot @p slot of @p layout, the layout of the last publication, is still on its way there
        [[nodiscard]] bool IsMoving(const TableLayout& layout, const SlotKey& slot) const;
        /// The items that left the source of a flight and have not landed
        [[nodiscard]] size_t FlyingCount() const;

        /// The zone and index of the resting item the board's hover has marked; none without one
        [[nodiscard]] Optional<TableBoardSlot> HoveredSlot() const;
        /// Takes the hover's mark off its item
        void DropHover();

        /// Whether the board's gestures hold a press of the pointer @p which
        [[nodiscard]] bool HoldsPress(uint32_t which) const;

        /// Takes the tiles and the hand strip off the board; a board that was never shown them is not touched
        void Clear();

        /// Whether the board was given @p table on the slots of its layout already
        [[nodiscard]] bool Shows(const TableBoardInput& table) const;

    private:
        /// Where the cells of one grid zone lie: a pile, a meld, a bonus row or another seat's hand
        struct Block {
            Rect first;  // the slot of the tile of index 0, as seen
            float rotation = 0.0f;
            Vec2 pitch;  // from a cell to the next one, along the zone's own axes
            int columns = 0;
            int rows = 0;  // 0: the block has no tile and its zone stays as it was
            bool flipX = false;
            bool flipY = false;

            [[nodiscard]] bool operator==(const Block&) const = default;
        };

        /// Where the zones lie for a layout: the first slot of the viewer's hand, the step to the next, its strip, the wall ring, the grid of the
        /// indicators and the grids by screen position (`others`: by the position less one, as the viewer's hand is a row)
        struct Geometry {
            Rect first;
            float pitch = 0.0f;
            Array<Block, kSeatCount - 1> others{};
            Array<Block, kSeatCount> piles{};
            Array<Array<Block, kMaxMelds>, kSeatCount> melds{};
            Array<Block, kSeatCount> bonus{};
            Array<Block, kSeatCount> sticks{};  // where the riichi stick of a position lies, shown or not
            Block indicators;
            Rect wall;
            Rect strip;  // `HandStripOf`

            [[nodiscard]] bool operator==(const Geometry&) const = default;
        };

        /// The view of the table a publication was made for: the board's moves do not cross a change of it
        struct View {
            Seat viewer = kNoSeat;
            TableShape shape = TableShape::Landscape;
            TableProfile profile;
            float width = 0.0f;
            float height = 0.0f;

            [[nodiscard]] bool operator==(const View&) const = default;
        };

        /// What the zones of a publication were written from
        struct Published {
            View view;
            Geometry geometry;

            [[nodiscard]] bool operator==(const Published&) const = default;
        };

        template <typename Layout>
        struct Zone {
            IntrusivePtr<TransformComponent> transform;
            IntrusivePtr<RectComponent> rect;
            IntrusivePtr<Layout> layout;
        };

        [[nodiscard]] static Published Describe(const TableLayout& layout);
        /// Takes into @p pile the slot of the tile of cell @p cell of a seat's pile; the cells come in order
        static void AddToPile(Block& pile, const TileSlot& slot, int cell);
        /// Takes into @p strip the slot of the tile @p index of a meld, a bonus row or another seat's hand; the tiles come in order. The grid has @p capacity
        /// columns, so a tile keeps its cell as its row grows
        static void AddToStrip(Block& strip, const TileSlot& slot, int index, int capacity);
        template <typename Layout>
        static bool FindZone(const SceneNode& board, PoolString name, Zone<Layout>& zone);
        /// Puts the first slot of @p zone on @p slot, the next ones @p pitch further
        static void WriteRow(const Zone<RowZoneComponent>& zone, const Rect& slot, float pitch);
        /// Puts the cells of @p zone on those of @p block
        static void WriteBlock(const Zone<GridZoneComponent>& zone, const Block& block);
        /// Puts the four sides of the ring on @p ring
        void WriteWall(const Rect& ring);
        /// Puts every zone on the slots of @p geometry
        void WriteZones(const Geometry& geometry);

        IntrusivePtr<ItemBoardComponent> _board;
        IntrusivePtr<ItemGesturesComponent> _gestures;
        Zone<RowZoneComponent> _strip;
        Zone<RowZoneComponent> _hand;
        Array<Zone<GridZoneComponent>, kSeatCount - 1> _otherHands;  // as `Geometry::others`
        Array<Zone<GridZoneComponent>, kSeatCount> _piles;           // by screen position, as the melds and bonus rows
        Array<Array<Zone<GridZoneComponent>, kMaxMelds>, kSeatCount> _melds;
        Array<Zone<GridZoneComponent>, kSeatCount> _bonus;
        Array<Zone<GridZoneComponent>, kSeatCount> _sticks;
        Zone<GridZoneComponent> _indicators;
        Zone<RowZoneComponent> _wallTop;
        Zone<RowZoneComponent> _wallBottom;
        Zone<GridZoneComponent> _wallRight;
        Zone<GridZoneComponent> _wallLeft;
        BoardView _view;
        BoardView _former;         // what the board showed before the publication under way, kept for its capacity
        Vector<uint32_t> _flying;  // the keys of the items that came from a source and may still be on their way
        Optional<Published> _published;
    };

}  // namespace BECore::Mahjong
