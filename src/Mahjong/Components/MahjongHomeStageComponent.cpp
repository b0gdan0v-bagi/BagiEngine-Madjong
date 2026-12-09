#include "MahjongHomeStageComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Profiler/Profiler.h>
#include <BECore/Renderer/IRenderer.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/Scene/Spatial/DirectionalLightComponent.h>
#include <BECore/Scene/Spatial/MeshRendererComponent.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/Time/Time.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIThemes.h>
#include <EASTL/algorithm.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongHomeStageComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Table/TablePalette.h>

namespace BECore::Mahjong {

    namespace {

        /// The names of the node files: `MahjongHomeStage.xml` and `MahjongHome.xml`.
        struct Names {
            static constexpr auto root = "HomeStage3D"_intern;
            static constexpr auto tableFit = "TableFit"_intern;
            static constexpr auto tablePitch = "TablePitch"_intern;
            static constexpr auto tableTurn = "TableTurn"_intern;
            static constexpr auto backdrop3D = "HomeBackdrop3D"_intern;
            static constexpr auto sun = "HomeSun"_intern;
            static constexpr auto stageMotif = "StageMotif"_intern;
            static constexpr auto homeBackdrop = "Backdrop"_intern;
            static constexpr auto shield = "Shield"_intern;
        };

        /// The layers of the canvases under Home (the table's: the HUD, plates, buttons, hints, score table, standings); `Setup` and the pages over it are from 30.
        constexpr int32_t kFirstLayerBelowHome = 1;
        constexpr int32_t kLastLayerBelowHome = 28;
        constexpr size_t kMostCanvasesBelowHome = 32;

        IntrusivePtr<SceneNode> FindNode(SceneNode& from, PoolString name) {
            for (const auto& child : from.GetChildren()) {
                if (child->GetName() == name) {
                    return child;
                }
                if (IntrusivePtr<SceneNode> found = FindNode(*child, name)) {
                    return found;
                }
            }
            return {};
        }

    }  // namespace

    MahjongHomeStageComponent* MahjongHomeStageComponent::s_active = nullptr;

    MahjongHomeStageComponent::~MahjongHomeStageComponent() {
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongHomeStageComponent::OnAttached() {
        s_active = this;
        _painted.reserve(kMostCanvasesBelowHome);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongHomeStageComponent::OnUpdate>(this);
    }

    void MahjongHomeStageComponent::FindNodes() {
        _nodesSought = true;
        _root = FindNode(GetNode(), Names::root);
        if (!_root) {
            LOG_ERROR("MahjongHomeStageComponent: no node 'HomeStage3D' below its node, Home has no 3D table");
            return;
        }
        const IntrusivePtr<SceneNode> fit = FindNode(*_root, Names::tableFit);
        const IntrusivePtr<SceneNode> pitch = FindNode(*_root, Names::tablePitch);
        const IntrusivePtr<SceneNode> turn = FindNode(*_root, Names::tableTurn);
        const IntrusivePtr<SceneNode> backdrop = FindNode(*_root, Names::backdrop3D);
        if (!fit || !pitch || !turn || !backdrop || !backdrop->GetComponent<MeshRendererComponent>()) {
            LOG_ERROR("MahjongHomeStageComponent: 'HomeStage3D' lacks one of 'TableFit', 'TablePitch', 'TableTurn', 'HomeBackdrop3D' (with a mesh renderer), Home has no 3D table");
            _root.Reset();
            return;
        }
        _tableNode = fit;
        _tableFit = fit->GetComponent<TransformComponent>();
        _tablePitch = pitch->GetComponent<TransformComponent>();
        _tableTurn = turn->GetComponent<TransformComponent>();
        _backdrop = backdrop->GetComponent<TransformComponent>();
        _backdropMesh = backdrop->GetComponent<MeshRendererComponent>();
        if (const IntrusivePtr<SceneNode> sun = FindNode(*_root, Names::sun)) {
            _sun = sun->GetComponent<TransformComponent>();
            _sunLight = sun->GetComponent<DirectionalLightComponent>();
        }
        if (!_sun || !_sunLight) {
            _sun.Reset();
            _sunLight.Reset();
            LOG_ERROR("MahjongHomeStageComponent: no 'HomeSun' with a transform and a directional light below 'HomeStage3D', Home's table casts no shadow");
        }
        // The root starts hidden: `visible` is run-time state of a node that no file says
        _root->SetVisible(false);
    }

    void MahjongHomeStageComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& /*event*/) {
        BE_PROFILE_SCOPE("MahjongHomeStage::OnUpdate");
        if (!_nodesSought) {
            FindNodes();
        }
        const bool on = _root && HomeStageOn(MahjongGame::GetActive());
        if (on != _on) {
            ApplyMode(on);
        }
        if (_on) {
            Fit();
            FollowTheme();
            Turn();
        }
    }

