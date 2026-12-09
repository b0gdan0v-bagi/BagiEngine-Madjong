#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/TempPath.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/ShippedThemes.h>
#include <tests/TutorialTestSupport.h>

/**
 * Home, the first page of the root menu of a `MahjongGame`, and how it differs from the form `Setup`: what opens over it, what returns
 * to it and what each page keeps of the offer of `Continue`. No scene.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kMatchSeed = 5;
        constexpr uint32_t kPracticeSeed = 17;

        class MahjongHomeGameTest : public ::testing::Test {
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

            /// A match in a hand is saved, and the game started again on the folder offers to continue it.
            void StartWithASavedMatch() {
                game->Start();
                ASSERT_TRUE(game->StartMatch(kMatchSeed).has_value());
                game->GetLocalSession().RunComputers();
                game->FlushSave();
                game->Stop();
                game = New<MahjongGame>();
                game->Start();
                ASSERT_TRUE(game->CanContinue());
            }

            const TutorialScript script = ShippedTutorialScript();
            TestTempFolder saves{"bagi-mahjong-home-game-saves"};
            TestTempFolder logs{"bagi-mahjong-home-game-logs"};
            IntrusivePtr<MahjongGame> game;

        private:
            Path _savesBefore;
            Path _logsBefore;
        };

    }  // namespace

    TEST_F(MahjongHomeGameTest, HomeIsAPageOfTheRootMenuAndTheFormIsAnother) {
        game->Start();
        game->CloseSetup();
        ASSERT_FALSE(game->IsSetupOpen());

        game->OpenHome();
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_TRUE(game->IsHomeOpen());
        EXPECT_TRUE(game->IsTablePaused());

        game->OpenSetup();
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsHomeOpen());

        game->OpenHome();
        game->CloseSetup();
        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsHomeOpen());
    }

    TEST_F(MahjongHomeGameTest, TheOfferOfContinueSurvivesAVisitToTheFormAndBack) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        game->OpenHome();
        const bool nothingToLose = game->NothingToLose();

        game->OpenSetup();
        game->OpenHome();

        EXPECT_TRUE(game->CanContinue());
        EXPECT_EQ(game->NothingToLose(), nothingToLose);
    }

    TEST_F(MahjongHomeGameTest, ClosingTheMenuFromHomeGivesTheOfferUp) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        game->OpenHome();

        game->CloseSetup();

        EXPECT_FALSE(game->CanContinue());
    }

    TEST_F(MahjongHomeGameTest, TheStatisticsOpenOverHomeButNotOverTheForm) {
        game->OpenSetup();
        EXPECT_FALSE(game->OpenStats());

        game->OpenHome();
        ASSERT_TRUE(game->OpenStats());
        EXPECT_TRUE(game->IsHomeOpen());

        game->CloseStats();
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_TRUE(game->IsHomeOpen());
        EXPECT_FALSE(game->IsStatsOpen());
    }

    TEST_F(MahjongHomeGameTest, ThePracticeOpenedFromHomeReturnsToIt) {
        game->OpenHome();
        ASSERT_TRUE(game->CanPractice());
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsHomeOpen());

        game->ClosePractice();

        EXPECT_FALSE(game->IsPracticeOpen());
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_TRUE(game->IsHomeOpen());
    }

    TEST_F(MahjongHomeGameTest, ThePracticeOpenedFromTheTableLeavesTheMenuClosed) {
        game->OpenHome();
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->ClosePractice();
        game->CloseSetup();

        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->ClosePractice();

        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsHomeOpen());
    }

    TEST_F(MahjongHomeGameTest, ThePracticeIsRefusedOverTheForm) {
        game->OpenSetup();

        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kPracticeSeed));
    }

    TEST_F(MahjongHomeGameTest, ClosingNoPracticeDoesNotOpenHome) {
        game->OpenHome();
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->OpenSetup();  // ends the practice
        ASSERT_FALSE(game->IsPracticeOpen());
        game->CloseSetup();

        game->ClosePractice();

        EXPECT_FALSE(game->IsSetupOpen());
    }

    TEST_F(MahjongHomeGameTest, HomeEndsAnOpenPracticeAndTutorial) {
        game->CloseSetup();
        ASSERT_TRUE(game->OpenPractice(kPracticeSeed));
        game->OpenHome();
        EXPECT_FALSE(game->IsPracticeOpen());

        game->CloseSetup();
        ASSERT_TRUE(game->OpenTutorial(script));
        game->OpenHome();
        EXPECT_FALSE(game->IsTutorialOpen());
        EXPECT_TRUE(game->IsHomeOpen());
    }

    TEST_F(MahjongHomeGameTest, TheTutorialClosesHome) {
        game->OpenHome();

        ASSERT_TRUE(game->OpenTutorial(script));

        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsHomeOpen());
    }

}  // namespace BECore::Mahjong::Tests
