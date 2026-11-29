#pragma once

#include <BECore/Scene/IComponent.h>

namespace BECore::Mahjong {

    class MahjongGame;

    /**
     * @brief The words of the practice mode (`Table/PracticeSession.h`): the node `Practice` (`config/nodes/MahjongPractice.xml`) carries
     *        this component and the canvas it fills.
     *
     * The panel `PracticePanel` (the question or the verdict, and the score) is up while `MahjongGame::IsPracticeOpen()`, the card
     * `PracticeCoachCard` once the position is answered. The page (`FormatPractice`) is published only when the practice opened or closed,
     * its version moved or the string table's did, so a frame at rest allocates nothing and moves no `UIVars`. It draws no table (the
     * table component does) and reads the game only.
     */
    class MahjongPracticeComponent : public IComponent {
        BE_CLASS(MahjongPracticeComponent)
    public:
        MahjongPracticeComponent() = default;
        ~MahjongPracticeComponent() override = default;

        void OnDraw() override;

    private:
        /// What the canvas shows depends on: when it is equal to the published one, nothing is made again.
        struct Key {
            const MahjongGame* game = nullptr;  ///< null with no practice open
            uint64_t version = 0;               ///< `PracticeSession::Version()`
            uint64_t strings = 0;               ///< `UIStrings::GetVersion()`
            bool operator==(const Key&) const = default;
        };

        void Publish(const MahjongGame* game);

        Key _published;  // the canvas as the file has it: closed
    };

}  // namespace BECore::Mahjong
