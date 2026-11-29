#pragma once

#include <BECore/Scene/IComponent.h>

namespace BECore {

    namespace InputEvents {
        struct ActionEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;

    /**
     * @brief The words and the buttons of the practice mode (`Table/PracticeSession.h`): the node `Practice`
     *        (`config/nodes/MahjongPractice.xml`) carries this component and the canvas it fills.
     *
     * The panel `PracticePanel` (the question or the verdict, and the score) is up while `MahjongGame::IsPracticeOpen()`, the card
     * `PracticeCoachCard` once the position is answered. The page (`FormatPractice`) is published only when the practice opened or closed,
     * its version moved or the string table's did, so a frame at rest allocates nothing and moves no `UIVars`. It draws no table (the
     * table component does) and takes no answer (the table's too).
     *
     * **The buttons** are elements of `Actions` and `ActionsCompact`, shown by name: `PracticeClose` while open, `PracticeNext` once
     * answered, `PracticeSource` while `PracticeHasLogs()`; it says the source it switches to. Their actions are ignored while the practice
     * is closed or the table is paused. A switch that finds no position keeps the source in use, and the prompt says so until the next
     * change of the practice.
     */
    class MahjongPracticeComponent : public IComponent {
        BE_CLASS(MahjongPracticeComponent)
    public:
        MahjongPracticeComponent() = default;
        ~MahjongPracticeComponent() override = default;

        void OnAttached() override;
        void OnDraw() override;

    private:
        /// What the canvas shows depends on: when it is equal to the published one, nothing is made again.
        struct Key {
            const MahjongGame* game = nullptr;  ///< null with no practice open
            uint64_t version = 0;               ///< `PracticeSession::Version()`
            uint64_t strings = 0;               ///< `UIStrings::GetVersion()`
            bool noPositions = false;           ///< the last switch of the source found none
            bool operator==(const Key&) const = default;
        };

        void OnAction(const InputEvents::ActionEvent& event);
        void Publish(const MahjongGame* game, bool noPositions);

        Key _published;                     // the screen as the files have it: closed
        Optional<uint64_t> _noPositionsAt;  // the practice version a switch found no position in
    };

}  // namespace BECore::Mahjong
