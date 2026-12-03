#pragma once

#include <BECore/Scene/IComponent.h>

namespace BECore {

    class UICanvasComponent;

    namespace InputEvents {
        struct ActionEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    struct StatsPage;

    /**
     * @brief The words and the buttons of the screen `Statistics` (`Table/StatsText.h`): the node `Stats` (`config/nodes/MahjongStats.xml`)
     *        carries this component and the canvas it fills.
     *
     * The canvas is shown exactly while `MahjongGame::IsStatsOpen()`. The page (`FormatStatsPage`) is published only when the game, its
     * numbers, what the screen is turned to or the string table moved, so a frame at rest allocates nothing and moves no `UIVars`. A
     * closing screen keeps what it showed.
     *
     * `MahjongStats`, the button of `Options`, is taken only while that page is open; every `MahjongStats*` action only while the screen
     * is. `MahjongStatsReset` only asks: the numbers are erased by `MahjongStatsErase` under the question. `MahjongStatsBack` is what
     * Escape does (`MahjongHudComponent`): it takes the question down, else it closes the screen.
     */
    class MahjongStatsComponent : public IComponent {
        BE_CLASS(MahjongStatsComponent)
    public:
        MahjongStatsComponent() = default;
        ~MahjongStatsComponent() override = default;

        void OnAttached() override;
        void OnDraw() override;

    private:
        /// What the canvas shows depends on: when it is equal to the published one, nothing is made again.
        struct Key {
            const MahjongGame* game = nullptr;  ///< null with no screen open
            uint64_t stats = 0;                 ///< `MahjongGame::StatsVersion()`
            uint64_t screen = 0;                ///< `StatsScreen::Version()`
            uint64_t strings = 0;               ///< `UIStrings::GetVersion()`
            bool operator==(const Key&) const = default;
        };

        void OnAction(const InputEvents::ActionEvent& event);
        void Publish(const MahjongGame& game);
        static void PublishElements(UICanvasComponent& canvas, const StatsPage& page);

        Key _published;  // the screen as the files have it: closed
    };

}  // namespace BECore::Mahjong
