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

        /// Shows @p hand on the slots the viewer's hand has in @p layout
        void Publish(const TableLayout& layout, const HandBoardInput& hand);

        /// Takes the hand off the board; a board that was never shown a hand is not touched
        void Clear();

        /// Whether the board was given @p hand on the slots of @p layout already
        [[nodiscard]] bool Shows(const TableLayout& layout, const HandBoardInput& hand) const;

    private:
        /// Where the zones lie for a layout: the first slot of the hand, the step to the next and the slot of the raised tile
        struct Geometry {
            Rect first;
            float pitch = 0.0f;
            Rect raised;

            [[nodiscard]] bool operator==(const Geometry&) const = default;
        };

        /// What a publication was made from
        struct Published {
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

        IntrusivePtr<ItemBoardComponent> _board;
        Zone _hand;
        Zone _raised;
        BoardView _view;
        Optional<Published> _published;
    };

}  // namespace BECore::Mahjong
