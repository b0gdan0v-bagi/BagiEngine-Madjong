#include <Mahjong/Components/MahjongHudComponent.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

/**
 * The tutorial beside the choice of the rules on `Setup`: its hand is the classic whatever the player chose, and neither the choice nor the
 * next match is touched by it.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kChosen = "hong-kong";

        /// A player who chose another preset than the classic in an earlier visit and has not answered the offer
        class MahjongTutorialRulesTest : public MahjongTutorialSceneBase {
        protected:
            void PrepareSaves() override {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(saver->ChooseRules(kChosen));
                saver->FlushSave();
            }

            static String PendingRules() {
                return String(Require(MahjongHudComponent::GetActive()).PendingRules());
            }

            void ExpectTheClassicHand(const char* after) {
                ASSERT_TRUE(_game->IsTutorialOpen()) << after;
                const MahjongSettings& hand = _game->GetMatch().GetSettings();
                EXPECT_EQ(RulesNameOf(hand), kClassicRulesName) << after;
                EXPECT_FALSE(hand.flowers) << after;
                EXPECT_EQ(_game->GetChosenRules(), kChosen) << after;
            }

            void ExpectTheChoiceOnTheFormAndInTheNextMatch(const char* after) {
                ExpectBackAtHome(after);
                EXPECT_EQ(_game->GetChosenRules(), kChosen) << after;
                Frame();
                ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
                EXPECT_EQ(PendingRules(), kChosen) << after;
                SettleTransitions();
                ASSERT_TRUE(ClickElement("Setup", "Start")) << after;
                Frame();
                ASSERT_FALSE(_game->IsSetupOpen()) << after;
                EXPECT_EQ(RulesNameOf(_game->GetMatch().GetSettings()), kChosen) << after;
                EXPECT_TRUE(_game->GetMatch().GetSettings().flowers) << after;
            }
        };

    }  // namespace

    TEST_F(MahjongTutorialRulesTest, TheHandOfferedAtAStartIsTheClassicAndLeavesTheChoice) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_EQ(PendingRules(), kChosen);
        ASSERT_TRUE(ClickPlateButton("TutorialNext"));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        ASSERT_NO_FATAL_FAILURE(ExpectTheClassicHand("the offer accepted"));

        Walk();

        ASSERT_NO_FATAL_FAILURE(ExpectTheChoiceOnTheFormAndInTheNextMatch("the hand played out"));
    }

    TEST_F(MahjongTutorialRulesTest, TheReplayByTheButtonOfSetupIsTheClassicAndLeavesTheChoice) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtHome("the offer declined");
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        SettleTransitions();
        EmitAction("MahjongSetRules", "classic-flowers");  // a pick that no `Start` has applied
        Frame();
        ASSERT_EQ(PendingRules(), "classic-flowers");

        ASSERT_TRUE(ClickElement("Setup", "SetupTutorial"));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        ASSERT_NO_FATAL_FAILURE(ExpectTheClassicHand("replayed"));
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);

        ASSERT_NO_FATAL_FAILURE(ExpectTheChoiceOnTheFormAndInTheNextMatch("the replay skipped"));
    }

}  // namespace BECore::Mahjong::Tests
