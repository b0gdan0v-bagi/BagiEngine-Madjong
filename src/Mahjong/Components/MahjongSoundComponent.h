#pragma once

#include <BECore/Scene/IComponent.h>
#include <Mahjong/Table/SoundLevel.h>

namespace BECore {

    namespace InputEvents {
        struct ActionEvent;
    }

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    class TableSession;

    /**
     * @brief The sound of the game (node `Sound`): the cues of the table on screen, whoever moved, a click for every button, and the player's
     *        level (`MahjongGame::GetSoundLevel()`) as the master level of the engine's audio.
     *
     * It only watches `GetSession()` / `GetMatch()` (the local table, a room's, the practice's or the tutorial's) and plays `CuesOf` what
     * changed since the last update **of the same hand**. Another hand, match, table or game, and the first one seen, is silent: what lies
     * on the table then is not news. Public data only. A steady frame compares a few numbers and allocates nothing; the clips are loaded at
     * attach, so no move waits for a decode.
     */
    class MahjongSoundComponent : public IComponent {
        BE_CLASS(MahjongSoundComponent)
    public:
        MahjongSoundComponent() = default;
        ~MahjongSoundComponent() override = default;

        void OnAttached() override;

    private:
        /// The hand the last update saw. The pointers are only compared, never read.
        struct SeenHand {
            const MahjongGame* game = nullptr;
            const TableSession* session = nullptr;
            uint64_t starts = 0;
            int handsPlayed = 0;
            size_t historySize = 0;

            bool operator==(const SeenHand&) const = default;
        };

        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        void OnAction(const InputEvents::ActionEvent& event);
        void ApplyLevel(const MahjongGame& game);
        void FollowTable(const MahjongGame& game);

        Optional<SoundLevel> _level;  // written to the audio manager last
        bool _clicked = false;        // a button since the last update: its click waits for the level that the button may have chosen
        SeenHand _hand;
        size_t _moves = 0;
        size_t _wall = 0;
        bool _over = false;
    };

}  // namespace BECore::Mahjong
