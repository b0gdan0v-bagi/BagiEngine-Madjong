#pragma once

#include <BECore/Format/Format.h>
#include <BECore/PoolString/PoolString.h>
#include <BECore/PoolString/StaticPoolString.h>
#include <BECore/Scene/Scene.h>
#include <BECore/UI/UICanvasComponent.h>

namespace BECore::Mahjong {

    /// The two nodes of the action buttons (the names of the scene files); one is shown at a time.
    struct ActionNodes {
        static constexpr auto actions = "Actions"_intern;
        static constexpr auto compact = "ActionsCompact"_intern;
    };

    /// The node of the root menu, `config/nodes/MahjongHome.xml`, and its element `Stage`, where the 3D table stands.
    struct HomeNodes {
        static constexpr auto home = "Home"_intern;
        static constexpr auto stage = "Stage"_intern;
    };

    /// The canvas on the node @p nodeName, a child of the root of @p scene; null when the scene has no such node or the node no canvas.
    [[nodiscard]] inline IntrusivePtr<UICanvasComponent> FindCanvasOf(Scene& scene, PoolString nodeName) {
        for (const auto& child : scene.GetRootNode().GetChildren()) {
            if (child->GetName() == nodeName) {
                return child->GetComponent<UICanvasComponent>();
            }
        }
        return {};
    }

    /// The name of the element or variable @p base of number @p index ("RulesLine3"). Formats and interns on every call, so a caller asks
    /// only when what it publishes moved, or keeps the answer.
    template <typename Index>
    [[nodiscard]] PoolString IndexedName(StringView base, Index index) {
        return PoolString::Intern(Format("{}{}", base, index));
    }

}  // namespace BECore::Mahjong
