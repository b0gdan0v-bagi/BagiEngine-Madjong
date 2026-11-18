#include <BECore/Control/Json.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Scene/SceneManager.h>
#include <Common/EngineEnvironment.h>
#include <Games/GameManager.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/ShippedScene.h>
#include <tests/StringsTestSupport.h>

/**
 * The game is registered and starts on its scene: the shipped scene (SceneConfig.xml and its node files, `ShippedScene.h`) is read from the source tree (a game's content is not mounted in the
 * test environment) and the game is started through GameManager like the executable does. Needs the engine services.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 11;
        constexpr int kStepLimit = 2000;

        /// Plays the hand in progress to its end: the computers run, a person seat takes the first legal action.
        bool PlayToHandOver(MahjongGame& game) {
            TableSession& session = game.GetSession();
            for (int step = 0; step < kStepLimit; ++step) {
                session.RunComputers();
                if (session.GetPhase() != SessionPhase::Playing) {
                    return session.GetPhase() == SessionPhase::HandOver;
                }
                if (!session.PerformPerson(game.GetMatch().Hand().LegalActions(session.Actor()).front()).has_value()) {
                    return false;
                }
            }
            return false;
        }

    }  // namespace

    class MahjongGameTest : public ::testing::Test {
    protected:
        static void SetUpTestSuite() {
            EngineEnvironment::EnsureCoreServices();
        }

        void SetUp() override {
            EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
            XmlDeserializer deserializer;
            ASSERT_TRUE(LoadShippedScene(deserializer)) << ShippedSceneConfig().string();
            _manager = New<SceneManager>();
            _manager->Deserialize(deserializer);
            ASSERT_FALSE(deserializer.HasErrors());
            _manager->Initialize();
            EngineEnvironment::UseSceneManager(_manager);  // GameManager switches to the scene of the game through CoreManager
            GameManager::GetInstance().Initialize();
        }

        void TearDown() override {
            GameManager::GetInstance().Shutdown();
            EngineEnvironment::UseSceneManager({});
            _manager.Reset();
            CoreManager::GetUIStrings().Clear();
        }

        IntrusivePtrAtomic<SceneManager> _manager;
    };

    TEST_F(MahjongGameTest, IsTheActiveGame) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        EXPECT_EQ(game->GetName(), "Mahjong"_intern);
        EXPECT_EQ(game->GetSceneName(), "MahjongScene"_intern);
    }

    TEST_F(MahjongGameTest, ItsSceneIsShippedAndActive) {
        const PoolString sceneName = "MahjongScene"_intern;
        ASSERT_NE(_manager->GetSceneByName(sceneName), nullptr);
        Scene* active = _manager->GetActiveScene();
        ASSERT_NE(active, nullptr);
        EXPECT_EQ(active->GetName(), sceneName);
    }

    TEST_F(MahjongGameTest, TheActiveGameOwnsAStartedMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        const Match& match = game->GetMatch();

        EXPECT_EQ(match.GetPhase(), MatchPhase::InHand);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(match.Scores()[seat], kExpectedStartingScore) << "seat " << seat;
        }
        ASSERT_TRUE(IsSeat(match.East()));
        EXPECT_EQ(match.Hand().GetPhase(), Phase::Discard);
        EXPECT_EQ(match.Hand().East(), match.East());
        EXPECT_EQ(match.HandsPlayed(), 0);
    }

    TEST_F(MahjongGameTest, StartMatchWithOneSeedGivesTheSameMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);

        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        const Seat east = game->GetMatch().East();
        const SeatWinds winds = game->GetMatch().Winds();
        const SeatScores scores = game->GetMatch().Scores();
        const String hand = Snapshot(game->GetMatch().Hand());
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());

        EXPECT_EQ(game->GetMatch().East(), east);
        EXPECT_EQ(game->GetMatch().Winds(), winds);
        EXPECT_EQ(game->GetMatch().Scores(), scores);
        EXPECT_EQ(Snapshot(game->GetMatch().Hand()), hand);
        EXPECT_EQ(game->GetMatch().GetPhase(), MatchPhase::InHand);
    }

    TEST_F(MahjongGameTest, ResetBeginsANewMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.winner = kNoSeat;
        settlement.deltas = SeatScores{};
        ASSERT_TRUE(game->GetMatch().ApplySettlement(settlement).has_value());
        ASSERT_FALSE(game->GetMatch().History().empty());

        game->Reset();

        EXPECT_EQ(game->GetMatch().GetPhase(), MatchPhase::InHand);
        EXPECT_TRUE(game->GetMatch().History().empty());
        EXPECT_EQ(game->GetMatch().HandsPlayed(), 0);
        EXPECT_EQ(Sum(game->GetMatch().Scores()), kSeatCount * kExpectedStartingScore);
    }

    TEST_F(MahjongGameTest, TheGameOwnsASessionInPlayAfterTheStart) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        const TableSession& session = game->GetSession();

        EXPECT_EQ(session.GetPhase(), SessionPhase::Playing);
        EXPECT_GT(session.Version(), 0u);
        EXPECT_EQ(session.Seats(), kDefaultSeatSetup);
        EXPECT_EQ(session.Actor(), game->GetMatch().East());
    }

    TEST_F(MahjongGameTest, ThereIsNothingToContinueOnAFreshStartWithSavingOff) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_FALSE(game->CanContinue());
        EXPECT_FALSE(game->ContinueMatch());
        EXPECT_TRUE(game->IsSetupOpen());
    }

    TEST_F(MahjongGameTest, StartMatchGoesThroughTheSessionWithTheSettingsAndTheSeats) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        SeatSetup seats = kDefaultSeatSetup;
        seats[0] = SeatKind::Computer;
        game->SetSettings(settings);
        game->SetSeats(seats);

        const uint64_t version = game->GetSession().Version();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());

        EXPECT_GT(game->GetSession().Version(), version);
        EXPECT_EQ(game->GetMatch().HandsTotal(), kShortMatchHands);
        EXPECT_EQ(game->GetSession().Seats(), seats);
        EXPECT_EQ(game->GetSession().PersonCount(), 0);

        // Settings that cannot be played are refused and the match in play is left as it is.
        settings.handsPerMatch = kUnplayableHandsPerMatch;
        game->SetSettings(settings);
        const String hand = Snapshot(game->GetMatch().Hand());
        const MatchStatus refused = game->StartMatch(kSeed);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::BadSettings);
        EXPECT_EQ(Snapshot(game->GetMatch().Hand()), hand);
    }

    TEST_F(MahjongGameTest, ResetKeepsTheSeatSetup) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        SeatSetup seats = kDefaultSeatSetup;
        seats[2] = SeatKind::Person;
        game->SetSeats(seats);

        game->Reset();

        EXPECT_EQ(game->GetSession().Seats(), seats);
        EXPECT_EQ(game->GetSession().PersonCount(), 2);
        EXPECT_EQ(game->GetSession().GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(game->GetSeats(), seats);
    }

    TEST_F(MahjongGameTest, TheLevelIsNormalByDefaultAndKeptAcrossResetAndStartMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        EXPECT_EQ(game->GetLevels()[0], ComputerLevel::Normal);
        EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel::Normal));

        for (const ComputerLevel level : kAllLevels) {
            game->SetLevel(level);
            EXPECT_EQ(game->GetLevels()[0], level);

            // StartMatch reaches the session with the level, a Reset and a second StartMatch keep it
            ASSERT_TRUE(game->StartMatch(kSeed).has_value());
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(level)) << ToStd(LevelText(level));
            game->Reset();
            EXPECT_EQ(game->GetLevels()[0], level) << ToStd(LevelText(level));
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(level)) << ToStd(LevelText(level));
            ASSERT_TRUE(game->StartMatch(kSeed + 1).has_value());
            EXPECT_EQ(game->GetLevels()[0], level) << ToStd(LevelText(level));
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(level)) << ToStd(LevelText(level));
        }
    }

    TEST_F(MahjongGameTest, ALevelPerSeatReachesTheSessionAndSetLevelSetsAllFour) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        EXPECT_EQ(game->GetLevels(), UniformLevels(ComputerLevel::Normal));

        const SeatLevels mixed{ComputerLevel{1}, ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{10}};
        game->SetLevels(mixed);
        EXPECT_EQ(game->GetLevels(), mixed);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_EQ(game->GetSession().Levels(), mixed);
        EXPECT_EQ(game->GetSession().LevelOf(2), ComputerLevel{6});
        game->Reset();
        EXPECT_EQ(game->GetLevels(), mixed) << "kept across Reset";
        EXPECT_EQ(game->GetSession().Levels(), mixed);

        game->SetLevel(ComputerLevel{7});
        EXPECT_EQ(game->GetLevels(), UniformLevels(ComputerLevel{7}));
    }

    TEST_F(MahjongGameTest, ARefusedStartLeavesTheLevelOfTheMatchInPlay) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->SetLevel(ComputerLevel::Easy);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());

        MahjongSettings settings;
        settings.handsPerMatch = kUnplayableHandsPerMatch;
        game->SetSettings(settings);
        game->SetLevel(ComputerLevel::Normal);
        ASSERT_FALSE(game->StartMatch(kSeed).has_value());

        EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel::Easy)) << "the match in play keeps the level it was started with";
        EXPECT_EQ(game->GetLevels()[0], ComputerLevel::Normal) << "the setting is the next match's";
    }

    TEST_F(MahjongGameTest, TheLanguageIsEnglishAfterTheStart) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);

        EXPECT_EQ(game->GetLanguage(), PoolString::Intern(kDefaultLanguage));
        EXPECT_EQ(game->GetLanguage(), "en"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "en"_intern);
    }

    TEST_F(MahjongGameTest, SetLanguageChangesTheStringTable) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);

        EXPECT_TRUE(game->SetLanguage("ru"_intern));

        EXPECT_EQ(game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
    }

    TEST_F(MahjongGameTest, AnUnknownLanguageIsRefusedAndNothingChanges) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        ASSERT_TRUE(game->SetLanguage("ru"_intern));
        const uint64_t version = CoreManager::GetUIStrings().GetVersion();

        EXPECT_FALSE(game->SetLanguage("xx"_intern));

        EXPECT_EQ(game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetVersion(), version);
    }

    TEST_F(MahjongGameTest, TheLanguageSurvivesResetAndStartMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        ASSERT_TRUE(game->SetLanguage("ru"_intern));

        game->Reset();
        EXPECT_EQ(game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);

        // Whoever reset the table in between (an earlier scene, a test), the next start puts the language back.
        CoreManager::GetUIStrings().SetLanguage("en"_intern);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_EQ(game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
    }

    TEST_F(MahjongGameTest, AnEmptyStringTableIsNotAnError) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        CoreManager::GetUIStrings().Clear();

        EXPECT_FALSE(game->SetLanguage("ru"_intern));  // the table has no such language
        EXPECT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_EQ(game->GetLanguage(), "en"_intern);
    }

    TEST_F(MahjongGameTest, TheRulesScreenIsClosedByDefaultAndOpensAndClosesWithItsFlag) {
        MahjongGame fresh;
        EXPECT_FALSE(fresh.IsRulesOpen());
        EXPECT_FALSE(fresh.IsTablePaused());

        fresh.OpenRules();
        EXPECT_TRUE(fresh.IsRulesOpen());
        fresh.CloseRules();
        EXPECT_FALSE(fresh.IsRulesOpen());
    }

    TEST_F(MahjongGameTest, TheTableIsPausedWhileEitherPanelIsOpen) {
        MahjongGame fresh;

        fresh.OpenSetup();
        EXPECT_TRUE(fresh.IsTablePaused());
        EXPECT_FALSE(fresh.IsRulesOpen());
        fresh.CloseSetup();
        EXPECT_FALSE(fresh.IsTablePaused());

        fresh.OpenRules();
        EXPECT_TRUE(fresh.IsTablePaused());
        EXPECT_FALSE(fresh.IsSetupOpen());
        fresh.OpenSetup();
        fresh.CloseRules();
        EXPECT_TRUE(fresh.IsTablePaused()) << "the seat choice still covers the table";
        fresh.CloseSetup();
        EXPECT_FALSE(fresh.IsTablePaused());
    }

    TEST_F(MahjongGameTest, TheOptionsPageIsClosedByDefaultPausesTheTableAndIsClosedByCloseSetup) {
        MahjongGame fresh;
        EXPECT_FALSE(fresh.IsOptionsOpen());

        fresh.OpenSetup();
        fresh.OpenOptions();
        EXPECT_TRUE(fresh.IsOptionsOpen());
        EXPECT_TRUE(fresh.IsSetupOpen()) << "Setup stays open under the page";
        EXPECT_TRUE(fresh.IsTablePaused());
        fresh.CloseOptions();
        EXPECT_FALSE(fresh.IsOptionsOpen());
        EXPECT_TRUE(fresh.IsSetupOpen());
        EXPECT_TRUE(fresh.IsTablePaused());

        fresh.OpenOptions();
        fresh.CloseSetup();
        EXPECT_FALSE(fresh.IsOptionsOpen());
        EXPECT_FALSE(fresh.IsTablePaused());
    }

    TEST_F(MahjongGameTest, AMatchThatBeganClosesTheOptionsPageAndARefusedStartDoesNot) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->OpenSetup();
        game->OpenOptions();

        MahjongSettings broken = game->GetSettings();
        broken.handsPerMatch = 3;  // not a multiple of four
        const MahjongSettings playable = game->GetSettings();
        game->SetSettings(broken);
        EXPECT_FALSE(game->StartMatch(kSeed).has_value());
        EXPECT_TRUE(game->IsOptionsOpen()) << "nothing began";

        game->SetSettings(playable);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_FALSE(game->IsOptionsOpen());
        EXPECT_FALSE(game->IsTablePaused());
    }

    TEST_F(MahjongGameTest, AMatchThatBeganClosesTheRulesAndARefusedStartDoesNot) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->OpenRules();

        MahjongSettings broken = game->GetSettings();
        broken.handsPerMatch = 3;  // not a multiple of four
        const MahjongSettings playable = game->GetSettings();
        game->SetSettings(broken);
        EXPECT_FALSE(game->StartMatch(kSeed).has_value());
        EXPECT_TRUE(game->IsRulesOpen()) << "nothing began";

        game->SetSettings(playable);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_FALSE(game->IsRulesOpen());
    }

    TEST_F(MahjongGameTest, TheReviewOpensOnAHandOverWithAPersonDecisionAndPausesTheTable) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->SetSeats({SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_FALSE(game->CanReview()) << "the hand is still played";
        game->OpenReview();
        EXPECT_FALSE(game->IsReviewOpen());

        ASSERT_TRUE(PlayToHandOver(*game));
        ASSERT_TRUE(game->CanReview());
        const uint64_t version = game->GetSession().Version();
        const Json before = game->AsControllable()->GetState().value();
        EXPECT_FALSE(game->IsTablePaused());

        game->OpenReview();

        ASSERT_TRUE(game->IsReviewOpen());
        ASSERT_NE(game->GetReview(), nullptr);
        EXPECT_FALSE(game->GetReview()->decisions.empty());
        EXPECT_TRUE(game->IsTablePaused());
        EXPECT_EQ(game->GetSession().Version(), version) << "opening changes nothing of the match";
        EXPECT_EQ(game->AsControllable()->GetState().value(), before);

        game->CloseReview();
        EXPECT_FALSE(game->IsReviewOpen());
        EXPECT_EQ(game->GetReview(), nullptr);
        EXPECT_FALSE(game->IsTablePaused());
    }

    TEST_F(MahjongGameTest, TheReviewIsRefusedInAWatchedMatch) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->SetSeats({SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_TRUE(PlayToHandOver(*game));
        EXPECT_TRUE(game->CanReview()) << "a hand over of a recorded match";
        game->OpenReview();
        EXPECT_FALSE(game->IsReviewOpen()) << "no person decided anything";
        EXPECT_FALSE(game->IsTablePaused());
    }

    TEST_F(MahjongGameTest, TheReviewIsRefusedForTheMatchDealtBehindSetup) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        ASSERT_TRUE(game->IsSetupOpen()) << "Start() deals behind Setup";
        ASSERT_TRUE(PlayToHandOver(*game));

        EXPECT_FALSE(game->CanReview()) << "the match is not recorded";
        game->OpenReview();
        EXPECT_FALSE(game->IsReviewOpen());
    }

    TEST_F(MahjongGameTest, AnyStartAndEveryAcceptedControlActionCloseTheReview) {
        MahjongGame* game = MahjongGame::GetActive();
        ASSERT_NE(game, nullptr);
        game->SetSeats({SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        IControllableGame* control = game->AsControllable();
        ASSERT_NE(control, nullptr);
        const auto reopen = [&] {
            ASSERT_TRUE(game->StartMatch(kSeed).has_value());
            ASSERT_TRUE(PlayToHandOver(*game));
            game->OpenReview();
            ASSERT_TRUE(game->IsReviewOpen());
        };

        ASSERT_NO_FATAL_FAILURE(reopen());
        ASSERT_TRUE(game->StartMatch(kSeed + 1).has_value());
        EXPECT_FALSE(game->IsReviewOpen()) << "a start";

        ASSERT_NO_FATAL_FAILURE(reopen());
        game->Reset();
        EXPECT_FALSE(game->IsReviewOpen()) << "reset";

        ASSERT_NO_FATAL_FAILURE(reopen());
        ASSERT_TRUE(control->Reset(Json::object()).has_value());
        EXPECT_FALSE(game->IsReviewOpen()) << "the control's reset";

        ASSERT_NO_FATAL_FAILURE(reopen());
        const Json next = ParseJson(R"({"type": "next_hand"})").value();
        ASSERT_TRUE(control->PerformAction(next).has_value());
        EXPECT_FALSE(game->IsReviewOpen()) << "perform_action";

        ASSERT_NO_FATAL_FAILURE(reopen());
        const Json position = ParseJson(R"({"log": ""})").value();
        EXPECT_FALSE(control->SetState(position).has_value()) << "a refused set_state changes nothing";
        EXPECT_TRUE(game->IsReviewOpen());
    }

}  // namespace BECore::Mahjong::Tests
