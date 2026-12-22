#pragma once

#include <BECore/Scene/IComponent.h>
#include <BECore/UI/UICanvasComponent.h>
#include <Mahjong/Components/MahjongTableState.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore {

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;

    /**
     * @brief The marks under the tiles (node `TableGround`, a child of `Table`): the rack, the backdrop of the acting seat, the blink of a set
     * just laid and the frames of the declared hands, elements of the `SceneView` canvas of the same node.
     *
     * The component stands before the canvas on its node, and the node before the item board: its draw runs after the table's, so
     * `MahjongTableComponent::GetLayout()` is this frame's, the canvas draws what was just published and the tiles lie over it. Every mark
     * is a region of the canvas, published at every draw and empty when the mark is absent, as an element of a region that was never
     * published fills its parent. Colours and widths are the node file's.
     *
     * With no started match the marks are hidden; under Home's 3D table the whole canvas is.
     *
     * The backdrop is behind the hand of the seat whose turn it is; in a claim window that is the discarder, never the seat asked to claim
     * first, which would tell a person that this computer holds a claim. The blink runs on `SceneUpdateEvent` time, which stops with the
     * table pause.
     */
    class MahjongTableGroundComponent : public IComponent {
        BE_CLASS(MahjongTableGroundComponent)
    public:
        MahjongTableGroundComponent() = default;
        ~MahjongTableGroundComponent() override = default;

        void OnAttached() override;
        void OnDraw() override;

    private:
        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        /// Takes the canvas of the node and its elements, once; false while the node lacks one
        bool FindElements();
        /// Starts the highlight of the set that the moves since the last draw laid (the last one that made a set, so a claim and the discard
        /// after it in one step still show the set); true when a set was laid. Another hand, match or game starts with none.
        bool FollowSets(const MahjongGame& game);
        void PublishMarks(const MahjongGame& game, const TableLayout& layout);
        /// Writes the visibility and invalidates the canvas only when it changes
        void Show(UIElement& element, bool visible);

        [[nodiscard]] float Seconds(float baseSeconds) const noexcept {
            return ScaledSeconds(baseSeconds, _speed);
        }

        IntrusivePtr<UICanvasComponent> _canvas;
        IntrusivePtr<UIElement> _marks;  // the group of all that shows only with a match
        bool _noElementsLogged = false;

        SeenHand _seenHand;  // the hand the draws follow
        size_t _movesSeen = 0;
        Seat _highlightSeat = kNoSeat;  // the set that blinks: the meld `_highlightMeld` of this seat
        int _highlightMeld = -1;
        float _highlightLeft = 0.0f;   // seconds of the highlight left, 0 for none
        bool _highlightWaits = false;  // the tiles of the set are still in the air: the highlight does not run and is not shown until they land
        AnimationSpeed _speed = kDefaultAnimationSpeed;
    };

}  // namespace BECore::Mahjong
