#pragma once

#include <BECore/Scene/Scene.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/Scene/Spatial/MeshRendererComponent.h>
#include <BECore/Scene/Spatial/ModelRendererComponent.h>
#include <gtest/gtest.h>
#include <numbers>

/**
 * What the tests of Home's 3D table share (`MahjongHomeStageTest`, the tutorial's offer over the stage, `MahjongHomeStageAllocTest`): finding the
 * stage's nodes, keeping its 3D draw asleep and reading the pose from a node's rotation. Header only; the nodes are those of
 * `config/nodes/MahjongHomeStage.xml`.
 */
namespace BECore::Mahjong::Tests {

    /// The first node named @p name below @p from (depth first); null when there is none.
    inline IntrusivePtr<SceneNode> FindNodeBelow(SceneNode& from, PoolString name) {
        for (const auto& child : from.GetChildren()) {
            if (child->GetName() == name) {
                return child;
            }
            if (IntrusivePtr<SceneNode> found = FindNodeBelow(*child, name)) {
                return found;
            }
        }
        return {};
    }

    /// The renderer of the tests has no GPU device, so the engine would log an error at each drawn mesh or model: the two components that draw are
    /// put to sleep and the rest of the stage (nodes, camera, fit) runs as in the game.
    inline void KeepTheStage3DAsleep(Scene& scene) {
        for (const char* name : {"HomeBackdrop3D", "TableModel"}) {
            const IntrusivePtr<SceneNode> node = FindNodeBelow(scene.GetRootNode(), PoolString::Intern(name));
            ASSERT_TRUE(node) << name;
            if (auto mesh = node->GetComponent<MeshRendererComponent>()) {
                mesh->SetEnabled(false);
            }
            if (auto model = node->GetComponent<ModelRendererComponent>()) {
                model->SetEnabled(false);
            }
        }
    }

    /// The yaw of `TableTurn` in degrees, from the rotation the node holds (a turn about the vertical axis).
    inline float YawDegreesOf(const Quat& turn) {
        return 2.0f * std::atan2(turn.y, turn.w) * 180.0f / std::numbers::pi_v<float>;
    }

    /// The pitch of `TablePitch` in degrees, from the rotation the node holds (a tilt about the horizontal axis).
    inline float PitchDegreesOf(const Quat& tilt) {
        return 2.0f * std::atan2(tilt.x, tilt.w) * 180.0f / std::numbers::pi_v<float>;
    }

}  // namespace BECore::Mahjong::Tests
