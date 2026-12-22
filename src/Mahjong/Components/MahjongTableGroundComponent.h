#pragma once

#include <BECore/Math/Color.h>
#include <BECore/Renderer/ITexture.h>
#include <BECore/Resource/ResourceHandle.h>
#include <BECore/Scene/IComponent.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIImageComponent.h>
#include <Mahjong/Components/MahjongTableState.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore {

    namespace ApplicationEvents {
        struct ApplicationCleanUpEvent;
    }

    namespace RenderEvents {
        struct DeviceResetEvent;
    }

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

    class IRenderer;

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    struct SeatPlateFacts;

    /**
     * @brief What lies under the tiles (node `TableGround`, a child of `Table`), elements of the `SceneView` canvas of the same node: the
     * felt with its rim and lip, the centre panel with its turn light and dealer mark, the four seat plates with their marks and emblems, the rack, the backdrop of the
     * acting seat, the blink of a set just laid and the frames of the declared hands.
     *
     * The component stands before the canvas on its node, and the node before the item board: its draw runs after the table's, so
     * `MahjongTableComponent::GetLayout()` is this frame's, the canvas draws what was just published and the tiles lie over it. What has a
     * place of its own on the table is a region of the canvas, published at every draw and empty when it is absent, as an element of a
     * region that was never published fills its parent; a mark inside a plate is shown or hidden. Colours and widths are the node file's,
     * but the felt, the emblem cells and the tints of their rings.
     *
     * With no started match only the felt, the rim and the lip are shown; under Home's 3D table the whole canvas is hidden.
     *
     * The felt is one soft picture made from pixels in the theme's colour and stretched over whichever view is active; its vignette
     * hides that the wide and the narrow view are not its design aspect. A renderer that gives no texture leaves the flat colour.
     *
     * The panel and the plates show public facts only (`MakeSeatPlateFacts`), so they are the same under the hot-seat cover and for a
     * spectator. The turn is on the seat whose turn it is; in a claim window that is the discarder, never the seat asked to claim first,
     * which would tell a person that this computer holds a claim. A claim that lost in the last window frames the claimer's plate while
     * the winner's blinks. Both blinks run on `SceneUpdateEvent` time, which stops with the table pause.
     */
    class MahjongTableGroundComponent : public IComponent {
        BE_CLASS(MahjongTableGroundComponent)
    public:
        MahjongTableGroundComponent() = default;
        ~MahjongTableGroundComponent() override;

        void OnAttached() override;
        void OnDraw() override;

        /// Draws the emblems of the seat plates with `texture` (made from pixels, `IRenderer::CreateTexture()`) instead of the atlas from the
        /// file (`Table/EmblemAtlas.h`); a test hands one. An empty texture draws the plates without emblems.
        void SetEmblemTexture(IntrusivePtr<ITexture> texture);

    private:
        /// The elements of one plate, by its screen position
        struct Plate {
            IntrusivePtr<UIElement> turn;
            IntrusivePtr<UIElement> dealer;
            IntrusivePtr<UIElement> emblem;
            IntrusivePtr<UIElement> turnRing;
            IntrusivePtr<UIElement> callingRing;
            IntrusivePtr<UIElement> callingBox;
            IntrusivePtr<UIElement> blink;
            IntrusivePtr<UIElement> lost;
            IntrusivePtr<UIImageComponent> emblemImage;
            IntrusivePtr<UIImageComponent> turnRingImage;
            IntrusivePtr<UIImageComponent> callingRingImage;
            PoolString region;
            /// What the images were last given: a sprite holds a reference of its own, so each change of the atlas is handed over
            const ITexture* atlas = nullptr;
            int cell = -1;
        };

        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        void OnApplicationCleanUp();
        /// Drops the felt after a lost GPU device, so the next draw makes it again; taken with a plain `Subscribe`, as a device is lost
        /// while the scene is not active too.
        void OnDeviceReset(const RenderEvents::DeviceResetEvent& event);
        /// Makes the felt on first use and again for another renderer (`GetId()`) or another felt colour of the theme. Needs the elements
        void RefreshFelt(IRenderer& renderer);
        /// Frees the felt texture, with the GPU idle when the renderer is the one that made it.
        void ReleaseFelt();
        /// Takes the canvas of the node and its elements, once; false while the node lacks one
        bool FindElements();
        bool FindPlate(UIElement& root, int position);
        /// Starts the highlight of the set that the moves since the last draw laid (the last one that made a set, so a claim and the discard
        /// after it in one step still show the set) and the marks of a claim window that was settled since; true when a set was laid. Another
        /// hand, match or game starts with neither.
        bool FollowMoves(const MahjongGame& game);
        void FollowClaimWindow(const HandModel& hand);
        void PublishPanels(const MahjongGame& game, const TableLayout& layout);
        void PublishEmblem(Plate& plate, const SeatPlateFacts& facts);
        void PublishMarks(const MahjongGame& game, const TableLayout& layout);
        /// Writes the visibility and invalidates the canvas only when it changes
        void Show(UIElement& element, bool visible);

        [[nodiscard]] float Seconds(float baseSeconds) const noexcept {
            return ScaledSeconds(baseSeconds, _speed);
        }

        IntrusivePtr<UICanvasComponent> _canvas;
        IntrusivePtr<UIElement> _match;             // the group of all that shows only with a match
        IntrusivePtr<UIElement> _feltFlat;          // shown when the renderer gave no felt texture
        IntrusivePtr<UIImageComponent> _feltImage;  // its sprite holds the felt made from pixels (`Table/TableLook.h`)
        uint64_t _feltRenderer = 0;                 // `IRenderer::GetId()` of the renderer the felt was asked of, 0 for none yet
        Color _feltColor;                           // the felt colour it was made with
        Color _themeFelt;                           // the felt colour of the theme at `_themeVersion`
        uint64_t _themeVersion = 0;                 // `UIThemes::GetVersion()` that `_themeFelt` was read at; 0 for never
        Array<Plate, kSeatCount> _plates;
        PoolString _panelRegion;
        ResourceHandle<ITexture> _emblems;  // `Table/EmblemAtlas.h`
        bool _noElementsLogged = false;

        SeenHand _seenHand;  // the hand the draws follow
        size_t _movesSeen = 0;
        Seat _highlightSeat = kNoSeat;  // the set that blinks: the meld `_highlightMeld` of this seat
        int _highlightMeld = -1;
        float _highlightLeft = 0.0f;           // seconds of the highlight left, 0 for none
        bool _highlightWaits = false;          // the tiles of the set are still in the air: the highlight does not run and is not shown until they land
        int _windowSeen = 0;                   // the serial of the last claim window looked at (`ClaimWindowResult::serial`), 0 for none
        Seat _lostWinner = kNoSeat;            // the seat that won the window whose losers are marked
        Array<bool, kSeatCount> _lostSeats{};  // the seats whose claim lost in it
        float _lostLeft = 0.0f;                // seconds of the marks of that window left, 0 for none
        AnimationSpeed _speed = kDefaultAnimationSpeed;
    };

}  // namespace BECore::Mahjong
