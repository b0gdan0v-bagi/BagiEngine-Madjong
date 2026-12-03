#include <BECore/Audio/AudioManager.h>
#include <Mahjong/Table/SoundCue.h>
#include <tests/MahjongTableTestSupport.h>

/**
 * `MahjongSoundComponent` on the shipped scene: what the table, the buttons and the `Sound` row of `Options` ask of the audio manager. There
 * is no backend and no `assets/` here, so nothing plays; the requests are recorded all the same.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// The manager is the process's: the levels of before come back.
        class ScopedAudioLevels {
        public:
            ScopedAudioLevels() : _before(CoreManager::GetAudio().GetSettings()) {}
            ~ScopedAudioLevels() {
                CoreManager::GetAudio().ApplySettings(_before);
            }
            ScopedAudioLevels(const ScopedAudioLevels&) = delete;
            ScopedAudioLevels& operator=(const ScopedAudioLevels&) = delete;

        private:
            AudioSettings _before;
        };

        constexpr int kTurnLimit = 400;

    }  // namespace

    class MahjongSoundTest : public MahjongTableTestBase {
    protected:
        /// The cues asked for since the last call, oldest first.
        Vector<SoundCue> TakeCues() {
            AudioManager& audio = CoreManager::GetAudio();
            Vector<AudioPlayRecord> recent;
            audio.GetRecentPlays(recent);
            Vector<SoundCue> cues;
            for (const AudioPlayRecord& record : recent) {
                if (record.index <= _taken) {
                    continue;
                }
                for (const SoundCue cue : EnumUtils<SoundCue>::Values()) {
                    if (ClipPath(cue) == record.clip) {
                        cues.push_back(cue);
                        EXPECT_EQ(record.bus, CueBus(cue));
                    }
                }
            }
            _taken = audio.GetRequestCount();
            return cues;
        }

        static bool Has(const Vector<SoundCue>& cues, SoundCue cue) {
            return eastl::find(cues.begin(), cues.end(), cue) != cues.end();
        }

        /// An update in which no time passes, so no computer plays.
        static void Update() {
            CoreManager::GetTime().Advance(0.0f);
            CoreManager::GetSceneManager().UpdateAll();
        }

        /// A table of computers behind no panel, seen once.
        void StartSeen() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->CloseSetup();
            Update();
            TakeCues();
        }

        static constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        ScopedAudioLevels _levels;
        uint64_t _taken = CoreManager::GetAudio().GetRequestCount();
    };

    TEST_F(MahjongSoundTest, EveryStepOfAHandSoundsAsTheMovesItMadeAndItsEndOnce) {
        ASSERT_NO_FATAL_FAILURE(StartSeen());
        TableSession& session = _game->GetSession();
        const HandModel& hand = _game->GetMatch().Hand();
        for (int step = 0; step < kTurnLimit && session.GetPhase() == SessionPhase::Playing; ++step) {
            const size_t moves = hand.Moves().size();
            const size_t wall = hand.GetWall().Remaining();
            ASSERT_TRUE(session.StepComputer().has_value());
            Update();

            TableChange change;
            change.moves = Span<const HandMove>(hand.Moves().data() + moves, hand.Moves().size() - moves);
            change.drew = hand.GetWall().Remaining() < wall;
            change.ended = session.GetPhase() != SessionPhase::Playing;
            change.won = hand.Result() && hand.Result()->winner != kNoSeat;
            const TableCues expected = CuesOf(change);
            const Vector<SoundCue> heard = TakeCues();
            ASSERT_EQ(heard.size(), (expected.main ? 1u : 0u) + (expected.draw ? 1u : 0u)) << "step " << step;
            if (expected.main) {
                EXPECT_TRUE(Has(heard, *expected.main)) << "step " << step;
            }
            EXPECT_EQ(Has(heard, SoundCue::Draw), expected.draw) << "step " << step;
        }
        ASSERT_NE(session.GetPhase(), SessionPhase::Playing);
        Update();
        EXPECT_TRUE(TakeCues().empty()) << "the end of the hand sounds once";
    }

    TEST_F(MahjongSoundTest, AFrameWithNoChangeAndANewHandOrMatchAreSilent) {
        ASSERT_NO_FATAL_FAILURE(StartSeen());
        Update();
        EXPECT_TRUE(TakeCues().empty());

        TableSession& session = _game->GetSession();
        session.RunComputers();
        Update();
        TakeCues();
        ASSERT_TRUE(session.NextHand().has_value());
        Update();
        EXPECT_TRUE(TakeCues().empty()) << "the deal of the next hand";

        ASSERT_TRUE(_game->StartMatch(kSeed + 1).has_value());
        Update();
        EXPECT_TRUE(TakeCues().empty()) << "another match";
    }

    TEST_F(MahjongSoundTest, EveryActionOfAButtonClicksOnce) {
        ASSERT_NO_FATAL_FAILURE(StartSeen());
        Draw();
        ASSERT_TRUE(ClickElement("HudMenu", "Options"));
        EXPECT_TRUE(TakeCues().empty()) << "it waits for the level of the update";
        Update();
        const Vector<SoundCue> heard = TakeCues();
        ASSERT_EQ(heard.size(), 1u);
        EXPECT_EQ(heard.front(), SoundCue::Click);
    }

    TEST_F(MahjongSoundTest, TheRowOfOptionsIsTheMasterLevelAtOnceAndOnlyWhileThePageIsOpen) {
        ASSERT_NO_FATAL_FAILURE(StartSeen());
        const AudioLevel& master = CoreManager::GetAudio().GetSettings()._master;
        EXPECT_FALSE(master._muted);
        _game->OpenOptions();
        EmitAction("MahjongSetSound", "quiet");
        Update();
        EXPECT_EQ(_game->GetSoundLevel(), SoundLevel::Quiet);
        EXPECT_FLOAT_EQ(master._volume, kQuietVolume);
        EmitAction("MahjongSetSound", "off");
        Update();
        EXPECT_TRUE(master._muted);
        EmitAction("MahjongSetSound", "warp");
        EXPECT_EQ(_game->GetSoundLevel(), SoundLevel::Off) << "text that is no level changes nothing";
        EmitAction("MahjongSetSound", "full");
        Update();
        EXPECT_FALSE(master._muted);
        EXPECT_FLOAT_EQ(master._volume, kFullVolume);
        _game->CloseOptions();
        EmitAction("MahjongSetSound", "off");
        EXPECT_EQ(_game->GetSoundLevel(), SoundLevel::Full) << "the page is closed: the event is out of date";
    }

}  // namespace BECore::Mahjong::Tests
