#include "MahjongHomeTurnComponent.h"

#include <BECore/Profiler/Profiler.h>
#include <BECore/Scene/Scene.h>
#include <BECore/UI/UICanvasComponent.h>
#include <Generated/MahjongHomeTurnComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongHomeStageComponent.h>
#include <SDL3/SDL_mouse.h>

namespace BECore::Mahjong {

    namespace {

        /// Home's laid-out `Stage` in scene units, as the last draw put it; empty while the stage is off or a variant hides `Stage`.
        Rect StageRectInScene(Scene& scene) {
            if (!HomeStageOn(MahjongGame::GetActive())) {
                return {};
            }
            const IntrusivePtr<UICanvasComponent> home = FindCanvasOf(scene, HomeNodes::home);
            const UIElement* stage = home ? home->GetRoot().FindByName(HomeNodes::stage) : nullptr;
            if (stage == nullptr || !stage->active.visible || stage->rect.IsEmpty()) {
                return {};
            }
            const Rect output = home->GetLayout().GetResolved().transform.ToOutput(stage->rect.x, stage->rect.y, stage->rect.w, stage->rect.h);
            const float left = scene.ScreenToSceneX(output.x);
            const float top = scene.ScreenToSceneY(output.y);
            const float right = scene.ScreenToSceneX(output.x + output.w);
            const float bottom = scene.ScreenToSceneY(output.y + output.h);
            return Rect{left, top, right - left, bottom - top};
        }

    }  // namespace

    void MahjongHomeTurnComponent::OnTargetDraw() {
        BE_PROFILE_SCOPE("MahjongHomeTurn::OnDraw");
        const Rect stage = StageRectInScene(GetScene());
        if (stage.IsEmpty()) {
            SetShape(PointerShape::InRect(Rect{}));
            // A drag whose table went away (Home closed, a variant hid the stage) ends here; the release that comes later finds nothing to end
            End();
            return;
        }
        SetShape(PointerShape::InRect(stage));
    }

    bool MahjongHomeTurnComponent::OnPointerPress(const PointerEvent& event) {
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        if (event.button != SDL_BUTTON_LEFT || _dragging || stage == nullptr) {
            return false;
        }
        _dragging = true;
        _pointer = event.which;
        _lastX = event.outputX;
        _lastY = event.outputY;
        stage->BeginDrag();
        return true;
    }

    bool MahjongHomeTurnComponent::OnPointerMove(const PointerEvent& /*event*/) {
        return false;
    }

    void MahjongHomeTurnComponent::OnPointerDrag(const PointerEvent& event) {
        if (!_dragging || event.which != _pointer) {
            return;
        }
        if (MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive()) {
            stage->DragBy(event.outputX - _lastX, event.outputY - _lastY);
        }
        _lastX = event.outputX;
        _lastY = event.outputY;
    }

    void MahjongHomeTurnComponent::OnPointerRelease(const PointerEvent& event) {
        if (event.which == _pointer) {
            End();
        }
    }

    void MahjongHomeTurnComponent::OnTargetEnabledChanged() {
        End();
    }

    void MahjongHomeTurnComponent::End() {
        if (!_dragging) {
            return;
        }
        _dragging = false;
        if (MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive()) {
            stage->EndDrag();
        }
    }

}  // namespace BECore::Mahjong