    void MahjongHomeStageComponent::BeginDrag() {
        if (_on) {
            _dragging = true;
        }
    }

    void MahjongHomeStageComponent::DragBy(float dxPixels, float dyPixels) {
        const IntrusivePtr<IRenderer>& renderer = CoreManager::GetRenderer();
        if (_on && _dragging && renderer) {
            _turn = DragTurn(_turn, dxPixels, dyPixels, static_cast<float>(renderer->GetOutputHeight()));
        }
    }

    void MahjongHomeStageComponent::EndDrag() {
        if (_dragging) {
            _dragging = false;
            // The turn after the release is stepped by the update: make sure one comes
            CoreManager::GetFrameDemand().Request();
        }
    }

    void MahjongHomeStageComponent::ApplyMode(bool on) {
        _on = on;
        _fitKey.reset();
        _turn = {};
        _dragging = false;
        _writtenYaw.reset();
        _writtenPitch.reset();
        _writtenScale.reset();
        _themeVersion.reset();
        _entranceSeconds = 0.0f;
        _entranceBegun = false;
        _root->SetVisible(on);
        if (const IntrusivePtr<UICanvasComponent> home = FindCanvasOf(GetScene(), HomeNodes::home)) {
            // The fallback is exactly what shows when off: the opaque backdrop and the still motif, no shield
            home->SetElementVisible(Names::homeBackdrop, !on);
            home->SetElementVisible(Names::stageMotif, !on);
            home->SetElementVisible(Names::shield, on);
        }
        PaintBelowHome(on);
        // The swap shows in the next draw, which an idle frame pacing would not make
        CoreManager::GetFrameDemand().Request();
    }

    void MahjongHomeStageComponent::PaintBelowHome(bool away) {
        if (away) {
            _painted.clear();
            for (const auto& child : GetScene().GetRootNode().GetChildren()) {
                const int32_t layer = child->GetLayer();
                if (layer < kFirstLayerBelowHome || layer > kLastLayerBelowHome) {
                    continue;
                }
                if (IntrusivePtr<UICanvasComponent> canvas = child->GetComponent<UICanvasComponent>()) {
                    _painted.push_back({canvas, canvas->_opacity});
                    canvas->_opacity = 0.0f;
                }
            }
            return;
        }
        for (const PaintedCanvas& painted : _painted) {
            painted.canvas->_opacity = painted.opacity;
        }
        _painted.clear();
    }

