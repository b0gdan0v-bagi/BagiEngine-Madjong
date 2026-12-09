#pragma once

#include <BECore/Scene/Components/PointerTargetComponent.h>

namespace BECore::Mahjong {

    /**
     * @brief The drag that turns Home's 3D table (node `HomeTurn`, `config/nodes/MahjongHomeTurn.xml`; the turning itself is `MahjongHomeStageComponent`).
     *
     * Home's transparent `Shield` blocks every press while the stage is on, so a target on the stage's own node (layer 0) never hears one. This node
     * is **after `Home` in the scene with the same layer**, so it is asked first; its shape is the laid-out `Stage` rect of Home and nothing else, where
     * no button lies, so the menu is still clicked through Home and everything else goes on to the `Shield`. A page over Home (layer 30 and above) and
     * the tutorial's offer are drawn above and take their presses before this one. With the stage off, or `Stage` hidden by a variant, the shape is
     * empty: nothing is taken and nothing is asked of the stage component.
     *
     * The left button (a touch is one) begins the drag, the motion passes its output pixels on and the release ends it; the table's turn is the stage
     * component's. A press of a second finger while one drags goes on to Home. It takes no wheel and no motion without a press, so hover reaches Home as before.
     */
    class MahjongHomeTurnComponent : public PointerTargetComponent {
        BE_CLASS(MahjongHomeTurnComponent)
    public:
        MahjongHomeTurnComponent() = default;

    protected:
        void OnTargetDraw() override;
        bool OnPointerPress(const PointerEvent& event) override;
        bool OnPointerMove(const PointerEvent& event) override;
        void OnPointerDrag(const PointerEvent& event) override;
        void OnPointerRelease(const PointerEvent& event) override;
        void OnTargetEnabledChanged() override;

    private:
        void End();

        bool _dragging = false;
        uint32_t _pointer = 0;
        float _lastX = 0.0f;
        float _lastY = 0.0f;
    };

}  // namespace BECore::Mahjong
