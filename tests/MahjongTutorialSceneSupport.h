#pragma once

#include <BECore/Control/ControlService.h>
#include <BECore/Tutorial/TutorialControl.h>
#include <BECore/Tutorial/TutorialHub.h>
#include <Common/ControlTestSupport.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/MahjongTutorialComponent.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/TutorialTestSupport.h>

/**
 * The fixture of the tutorial on the screen of the shipped scene: saves in a temporary folder, so the offer is made, the shipped steps and
 * hand handed to the component, and the runner read as a tool reads it, by `tutorial_state`. Header only.
 */
namespace BECore::Mahjong::Tests {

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

    class MahjongTutorialSceneBase : public MahjongTableTestBase {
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

        /// A click by the mouse, a tap while `_touch`
        bool Press(float x, float y) {
            return _touch ? Tap(x, y) : Click(x, y);
        }

        bool ClickTarget(const Shown& shown) {
            EXPECT_TRUE(shown.target.has_value()) << shown.step.c_str();
            return shown.target.has_value() && Press(shown.target->x + shown.target->w * 0.5f, shown.target->y + shown.target->h * 0.5f);
        }

        /// A button of the plate, in the window of the design (the canvas's units are the output's pixels there)
        bool ClickPlateButton(const char* name) {
            const UIElement* button = Element("TutorialScreen", name);
            EXPECT_NE(button, nullptr) << name;
            return button != nullptr && Press(button->rect.x + button->rect.w * 0.5f, button->rect.y + button->rect.h * 0.5f);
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
            SettleTransitions();  // Home under it has come in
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

        /// An active step as it is drawn, before the walk acts on it: once for each step, and again when its target has moved
        virtual void LookAt(const Shown& /*shown*/) {}

        /// Plays the running guided hand to its end; the ids of the steps in the order they were shown
        Vector<String> Walk(const char* until = nullptr) {
            Vector<String> seen;
            Optional<Shown> looked;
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
                    if (!looked.has_value() || looked->step != shown.step || !SameTarget(looked->target, shown.target)) {
                        looked = shown;
                        LookAt(shown);
                    }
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

        static bool SameTarget(const Optional<Rect>& a, const Optional<Rect>& b) {
            return a.has_value() == b.has_value() && (!a.has_value() || SameRect(*a, *b));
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

        void ExpectBackAtHome(const char* after) {
            EXPECT_EQ(State().phase, "idle") << after;
            EXPECT_FALSE(_game->IsTutorialOpen()) << after;
            EXPECT_TRUE(_game->IsSetupOpen()) << after;
            EXPECT_TRUE(_game->IsHomeOpen()) << after;
            EXPECT_FALSE(CanvasShown("TutorialScreen")) << after;
        }

        MahjongTutorialComponent* _tutorial = nullptr;
        ControlService _control;
        int64_t _lastId = 0;
        Path _folder;
        bool _touch = false;
    };

}  // namespace BECore::Mahjong::Tests