    void MahjongHomeStageComponent::Fit() {
        const IntrusivePtr<IRenderer>& renderer = CoreManager::GetRenderer();
        const IntrusivePtr<UICanvasComponent> home = FindCanvasOf(GetScene(), HomeNodes::home);
        if (!renderer || !home) {
            return;
        }
        FitKey key;
        key.outputWidth = renderer->GetOutputWidth();
        key.outputHeight = renderer->GetOutputHeight();
        if (const UIElement* stage = home->GetRoot().FindByName(HomeNodes::stage)) {
            // Hidden by a variant (a short phone) or not laid out yet, the rect is empty
            if (stage->active.visible && !stage->rect.IsEmpty()) {
                const Rect& rect = stage->rect;
                key.stage = home->GetLayout().GetResolved().transform.ToOutput(rect.x, rect.y, rect.w, rect.h);
            }
        }
        if (_fitKey && *_fitKey == key) {
            return;
        }
        _fitKey = key;
        const StageFit fit = FitTableToStage(key.stage, key.outputWidth, key.outputHeight);
        if (fit.valid != _tableShown) {
            _tableShown = fit.valid;
            _tableNode->SetVisible(fit.valid);
        }
        if (fit.valid) {
            _tableFit->SetPosition({fit.x, fit.y, -kStageTableDepth});
            _tableFit->SetScale({fit.scale, fit.scale, fit.scale});
        }
        FitShadow(fit);
        const Vec2 backdrop = BackdropSizeFor(key.outputWidth, key.outputHeight);
        // The plane is turned to face the camera, so its x and z are the width and the height; y has no extent
        _backdrop->SetScale({backdrop.x, 1.0f, backdrop.y});
        // What Home laid out is that of the last draw: the next frame confirms the fit
        CoreManager::GetFrameDemand().Request();
    }

    void MahjongHomeStageComponent::FollowTheme() {
        const UIThemes& themes = CoreManager::GetUIThemes();
        if (_themeVersion && *_themeVersion == themes.GetVersion()) {
            return;
        }
        _themeVersion = themes.GetVersion();
        _backdropMesh->_material.tint = MakeTablePalette(themes).stageBackdrop;
        // The tint is read at the next draw, which an idle frame pacing would not make
        CoreManager::GetFrameDemand().Request();
    }

    void MahjongHomeStageComponent::FitShadow(const StageFit& fit) {
        if (!_sun) {
            return;
        }
        const StageShadow shadow = ShadowFor(fit);
        _sun->SetPosition(shadow.center);
        _sunLight->_shadowRadius = shadow.radius;
        _sunLight->_shadowBias = shadow.bias;
    }

    void MahjongHomeStageComponent::Turn() {
        FrameDemand& demand = CoreManager::GetFrameDemand();
        const bool autoTurnAllowed = !demand.IsDecorativeHeld();
        const float seconds = CoreManager::GetTime().GetDeltaTime();
        _turn = StepTurn(_turn, seconds, _dragging, autoTurnAllowed);
        if (_entranceBegun) {
            if (seconds > 0.0f) {
                _entranceSeconds += eastl::min(seconds, kMaxTurnStepSeconds);
            }
        } else {
            _entranceBegun = true;
        }
        const Entrance entrance = EntranceAt(_entranceSeconds);
        TurnState shown = _turn;
        shown.yawDegrees += entrance.yawDegrees;
        if (!_writtenYaw || !_writtenPitch || *_writtenYaw != shown.yawDegrees || *_writtenPitch != shown.pitchDegrees) {
            const TurnRotations rotations = RotationsOf(shown);
            if (!_writtenPitch || *_writtenPitch != shown.pitchDegrees) {
                _tablePitch->SetRotation(rotations.pitch);
            }
            if (!_writtenYaw || *_writtenYaw != shown.yawDegrees) {
                _tableTurn->SetRotation(rotations.turn);
            }
            _writtenYaw = shown.yawDegrees;
            _writtenPitch = shown.pitchDegrees;
        }
        if (!_writtenScale || *_writtenScale != entrance.scale) {
            _tablePitch->SetScale({entrance.scale, entrance.scale, entrance.scale});
            _writtenScale = entrance.scale;
        }
        if (EntranceActive(_entranceSeconds)) {
            demand.Need(AnimationFrameClass::Interactive);
        }
        switch (TurnActivityOf(_turn, _dragging, autoTurnAllowed)) {
            case TurnActivity::Easing:
                demand.Need(AnimationFrameClass::Interactive);
                break;
            case TurnActivity::AutoTurn:
                demand.Need(AnimationFrameClass::DecorativeLoop);
                break;
            case TurnActivity::None:
                break;
        }
    }

}  // namespace BECore::Mahjong
