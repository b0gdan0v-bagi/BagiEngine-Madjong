#pragma once

#include <BECore/Scene/IComponent.h>
#include <Mahjong/Table/HomeStage.h>

namespace BECore {

    class SceneNode;
    class TransformComponent;

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    /**
     * @brief The 3D table behind Home's menu (node `HomeStage`, `config/nodes/MahjongHomeStage.xml`; the rules and numbers: `Table/HomeStage.h`).
     *
     * On a change of the mode (`HomeStageOn`) it shows or hides the 3D root and swaps Home's own background: `Backdrop` and `StageMotif` give way
     * to `Shield`. While on, it puts the table in the laid-out rect of Home's `Stage` and sizes the backdrop to the output, only when either
     * moved. It runs in the update, never in a draw: the engine forbids changing a node's visibility while drawing. Home's layout is that of the
     * last draw, so a changed fit asks for one more frame. A steady frame writes nothing and allocates nothing.
     */
    class MahjongHomeStageComponent : public IComponent {
        BE_CLASS(MahjongHomeStageComponent)
    public:
        MahjongHomeStageComponent() = default;
        ~MahjongHomeStageComponent() override = default;

        void OnAttached() override;

    private:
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
        /// Fits the table and the backdrop to what Home laid out and the output, when either moved.
        void Fit();

        bool _nodesSought = false;
        bool _on = false;
        bool _tableShown = true;
        Optional<FitKey> _fitKey;
        IntrusivePtr<SceneNode> _root;  // HomeStage3D
        IntrusivePtr<TransformComponent> _tableFit;
        IntrusivePtr<TransformComponent> _tablePitch;
        IntrusivePtr<TransformComponent> _backdrop;
        IntrusivePtr<SceneNode> _tableNode;
    };

}  // namespace BECore::Mahjong
