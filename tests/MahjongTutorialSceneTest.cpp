#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Time/FrameDemand.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongHomeTurnComponent.h>
#include <Mahjong/Table/HomeStage.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongHomeStageTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

/**
 * The tutorial on the screen of the shipped scene (`Components/CLAUDE.md`, "The tutorial"): the offer over Home, the guided hand
 * walked by the pointer through the engine's overlay, and the ways out of it.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        class MahjongTutorialSceneTest : public MahjongTutorialSceneBase {};

        /// The offer over Home with the 3D table: the stage is forced on from the first update (the renderer of the tests has no GPU device) with its 3D draw asleep.
        class MahjongTutorialSceneOnTheStageTest : public MahjongTutorialSceneBase {
        protected:
            void BeforeFirstUpdate() override {
                SetHomeStageForced(true);
                Scene* scene = TableScene();
                ASSERT_NE(scene, nullptr);
                KeepTheStage3DAsleep(*scene);
            }

            void TearDown() override {
                SetHomeStageForced(std::nullopt);
                CoreManager::GetFrameDemand().Reset();
                MahjongTutorialSceneBase::TearDown();
            }

            IntrusivePtr<SceneNode> Node(const char* name) const {
                Scene* scene = TableScene();
                return scene != nullptr ? FindNodeBelow(scene->GetRootNode(), PoolString::Intern(name)) : IntrusivePtr<SceneNode>();
            }

            const TransformComponent& TransformOf(const char* name) const {
                const IntrusivePtr<SceneNode> node = Node(name);
                EXPECT_TRUE(node) << name;
                return Require(node ? node->GetComponent<TransformComponent>().Get() : nullptr);
            }

            bool StageOn() const {
                const IntrusivePtr<SceneNode> root = Node("HomeStage3D");
                return root && root->IsVisible();
            }

            bool HomeElementShown(const char* element) const {
                const UIElement* found = Element("Home", element);
                return found != nullptr && found->style.visible;
            }

            float YawNow() const {
                return YawDegreesOf(TransformOf("TableTurn").GetRotation());
            }

            float PitchNow() const {
                return PitchDegreesOf(TransformOf("TablePitch").GetRotation());
            }

            float ScaleNow() const {
                return TransformOf("TablePitch").GetScale().x;
            }

            /// A mouse drag that starts in the middle of Home's `Stage` (the press, a motion with the button held, the release), through the engine's input path.
            /// Whether the drag target of the stage took the press.
            bool DragOverTheStage(float dx, float dy) {
                const UIElement* stage = Element("Home", "Stage");
                EXPECT_NE(stage, nullptr);
                if (stage == nullptr) {
                    return false;
                }
                const auto [x, y] = OutputCenterOf(Require(Canvas("Home")), *stage);
                const IntrusivePtr<SceneNode> turnNode = Node("HomeTurn");
                EXPECT_TRUE(turnNode);
                UIInput& input = CoreManager::GetUIInput();
                input.DispatchMouseButtonDown(MouseButton(x, y, true));
                const bool taken = turnNode && input.LastPressTaker() == static_cast<const IUIInputHandler*>(turnNode->GetComponent<MahjongHomeTurnComponent>().Get());
                SDL_MouseMotionEvent motion{};
                motion.type = SDL_EVENT_MOUSE_MOTION;
                motion.state = SDL_BUTTON_LMASK;
                motion.x = x + dx;
                motion.y = y + dy;
                motion.xrel = dx;
                motion.yrel = dy;
                input.DispatchMouseMotion(motion);
                input.DispatchMouseButtonUp(MouseButton(x + dx, y + dy, false));
                return taken;
            }

            /// Home's stage after the offer was declined: on, at rest (the entrance ran out, nothing is tilted), under its shield, and a drag turns it again.
            void ExpectHomesStageWhole() {
                Frame(8);  // longer than the entrance
                EXPECT_TRUE(StageOn());
                EXPECT_TRUE(HomeElementShown("Shield"));
                EXPECT_FALSE(HomeElementShown("Backdrop"));
                EXPECT_FALSE(HomeElementShown("StageMotif"));
                EXPECT_EQ(ScaleNow(), 1.0f);
                EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
                EXPECT_TRUE(DragOverTheStage(20.0f, 60.0f)) << "the offer is gone: the table takes the drag";
                Frame();
                EXPECT_GT(PitchNow(), kStagePitchDegrees + 1.0f);
            }
        };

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
        ExpectBackAtHome("a declined offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
        EXPECT_FALSE(_game->IsTutorialOfferDue());
        _game->CloseSetup();
        _game->OpenHome();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle");
    }

    TEST_F(MahjongTutorialSceneTest, LearnOnHomeBeginsTheGuidedHandAndItsEndGivesHomeBack) {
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
        ExpectBackAtHome("a skipped guided hand");
    }

    TEST_F(MahjongTutorialSceneTest, EscapeDeclinesTheOfferAtTheNextUpdateAndHomeStays) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        EXPECT_EQ(State().step, "offer") << "not inside the press";
        Frame(kFewFrames);
        ExpectBackAtHome("Escape on the offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
    }

    TEST_F(MahjongTutorialSceneTest, ClosingHomeUnderTheOfferStopsIt) {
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

    TEST_F(MahjongTutorialSceneTest, EveryStepIsReachedInOrderByItsTargetOrNextAndTheEndGivesHomeBack) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        const Vector<String> seen = Walk();
        Frame(kFewFrames);
        const Vector<String> steps = StepsOfTheGuidedHand();
        ASSERT_FALSE(steps.empty());
        EXPECT_EQ(seen, steps);
        EXPECT_EQ(RecordOf("firstHand"), "Completed");
        ExpectBackAtHome("the last step");

        // The question mark plays it again, whatever is known of it
        SettleTransitions();
        ASSERT_TRUE(ClickElement("Home", "HomeLearn"));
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
        ExpectBackAtHome("a skip by a tool");
    }

    TEST_F(MahjongTutorialSceneOnTheStageTest, TheOfferShowsOverTheStageWhichKeepsItsShieldAndNeitherOpaqueCover) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        EXPECT_EQ(State().tutorial, "offer");
        EXPECT_TRUE(CanvasShown("TutorialScreen"));
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(StageOn());
        EXPECT_TRUE(HomeElementShown("Shield"));
        EXPECT_FALSE(HomeElementShown("Backdrop"));
        EXPECT_FALSE(HomeElementShown("StageMotif"));
    }

    TEST_F(MahjongTutorialSceneOnTheStageTest, ADragOverTheStageTurnsNothingWhileTheOfferIsUp) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        Frame(8);  // longer than the entrance, which turns the table by itself
        ASSERT_EQ(ScaleNow(), 1.0f);
        const float yaw = YawNow();
        EXPECT_FALSE(DragOverTheStage(300.0f, 150.0f)) << "the overlay takes the press, not the table";
        Frame();
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        EXPECT_NEAR(YawNow(), yaw, 2.0f);
        EXPECT_EQ(State().step, "offer");
    }

    TEST_F(MahjongTutorialSceneOnTheStageTest, NextAcceptsTheOfferAndTheStageGoesOffWithHome) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Frame(kFewFrames);
        EXPECT_EQ(State().tutorial, "firstHand");
        EXPECT_TRUE(_game->IsTutorialOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(StageOn());
    }

    TEST_F(MahjongTutorialSceneOnTheStageTest, SkipDeclinesTheOfferAndHomesStageStaysWhole) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtHome("a declined offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
        ExpectHomesStageWhole();
    }

    TEST_F(MahjongTutorialSceneOnTheStageTest, EscapeDeclinesTheOfferAndHomesStageStaysWhole) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        Frame(kFewFrames);
        ExpectBackAtHome("Escape on the offer");
        EXPECT_EQ(RecordOf("offer"), "Skipped");
        ExpectHomesStageWhole();
    }

    TEST_F(MahjongTutorialSceneContinueTest, ASkipInTheMiddleOfTheHandReturnsToHomeWithItsContinue) {
        ASSERT_TRUE(_game->CanContinue());
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Walk("pung");
        ASSERT_EQ(State().step, "pung");
        ASSERT_TRUE(ClickPlateButton("TutorialSkip"));
        Frame(kFewFrames);
        ExpectBackAtHome("Skip");
        EXPECT_TRUE(_game->CanContinue());
        EXPECT_EQ(RecordOf("firstHand"), "Skipped");
        SettleTransitions();
        const UIElement* proceed = Element("Home", "HomeContinue");
        ASSERT_NE(proceed, nullptr);
        EXPECT_TRUE(proceed->style.visible);
    }

}  // namespace BECore::Mahjong::Tests
