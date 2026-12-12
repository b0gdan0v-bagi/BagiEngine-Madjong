#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/GameFileEnvironments.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameOnlineTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/ShippedThemes.h>
#include <tests/TutorialTestSupport.h>

/**
 * The tutorial of a `MahjongGame`: the table it opens and what ends it, that this machine's own game, its saves, its match log and the
 * control API see nothing of it, its progress in the save and when it is offered. No scene.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kMatchSeed = 5;
        constexpr const char* kTutorialSlotFile = "tutorial.save";

        /// The hand of the open tutorial played as the table component plays it, the person's offered action at a time.
        void PlayTheTutorialHand(MahjongGame& game) {
            while (PlayTutorialAction(game.GetTutorialTable())) {
            }
        }

        class MahjongTutorialGameTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                _savesBefore = MatchSaveDirectory();
                _logsBefore = MatchLogDirectory();
                SetMatchSaveDirectory(Path(saves.PathOf("")));
                SetMatchLogDirectory(Path(logs.PathOf("")));
                game = New<MahjongGame>();
            }

            void TearDown() override {
                game.Reset();
                SetMatchSaveStorage(std::nullopt);
                SetMatchSaveDirectory(_savesBefore);
                SetMatchLogDirectory(_logsBefore);
                CoreManager::GetUIThemes().Clear();
            }

            /// A saved match of a person against three computers, the person to act.
            void StartLocalMatch() {
                game->Start();
                ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
                game->GetLocalSession().RunComputers();
                ASSERT_TRUE(game->GetLocalSession().ActorIsPerson());
                game->FlushSave();
            }

            /// The game is closed and another one started on the same folders.
            void Restart() {
                game->Stop();
                game = New<MahjongGame>();
                game->Start();
            }

            bool Open() {
                return game->OpenTutorial(script);
            }

            IControllableGame& Control() {
                return *game->AsControllable();
            }

            /// The table shows the local game and no tutorial is open.
            void ExpectTheLocalTable(const char* after) {
                EXPECT_FALSE(game->IsTutorialOpen()) << after;
                EXPECT_EQ(&game->GetMatch(), &game->GetLocalMatch()) << after;
                EXPECT_EQ(&game->GetSession(), &game->GetLocalSession()) << after;
            }

            String SlotBytes(const char* name) const {
                return ReadFile(Path(saves.PathOf(name)));
            }

            const TutorialScript script = ShippedTutorialScript();
            TestTempFolder saves{"bagi-mahjong-tutorial-game-saves"};
            TestTempFolder logs{"bagi-mahjong-tutorial-game-logs"};
            IntrusivePtr<MahjongGame> game;

        private:
            Path _savesBefore;
            Path _logsBefore;
        };

        class MahjongTutorialGameRoomTest : public MahjongGameOnlineFixture {};

    }  // namespace

    TEST_F(MahjongTutorialGameTest, AnOpenTutorialShowsItsHandOnATableOfItsOwnAndClosesTheScreens) {
        game->Start();
        game->OpenOptions();
        game->OpenRules();
        game->OpenOnline();

        ASSERT_TRUE(Open());

        ASSERT_TRUE(game->IsTutorialOpen());
        EXPECT_FALSE(game->IsTablePaused());
        EXPECT_FALSE(game->IsOptionsOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        EXPECT_FALSE(game->IsOnlineOpen());
        EXPECT_EQ(&game->GetMatch(), &game->GetTutorialTable().GetMatch());
        EXPECT_EQ(&game->GetSession(), &game->GetTutorialTable().GetSession());
        EXPECT_NE(&game->GetSession(), &game->GetLocalSession());
        EXPECT_EQ(game->GetSession().Viewer(), kTutorialPerson);
        EXPECT_EQ(game->ViewerTableView(kTutorialPerson).own.concealed, MakeTableView(game->GetTutorialTable().GetMatch().Hand(), kTutorialPerson).own.concealed);

        // Opened again: the hand starts afresh on a table no count of the earlier one repeats
        const uint64_t starts = game->GetSession().StartCount();
        ASSERT_TRUE(PlayTutorialAction(game->GetTutorialTable()));
        ASSERT_TRUE(Open());
        EXPECT_EQ(game->GetTutorialTable().MovesDone(), 0U);
        EXPECT_GT(game->GetSession().StartCount(), starts);
    }

    TEST_F(MahjongTutorialGameTest, TheLocalGameItsSavesItsLogAndTheControlApiSeeNothingOfIt) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        game->SetHintsMode(HintsMode::Coach);
        game->FlushSave();
        const String match = SlotBytes("match.save");
        const Path log = game->GetMatchLog().FilePath();
        const String logged = ReadFile(log);
        const uint64_t version = game->GetLocalSession().Version();
        const String state = String(StateOf(Control()).Text());
        const String listed = String(ActionsOf(Control()).Text());
        ASSERT_FALSE(logged.empty());
        const auto expectUntouched = [&](const char* when) {
            game->FlushSave();
            EXPECT_EQ(SlotBytes("match.save"), match) << when;
            EXPECT_FALSE(PathExists(Path(saves.PathOf("match-live.save")))) << when;
            EXPECT_EQ(game->GetMatchLog().FilePath(), log) << when;
            EXPECT_EQ(ReadFile(log), logged) << when;
            EXPECT_EQ(game->GetLocalSession().Version(), version) << when;
            EXPECT_EQ(Control().GetStateVersion(), version) << when;
            EXPECT_EQ(String(StateOf(Control()).Text()), state) << when;
            EXPECT_EQ(String(ActionsOf(Control()).Text()), listed) << when;
            EXPECT_FALSE(game->GetCoach().Note().has_value()) << when;
        };

        ASSERT_TRUE(Open());
        EXPECT_FALSE(game->HintsActive());
        EXPECT_FALSE(game->CoachActive());
        EXPECT_EQ(game->GetHintsMode(), HintsMode::Coach) << "the choice stays";
        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kMatchSeed));
        PlayTheTutorialHand(*game);
        ASSERT_EQ(game->GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_TRUE(game->IsTutorialOpen()) << "reading the control API ends nothing";
        expectUntouched("during");

        game->CloseSetup();
        ExpectTheLocalTable("CloseSetup");
        EXPECT_TRUE(game->CoachActive());
        EXPECT_TRUE(game->CanPractice());
        expectUntouched("after");
    }

    TEST_F(MahjongTutorialGameTest, TheLocalHandOverIsNotReviewedFromTheTutorial) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        TableSession& session = game->GetLocalSession();
        while (session.GetPhase() == SessionPhase::Playing) {
            ASSERT_TRUE(session.PerformPerson(game->GetLocalMatch().Hand().LegalActions(session.Actor()).front()).has_value());
            session.RunComputers();
        }
        ASSERT_TRUE(game->ReviewOffered());
        game->OpenReview();
        ASSERT_TRUE(game->IsReviewOpen());

        ASSERT_TRUE(Open());

        EXPECT_FALSE(game->IsReviewOpen());
        PlayTheTutorialHand(*game);
        EXPECT_FALSE(game->CanReview());
        EXPECT_FALSE(game->ReviewOffered());
        game->OpenReview();
        EXPECT_FALSE(game->IsReviewOpen());

        game->EndTutorial();
        EXPECT_TRUE(game->CanReview());
    }

    TEST_F(MahjongTutorialGameTest, EndingItOpensHomeWithTheOfferOfContinueAsItWas) {
        // No saved match: the table `Start()` dealt is still nothing to lose, and nothing is offered
        game->Start();
        ASSERT_TRUE(Open());
        EXPECT_TRUE(game->NothingToLose());
        game->EndTutorial();
        ExpectTheLocalTable("EndTutorial");
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_TRUE(game->IsHomeOpen());
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "a guided hand that ran is not offered again over the Home it ends on";
        EXPECT_FALSE(game->CanContinue());
        EXPECT_TRUE(game->NothingToLose());

        // A saved one
        ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
        game->GetLocalSession().RunComputers();
        Restart();
        ASSERT_TRUE(game->CanContinue());
        const uint64_t version = game->GetLocalSession().Version();
        ASSERT_TRUE(Open());
        EXPECT_TRUE(game->CanContinue());
        EXPECT_FALSE(game->NothingToLose());
        game->EndTutorial();
        EXPECT_TRUE(game->IsHomeOpen());
        EXPECT_TRUE(game->CanContinue());
        EXPECT_EQ(game->GetLocalSession().Version(), version);

        // `Continue` itself ends one too
        ASSERT_TRUE(Open());
        ASSERT_TRUE(game->ContinueMatch());
        ExpectTheLocalTable("ContinueMatch");

        // With none open there is nothing to end
        game->EndTutorial();
        EXPECT_FALSE(game->IsSetupOpen());
    }

    TEST_F(MahjongTutorialGameTest, SetupEveryNewMatchAStartAndAStopEndIt) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());

        ASSERT_TRUE(Open());
        game->OpenSetup();
        ExpectTheLocalTable("OpenSetup");

        ASSERT_TRUE(Open());
        game->CloseSetup();
        ExpectTheLocalTable("CloseSetup");

        ASSERT_TRUE(Open());
        ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
        ExpectTheLocalTable("StartMatch");

        ASSERT_TRUE(Open());
        game->Reset();
        ExpectTheLocalTable("Reset");

        ASSERT_TRUE(Open());
        game->Stop();
        ExpectTheLocalTable("Stop");

        game->Start();
        ASSERT_TRUE(Open());
        game->Start();
        ExpectTheLocalTable("Start");
    }

    TEST_F(MahjongTutorialGameTest, AnAcceptedControlActionEndsItAndARefusedOneDoesNot) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        const String first = String(ItemAt(ActionsOf(Control()).View(), 0).Raw());

        ASSERT_TRUE(Open());
        EXPECT_FALSE(PerformActionText(Control(), NextHandText()).has_value());
        EXPECT_FALSE(ResetText(Control(), "{\"level\": 99}").has_value());
        EXPECT_FALSE(SetStateText(Control(), "{}").has_value());
        EXPECT_TRUE(game->IsTutorialOpen());

        ASSERT_TRUE(PerformActionText(Control(), first).has_value());
        ExpectTheLocalTable("perform_action");

        ASSERT_TRUE(Open());
        ASSERT_TRUE(ResetText(Control(), "{\"seed\": 3}").has_value());
        ExpectTheLocalTable("reset");

        const String text = ReadFile(game->GetMatchLog().FilePath());
        ASSERT_TRUE(Open());
        const String request = JsonWith("{}", "/log", WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); }));
        const auto set = SetStateText(Control(), request);
        ASSERT_TRUE(set.has_value()) << set.error().message.c_str();
        ExpectTheLocalTable("set_state");
    }

    TEST_F(MahjongTutorialGameTest, AFirstStartWithSavesOffersItUntilTheSetupClosesOrATutorialOpens) {
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "not before a start";
        game->Start();
        EXPECT_TRUE(game->IsTutorialOfferDue());
        game->CloseSetup();
        EXPECT_FALSE(game->IsTutorialOfferDue());
        ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
        game->OpenSetup();
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "a later New game never offers";

        Restart();
        EXPECT_TRUE(game->IsTutorialOfferDue()) << "never answered";
        ASSERT_TRUE(Open());
        EXPECT_FALSE(game->IsTutorialOfferDue());
        game->EndTutorial();
        EXPECT_FALSE(game->IsTutorialOfferDue());
    }

    TEST_F(MahjongTutorialGameTest, ThereIsNoOfferWithoutRememberedSaves) {
        SetMatchSaveDirectory(Path());
        game->Start();
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "saving off";

        SetMatchSaveDirectory(Path(saves.PathOf("")));
        SetMatchSaveStorage(SaveStorageState::NotRemembered);
        Restart();
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "a storage that forgets";
    }

    TEST_F(MahjongTutorialGameTest, AnAnsweredOfferDoesNotComeBack) {
        game->Start();
        {
            TutorialRecorderRun run(game->GetTutorialProgress());
            ASSERT_TRUE(run.runner.Start(TutorialStepNames::offer).has_value());
            game->FlushSave();
        }
        Restart();
        EXPECT_TRUE(game->IsTutorialOfferDue()) << "shown and not answered";

        {
            TutorialRecorderRun run(game->GetTutorialProgress());
            ASSERT_TRUE(run.runner.Start(TutorialStepNames::offer).has_value());
            ASSERT_TRUE(run.runner.Skip());
        }
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "declined";
        Restart();  // `Stop()` writes what no frame did
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "declined";

        game->GetTutorialProgress().Clear();
        {
            TutorialRecorderRun run(game->GetTutorialProgress());
            ASSERT_TRUE(run.runner.Start(TutorialStepNames::offer).has_value());
            ASSERT_TRUE(run.runner.Advance());
        }
        Restart();
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "completed";

        game->GetTutorialProgress().Clear();
        {
            TutorialRecorderRun run(game->GetTutorialProgress());
            ASSERT_TRUE(run.runner.Start(TutorialStepNames::firstHand).has_value());
        }
        Restart();
        EXPECT_FALSE(game->IsTutorialOfferDue()) << "the guided hand was begun";
    }

    TEST_F(MahjongTutorialGameTest, TheProgressIsWrittenWhenItMovedAndABrokenSlotIsDropped) {
        const Path slot(saves.PathOf(kTutorialSlotFile));
        game->Start();
        game->FlushSave();
        EXPECT_FALSE(PathExists(slot)) << "nothing moved";

        TutorialRecorderRun run(game->GetTutorialProgress());
        ASSERT_TRUE(run.runner.Start(TutorialStepNames::offer).has_value());
        game->FlushSave();
        ASSERT_TRUE(PathExists(slot));
        RemoveFileIfPresent(slot);
        game->FlushSave();
        EXPECT_FALSE(PathExists(slot)) << "a steady frame writes nothing";
        ASSERT_TRUE(run.runner.Skip());
        game->FlushSave();
        EXPECT_TRUE(PathExists(slot));

        game->Stop();
        saves.Write(kTutorialSlotFile, "not a save");
        game->Start();
        EXPECT_EQ(game->GetTutorialProgress().Find(TutorialStepNames::offer), nullptr);
        EXPECT_TRUE(game->IsTutorialOfferDue());
    }

    TEST_F(MahjongTutorialGameRoomTest, ARoomsTableEndsItAndRefusesIt) {
        const TutorialScript script = ShippedTutorialScript();
        IntrusivePtr<MahjongGame> game = StartedGame();
        ASSERT_TRUE(game->OpenTutorial(script));
        OnlineClient& client = game->GetOnline();
        Vector<UniquePtr<HubPlayer>> others;
        const auto pump = [&](const auto& done) {
            return Pump(*game, [&] {
                for (const UniquePtr<HubPlayer>& other : others) {
                    other->Update();
                }
                game->SyncOnlineTable();
                return done();
            });
        };
        ASSERT_TRUE(client.Host("ws://hub.test", "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        ASSERT_TRUE(pump([&] { return InStage(*game, OnlineStage::Lobby); }));
        for (const char* name : {"Bo", "Cy", "Di"}) {
            others.push_back(MakeUnique<HubPlayer>(world));
            ASSERT_TRUE(others.back()->Client().Join("ws://hub.test", client.Room(), name));
            ASSERT_TRUE(pump([&] { return others.back()->Client().Stage() == OnlineStage::Lobby; }));
        }
        ASSERT_TRUE(pump([&] { return client.Lobby().canStart; }));
        EXPECT_TRUE(game->IsTutorialOpen()) << "a lobby puts nothing on the table";
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(pump([&] { return game->IsOnlineTable(); }));

        EXPECT_FALSE(game->IsTutorialOpen());
        EXPECT_NE(&game->GetSession(), &game->GetLocalSession()) << "the room's pair";
        EXPECT_FALSE(game->OpenTutorial(script));
    }

}  // namespace BECore::Mahjong::Tests
