#include <BECore/File/File.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/LifecycleEvents.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/LogRecorder.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/GameFileEnvironments.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/OldLogSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/ShippedThemes.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 5;
        constexpr int kSeedsToSearch = 60;
        constexpr int kStepsPerSeed = 300;
        constexpr int kPersonActions = 2;
        constexpr int kMatchHands = 8;
        constexpr int kEventsKept = 20;
        constexpr const char* kFolderPrefix = "BagiMahjongSaveGameTest";
        constexpr const char* kMatchFile = "match.save";
        constexpr const char* kLiveMatchFile = "match-live.save";
        constexpr const char* kPrefsFile = "settings.save";
        constexpr const char* kLivePrefsFile = "settings-live.save";
        constexpr const char* kOnlineFile = "online.save";

        class MahjongSaveGameTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                folder = TestTempDirectory(kFolderPrefix);
                RemoveDirectory(folder);
                SetMatchSaveDirectory(folder);
            }

            void TearDown() override {
                SetMatchSaveDirectory(Path());
                SetMatchSaveStorage(std::nullopt);
                SetSaveChangedHandler({});
                RemoveDirectory(folder);
                CoreManager::GetUIStrings().Clear();
                CoreManager::GetUIThemes().Clear();
            }

            IntrusivePtr<MahjongGame> NewGame() const {
                return New<MahjongGame>();
            }

            /// The text of the state a client sees, without the version (two games reach the same table by different numbers of steps).
            static String State(MahjongGame& game) {
                return JsonWithout(StateOf(*game.AsControllable()).Text(), "/version");
            }

            /// The `phase` of the state.
            static String Phase(MahjongGame& game) {
                return Str(Required(StateOf(*game.AsControllable()).View(), "phase"));
            }

            /// The listed actions as an owned reply (a view of it is valid while the reply is).
            static ControlReply Actions(MahjongGame& game) {
                return ActionsOf(*game.AsControllable());
            }

            static String ListedText(MahjongGame& game) {
                return String(Actions(game).Text());
            }

            /// `reset` with options such as {"seed": 5, "seats": "PCCC", "hands": 8}.
            static void Reset(MahjongGame& game, StringView options) {
                const auto reset = ResetText(*game.AsControllable(), options);
                ASSERT_TRUE(reset.has_value()) << reset.error().message.c_str();
            }

            /// The person's first listed action, `count` times (fewer when nothing is listed any more).
            static void PlayFirstActions(MahjongGame& game, int count) {
                for (int played = 0; played < count; ++played) {
                    const ControlReply actions = Actions(game);
                    if (IsEmptyList(actions.View())) {
                        return;
                    }
                    ASSERT_TRUE(PerformActionText(*game.AsControllable(), ItemAt(actions.View(), 0).Raw()).has_value());
                }
            }

            /// A person at seat 0 against three computers in a fresh match, played until the person is asked in a claim window. False when
            /// no seed of the search gives one.
            static bool ResetToAClaimWindow(MahjongGame& game) {
                for (int seed = 1; seed <= kSeedsToSearch; ++seed) {
                    Reset(game, Format("{{\"seed\": {}, \"seats\": \"PCCC\", \"hands\": {}}}", seed, kMatchHands));
                    if (::testing::Test::HasFatalFailure()) {
                        return false;
                    }
                    for (int step = 0; step < kStepsPerSeed; ++step) {
                        const ControlReply stateReply = StateOf(*game.AsControllable());
                        const JsonView state = stateReply.View();
                        if (Str(Required(state, "phase")) != "playing") {
                            break;
                        }
                        const JsonView turn = Required(state, "turn");
                        if (Str(Required(turn, "phase")) == "claim" && BoolMember(turn, "yourTurn")) {
                            return true;
                        }
                        const ControlReply actions = Actions(game);
                        if (IsEmptyList(actions.View())) {
                            break;
                        }
                        JsonView chosen = ItemAt(actions.View(), 0);
                        for (const JsonView action : actions.View().Items()) {
                            if (Str(Required(action, "type")) == "pass") {
                                chosen = action;
                            }
                        }
                        if (!PerformActionText(*game.AsControllable(), chosen.Raw()).has_value()) {
                            break;
                        }
                    }
                }
                return false;
            }

            /// Four computers: the hands play themselves, `next_hand` settles and plays the next.
            static void NextHand(MahjongGame& game) {
                ASSERT_TRUE(PerformActionText(*game.AsControllable(), NextHandText()).has_value());
            }

            /// A game that starts on the folder as the executable does.
            IntrusivePtr<MahjongGame> StartedGame() const {
                IntrusivePtr<MahjongGame> game = NewGame();
                game->Start();
                return game;
            }

            /// The match slot written with `events`, by a store of its own.
            void WriteMatch(const Vector<MatchLogEvent>& events) const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                ASSERT_TRUE(store.Open(folder));
                ASSERT_TRUE(store.SaveMatch(events));
            }

            Vector<MatchLogEvent> ReadMatch() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                auto events = store.LoadMatch();
                EXPECT_TRUE(events.has_value());
                return events ? *events : Vector<MatchLogEvent>();
            }

            void WriteLiveMatch(const Vector<MatchLogEvent>& events) const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                ASSERT_TRUE(store.Open(folder));
                ASSERT_TRUE(store.SaveLiveMatch(events));
            }

            Vector<MatchLogEvent> ReadLiveMatch() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                auto events = store.LoadLiveMatch();
                EXPECT_TRUE(events.has_value());
                return events ? *events : Vector<MatchLogEvent>();
            }

            /// How many times @p save made the disk be waited for.
            template <typename Save>
            static uint64_t SyncsOf(const Save& save) {
                const uint64_t before = FileSyncCount();
                save();
                return FileSyncCount() - before;
            }

            static uint64_t SyncsOfFrame(MahjongGame& game) {
                return SyncsOf([&game] { game.FlushSave(); });
            }

            /// A move that a frame saved is synced by @p rest with no further move, and a second @p rest has nothing to sync.
            template <typename Rest>
            void ExpectRestSyncsTheLiveMoves(const Rest& rest) {
                IntrusivePtr<MahjongGame> game = StartedGame();
                // The choices stay the defaults, so only the match is waited for
                ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 16}"));
                game->FlushSave();
                ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
                ASSERT_EQ(Phase(*game), "playing");
                ASSERT_EQ(SyncsOfFrame(*game), 0u);
                const Vector<MatchLogEvent> latest = ReadLiveMatch();
                ASSERT_FALSE(ReadMatch() == latest);

                EXPECT_EQ(SyncsOf([&] { rest(*game); }), 1u);
                EXPECT_TRUE(ReadMatch() == latest) << "the synced slot holds the latest table";
                EXPECT_EQ(SyncsOf([&] { rest(*game); }), 0u) << "nothing new";
            }

            Path Slot(const char* name) const {
                return folder / name;
            }

            /// A save that is not used: a random match is dealt, the game is playable and the file stays as it is until a match replaces it.
            void ExpectNotOffered(const char* what) const {
                const String before = ReadFile(Slot(kMatchFile));
                IntrusivePtr<MahjongGame> game = StartedGame();
                EXPECT_FALSE(game->CanContinue()) << what;
                EXPECT_TRUE(game->IsSetupOpen()) << what;
                EXPECT_TRUE(game->NothingToLose()) << what;
                EXPECT_EQ(game->GetSession().GetPhase(), SessionPhase::Playing) << what;
                game->GetSession().RunComputers();
                EXPECT_NE(game->GetSession().GetPhase(), SessionPhase::MatchOver) << what;
                game->FlushSave();
                EXPECT_EQ(ReadFile(Slot(kMatchFile)), before) << what;  // the match behind the panel is not recorded
                ASSERT_TRUE(game->StartRandomMatch().has_value()) << what;
                game->FlushSave();
                EXPECT_NE(ReadFile(Slot(kMatchFile)), before) << what;  // a match begun by a person replaces it
                EXPECT_TRUE(StartedGame()->CanContinue()) << what;
            }

            /// The files in the save folder (none while the folder is not made).
            int FilesInFolder() const {
                int count = 0;
                [[maybe_unused]] const auto walked = WalkDirectory(folder, WalkMode::Folder, [&count](StringView, FileKind) {
                    ++count;
                    return true;
                });
                return count;
            }

            Path folder;
        };

    }  // namespace

    TEST(MahjongSaveEnvironmentTest, SavingIsOffForTestsThatDoNotSwitchItOn) {
        EXPECT_TRUE(MatchSaveDirectory().Empty());
    }

    TEST_F(MahjongSaveGameTest, TheSlotIsWrittenByFlushOnceForABurstOfPlay) {
        // The notifier fires once per successful write or delete of a slot, so it counts the writes of the game. A flush writes one match
        // slot when the recorder's counter moved and the live prefs when the choices differ from the newest copy; the online slot is not
        // dirty here.
        int notified = 0;
        SetSaveChangedHandler([&notified] { ++notified; });
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));  // a whole hand of computers is thousands of events
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
        EXPECT_EQ(notified, 0) << "the burst of play writes nothing by itself";

        // First flush: the match slot once (however many events there were) plus the live prefs once, because the seats "CCCC" differ
        // from the default "PCCC" the game starts with: 1 + 1.
        constexpr int kFirstFlushWrites = 2;
        game->FlushSave();
        ASSERT_TRUE(PathExists(Slot(kMatchFile)));
        EXPECT_EQ(notified, kFirstFlushWrites);

        RemoveFileIfPresent(Slot(kMatchFile));
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kMatchFile))) << "nothing changed, so nothing is written";
        EXPECT_EQ(notified, kFirstFlushWrites);

        // `next_hand` plays to the end of the next hand: the match slot again, once; the prefs are as saved: +1.
        ASSERT_NO_FATAL_FAILURE(NextHand(*game));
        game->FlushSave();
        EXPECT_TRUE(PathExists(Slot(kMatchFile)));
        EXPECT_EQ(notified, kFirstFlushWrites + 1);

        // `Stop` writes whatever changed and syncs the choices: the match slot, the prefs slot and the delete of the live prefs: +3.
        RemoveFileIfPresent(Slot(kMatchFile));
        ASSERT_NO_FATAL_FAILURE(NextHand(*game));
        game->Stop();  // the game ends: whatever changed is written
        EXPECT_TRUE(PathExists(Slot(kMatchFile)));
        EXPECT_TRUE(PathExists(Slot(kPrefsFile)));
        EXPECT_FALSE(PathExists(Slot(kLivePrefsFile)));
        EXPECT_EQ(notified, kFirstFlushWrites + 1 + 3);
    }

    TEST_F(MahjongSaveGameTest, AMatchInTheMiddleOfAHandIsTheTableBehindTheSeatChoice) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8, \"level\": 1}"));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_TRUE(second->CanContinue());
        EXPECT_TRUE(second->IsSetupOpen());
        EXPECT_FALSE(second->NothingToLose()) << "the panel offers the saved match";
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(ListedText(*second), ListedText(*game));
        EXPECT_EQ(second->GetLevels()[0], ComputerLevel::Easy);
        EXPECT_EQ(second->GetSettings().handsPerMatch, kShortMatchHands);

        const uint64_t version = second->GetSession().Version();
        EXPECT_TRUE(second->ContinueMatch());
        EXPECT_FALSE(second->IsSetupOpen());
        EXPECT_FALSE(second->CanContinue());
        EXPECT_FALSE(second->ContinueMatch());
        EXPECT_EQ(second->GetSession().Version(), version);  // continuing plays nothing by itself
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*second, 1));
    }

    TEST_F(MahjongSaveGameTest, ALevelPerSeatIsKeptByTheMatchContinueAndThePrefs) {
        const SeatLevels mixed{ComputerLevel{2}, ComputerLevel{6}, ComputerLevel::Easy, ComputerLevel{10}};
        IntrusivePtr<MahjongGame> game = NewGame();
        game->SetSeats(SeatSetup{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        game->SetLevels(mixed);
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        game->SetSettings(settings);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        // The panel's choices move on after the match began: the resumed match's own levels win
        game->SetLevels(UniformLevels(ComputerLevel::Normal));
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(second->GetSession().Levels(), mixed);
        EXPECT_EQ(second->GetLevels(), mixed) << "the game's levels become those of the resumed Start";
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_TRUE(second->ContinueMatch());
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*second, 1));
    }

    TEST_F(MahjongSaveGameTest, TheLevelsOfAMatchOfPeopleAreKeptByContinueToo) {
        const SeatLevels mixed{ComputerLevel{3}, ComputerLevel{4}, ComputerLevel{7}, ComputerLevel{9}};
        IntrusivePtr<MahjongGame> game = NewGame();
        game->SetSeats(SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Person, SeatKind::Person});
        game->SetLevels(mixed);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(second->GetLevels(), mixed) << "a person's seat turns computer again at the level it had";
    }

    TEST_F(MahjongSaveGameTest, ThePrefsKeepALevelPerSeatAndAnOldSlotGivesOneLevel) {
        const SeatLevels mixed{ComputerLevel{1}, ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{10}};
        IntrusivePtr<MahjongGame> game = NewGame();
        game->SetLevels(mixed);
        game->FlushSave();
        EXPECT_EQ(StartedGame()->GetLevels(), mixed) << "after a restart";

        // A slot of the old kind: `level` only
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        MahjongPrefsSave old;
        old.level = "3";
        ASSERT_TRUE(store.SavePrefs(old));
        EXPECT_EQ(StartedGame()->GetLevels(), UniformLevels(ComputerLevel{3}));
    }

    TEST_F(MahjongSaveGameTest, BrokenLevelsInThePrefsApplyNothing) {
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        for (const char* bad : {"5,5,5", "5,5,5,11", "a"}) {
            MahjongPrefsSave prefs = MakePrefs("ru", false, kDefaultSeatSetup, kShortMatchHands, ComputerLevel::Easy);
            prefs.levels = bad;
            ASSERT_TRUE(store.SavePrefs(prefs));
            IntrusivePtr<MahjongGame> game = StartedGame();
            EXPECT_EQ(game->GetLevels(), UniformLevels(kDefaultLevel)) << bad;
            EXPECT_TRUE(game->HintsOn()) << bad;
            EXPECT_EQ(game->GetSettings().handsPerMatch, kFullMatchHands) << bad;
            EXPECT_EQ(game->GetLanguage(), PoolString::Intern(kDefaultLanguage)) << bad;
        }
    }

    TEST_F(MahjongSaveGameTest, TheSeatsLevelAndHandsOfAResumedMatchAreWhatTheGameHasNext) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8, \"level\": 1}"));
        // The choices of the game moved on after the match began (a client set them): the prefs slot says so
        game->SetSeats(SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Person});
        game->SetLevel(ComputerLevel::Normal);
        MahjongSettings settings = game->GetSettings();
        settings.handsPerMatch = kFullMatchHands;
        game->SetSettings(settings);
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(second->GetSeats(), (SeatSetup{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer})) << "the panel shows the match behind it";
        EXPECT_EQ(second->GetLevels()[0], ComputerLevel::Easy);
        EXPECT_EQ(second->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_EQ(second->GetSession().Levels(), UniformLevels(ComputerLevel::Easy));
    }

    TEST_F(MahjongSaveGameTest, AClaimWindowIsResumedAsItWas) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_TRUE(ResetToAClaimWindow(*game));
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        const String state = State(*second);
        EXPECT_EQ(state, State(*game));
        EXPECT_EQ(Str(Required(Required(ParsedDoc(state), "turn"), "phase")), "claim");
        EXPECT_EQ(ListedText(*second), ListedText(*game));
        ASSERT_TRUE(PerformActionText(*second->AsControllable(), ActionText(HandAction::MakePass())).has_value());
    }

    TEST_F(MahjongSaveGameTest, TheScoreTableIsResumedBeforeNextHandAndTheLastHandDeletesTheSlot) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        ASSERT_EQ(Phase(*game), "hand_over");
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(second->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_NO_FATAL_FAILURE(NextHand(*second));

        for (int hand = 0; hand < kMatchHands && Phase(*game) != "match_over"; ++hand) {
            game->FlushSave();
            EXPECT_TRUE(PathExists(Slot(kMatchFile))) << hand;
            ASSERT_NO_FATAL_FAILURE(NextHand(*game));
        }
        ASSERT_EQ(Phase(*game), "match_over");
        ASSERT_NO_FATAL_FAILURE(WriteLiveMatch(ReadMatch()));
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
        EXPECT_FALSE(PathExists(Slot(kLiveMatchFile)));
        EXPECT_FALSE(StartedGame()->CanContinue());
    }

    TEST_F(MahjongSaveGameTest, WithTwoPeopleTheCoverIsUpOnTheResumedTable) {
        IntrusivePtr<MahjongGame> two = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*two, "{\"seed\": 5, \"seats\": \"PPCC\", \"hands\": 8}"));
        two->FlushSave();
        IntrusivePtr<MahjongGame> resumedTwo = StartedGame();
        ASSERT_TRUE(resumedTwo->CanContinue());
        EXPECT_TRUE(resumedTwo->GetSession().HandoffPending());
        resumedTwo->GetSession().Reveal();
        EXPECT_FALSE(resumedTwo->GetSession().HandoffPending());

        IntrusivePtr<MahjongGame> one = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*one, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        one->FlushSave();
        IntrusivePtr<MahjongGame> resumedOne = StartedGame();
        ASSERT_TRUE(resumedOne->CanContinue());
        EXPECT_FALSE(resumedOne->GetSession().HandoffPending());
    }

    TEST_F(MahjongSaveGameTest, TheStepsOfAComputerAtAPaceAreSavedLikeTheControlPath) {
        IntrusivePtr<MahjongGame> game = NewGame();
        game->SetSeats(SeatSetup{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        game->SetSettings(settings);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        TableSession& session = game->GetSession();
        for (int steps = 0; steps < 10 && session.GetPhase() == SessionPhase::Playing && !session.ActorIsPerson(); ++steps) {
            ASSERT_TRUE(session.StepComputer().has_value());
            game->FlushSave();  // a frame at the pace of the table
        }

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(second->GetMatch().Hand().Moves().size(), game->GetMatch().Hand().Moves().size());
    }

    TEST_F(MahjongSaveGameTest, StartDoesNotOverwriteTheSavedMatchButTheMatchOfAPersonDoes) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();
        const String saved = ReadFile(Slot(kMatchFile));

        IntrusivePtr<MahjongGame> second = StartedGame();  // deals a background match only if nothing is saved: here it resumes
        second->FlushSave();
        EXPECT_EQ(ReadFile(Slot(kMatchFile)), saved) << "a resumed match is already in the slot";
        IntrusivePtr<MahjongGame> third = StartedGame();
        EXPECT_TRUE(third->CanContinue());
        EXPECT_EQ(ReadFile(Slot(kMatchFile)), saved);

        // The panel's Start: a match of a person, written at the next flush
        ASSERT_TRUE(third->StartRandomMatch().has_value());
        EXPECT_FALSE(third->CanContinue());
        third->FlushSave();
        EXPECT_NE(ReadFile(Slot(kMatchFile)), saved);

        // Reset() records too
        RemoveFileIfPresent(Slot(kMatchFile));
        IntrusivePtr<MahjongGame> fourth = NewGame();
        fourth->Reset();
        fourth->FlushSave();
        EXPECT_TRUE(PathExists(Slot(kMatchFile)));
    }

    TEST_F(MahjongSaveGameTest, TheBackgroundMatchOfStartIsNotRecordedWhenNothingIsSaved) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_FALSE(game->CanContinue());
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        game->FlushSave();
        EXPECT_TRUE(PathExists(Slot(kMatchFile)));
    }

    TEST_F(MahjongSaveGameTest, APositionSetByTheControlIsSavedAndContinues) {
        IntrusivePtr<MahjongGame> game = NewGame();
        const String request = JsonWith(R"({"handsPlayed": 5, "scores": [250, 120, -40, 900], "seats": "PCCC"})", "/deal", FixedDealText(MakeSamplePosition(2, 5).deal));
        ASSERT_TRUE(SetStateText(*game->AsControllable(), request).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        game->FlushSave();
        ASSERT_TRUE(PathExists(Slot(kMatchFile)));

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(ListedText(*second), ListedText(*game));
        EXPECT_EQ(second->GetLocalMatch().HandsPlayed(), 5);
        EXPECT_EQ(second->GetLocalMatch().Scores()[3], 900);
    }

    TEST_F(MahjongSaveGameTest, ALogSetByTheControlIsSavedAndContinues) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        const String text = ReadFile(game->GetMatchLog().FilePath());
        const String quoted = WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); });
        const String request = JsonWith(Format("{{\"seats\": \"PPPP\", \"until\": {}}}", kEventsKept), "/log", quoted);
        ASSERT_TRUE(SetStateText(*game->AsControllable(), request).has_value());
        game->FlushSave();
        ASSERT_TRUE(PathExists(Slot(kMatchFile)));

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(ListedText(*second), ListedText(*game));
    }

    TEST_F(MahjongSaveGameTest, TheChoicesOfSetupAreTheDefaultsOfTheNextGame) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_TRUE(game->SetLanguage("ru"_intern));
        game->SetHintsOn(false);
        game->SetSeats(SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer});
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        settings.flowers = true;  // a rule that only the control reset sets: not a choice of Setup
        settings.limit = 300;
        game->SetSettings(settings);
        game->SetLevel(ComputerLevel::Easy);
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        game->FlushSave();
        CoreManager::GetUIStrings().SetLanguage("en"_intern);

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_EQ(second->GetLanguage(), "ru"_intern);
        EXPECT_FALSE(second->HintsOn());
        EXPECT_EQ(second->GetSeats(), game->GetSeats());
        EXPECT_EQ(second->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_FALSE(second->GetSettings().flowers);
        EXPECT_EQ(second->GetSettings().limit, MahjongSettings{}.limit);
        EXPECT_EQ(second->GetLevels()[0], ComputerLevel::Easy);
        EXPECT_EQ(second->GetAnimationSpeed(), AnimationSpeed::Slow);
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
    }

    TEST_F(MahjongSaveGameTest, TheChosenRulesSurviveARestartAndTheDealtMatchHasThem) {
        IntrusivePtr<MahjongGame> game = NewGame();
        EXPECT_EQ(game->GetChosenRules(), kClassicRulesName);
        ASSERT_TRUE(game->ChooseRules("hong-kong"));
        EXPECT_FALSE(game->ChooseRules("my-house"));
        EXPECT_EQ(game->GetChosenRules(), "hong-kong") << "a refused name changes nothing";
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_EQ(second->GetChosenRules(), "hong-kong");
        EXPECT_EQ(RulesNameOf(second->GetSettings()), "hong-kong");
        EXPECT_EQ(RulesNameOf(second->GetLocalMatch().GetSettings()), "hong-kong") << "the match dealt behind the panel";
        EXPECT_TRUE(second->GetLocalMatch().GetSettings().flowers);

        ASSERT_TRUE(second->ChooseRules(kClassicRulesName));
        second->FlushSave();
        IntrusivePtr<MahjongGame> third = StartedGame();
        EXPECT_EQ(third->GetChosenRules(), kClassicRulesName);
        EXPECT_TRUE(third->GetSettings().rulesName.Empty());
        EXPECT_FALSE(third->GetSettings().flowers) << "the tiles the earlier rules brought went with them";
    }

    TEST_F(MahjongSaveGameTest, SavedRulesNoPresetHasAreTheClassicAndTheOtherChoicesApply) {
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        MahjongPrefsSave prefs = MakePrefs("en", false, kDefaultSeatSetup, kShortMatchHands, ComputerLevel::Easy);
        prefs.rules = "my-house";
        ASSERT_TRUE(store.SavePrefs(prefs));

        BECore::Tests::LogRecorder recorder;
        IntrusivePtr<MahjongGame> game = StartedGame();
        LogEvent::Flush();
        EXPECT_EQ(recorder.Count(LogLevel::Warning, {"MahjongGame", "my-house"}), 1u);
        EXPECT_EQ(game->GetChosenRules(), kClassicRulesName);
        EXPECT_TRUE(game->GetSettings().rulesName.Empty());
        EXPECT_FALSE(game->HintsOn());
        EXPECT_EQ(game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_EQ(game->GetLevels()[0], ComputerLevel::Easy);
    }

    TEST_F(MahjongSaveGameTest, AResumedMatchKeepsItsOwnRulesWhileTheChoiceStays) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, R"({"seed": 5, "seats": "PCCC", "hands": 8, "rules": "no-calling"})"));
        ASSERT_TRUE(game->ChooseRules("hong-kong"));
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(RulesNameOf(second->GetLocalMatch().GetSettings()), "no-calling");
        EXPECT_EQ(second->GetChosenRules(), "hong-kong");
        EXPECT_EQ(RulesNameOf(second->GetSettings()), "hong-kong") << "the next match plays the choice, not the saved match's rules";
        ASSERT_TRUE(second->ContinueMatch());
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*second, 1));
        second->FlushSave();
        EXPECT_EQ(StartedGame()->GetChosenRules(), "hong-kong");
    }

    TEST_F(MahjongSaveGameTest, TheRulesOfAControlResetAreNoSavedChoice) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_TRUE(game->ChooseRules("no-calling"));
        ASSERT_NO_FATAL_FAILURE(Reset(*game, R"({"seed": 5, "rules": "hong-kong"})"));
        ASSERT_NO_FATAL_FAILURE(Reset(*game, R"({"seed": 6})"));
        EXPECT_EQ(RulesNameOf(game->GetLocalMatch().GetSettings()), "hong-kong") << "a reset without rules plays the game's current preset";
        EXPECT_EQ(game->GetChosenRules(), "no-calling");
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_EQ(second->GetChosenRules(), "no-calling");
        ASSERT_NO_FATAL_FAILURE(Reset(*second, R"({"seed": 7})"));
        EXPECT_EQ(RulesNameOf(second->GetLocalMatch().GetSettings()), "no-calling") << "after a restart it is the restored one";
    }

    TEST_F(MahjongSaveGameTest, TheThemeIsKeptAndAppliedAtEveryStart) {
        const PoolString navy = "navy"_intern;
        const PoolString classic = PoolString::Intern(kDefaultTheme);
        IntrusivePtr<MahjongGame> game = NewGame();
        EXPECT_EQ(game->GetTheme(), classic);
        ASSERT_TRUE(game->SetTheme(navy));
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), navy) << "applied at once";
        game->FlushSave();

        CoreManager::GetUIThemes().SetTheme(classic);
        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_EQ(second->GetTheme(), navy);
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), navy) << "Start applies the saved choice";

        // The choice outlives a reset and a new match, and the table of themes follows the game's
        CoreManager::GetUIThemes().SetTheme(classic);
        second->Reset();
        EXPECT_EQ(second->GetTheme(), navy);
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), navy);
        CoreManager::GetUIThemes().SetTheme(classic);
        ASSERT_TRUE(second->StartMatch(kSeed).has_value());
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), navy);
    }

    TEST_F(MahjongSaveGameTest, ContinueRestoresTheTheme) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_TRUE(game->SetTheme("navy"_intern));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();

        CoreManager::GetUIThemes().SetTheme(PoolString::Intern(kDefaultTheme));
        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(second->GetTheme(), "navy"_intern);
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), "navy"_intern);
    }

    TEST_F(MahjongSaveGameTest, ATableWithoutTheThemeIsLeftAloneAndAThemeTheTableLacksChangesNothing) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_TRUE(game->SetTheme("navy"_intern));
        EXPECT_FALSE(game->SetTheme("nope"_intern));
        EXPECT_FALSE(game->SetTheme(PoolString()));
        EXPECT_EQ(game->GetTheme(), "navy"_intern);
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), "navy"_intern);

        // A slot that names a theme the table lacks leaves the default and the other choices are still read
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        MahjongPrefsSave prefs = MakePrefs("ru", false, kDefaultSeatSetup, kShortMatchHands, ComputerLevel::Easy, kDefaultAnimationSpeed, false, "nope");
        ASSERT_TRUE(store.SavePrefs(prefs));
        CoreManager::GetUIThemes().SetTheme(PoolString::Intern(kDefaultTheme));
        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_EQ(second->GetTheme(), PoolString::Intern(kDefaultTheme));
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), PoolString::Intern(kDefaultTheme));
        EXPECT_EQ(second->GetLanguage(), "ru"_intern);
        EXPECT_FALSE(second->HintsOn());
        EXPECT_EQ(second->GetSettings().handsPerMatch, kShortMatchHands);

        // An empty table (no theme file) leaves the game on its default and breaks nothing
        CoreManager::GetUIThemes().Clear();
        IntrusivePtr<MahjongGame> bare = StartedGame();
        EXPECT_EQ(bare->GetTheme(), PoolString::Intern(kDefaultTheme));
        EXPECT_FALSE(bare->SetTheme("navy"_intern));
    }

    TEST_F(MahjongSaveGameTest, TheHintsModeIsKeptWhateverItIs) {
        IntrusivePtr<MahjongGame> game = NewGame();
        for (const HintsMode mode : {HintsMode::Coach, HintsMode::Off, HintsMode::Hints}) {  // each differs from the one saved before it
            SCOPED_TRACE(HintsModeText(mode).data());
            game->SetHintsMode(mode);
            game->FlushSave();
            IntrusivePtr<MahjongGame> second = StartedGame();
            EXPECT_EQ(second->GetHintsMode(), mode);
            EXPECT_EQ(second->GetCoach().Enabled(), mode == HintsMode::Coach) << "the ledger follows the mode";
        }
    }

    TEST_F(MahjongSaveGameTest, APrefsSlotThatCannotBeUsedLeavesTheDefaults) {
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));

        // A language the table does not have is ignored, the rest is applied
        MahjongPrefsSave unknown = MakePrefs("xx", false, kDefaultSeatSetup, kShortMatchHands, ComputerLevel::Easy);
        ASSERT_TRUE(store.SavePrefs(unknown));
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_EQ(game->GetLanguage(), PoolString::Intern(kDefaultLanguage));
        EXPECT_FALSE(game->HintsOn());
        EXPECT_EQ(game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_EQ(game->GetLevels()[0], ComputerLevel::Easy);

        // Hands that are not 16 or 8 are refused: the game keeps 16
        MahjongPrefsSave odd = unknown;
        odd.hands = 12;
        ASSERT_TRUE(store.SavePrefs(odd));
        IntrusivePtr<MahjongGame> kept = StartedGame();
        EXPECT_EQ(kept->GetSettings().handsPerMatch, kFullMatchHands);
        EXPECT_EQ(kept->GetSession().GetPhase(), SessionPhase::Playing);
    }

    TEST_F(MahjongSaveGameTest, ASaveThatIsBrokenOrOfAnotherGameOrVersionIsNotOffered) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        ASSERT_NO_FATAL_FAILURE(NextHand(*game));  // a settlement is in the log
        game->FlushSave();
        const Vector<MatchLogEvent> good = ReadMatch();
        ASSERT_GT(good.size(), 2u);

        {
            WriteFile(Slot(kMatchFile), "this is not a save");
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("garbage"));
        }
        {
            MahjongMatchSave state;
            state.log = MatchSaveText(good);
            SaveGameService service(CoreManager::GetFileSystem());
            ASSERT_TRUE(service.Initialize(folder));
            ASSERT_TRUE(service.Save(kMatchSlot, SaveSchema{"Chess", kMahjongSaveVersion, kMahjongSaveMinVersion}, state).has_value());
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("another game"));
            ASSERT_TRUE(service.Save(kMatchSlot, SaveSchema{kMahjongSaveGame, kMahjongSaveVersion + 1, kMahjongSaveMinVersion}, state).has_value());
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a newer version"));
        }
        {
            Vector<MatchLogEvent> wrongSeat = good;
            for (MatchLogEvent& event : wrongSeat) {
                if (event.kind == MatchLogKind::Action) {
                    event.seat = NextSeat(event.seat);
                    break;
                }
            }
            ASSERT_NO_FATAL_FAILURE(WriteMatch(wrongSeat));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("an action of the wrong seat"));
        }
        {
            Vector<MatchLogEvent> paid = good;
            for (MatchLogEvent& event : paid) {
                if (event.kind == MatchLogKind::Settlement) {
                    event.settlement.deltas[0] += 10;
                }
            }
            ASSERT_NO_FATAL_FAILURE(WriteMatch(paid));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a settlement that pays otherwise"));
        }
        {
            ASSERT_NO_FATAL_FAILURE(WriteMatch(Vector<MatchLogEvent>(good.begin() + 1, good.end())));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a first line that is not a start"));
        }
        constexpr int kIntMax = std::numeric_limits<int>::max();
        {
            Vector<MatchLogEvent> huge = good;
            huge[0].settings.startingScore = kIntMax;
            ASSERT_NO_FATAL_FAILURE(WriteMatch(huge));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a starting score beyond the bound"));
        }
        {
            Vector<MatchLogEvent> huge = good;
            huge[0].settings.limit = kIntMax;
            ASSERT_NO_FATAL_FAILURE(WriteMatch(huge));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a limit beyond the bound"));
        }
        {
            Vector<MatchLogEvent> huge = good;
            huge[0].state = MakeSamplePosition();
            huge[0].state->scores[0] = kIntMax;
            ASSERT_NO_FATAL_FAILURE(WriteMatch(huge));
            ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a score of the position beyond the bound"));
        }
    }

    TEST_F(MahjongSaveGameTest, AFinishedMatchInTheSlotIsNotOffered) {
        // The log of a whole match of four computers, as the recorder would keep it before its End
        Match match;
        TableSession session(match);
        MatchRecorder recorder;
        session.SetLogSink(&recorder);
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        ASSERT_TRUE(session.StartMatch(settings, kSeed, SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}).has_value());
        ASSERT_TRUE(PlayOutMatch(session));
        ASSERT_TRUE(recorder.Finished());
        ASSERT_NO_FATAL_FAILURE(WriteMatch(recorder.Events()));
        ASSERT_NO_FATAL_FAILURE(ExpectNotOffered("a finished match"));
    }

    TEST_F(MahjongSaveGameTest, WhenTheStorageIsPersistentTheMatchTheChoicesAndTheNameComeBackAfterARestart) {
        SetMatchSaveStorage(SaveStorageState::Persistent);
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_TRUE(game->SavesAreRemembered());
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->SetHintsOn(false);
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        game->SetOnlineName("Ann");
        game->FlushSave();
        EXPECT_TRUE(PathExists(Slot(kMatchFile)));
        EXPECT_TRUE(PathExists(Slot(kLivePrefsFile)));
        EXPECT_TRUE(PathExists(Slot(kOnlineFile)));

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_TRUE(second->CanContinue());
        EXPECT_TRUE(second->SavesAreRemembered());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_FALSE(second->HintsOn());
        EXPECT_EQ(second->GetAnimationSpeed(), AnimationSpeed::Slow);
        EXPECT_EQ(second->StoredOnline().name, "Ann");
    }

    TEST_F(MahjongSaveGameTest, WhenTheStorageIsNotRememberedNothingIsWrittenReadOrOfferedAndTheGamePlaysOn) {
        // A save of an earlier visit is in the folder: this visit must neither read nor touch it
        SetMatchSaveStorage(SaveStorageState::Persistent);
        {
            IntrusivePtr<MahjongGame> earlier = StartedGame();
            ASSERT_NO_FATAL_FAILURE(Reset(*earlier, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
            earlier->SetHintsOn(false);
            earlier->SetOnlineName("Ann");
            earlier->Stop();
        }
        const String match = ReadFile(Slot(kMatchFile));
        const String prefs = ReadFile(Slot(kPrefsFile));
        const String online = ReadFile(Slot(kOnlineFile));
        ASSERT_FALSE(match.empty());

        SetMatchSaveStorage(SaveStorageState::NotRemembered);
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_FALSE(game->CanContinue());
        EXPECT_FALSE(game->SavesAreRemembered());
        EXPECT_TRUE(game->HintsOn()) << "the defaults, not the saved choices";
        EXPECT_TRUE(game->StoredOnline().name.empty());
        EXPECT_TRUE(game->IsSetupOpen());

        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        game->SetHintsOn(false);
        game->SetOnlineName("Bob");
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(NextHand(*game));
        EXPECT_NE(game->GetSession().GetPhase(), SessionPhase::MatchOver);
        game->Stop();
        EXPECT_EQ(ReadFile(Slot(kMatchFile)), match);
        EXPECT_EQ(ReadFile(Slot(kPrefsFile)), prefs);
        EXPECT_EQ(ReadFile(Slot(kOnlineFile)), online);
        EXPECT_FALSE(game->SavesAreRemembered());
    }

    TEST_F(MahjongSaveGameTest, WhenTheStorageIsNotRememberedNoFolderIsMadeAndNoFileWritten) {
        SetMatchSaveStorage(SaveStorageState::NotRemembered);
        IntrusivePtr<MahjongGame> game = StartedGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->SetHintsOn(false);
        game->SetOnlineName("Ann");
        game->FlushSave();
        game->Stop();
        EXPECT_EQ(FilesInFolder(), 0);
        EXPECT_FALSE(StartedGame()->CanContinue());
    }

    TEST_F(MahjongSaveGameTest, SavesAreRememberedWhenSavingIsOnAndTheStorageKeepsThem) {
        EXPECT_TRUE(StartedGame()->SavesAreRemembered()) << "a desktop folder";
        SetMatchSaveDirectory(Path());
        EXPECT_FALSE(StartedGame()->SavesAreRemembered()) << "saving is off";
        SetMatchSaveStorage(SaveStorageState::Persistent);
        EXPECT_FALSE(StartedGame()->SavesAreRemembered()) << "saving is off, whatever the storage is";
        SetMatchSaveDirectory(folder);
        EXPECT_TRUE(StartedGame()->SavesAreRemembered());
        SetMatchSaveStorage(SaveStorageState::NotRemembered);
        EXPECT_FALSE(StartedGame()->SavesAreRemembered());
    }

    TEST_F(MahjongSaveGameTest, EveryWriteAndDeleteOfTheGameReachesTheStorageNotifier) {
        int notified = 0;
        SetSaveChangedHandler([&notified] { ++notified; });
        IntrusivePtr<MahjongGame> game = StartedGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        game->FlushSave();
        ASSERT_TRUE(PathExists(Slot(kMatchFile)));
        EXPECT_GT(notified, 0) << "a slot was written";

        const int afterWrite = notified;
        game->FlushSave();
        EXPECT_EQ(notified, afterWrite) << "nothing new, nothing written";

        for (int hands = 0; game->GetSession().GetPhase() != SessionPhase::MatchOver && hands < kHandLimitPerMatch; ++hands) {
            ASSERT_NO_FATAL_FAILURE(NextHand(*game));
        }
        ASSERT_EQ(game->GetSession().GetPhase(), SessionPhase::MatchOver);
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kMatchFile))) << "the finished match's slot is deleted";
        EXPECT_GT(notified, afterWrite) << "and the delete is told too";
    }

    TEST_F(MahjongSaveGameTest, EnteringTheBackgroundSavesWhatChangedSinceTheLastFrame) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();  // the last frame
        const String lastFrame = ReadFile(Slot(kMatchFile));
        ASSERT_FALSE(lastFrame.empty());

        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        LifecycleEvents::EnterBackgroundEvent::Emit();
        EXPECT_NE(ReadFile(Slot(kMatchFile)), lastFrame);

        IntrusivePtr<MahjongGame> second = StartedGame();
        EXPECT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
        EXPECT_EQ(second->GetAnimationSpeed(), AnimationSpeed::Slow);
    }

    TEST_F(MahjongSaveGameTest, AMoveDoesNotWaitForTheDiskButTheStartOfAMatchAndTheEndOfAHandDo) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        EXPECT_EQ(SyncsOfFrame(*game), 1u) << "the first save of a new match";
        const String atStart = ReadFile(Slot(kMatchFile));
        EXPECT_FALSE(PathExists(Slot(kLiveMatchFile)));

        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        ASSERT_EQ(Phase(*game), "playing");
        EXPECT_EQ(SyncsOfFrame(*game), 0u);
        const String firstMove = ReadFile(Slot(kLiveMatchFile));
        ASSERT_FALSE(firstMove.empty());
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        ASSERT_EQ(Phase(*game), "playing");
        EXPECT_EQ(SyncsOfFrame(*game), 0u);
        EXPECT_NE(ReadFile(Slot(kLiveMatchFile)), firstMove);
        EXPECT_EQ(ReadFile(Slot(kMatchFile)), atStart);

        for (int step = 0; step < kStepsPerSeed && Phase(*game) == "playing"; ++step) {
            ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        }
        ASSERT_EQ(Phase(*game), "hand_over");
        EXPECT_EQ(SyncsOfFrame(*game), 1u) << "the end of a hand";
        EXPECT_NE(ReadFile(Slot(kMatchFile)), atStart);
    }

    TEST_F(MahjongSaveGameTest, EnteringTheBackgroundSyncsTheMovesThatOnlyTheLiveSlotHolds) {
        ExpectRestSyncsTheLiveMoves([](MahjongGame&) { LifecycleEvents::EnterBackgroundEvent::Emit(); });
    }

    TEST_F(MahjongSaveGameTest, StopSyncsTheMovesThatOnlyTheLiveSlotHolds) {
        ExpectRestSyncsTheLiveMoves([](MahjongGame& game) { game.Stop(); });
    }

    TEST_F(MahjongSaveGameTest, TheLiveCopyBringsBackTheLatestMoveOnlyWhenItCanBeTrusted) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        game->FlushSave();
        const String atCheckpoint = State(*game);
        const Vector<MatchLogEvent> checkpoint = ReadMatch();
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        game->FlushSave();
        const String latestState = State(*game);
        const Vector<MatchLogEvent> latest = ReadLiveMatch();
        ASSERT_GT(latest.size(), checkpoint.size());
        ASSERT_NE(latestState, atCheckpoint);

        const auto expectOffered = [this](const String& state, const char* what) {
            IntrusivePtr<MahjongGame> second = StartedGame();
            ASSERT_TRUE(second->CanContinue()) << what;
            EXPECT_EQ(State(*second), state) << what;
        };
        ASSERT_NO_FATAL_FAILURE(expectOffered(latestState, "a game that was never stopped"));

        WriteFile(Slot(kLiveMatchFile), "this is not a save");
        ASSERT_NO_FATAL_FAILURE(expectOffered(atCheckpoint, "a damaged live copy"));

        Vector<MatchLogEvent> wrongSeat = latest;
        wrongSeat[checkpoint.size()].seat = NextSeat(wrongSeat[checkpoint.size()].seat);
        ASSERT_NO_FATAL_FAILURE(WriteLiveMatch(wrongSeat));
        ASSERT_NO_FATAL_FAILURE(expectOffered(atCheckpoint, "a live copy that goes on and does not replay"));

        Match match;
        TableSession session(match);
        MatchRecorder otherMatch;
        session.SetLogSink(&otherMatch);
        ASSERT_TRUE(session.StartMatch(MahjongSettings{}, kSeed + 1, kAllComputers).has_value());
        session.RunComputers();
        ASSERT_GT(otherMatch.Events().size(), latest.size());
        ASSERT_NO_FATAL_FAILURE(WriteLiveMatch(otherMatch.Events()));
        ASSERT_NO_FATAL_FAILURE(expectOffered(atCheckpoint, "a live copy of another match"));

        ASSERT_NO_FATAL_FAILURE(WriteMatch(latest));
        ASSERT_NO_FATAL_FAILURE(WriteLiveMatch(checkpoint));
        ASSERT_NO_FATAL_FAILURE(expectOffered(latestState, "an older live copy"));

        WriteFile(Slot(kMatchFile), "this is not a save");
        ASSERT_NO_FATAL_FAILURE(WriteLiveMatch(latest));
        EXPECT_FALSE(StartedGame()->CanContinue()) << "no live copy stands in for a damaged match";
        RemoveFileIfPresent(Slot(kMatchFile));
        EXPECT_FALSE(StartedGame()->CanContinue()) << "nor for a missing one";
    }

    TEST_F(MahjongSaveGameTest, ANewMatchOfTheSameSeedDoesNotTakeTheLiveMovesOfTheOldOne) {
        IntrusivePtr<MahjongGame> game = NewGame();
        constexpr StringView kOptions = "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}";
        ASSERT_NO_FATAL_FAILURE(Reset(*game, kOptions));
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();
        ASSERT_TRUE(PathExists(Slot(kLiveMatchFile)));

        ASSERT_NO_FATAL_FAILURE(Reset(*game, kOptions));  // the same start event as the old match's
        game->FlushSave();
        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        EXPECT_EQ(State(*second), State(*game));
    }

    TEST_F(MahjongSaveGameTest, WhileANewMatchCannotBeSyncedNoLiveCopyOfItIsWritten) {
        MakeDirectory(Slot(kMatchFile));  // a folder where the file belongs: the write fails
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kLiveMatchFile)));

        RemoveDirectory(Slot(kMatchFile));
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, 1));
        EXPECT_EQ(SyncsOfFrame(*game), 1u) << "the next change tries again";
        EXPECT_TRUE(StartedGame()->CanContinue());
        EXPECT_FALSE(PathExists(Slot(kLiveMatchFile)));
    }

    TEST_F(MahjongSaveGameTest, AMatchContinuedFromTheLiveCopyIsSyncedWhenTheGameStops) {
        IntrusivePtr<MahjongGame> game = NewGame();
        ASSERT_NO_FATAL_FAILURE(Reset(*game, "{\"seed\": 5, \"seats\": \"PCCC\", \"hands\": 8}"));
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(PlayFirstActions(*game, kPersonActions));
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->CanContinue());
        second->Stop();
        RemoveFileIfPresent(Slot(kLiveMatchFile));
        IntrusivePtr<MahjongGame> third = StartedGame();
        ASSERT_TRUE(third->CanContinue());
        EXPECT_EQ(State(*third), State(*game));
    }

    TEST_F(MahjongSaveGameTest, AMatchSavedWithPassesOfASettledWindowIsSyncedAnewAtItsFirstChange) {
        // A match of computers in the middle of a hand, as an older game saved it
        Vector<MatchLogEvent> old;
        int added = 0;
        for (int seed = 1; seed <= kSeedsToSearch && added == 0; ++seed) {
            Match match;
            TableSession session(match);
            MatchRecorder recorder;
            session.SetLogSink(&recorder);
            ASSERT_TRUE(session.StartMatch(MahjongSettings{}, seed, kAllComputers).has_value());
            while (added == 0 && session.GetPhase() == SessionPhase::Playing) {
                ASSERT_TRUE(session.StepComputer().has_value());
                old.clear();
                added = session.GetPhase() == SessionPhase::Playing ? WithSettledWindowPasses(recorder.Events(), old) : 0;
            }
        }
        ASSERT_GT(added, 0);
        ASSERT_NO_FATAL_FAILURE(WriteMatch(old));

        IntrusivePtr<MahjongGame> second = StartedGame();
        ASSERT_TRUE(second->ContinueMatch());
        ASSERT_TRUE(second->GetSession().StepComputer().has_value());
        ASSERT_EQ(Phase(*second), "playing");
        EXPECT_EQ(SyncsOfFrame(*second), 1u) << "no live copy could go on from the old log";
        ASSERT_TRUE(second->GetSession().StepComputer().has_value());
        ASSERT_EQ(Phase(*second), "playing");
        EXPECT_EQ(SyncsOfFrame(*second), 0u);

        IntrusivePtr<MahjongGame> third = StartedGame();
        ASSERT_TRUE(third->CanContinue());
        EXPECT_EQ(State(*third), State(*second)) << "the latest move of a game that was never stopped";
    }

    TEST_F(MahjongSaveGameTest, AChangedChoiceIsSavedWithoutWaitingForTheDiskAndStopSyncsIt) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        EXPECT_EQ(SyncsOfFrame(*game), 0u);
        EXPECT_TRUE(PathExists(Slot(kLivePrefsFile)));
        EXPECT_FALSE(PathExists(Slot(kPrefsFile)));
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Slow) << "a game that was never stopped";

        EXPECT_EQ(SyncsOf([&game] { game->Stop(); }), 1u);
        EXPECT_TRUE(PathExists(Slot(kPrefsFile)));
        EXPECT_FALSE(PathExists(Slot(kLivePrefsFile)));
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Slow);
    }

    TEST_F(MahjongSaveGameTest, AChoiceChangedBackWithNoFrameBeforeStopIsTheOneOfTheNextStart) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        game->FlushSave();
        game->SetAnimationSpeed(kDefaultAnimationSpeed);  // what the synced slot, which is not there, stands for
        game->Stop();
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), kDefaultAnimationSpeed);
    }

    TEST_F(MahjongSaveGameTest, ALiveCopyOfTheChoicesThatCannotBeUsedLeavesTheSyncedOnes) {
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        const auto prefsAt = [](AnimationSpeed speed) { return MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, speed); };
        ASSERT_TRUE(store.SavePrefs(prefsAt(AnimationSpeed::Slow)));
        ASSERT_TRUE(store.SaveLivePrefs(prefsAt(AnimationSpeed::Fast)));
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Fast) << "the live copy is the newer";

        MahjongPrefsSave refused = prefsAt(AnimationSpeed::Fast);
        refused.seats = "PC";
        ASSERT_TRUE(store.SaveLivePrefs(refused));
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Slow);

        WriteFile(Slot(kLivePrefsFile), "this is not a save");
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Slow);
    }

    TEST_F(MahjongSaveGameTest, TheLiveCopyHoldsTheCurrentChoicesWhenTheSyncedWriteAtRestDoesNotComplete) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->SetAnimationSpeed(AnimationSpeed::Fast);
        game->FlushSave();
        game->SetAnimationSpeed(AnimationSpeed::Slow);  // no frame before the stop
        MakeDirectory(Slot(kPrefsFile));                // the synced write fails, as a kill between the two writes would leave it
        game->Stop();
        RemoveDirectory(Slot(kPrefsFile));
        EXPECT_EQ(StartedGame()->GetAnimationSpeed(), AnimationSpeed::Slow) << "the older live copy must not win";
    }

    TEST_F(MahjongSaveGameTest, AnUnusableLiveCopyOfTheChoicesIsDeletedByTheSaveAtRest) {
        WriteFile(Slot(kLivePrefsFile), "this is not a save");
        {
            BECore::Tests::LogRecorder recorder;
            IntrusivePtr<MahjongGame> game = StartedGame();
            LogEvent::Flush();
            EXPECT_GT(recorder.Count(LogLevel::Warning, {"MahjongGame", "are not used"}), 0u) << "the start says why the copy is not used";
            EXPECT_EQ(FilesInFolder(), 1) << "the start writes nothing";
            game->Stop();
        }
        EXPECT_FALSE(PathExists(Slot(kLivePrefsFile)));

        BECore::Tests::LogRecorder next;
        StartedGame();
        LogEvent::Flush();
        EXPECT_EQ(next.Count(LogLevel::Warning, {"MahjongGame"}), 0u) << "the next start has nothing to warn about";
    }

    TEST_F(MahjongSaveGameTest, ALiveCopyThatTheReaderRefusesIsDeletedByTheSaveAtRest) {
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(folder));
        MahjongPrefsSave refused = MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, AnimationSpeed::Fast);
        refused.seats = "PC";
        ASSERT_TRUE(store.SaveLivePrefs(refused));
        StartedGame()->Stop();
        EXPECT_FALSE(PathExists(Slot(kLivePrefsFile)));
    }

    TEST_F(MahjongSaveGameTest, EnteringTheBackgroundWritesNothingBeforeStartOrAfterStop) {
        IntrusivePtr<MahjongGame> game = NewGame();
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        LifecycleEvents::EnterBackgroundEvent::Emit();
        EXPECT_EQ(FilesInFolder(), 0) << "a game that has not read its slots must not overwrite them";

        game->Start();
        game->SetAnimationSpeed(AnimationSpeed::Slow);
        game->Stop();
        const String atStop = ReadFile(Slot(kPrefsFile));
        ASSERT_FALSE(atStop.empty());
        game->SetAnimationSpeed(AnimationSpeed::Fast);
        LifecycleEvents::EnterBackgroundEvent::Emit();
        EXPECT_EQ(ReadFile(Slot(kPrefsFile)), atStop);
    }

}  // namespace BECore::Mahjong::Tests
