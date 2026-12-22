#pragma once

#include <BECore/Scene/Components/PointerTargetComponent.h>

namespace BECore::Mahjong {

    /**
     * @brief Sees a press on the window before the board's gestures do and hands it to the table (`MahjongTableComponent::NoteBoardPress`):
     * a gesture carries neither its point nor the kind of its pointer
     *
     * It takes nothing, no motion either. Its node is a child of the board's node `TileBoard`, so it is asked before the gestures.
     */
    class MahjongPointerWatchComponent : public PointerTargetComponent {
        BE_CLASS(MahjongPointerWatchComponent)
    public:
        MahjongPointerWatchComponent() = default;
        ~MahjongPointerWatchComponent() override = default;

    protected:
        void OnTargetDraw() override;
        bool OnPointerPress(const PointerEvent& event) override;
        bool OnPointerMove(const PointerEvent& event) override;
    };

}  // namespace BECore::Mahjong
