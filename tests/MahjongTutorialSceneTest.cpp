#include <CoreSDL/SDLEvents.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

/**
 * The tutorial on the screen of the shipped scene (`Components/CLAUDE.md`, "The tutorial"): the offer over Home, the guided hand
 * walked by the pointer through the engine's overlay, and the ways out of it.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        class MahjongTutorialSceneTest : public MahjongTutorialSceneBase {};

        /// A match saved by an earlier run of the game
        class MahjongTutorialSceneContinueTest : public MahjongTutorialSceneBase {
        protected:
            void PrepareSaves() override {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
                saver->FlushSave();
            }
        };

    }  // namespace

    TEST_F(MahjongTutorialSceneTest, AFirstStartOffersItOverHomeAndPointsAtItsLearnButton) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        const Shown shown = State();
        EXPECT_EQ(shown.tutorial, "offer");
        EXPECT_TRUE(CanvasShown("TutorialScreen"));
        EXPECT_TRUE(HomeShown());
        ASSERT_TRUE(shown.target.has_value());
        const UIElement* button = Element("Home", "HomeLearn");
        ASSERT_NE(button, nullptr);
        EXPECT_NEAR(shown.target->x, button->rect.x, 1.0f);
        EXPECT_NEAR(shown.target->y, button->rect.y, 1.0f);
        EXPECT_NEAR(shown.target->w, button->rect.w, 1.0f);

        // The offer takes its button, its target and nothing else
        const UIElement* play = Element("Home", "HomePlay");
        ASSERT_NE(play, nullptr);
        Click(play->rect.x + play->rect.w * 0.5f, play->rect.y + play->rect.h * 0.5f);
        Frame(kFewFrames);
        EXPECT_EQ(State().step, "offer");
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongTutorialSceneTest, NextAcceptsTheOffer) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        EXPECT_EQ(State().tutorial, "firstHand");
        EXPECT_TRUE(_game->IsTutorialOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_TRUE(_game->GetTutorialTable().Held()) << "the first step is read";
        EXPECT_EQ(RecordOf("offer"), "Completed");
    }

    TEST_F(MahjongTutorialSceneTest, TheLearnButtonAcceptsTheOffer) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickTarget(State()));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        EXPECT_EQ(RecordOf("offer"), "Completed");
        EXPECT_TRUE(_game->IsTutorialOpen());
    }

    TEST_F(MahjongTutorialSceneTest, SkipDeclinesTheOfferForGood) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtSetup("a declined offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
        EXPECT_FALSE(_game->IsTutorialOfferDue());
        _game->CloseSetup();
        _game->OpenHome();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle");
    }

    TEST_F(MahjongTutorialSceneTest, LearnOnHomeBeginsTheGuidedHandAndItsEndStillGivesSetupBack) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));  // the offer is answered, so `Learn` is a plain button
        Frame(kFewFrames);
        ASSERT_TRUE(HomeShown());

        ASSERT_TRUE(ClickElement("Home", "HomeLearn"));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        EXPECT_EQ(State().tutorial, "firstHand");
        EXPECT_TRUE(_game->IsTutorialOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(SetupShown());

        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtSetup("a skipped guided hand");
    }

    TEST_F(MahjongTutorialSceneTest, EscapeDeclinesTheOfferAtTheNextUpdateAndSetupStays) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        EXPECT_EQ(State().step, "offer") << "not inside the press";
        Frame(kFewFrames);
        ExpectBackAtSetup("Escape on the offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
    }

    TEST_F(MahjongTutorialSceneTest, ClosingSetupUnderTheOfferStopsIt) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        _game->CloseSetup();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle");
        EXPECT_FALSE(CanvasShown("TutorialScreen"));
        _game->OpenHome();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle") << "the offer is for the first Home only";
    }

    TEST_F(MahjongTutorialSceneTest, TheFormStopsTheOfferAndHomeShowsItAgain) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        _game->OpenSetup();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle") << "the offer is made over Home, never over the form";
        EXPECT_FALSE(CanvasShown("TutorialScreen"));
        EXPECT_TRUE(_game->IsTutorialOfferDue()) << "nothing answered it";

        _game->OpenHome();
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("offer"));
        EXPECT_TRUE(CanvasShown("TutorialScreen"));
    }

    TEST_F(MahjongTutorialSceneTest, EveryStepIsReachedInOrderByItsTargetOrNextAndTheEndGivesSetupBack) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        const Vector<String> seen = Walk();
        Frame(kFewFrames);
        const Vector<String> steps = StepsOfTheGuidedHand();
        ASSERT_FALSE(steps.empty());
        EXPECT_EQ(seen, steps);
        EXPECT_EQ(RecordOf("firstHand"), "Completed");
        ExpectBackAtSetup("the last step");

        // The question mark plays it again, whatever is known of it
        SettleTransitions();
        ASSERT_TRUE(ClickElement("Setup", "SetupTutorial"));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        EXPECT_TRUE(_game->IsTutorialOpen());
        EXPECT_EQ(_game->GetTutorialTable().MovesDone(), 0U);
    }

    TEST_F(MahjongTutorialSceneTest, OutsideTheTargetOfAStepThatAsksForAMoveAClickChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Walk("draw");
        const Shown shown = State();
        ASSERT_EQ(shown.step, "draw");
        ASSERT_TRUE(shown.target.has_value());
        const uint64_t version = _game->GetSession().Version();
        for (int i = 0; i < static_cast<int>(Hand().GetHand(kTutorialPerson).concealed.size()); ++i) {
            const TileSlot* slot = HandSlot(i);
            ASSERT_NE(slot, nullptr);
            if (!SameRect(slot->rect, *shown.target)) {
                ClickHandTile(i);
            }
        }
        Frame(kFewFrames);
        EXPECT_EQ(_game->GetSession().Version(), version);
        EXPECT_EQ(State().step, "draw");
    }

    TEST_F(MahjongTutorialSceneTest, AControlResetStopsTheRunAndKeepsItUnfinished) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Walk("draw");
        ASSERT_TRUE(ResetText(*_game->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle");
        EXPECT_FALSE(_game->IsTutorialOpen());
        EXPECT_FALSE(_game->IsSetupOpen()) << "the control action's table stays on screen";
        EXPECT_FALSE(CanvasShown("TutorialScreen"));
        EXPECT_EQ(RecordOf("firstHand"), "InProgress");
    }

    TEST_F(MahjongTutorialSceneTest, ARunStartedByAToolDealsItsOwnTableAndASkipEndsIt) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        const ControlReply started = BECore::Tests::CallControlText(_control, ++_lastId, "tutorial_start", R"({"id": "firstHand", "replay": true})");
        ASSERT_TRUE(started.IsOk()) << String(started.Text()).c_str();
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        EXPECT_TRUE(_game->IsTutorialOpen());
        ASSERT_TRUE(BECore::Tests::CallControlText(_control, ++_lastId, "tutorial_skip").IsOk());
        Frame(kFewFrames);
        ExpectBackAtSetup("a skip by a tool");
    }

    TEST_F(MahjongTutorialSceneContinueTest, ASkipInTheMiddleOfTheHandReturnsToSetupWithItsContinue) {
        ASSERT_TRUE(_game->CanContinue());
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Walk("pung");
        ASSERT_EQ(State().step, "pung");
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtSetup("Skip");
        EXPECT_TRUE(_game->CanContinue());
        EXPECT_EQ(RecordOf("firstHand"), "Skipped");
        SettleTransitions();
        const UIElement* proceed = Element("Setup", "Continue");
        ASSERT_NE(proceed, nullptr);
        EXPECT_TRUE(proceed->style.visible);
    }

}  // namespace BECore::Mahjong::Tests
