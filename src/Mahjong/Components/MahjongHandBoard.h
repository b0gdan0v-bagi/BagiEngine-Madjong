#pragma once

#include <BECore/Board/BoardView.h>
#include <BECore/Board/ItemBoardComponent.h>
#include <BECore/Board/RowZoneComponent.h>
#include <BECore/RefCounted/IntrusivePtr.h>
#include <BECore/Scene/Components/RectComponent.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/SceneNode.h>
#include <Mahjong/Table/HandBoardView.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    /// The duration scale that holds the board's moves where they are: a move then takes this many times its duration, so no frame
    /// advances it until a publication gives the board a normal scale. The board still asks for frames while a move is held
    inline constexpr float kHeldDurationScale = 1.0e30f;

    /// How the next publication of the hand moves
    struct HandBoardMotion {
        const TileSlot* from = nullptr;  ///< the slot of the last drawn layout a new tile flies from; null: it appears on its slot
        float durationScale = 0.0f;      ///< of the durations of the board's move rules; 0: every item is on its slot at once
        bool settle = false;             ///< another hand: the running moves land and nothing flies
    };

    /**
     * @brief The viewer's hand on the item board below the node `Table`: the zones follow the hand slots of the table's layout, the view is
     * `WriteHandBoardView`'s
     *
     * Not to be called while the scene draws, but for `Shows()`, `Found()` and `HasHand()`, which change nothing.
     */
    class MahjongHandBoard {
    public:
        /// Takes the board `HandBoard` and its zones below @p table; false when the node lacks them, and the table draws the hand itself
        bool Find(const SceneNode& table);

        [[nodiscard]] bool Found() const {
            return _board != nullptr && _board->TryGetNode() != nullptr;
        }

        /// Whether the board shows a hand
        [[nodiscard]] bool HasHand() const {
            return !_view.items.empty();
        }

        /// Shows @p hand on the slots the viewer's hand has in @p layout. A change of the viewer, the shape or the view size settles
        /// too, whatever @p motion says. What left the hand goes first, in a view of its own: else the board would keep a tile until the
        /// row had closed up, while the table flies it to the pile already
        void Publish(const TableLayout& layout, const HandBoardInput& hand, const HandBoardMotion& motion);

        /// Whether the tile of the hand slot @p index is on its way there
        [[nodiscard]] bool IsMoving(int index) const;

        /// Takes the hand off the board; a board that was never shown a hand is not touched
        void Clear();

        /// Whether the board was given @p hand on the slots of @p layout already
        [[nodiscard]] bool Shows(const TableLayout& layout, const HandBoardInput& hand) const;

    private:
        /// Where the zones lie for a layout: the first slot of the hand and the step to the next
        struct Geometry {
            Rect first;
            float pitch = 0.0f;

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

        /// What a publication was made from
        struct Published {
            View view;
            Geometry geometry;
            Array<Tile, kMaxConcealedTiles> concealed{};
            Array<HandTileMarks, kMaxConcealedTiles> marks{};
            size_t count = 0;
            bool faceUp = false;
            const TileBackSet* backs = nullptr;

            [[nodiscard]] bool operator==(const Published&) const = default;
        };

        struct Zone {
            IntrusivePtr<TransformComponent> transform;
            IntrusivePtr<RectComponent> rect;
            IntrusivePtr<RowZoneComponent> layout;
        };

        [[nodiscard]] static Published Describe(const TableLayout& layout, const HandBoardInput& hand);
        static bool FindZone(const SceneNode& board, PoolString name, Zone& zone);
        /// Puts the first slot of @p zone on @p slot, the next ones @p pitch further
        static void WriteZone(const Zone& zone, const Rect& slot, float pitch);
        /// Puts the slot of `Source` where @p from is, turned as it is
        void WriteSource(const TileSlot& from);
        /// Takes off the view the items @p hand no longer holds; true when any
        bool EraseGone(const HandBoardInput& hand, size_t count);

        IntrusivePtr<ItemBoardComponent> _board;
        Zone _hand;
        Zone _source;
        BoardView _view;
        Optional<Published> _published;
    };

}  // namespace BECore::Mahjong
