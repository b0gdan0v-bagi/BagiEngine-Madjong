#include "MahjongPointerWatchComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Renderer/IRenderer.h>
#include <BECore/Scene/Scene.h>
#include <Generated/MahjongPointerWatchComponent.gen.hpp>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Components/WindowPointerShape.h>

namespace BECore::Mahjong {

    void MahjongPointerWatchComponent::OnTargetDraw() {
        SetShape(WholeWindowShape(GetScene(), *CoreManager::GetRenderer()));
    }

    bool MahjongPointerWatchComponent::OnPointerPress(const PointerEvent& event) {
        if (MahjongTableComponent* table = MahjongTableComponent::GetActive()) {
            table->NoteBoardPress(event);
        }
        return false;
    }

    bool MahjongPointerWatchComponent::OnPointerMove(const PointerEvent& event) {
        if (MahjongTableComponent* table = MahjongTableComponent::GetActive()) {
            table->NoteBoardMotion(event);
        }
        return false;
    }

}  // namespace BECore::Mahjong
