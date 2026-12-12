#pragma once

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Renderer/IRenderer.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/HomeStage.h>

namespace BECore::Mahjong {

    /// The test's word about the mode of Home's 3D stage (`StageOn`): set by `SetHomeStageForced`, none in the game.
    [[nodiscard]] inline Optional<bool>& HomeStageForced() noexcept {
        static Optional<bool> forced;
        return forced;
    }

    /// A test makes the stage on or off whatever the renderer has; nullopt gives the renderer's word back.
    inline void SetHomeStageForced(Optional<bool> forced) noexcept {
        HomeStageForced() = forced;
    }

    /**
     * Whether Home shows its 3D table (Home up, a GPU device on the renderer, or forced): **the one predicate** of the stage component and of the
     * table, so neither waits for the other's frame. The renderer is asked each time and never kept.
     */
    [[nodiscard]] inline bool HomeStageOn(const MahjongGame* game) {
        if (game == nullptr) {
            return false;
        }
        const IntrusivePtr<IRenderer>& renderer = CoreManager::GetRenderer();
        const bool gpu = renderer && renderer->GetGpuDevice() != nullptr;
        return StageOn(game->IsSetupOpen() && game->IsHomeOpen(), gpu, HomeStageForced());
    }

}  // namespace BECore::Mahjong
