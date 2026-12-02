#include <BECore/Control/ControlService.h>
#include <BECore/Tutorial/TutorialControl.h>
#include <BECore/Tutorial/TutorialHub.h>
#include <Common/ControlTestSupport.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Components/MahjongTutorialComponent.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/TutorialTestSupport.h>

/**
 * The tutorial on the screen of the shipped scene (`Components/CLAUDE.md`, "The tutorial"): the offer over `Setup`, the guided hand
 * walked by the pointer through the engine's overlay, and the ways out of it. The runner is read as a tool reads it, by `tutorial_state`.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// A frame of the walk: the update, which moves the runner and the table, and the draw, which publishes the targets
        constexpr float kFrame = 0.125f;
        /// Far more frames than the guided hand takes: a loop that needs them stands still
        constexpr int kMostFrames = 2000;
        constexpr int kFewFrames = 4;

        /// What `tutorial_state` says, as owned values
        struct Shown {
            String tutorial;
            String step;
            String phase;
            Optional<Rect> target;
        };

        class MahjongTutorialSceneTest : public MahjongTableTestBase {
        protected:
            void SetUp() override {
                _folder = TestTempDirectory("BagiMahjongTutorialSceneTest");
                BECore::Tests::RemoveDirectory(_folder);
                SetMatchSaveDirectory(_folder);  // the offer is made only where saves are remembered
                PrepareSaves();
                MahjongTableTestBase::SetUp();
                ASSERT_NE(_game, nullptr);
                _tutorial = MahjongTutorialComponent::GetActive();
                ASSERT_NE(_tutorial, nullptr);
                _tutorial->Use(ShippedTutorialSteps(), ShippedTutorialScript());  // `config/` is not mounted
                RegisterTutorialControl(_control, CoreManager::GetTutorials());
                Draw();
            }

            void TearDown() override {
                MahjongTableTestBase::TearDown();  // the game stops: its last flush still goes to the folder
                SetMatchSaveDirectory(Path());
                BECore::Tests::RemoveDirectory(_folder);
            }

            /// What lies in the save folder before the game starts
            virtual void PrepareSaves() {}

            void Frame(int count = 1) {
                for (int i = 0; i < count; ++i) {
                    Elapse(kFrame);
                    Draw();
                }
            }

            Shown State() {
                const ControlReply reply = BECore::Tests::CallControlText(_control, ++_lastId, "tutorial_state");
                EXPECT_TRUE(reply.IsOk()) << String(reply.Text()).c_str();
                Shown shown;
                shown.tutorial = BECore::Tests::StringOf(reply.Result(), "tutorial");
                shown.step = BECore::Tests::StringOf(reply.Result(), "step");
                shown.phase = BECore::Tests::StringOf(reply.Result(), "phase");
                if (const Optional<JsonView> target = reply.Result().Find("target")) {
                    const auto number = [&](const char* name) { return static_cast<float>(BECore::Tests::NumberOf(*target, name)); };
                    shown.target = Rect{number("x"), number("y"), number("w"), number("h")};
                }
                return shown;
            }

            /// The state of the record of the tutorial `id`, as the progress has it; empty with none
            String RecordOf(const char* id) {
                const TutorialRecord* record = _game->GetTutorialProgress().Find(id);
                return record != nullptr ? String(EnumUtils<TutorialRecordState>::ToString(record->state).data()) : String();
            }

            bool ClickTarget(const Shown& shown) {
                EXPECT_TRUE(shown.target.has_value()) << shown.step.c_str();
                return shown.target.has_value() && Click(shown.target->x + shown.target->w * 0.5f, shown.target->y + shown.target->h * 0.5f);
            }

            bool ClickPlateButton(const char* name) {
                const UIElement* button = Element("TutorialScreen", name);
                EXPECT_NE(button, nullptr) << name;
                return button != nullptr && Click(button->rect.x + button->rect.w * 0.5f, button->rect.y + button->rect.h * 0.5f);
            }

            /// Frames until the step `id` is active and drawn; a failure when it does not come
            void FramesUntilActive(const char* id) {
                for (int frame = 0; frame < kMostFrames; ++frame) {
                    const Shown shown = State();
                    if (shown.step == id && shown.phase == "active") {
                        return;
                    }
                    Frame();
                }
                FAIL() << "no active step " << id << ", the runner is at " << State().step.c_str();
            }

            /// The offer, shown at the first frames of a fresh game
            void ShowTheOffer() {
                ASSERT_NO_FATAL_FAILURE(FramesUntilActive("offer"));
                SettleTransitions();  // `Setup` under it has come in
                Frame();
            }

            /// The guided hand begun by accepting the offer
            void BeginByTheOffer() {
                ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
                ASSERT_TRUE(ClickPlateButton("TutorialNext"));
                ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
            }

            /// One thing a player does at the active step: Next, or the target of a step that asks for a move while the person is to
            /// act. Nothing otherwise: the table plays.
            void DoTheStep(const Shown& shown) {
                const TutorialRunner* runner = CoreManager::GetTutorials().GetRunner();
                ASSERT_NE(runner, nullptr);
                const TutorialStep* step = runner->GetStep();
                ASSERT_NE(step, nullptr);
                if (step->confirm) {
                    ASSERT_TRUE(ClickPlateButton("TutorialNext")) << shown.step.c_str();
                } else if (_game->GetSession().ActorIsPerson()) {
                    ClickTarget(shown);
                }
            }

            /// Plays the running guided hand to its end; the ids of the steps in the order they were shown
            Vector<String> Walk(const char* until = nullptr) {
                Vector<String> seen;
                for (int frame = 0; frame < kMostFrames; ++frame) {
                    const Shown shown = State();
                    if (shown.phase == "idle") {
                        return seen;
                    }
                    if (shown.phase == "active") {
                        if (seen.empty() || seen.back() != shown.step) {
                            seen.push_back(shown.step);
                        }
                        EXPECT_TRUE(shown.target.has_value()) << shown.step.c_str() << " points at nothing";
                        if (until != nullptr && shown.step == until) {
                            return seen;
                        }
                        DoTheStep(shown);
                        if (::testing::Test::HasFatalFailure()) {
                            return seen;
                        }
                    }
                    Frame();
                }
                ADD_FAILURE() << "the hand stands at " << State().step.c_str();
                return seen;
            }

            static Vector<String> StepsOfTheGuidedHand() {
                const TutorialLibrary library = ShippedTutorialSteps();
                Vector<String> ids;
                if (const TutorialDefinition* hand = library.Find(TutorialStepNames::firstHand)) {
                    for (const TutorialStep& step : hand->steps) {
                        ids.push_back(String(step.id.ToStringView()));
                    }
                }
                return ids;
            }

            void ExpectBackAtSetup(const char* after) {
                EXPECT_EQ(State().phase, "idle") << after;
                EXPECT_FALSE(_game->IsTutorialOpen()) << after;
                EXPECT_TRUE(_game->IsSetupOpen()) << after;
                EXPECT_FALSE(CanvasShown("TutorialScreen")) << after;
            }

            MahjongTutorialComponent* _tutorial = nullptr;
            ControlService _control;
            int64_t _lastId = 0;
            Path _folder;
        };

        /// A match saved by an earlier run of the game
        class MahjongTutorialSceneContinueTest : public MahjongTutorialSceneTest {
        protected:
            void PrepareSaves() override {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
                saver->FlushSave();
            }
        };

    }  // namespace

    TEST_F(MahjongTutorialSceneTest, AFirstStartOffersItOverSetupAndPointsAtTheQuestionMark) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        const Shown shown = State();
        EXPECT_EQ(shown.tutorial, "offer");
        EXPECT_TRUE(CanvasShown("TutorialScreen"));
        EXPECT_TRUE(SetupShown());
        ASSERT_TRUE(shown.target.has_value());
        const UIElement* button = Element("Setup", "SetupTutorial");
        ASSERT_NE(button, nullptr);
        EXPECT_NEAR(shown.target->x, button->rect.x, 1.0f);
        EXPECT_NEAR(shown.target->y, button->rect.y, 1.0f);
        EXPECT_NEAR(shown.target->w, button->rect.w, 1.0f);

        // The offer takes its button, its target and nothing else
        const UIElement* start = Element("Setup", "Start");
        ASSERT_NE(start, nullptr);
        Click(start->rect.x + start->rect.w * 0.5f, start->rect.y + start->rect.h * 0.5f);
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

    TEST_F(MahjongTutorialSceneTest, TheQuestionMarkAcceptsTheOffer) {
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
        _game->OpenSetup();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle");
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
        _game->OpenSetup();
        Frame(kFewFrames);
        EXPECT_EQ(State().phase, "idle") << "the offer is for the first Setup only";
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
