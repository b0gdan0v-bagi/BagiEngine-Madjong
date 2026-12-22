#include "MahjongSoundComponent.h"

#include <BECore/Audio/AudioClip.h>
#include <BECore/Audio/AudioManager.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Resource/ResourceManager.h>
#include <Events/InputEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongSoundComponent.gen.hpp>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/SoundCue.h>
#include <Mahjong/Table/TableBoardView.h>

namespace BECore::Mahjong {

    namespace {

        void PlayCue(SoundCue cue, bool ofOthers = false) {
            CoreManager::GetAudio().Play(ClipPath(cue), CueBus(cue), CueVolume(cue) * (ofOthers ? kOthersVolume : 1.0f));
        }

    }  // namespace

    void MahjongSoundComponent::OnAttached() {
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongSoundComponent::OnUpdate>(this);
        SubscribeInScene<InputEvents::ActionEvent, &MahjongSoundComponent::OnAction>(this);
        // Cached by path: the first `Play()` of a cue finds its clip loaded
        for (const SoundCue cue : EnumUtils<SoundCue>::Values()) {
            CoreManager::GetResourceManager().Load<AudioClip>(ClipPath(cue).ToStringView());
        }
    }

    void MahjongSoundComponent::OnAction(const InputEvents::ActionEvent& event) {
        // The board's tap on the hand is no button: what it does is heard by its move
        if (event.action.ToStringView() != kTapHandAction) {
            _clicked = true;
        }
    }

    void MahjongSoundComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& /*event*/) {
        BE_PROFILE_SCOPE("MahjongSound::OnUpdate");
        const MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            _hand = SeenHand{};
            _clicked = false;
            return;
        }
        ApplyLevel(*game);
        if (std::exchange(_clicked, false)) {
            PlayCue(SoundCue::Click);
        }
        FollowTable(*game);
    }

    void MahjongSoundComponent::ApplyLevel(const MahjongGame& game) {
        const SoundLevel level = game.GetSoundLevel();
        if (_level == level) {
            return;  // a level set by `audio_set` stays until the player's choice moves
        }
        _level = level;
        AudioManager& audio = CoreManager::GetAudio();
        audio.SetMasterVolume(VolumeOf(level));
        audio.SetMasterMuted(level == SoundLevel::Off);
    }

    void MahjongSoundComponent::FollowTable(const MahjongGame& game) {
        const Match& match = game.GetMatch();
        const TableSession& session = game.GetSession();
        const HandModel& hand = match.Hand();
        const Vector<HandMove>& moves = hand.Moves();
        const size_t wall = hand.GetWall().Remaining();
        const bool over = session.GetPhase() != SessionPhase::Playing;
        const SeenHand now{&game, &session, session.StartCount(), match.HandsPlayed(), match.History().size()};

        if (now == _hand && moves.size() >= _moves) {
            TableChange change;
            change.moves = Span<const HandMove>(moves.data() + _moves, moves.size() - _moves);
            change.drew = wall < _wall;
            change.ended = over && !_over;
            change.won = hand.Result() && hand.Result()->winner != kNoSeat;
            change.viewer = session.Viewer();
            change.current = hand.CurrentSeat();
            const TableCues cues = CuesOf(change);
            if (cues.main) {
                PlayCue(*cues.main, cues.mainOfOthers);
            }
            if (cues.draw) {
                PlayCue(SoundCue::Draw, cues.drawOfOthers);
            }
        }
        _hand = now;
        _moves = moves.size();
        _wall = wall;
        _over = over;
    }

}  // namespace BECore::Mahjong
