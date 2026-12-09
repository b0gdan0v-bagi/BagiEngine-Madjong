#pragma once

#include <BECore/Scene/IComponent.h>
#include <BECore/Types/Types.h>
#include <Mahjong/Table/HomeStage.h>

namespace BECore {

    class DirectionalLightComponent;
    class MeshRendererComponent;
    class SceneNode;
    class TransformComponent;
    class UICanvasComponent;

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    /**
     * @brief The 3D table behind Home's menu (node `HomeStage`, `config/nodes/MahjongHomeStage.xml`; the rules and numbers: `Table/HomeStage.h`).
     *
     * On a change of the mode (`HomeStageOn`) it shows or hides the 3D root and swaps Home's own background: `Backdrop` and `StageMotif` give way
     * to `Shield`, and every canvas of the table's layers 1 to 28 is painted at opacity 0 (their state, visibility and events are untouched) and
     * given its own value back when the mode ends. While on, it puts the table in the laid-out rect of Home's `Stage` and sizes the backdrop to the output, only when either
     * moved; the fit also stands `HomeSun` at the table's place and sizes its shadow box to the table's circle (`ShadowFor`). The backdrop's grey picture is tinted with the theme's `stageBackdrop`
     * when the mode begins and whenever the themes' version moves (asking a frame for it). It runs in the update, never in a draw: the engine forbids changing a node's visibility while drawing.
     * Home's layout is that of the last draw, so a changed fit asks for one more frame. A steady frame writes nothing and allocates nothing.
     *
     * **The turning.** While on it keeps the table's `TurnState` (`Table/HomeStage.h`), steps it by the frame's time and writes `TablePitch` and
     * `TableTurn` only when the pose moved. It tells the loop what is moving: the interactive class while a drag, a fling or the tilt's ease lasts, the
     * decorative one while the table turns by itself (the engine caps that loop and holds it after a time without input or in low power: then the
     * table stands and asks for nothing). A change of the mode starts from the rest pose and with the entrance (`EntranceAt`: the scale goes on `TablePitch`,
     * the yaw is added to the turn's own), which asks the interactive class for its short time and ends exactly at the rest pose. `MahjongHomeTurnComponent` feeds it a drag through
     * `BeginDrag`, `DragBy` and `EndDrag`, which do nothing while the stage is off.
     */
    class MahjongHomeStageComponent : public IComponent {
        BE_CLASS(MahjongHomeStageComponent)
    public:
        MahjongHomeStageComponent() = default;
        ~MahjongHomeStageComponent() override;

        void OnAttached() override;

        /// The component of the scene that is up (null before the scene attaches it).
        [[nodiscard]] static MahjongHomeStageComponent* GetActive() noexcept {
            return s_active;
        }

        /// A drag of the table begins: nothing turns by itself while it lasts.
        void BeginDrag();
        /// The finger or the mouse moved by these output pixels.
        void DragBy(float dxPixels, float dyPixels);
        /// The drag ends; the table goes on with what the drag gave it.
        void EndDrag();

    private:
        /// A canvas under Home and the opacity it had when the mode began.
        struct PaintedCanvas {
            IntrusivePtr<UICanvasComponent> canvas;
            float opacity = 1.0f;
        };

        /// What the last fit was made for.
        struct FitKey {
            Rect stage;
            float outputWidth = 0.0f;
            float outputHeight = 0.0f;

            bool operator==(const FitKey& other) const {
                return stage.x == other.stage.x && stage.y == other.stage.y && stage.w == other.stage.w && stage.h == other.stage.h && outputWidth == other.outputWidth &&
                       outputHeight == other.outputHeight;
            }
        };

        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        void FindNodes();
        void ApplyMode(bool on);
        /// Paints the canvases under Home away or gives their opacity back.
        void PaintBelowHome(bool away);
        /// Fits the table and the backdrop to what Home laid out and the output, when either moved.
        void Fit();
        /// Tints the backdrop's picture with the theme's `stageBackdrop` when the mode began or the themes moved.
        void FollowTheme();
        /// Stands the sun at the table's place and sizes its shadow box to the table's circle.
        void FitShadow(const StageFit& fit);
        /// Steps the turn and the entrance by the frame's time, writes the pose when it moved and says to the loop what moves.
        void Turn();

        static MahjongHomeStageComponent* s_active;

        bool _nodesSought = false;
        bool _on = false;
        bool _tableShown = true;
        bool _dragging = false;
        Optional<FitKey> _fitKey;
        TurnState _turn;
        float _entranceSeconds = 0.0f;
        bool _entranceBegun = false;  // the frame of the mode's change shows the entrance's start, so it does not step
        Optional<float> _writtenYaw;  // the pose in the nodes (the yaw with the entrance's): none after a change of the mode
        Optional<float> _writtenPitch;
        Optional<float> _writtenScale;
        Optional<uint64_t> _themeVersion;  // the themes' version the backdrop's tint was written for: none after a change of the mode
        IntrusivePtr<SceneNode> _root;     // HomeStage3D
        IntrusivePtr<TransformComponent> _tableFit;
        IntrusivePtr<TransformComponent> _tablePitch;
        IntrusivePtr<TransformComponent> _tableTurn;
        IntrusivePtr<TransformComponent> _backdrop;
        IntrusivePtr<MeshRendererComponent> _backdropMesh;
        IntrusivePtr<TransformComponent> _sun;  // HomeSun: none when the file lacks it, then Home has no shadow
        IntrusivePtr<DirectionalLightComponent> _sunLight;
        IntrusivePtr<SceneNode> _tableNode;
        Vector<PaintedCanvas> _painted;  // a member so it keeps its capacity
    };

}  // namespace BECore::Mahjong
