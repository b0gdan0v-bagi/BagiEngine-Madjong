#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameOnlineTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/ShippedThemes.h>

/**
 * The practice table a `MahjongGame` holds (`PracticeTable.h`): what it shows, what ends it and that this machine's own game, its save,
 * its match log and the control API see nothing of it. No scene.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kMatchSeed = 5;
        constexpr uint32_t kPracticeSeed = 17;
        constexpr uint32_t kLogSeed = 41;

        /// A tile the position lets the seat discard that is not the computer's.
        Tile WrongTile(const PracticePuzzle& puzzle) {
            for (const HandAction& action : puzzle.view.legal) {
                if (action.kind == ActionKind::Discard && !action.declareCalling && action.tile != puzzle.explained.Action().tile) {
                    return action.tile;
                }
            }
            ADD_FAILURE() << "the position offers one tile only";
            return Tile{};
        }

        /// The first `count` positions of the dealt sequence of `seed`.
        Vector<TableView> DealtViews(uint32_t seed, int count) {
            SeedPracticeSource source(seed);
            Vector<TableView> views;
            for (int index = 0; index < count; ++index) {
                const Optional<PracticePuzzle> puzzle = source.Next();
                EXPECT_TRUE(puzzle.has_value());
                views.push_back(puzzle.has_value() ? puzzle->view : TableView{});
            }
            return views;
        }

        class MahjongPracticeGameTest : public ::testing::Test {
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

            IControllableGame& Control() {
                return *game->AsControllable();
            }

            String ControlState() {
                return String(StateOf(Control()).Text());
            }

            const PracticePuzzle& Puzzle() const {
                return *game->GetPractice().Current();
            }

            /// The table shows the local game and no practice is open.
            void ExpectTheLocalTable(const char* after) {
                EXPECT_FALSE(game->IsPracticeOpen()) << after;
                EXPECT_EQ(&game->GetMatch(), &game->GetLocalMatch()) << after;
                EXPECT_EQ(&game->GetSession(), &game->GetLocalSession()) << after;
            }

            TestTempFolder saves{"bagi-mahjong-practice-game-saves"};
            TestTempFolder logs{"bagi-mahjong-practice-game-logs"};
            IntrusivePtr<MahjongGame> game;

        private:
            Path _savesBefore;
            Path _logsBefore;
        };

        class MahjongPracticeGameRoomTest : public MahjongGameOnlineFixture {};

    }  // namespace

    TEST_F(MahjongPracticeGameTest, AnOpenPracticeShowsItsPositionOnADisplayTable) {
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));

        ASSERT_TRUE(game->IsPracticeOpen());
        const PracticePuzzle& puzzle = Puzzle();
        EXPECT_TRUE(puzzle.view == DealtViews(kPracticeSeed, 1).front());
        EXPECT_NE(&game->GetMatch(), &game->GetLocalMatch());
        EXPECT_NE(&game->GetSession(), &game->GetLocalSession());
        const TableSession& session = game->GetSession();
        const Seat seat = puzzle.view.seat;
        EXPECT_TRUE(session.IsRemote());
        EXPECT_EQ(session.GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(session.Actor(), seat);
        EXPECT_EQ(session.Viewer(), seat);
        EXPECT_EQ(session.PersonCount(), 1);
        EXPECT_EQ(session.KindOf(seat), SeatKind::Person);
        const Match& match = game->GetMatch();
        EXPECT_EQ(match.HandsPlayed(), puzzle.handsPlayed);
        EXPECT_EQ(match.East(), puzzle.east);
        EXPECT_EQ(match.Scores(), puzzle.scores);
        EXPECT_TRUE(match.Hand().IsDisplayOnly());
        EXPECT_EQ(game->ViewerTableView(seat).own.concealed, puzzle.view.own.concealed);
    }

    TEST_F(MahjongPracticeGameTest, APositionTakesOneAnswerAndTheNextIsANewTable) {
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        const Vector<TableView> dealt = DealtViews(kPracticeSeed, 2);
        const uint64_t starts = game->GetSession().StartCount();

        EXPECT_FALSE(game->NextPractice()) << "not before an answer";
        ASSERT_TRUE(game->AnswerPractice(Puzzle().explained.Action().tile));
        EXPECT_EQ(game->GetPractice().Score(), (PracticeScore{1, 1}));
        EXPECT_FALSE(game->AnswerPractice(WrongTile(Puzzle()))) << "one answer";
        EXPECT_EQ(game->GetSession().StartCount(), starts);

        ASSERT_TRUE(game->NextPractice());
        EXPECT_TRUE(Puzzle().view == dealt[1]);
        EXPECT_GT(game->GetSession().StartCount(), starts);
        EXPECT_EQ(game->GetSession().Viewer(), Puzzle().view.seat);
        ASSERT_TRUE(game->AnswerPractice(WrongTile(Puzzle())));
        EXPECT_EQ(game->GetPractice().Score(), (PracticeScore{2, 1}));

        game->ClosePractice();
        ExpectTheLocalTable("ClosePractice");
        EXPECT_FALSE(game->AnswerPractice(Puzzle().explained.Action().tile));
        EXPECT_FALSE(game->NextPractice());
        EXPECT_FALSE(game->SetPracticeFromLogs(false));

        // A practice opened again starts afresh, on a table that no count of the earlier one repeats
        const uint64_t closed = starts + 1;
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_TRUE(Puzzle().view == dealt[0]);
        EXPECT_EQ(game->GetPractice().Score(), PracticeScore{});
        EXPECT_FALSE(game->GetPractice().Answered());
        EXPECT_GT(game->GetSession().StartCount(), closed);
    }

    TEST_F(MahjongPracticeGameTest, ItIsRefusedUnderTheFormSetupAndTheOnlinePanelAndWhileOpen) {
        game->Start();
        ASSERT_TRUE(game->IsHomeOpen()) << "Home allows it";
        EXPECT_TRUE(game->CanPractice());
        game->OpenSetup();
        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kPracticeSeed));
        ExpectTheLocalTable("under the form");

        game->CloseSetup();
        game->OpenOnline();
        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kPracticeSeed));
        ExpectTheLocalTable("under the online panel");

        game->CloseOnline();
        ASSERT_TRUE(game->OpenPractice());
        ASSERT_TRUE(game->AnswerPractice(Puzzle().explained.Action().tile));
        EXPECT_FALSE(game->OpenPractice(kPracticeSeed)) << "a practice is open";
        EXPECT_TRUE(game->GetPractice().Answered());
        EXPECT_EQ(game->GetPractice().Score(), (PracticeScore{1, 1}));
    }

    TEST_F(MahjongPracticeGameTest, OpeningClosesTheScreensOverTheTable) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        TableSession& session = game->GetLocalSession();
        while (session.GetPhase() == SessionPhase::Playing) {
            ASSERT_TRUE(session.PerformPerson(game->GetLocalMatch().Hand().LegalActions(session.Actor()).front()).has_value());
            session.RunComputers();
        }
        game->OpenReview();
        ASSERT_TRUE(game->IsReviewOpen());
        game->OpenOptions();
        game->OpenRules();

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));

        EXPECT_FALSE(game->IsOptionsOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        EXPECT_FALSE(game->IsReviewOpen());
        EXPECT_FALSE(game->IsTablePaused());
    }

    TEST_F(MahjongPracticeGameTest, TheLocalGameItsSaveItsLogAndTheControlApiSeeNothingOfIt) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        game->SetHintsMode(HintsMode::Coach);
        const Path slot(saves.PathOf("match.save"));
        const Path log = game->GetMatchLog().FilePath();
        const String saved = ReadFile(slot);
        const String logged = ReadFile(log);
        const uint64_t version = game->GetLocalSession().Version();
        const String state = ControlState();
        const String listed = String(ActionsOf(Control()).Text());
        ASSERT_FALSE(logged.empty());
        const auto expectUntouched = [&](const char* when) {
            game->FlushSave();
            EXPECT_EQ(ReadFile(slot), saved) << when;
            EXPECT_EQ(game->GetMatchLog().FilePath(), log) << when;
            EXPECT_EQ(ReadFile(log), logged) << when;
            EXPECT_EQ(game->GetLocalSession().Version(), version) << when;
            EXPECT_EQ(Control().GetStateVersion(), version) << when;
            EXPECT_EQ(ControlState(), state) << when;
            EXPECT_EQ(String(ActionsOf(Control()).Text()), listed) << when;
            EXPECT_FALSE(game->GetCoach().Note().has_value()) << when;
        };

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_FALSE(game->HintsActive());
        EXPECT_FALSE(game->CoachActive());
        EXPECT_EQ(game->GetHintsMode(), HintsMode::Coach) << "the choice stays";
        ASSERT_TRUE(game->AnswerPractice(WrongTile(Puzzle())));
        ASSERT_TRUE(game->NextPractice());
        EXPECT_TRUE(game->IsPracticeOpen()) << "reading the control API ends nothing";
        expectUntouched("during");

        game->ClosePractice();
        EXPECT_TRUE(game->CoachActive());
        ExpectTheLocalTable("ClosePractice");
        expectUntouched("after");
    }

    TEST_F(MahjongPracticeGameTest, AnAcceptedControlActionEndsItAndARefusedOneDoesNot) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        const String first = String(ItemAt(ActionsOf(Control()).View(), 0).Raw());

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_FALSE(PerformActionText(Control(), NextHandText()).has_value());
        EXPECT_FALSE(ResetText(Control(), "{\"level\": 99}").has_value());
        EXPECT_FALSE(SetStateText(Control(), "{}").has_value());
        EXPECT_TRUE(game->IsPracticeOpen());

        ASSERT_TRUE(PerformActionText(Control(), first).has_value());
        ExpectTheLocalTable("perform_action");

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        ASSERT_TRUE(ResetText(Control(), "{\"seed\": 3}").has_value());
        ExpectTheLocalTable("reset");

        // A log to set the state from: the one the match above wrote
        const String text = ReadFile(game->GetMatchLog().FilePath());
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        const String request = JsonWith("{}", "/log", WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); }));
        const auto set = SetStateText(Control(), request);
        ASSERT_TRUE(set.has_value()) << set.error().message.c_str();
        ExpectTheLocalTable("set_state");
    }

    TEST_F(MahjongPracticeGameTest, SetupAndEveryNewMatchEndIt) {
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        // Nothing is offered with `Setup` closed, so the way to `Continue` goes through the panel, which ends the practice
        EXPECT_FALSE(game->ContinueMatch());
        EXPECT_TRUE(game->IsPracticeOpen());
        game->OpenSetup();
        ExpectTheLocalTable("OpenSetup");

        game->CloseSetup();
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->CloseSetup();
        ExpectTheLocalTable("CloseSetup");

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
        ExpectTheLocalTable("StartMatch");

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->Reset();
        ExpectTheLocalTable("Reset");
    }

    TEST_F(MahjongPracticeGameTest, AStartAfterAStopEndsItWithASavedMatchAndWithout) {
        // A saved match: `Start()` resumes it and begins none
        ASSERT_NO_FATAL_FAILURE(StartLocalMatch());
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->Stop();
        game->Start();
        EXPECT_TRUE(game->CanContinue());
        ExpectTheLocalTable("Start with a saved match");
        EXPECT_TRUE(game->ContinueMatch());
        ExpectTheLocalTable("ContinueMatch");

        // None: `Start()` deals one
        SetMatchSaveDirectory(Path());
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->Stop();
        game->Start();
        EXPECT_FALSE(game->CanContinue());
        ExpectTheLocalTable("Start with no saved match");
    }

    TEST_F(MahjongPracticeGameTest, WithNoLogThePositionsStayTheDealtOnes) {
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_FALSE(game->PracticeHasLogs());
        const uint64_t version = game->GetPractice().Version();
        const uint64_t starts = game->GetSession().StartCount();

        EXPECT_FALSE(game->SetPracticeFromLogs(true));

        EXPECT_FALSE(game->PracticeFromLogs());
        EXPECT_EQ(game->GetPractice().Version(), version);
        EXPECT_EQ(game->GetSession().StartCount(), starts);
        EXPECT_TRUE(game->SetPracticeFromLogs(false)) << "the source in use";
        EXPECT_EQ(game->GetPractice().Version(), version);
    }

    TEST_F(MahjongPracticeGameTest, TheSourceSwitchesBetweenTheLogsAndTheDealtPositions) {
        logs.Write("2026-11-01T10-00-00_seed41.jsonl", LogText(PlayLog({.seed = kLogSeed, .seats = kLogPersonFirst})));
        const Vector<TableView> dealt = DealtViews(kPracticeSeed, 2);
        LogPracticeSource fromLogs(Path(logs.PathOf("")), kPracticeSeed);
        const Optional<PracticePuzzle> first = fromLogs.Next();
        const Optional<PracticePuzzle> second = fromLogs.Next();
        ASSERT_TRUE(first.has_value() && second.has_value());

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_TRUE(game->PracticeHasLogs());
        EXPECT_FALSE(game->PracticeFromLogs()) << "the dealt positions come first";
        ASSERT_TRUE(game->AnswerPractice(Puzzle().explained.Action().tile));

        ASSERT_TRUE(game->SetPracticeFromLogs(true));
        EXPECT_TRUE(game->PracticeFromLogs());
        EXPECT_TRUE(Puzzle().view == first->view);
        EXPECT_EQ(game->GetSession().Viewer(), first->view.seat);
        EXPECT_EQ(game->GetPractice().Score(), (PracticeScore{1, 1}));

        ASSERT_TRUE(game->SetPracticeFromLogs(false));
        EXPECT_TRUE(Puzzle().view == dealt[1]) << "the dealt sequence goes on";
        ASSERT_TRUE(game->SetPracticeFromLogs(true));
        EXPECT_TRUE(Puzzle().view == second->view) << "and so does that of the logs";
    }

    TEST_F(MahjongPracticeGameRoomTest, ARoomsTableEndsItAndRefusesIt) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->CloseSetup();
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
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
        EXPECT_TRUE(game->IsPracticeOpen()) << "a lobby puts nothing on the table";
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(pump([&] { return game->IsOnlineTable(); }));

        EXPECT_FALSE(game->IsPracticeOpen());
        EXPECT_NE(&game->GetSession(), &game->GetLocalSession()) << "the room's pair";
        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kPracticeSeed));
    }

}  // namespace BECore::Mahjong::Tests
