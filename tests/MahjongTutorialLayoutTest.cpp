#include <BECore/Tutorial/TutorialTarget.h>
#include <EASTL/algorithm.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

/**
 * The screen of every step of the tutorial over the table's window matrix in both languages, by the mouse and by touch: what the step
 * points at is on screen and not under the plate, a step about the hand leaves the viewer's hand free, the text is whole and the
 * plate's buttons are touch targets.
 *
 * The overlay has one plate size for every step, so two cases cannot be met and are named here (`MayCoverTheHand`, `MayCoverTheTarget`).
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// What a sum of floats may lose, in output pixels
        constexpr float kSlack = 1.0f;

        constexpr const char* kStepsAboutTheHand[] = {"welcome", "goal", "draw", "pung", "afterPung", "chow", "afterChow", "kong", "declare", "declareDiscard", "waits", "win"};
        /// The steps that point at an action button
        constexpr const char* kButtonSteps[] = {"pung", "chow", "kong", "declare", "win"};
        /// The steps that point at a part of the score table
        constexpr const char* kScoreSteps[] = {"score", "why"};

        template <size_t N>
        bool IsOneOf(const String& step, const char* const (&steps)[N]) {
            return eastl::find_if(eastl::begin(steps), eastl::end(steps), [&](const char* entry) { return step == entry; }) != eastl::end(steps);
        }

        /// The lowest phone has no room for the plate beside an action button, so there it lies on the hand
        bool MayCoverTheHand(const String& step, const MatrixWindow& window) {
            return IsOneOf(step, kButtonSteps) && window.label.find("phone 780x300") == 0;
        }

        /// In a low wide window with insets or on a phone the score table fills the height, so the plate lies on a part of it
        bool MayCoverTheTarget(const String& step, const MatrixWindow& window) {
            return IsOneOf(step, kScoreSteps) && ShapeOf(window) == TableShape::Wide && (window.HasInsets() || window.pixelDensity > 1.0f);
        }

        class MahjongTutorialLayoutTest : public MahjongTutorialSceneBase {
        protected:
            void TearDown() override {
                CoreManager::GetUIEnvironment().SetSafeAreaOverride(std::nullopt);
                MahjongTutorialSceneBase::TearDown();
            }

            /// A frame in which no time passes: the runner reads its words again and nobody plays on
            void StandStill() {
                CoreManager::GetTime().Advance(0.0);
                _manager->UpdateAll();
                Draw();
            }

            void Stand(const MatrixWindow& window) {
                SetWindow(*_renderer, window);
                CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
                StandStill();
            }

            void LookAt(const Shown& shown) override {
                for (const PoolString language : {PoolString("en"_intern), PoolString("ru"_intern)}) {
                    ASSERT_TRUE(_game->SetLanguage(language));
                    ForEachTableWindow([&](const MatrixWindow& window) {
                        SCOPED_TRACE(Format("{} {} {}{}", shown.step, language.ToStringView(), window.label, _touch ? " touch" : "").c_str());
                        Stand(window);
                        Check(shown.step, window);
                    });
                }
                ASSERT_TRUE(_game->SetLanguage("en"_intern));
                Stand(DesignWindowOf(TableShape::Landscape));
                _looked.push_back(shown.step);
            }

            void Check(const String& id, const MatrixWindow& window) {
                const TutorialRunner* runner = CoreManager::GetTutorials().GetRunner();
                ASSERT_NE(runner, nullptr);
                const TutorialStep* step = runner->GetStep();
                ASSERT_NE(step, nullptr);
                Scene* scene = TableScene();
                ASSERT_NE(scene, nullptr);
                const Optional<Rect> target = FindTutorialTargetRect(*scene, step->target, *_tutorial, _scratch);
                ASSERT_TRUE(target.has_value()) << "the target is not there";
                EXPECT_GE(target->x, -kSlack);
                EXPECT_GE(target->y, -kSlack);
                EXPECT_LE(target->x + target->w, window.outputWidth + kSlack);
                EXPECT_LE(target->y + target->h, window.outputHeight + kSlack);

                const auto canvas = Canvas("TutorialScreen");
                ASSERT_TRUE(canvas);
                ASSERT_TRUE(canvas->_visible);
                const UICanvasResolved& resolved = canvas->GetLayout().GetResolved();
                const Rect& laid = Require(Element("TutorialScreen", "TutorialPlate")).rect;
                const Rect plate = resolved.transform.ToOutput(laid.x, laid.y, laid.w, laid.h);
                if (Intersects(plate, *target)) {
                    EXPECT_TRUE(MayCoverTheTarget(id, window)) << "the plate lies on the target";
                    _targetsCovered += MayCoverTheTarget(id, window) ? 1 : 0;
                }
                const Rect box = BoundsOf(_table->GetLayout(), SlotRole::HandTile, _table->GetLayout().viewer);
                if (IsOneOf(id, kStepsAboutTheHand) && Intersects(plate, scene->GetViewTransform().ToOutput(box.x, box.y, box.w, box.h))) {
                    EXPECT_TRUE(MayCoverTheHand(id, window)) << "the plate lies on the viewer's hand";
                    _handsCovered += MayCoverTheHand(id, window) ? 1 : 0;
                }
                if (id == "declare") {
                    ExpectTheDeclareCaptionIsWhole();
                }

                const UIElement& text = Require(Element("TutorialScreen", "TutorialText"));
                EXPECT_TRUE(text.CheckContent(text.rect.w, text.rect.h, resolved.scale).fits) << "the text is cut";
                for (const char* name : {"TutorialNext", "TutorialSkip"}) {
                    const UIElement& button = Require(Element("TutorialScreen", name));
                    if (!step->confirm && StringView(name) == "TutorialNext") {
                        EXPECT_FALSE(button.style.visible);
                        continue;
                    }
                    ASSERT_FALSE(button.rect.IsEmpty()) << name;
                    EXPECT_GE(eastl::min(button.rect.w, button.rect.h) * resolved.scale / window.pixelDensity, EngineTouchMinimum() - 0.01f) << name;
                    EXPECT_TRUE(button.CheckContent(button.rect.w, button.rect.h, resolved.scale).fits) << name << " cuts its word";
                }
            }

            /// The step asks for the switch by its word, so the word has to be on it
            void ExpectTheDeclareCaptionIsWhole() {
                const char* actions = Require(Canvas("Actions"))._visible ? "Actions" : "ActionsCompact";
                const UIElement& caption = Require(Element(actions, "DeclareCaption"));
                ASSERT_FALSE(caption.rect.IsEmpty()) << actions;
                EXPECT_TRUE(caption.CheckContent(caption.rect.w, caption.rect.h, Canvas(actions)->GetLayout().GetResolved().scale).fits) << actions << " cuts the word of Declare";
            }

            /// The offer and the whole guided hand, every step looked at over the matrix
            void WalkOverTheWindows() {
                ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
                LookAt(State());
                ASSERT_TRUE(ClickPlateButton("TutorialNext"));
                ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
                if (_touch) {
                    Tap(1.0f, 1.0f);  // the felt: from here on the table knows a finger, and the first tap on a tile selects it
                    Frame();
                    ASSERT_TRUE(_table->TapToSelect());
                }
                Walk();
                for (const String& step : StepsOfTheGuidedHand()) {
                    EXPECT_NE(eastl::find(_looked.begin(), _looked.end(), step), _looked.end()) << step.c_str();
                }
                // The named cases still happen: one that is gone is taken out
                EXPECT_GT(_handsCovered, 0);
                EXPECT_GT(_targetsCovered, 0);
            }

            String _scratch;
            Vector<String> _looked;
            int _handsCovered = 0;
            int _targetsCovered = 0;
        };

    }  // namespace

    TEST_F(MahjongTutorialLayoutTest, EveryStepLeavesItsTargetAndTheHandFreeAndIsWholeInEveryWindowByTheMouse) {
        WalkOverTheWindows();
    }

    TEST_F(MahjongTutorialLayoutTest, EveryStepLeavesItsTargetAndTheHandFreeAndIsWholeInEveryWindowByTouch) {
        _touch = true;
        WalkOverTheWindows();
    }

}  // namespace BECore::Mahjong::Tests
