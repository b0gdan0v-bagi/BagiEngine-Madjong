#include <BECore/UI/UIVars.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/MahjongTouchTestSupport.h>

/**
 * The touch size of the shipped scene: every control is a touch target of the engine's minimum in every window of the size matrix.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kEngineTouchMinimum = 32.0f;

        // The Next hand button and the gap of the score table that holds it (the numbers of MahjongHandOver.xml and MahjongHandOverAction.xml;
        // MahjongEndScreenTest holds the files to them), and the ratio of the window scale to the fit of the table that the 32:9 window of the matrix
        // is known to exceed (the largest in a landscape window is 1.42)
        constexpr float kNextHandButtonHeight = 56.0f;
        constexpr float kNextHandGapHeight = 64.0f;
        constexpr float kNextHandPortraitGapHeight = 112.0f;
        constexpr float kLandscapeScaleRatioFloor = 1.4f;

        /// The window of 1280 x 720 pixels, where the view is the output and a canvas of a scene is the view.
        MatrixWindow DesignWindow() {
            MatrixWindow window;
            window.label = "design 1280x720";
            window.outputWidth = kViewWidth;
            window.outputHeight = kViewHeight;
            return window;
        }

        MatrixWindow WindowOf(float width, float height) {
            MatrixWindow window = DesignWindow();
            window.label = Format("{}x{}", static_cast<int>(width), static_cast<int>(height)).c_str();
            window.outputWidth = width;
            window.outputHeight = height;
            return window;
        }

        void ExpectSameRect(const Rect& actual, const Rect& expected, const char* label) {
            EXPECT_NEAR(actual.x, expected.x, 0.01f) << label;
            EXPECT_NEAR(actual.y, expected.y, 0.01f) << label;
            EXPECT_NEAR(actual.w, expected.w, 0.01f) << label;
            EXPECT_NEAR(actual.h, expected.h, 0.01f) << label;
        }

    }  // namespace

    class MahjongTouchSizeTest : public MahjongTableTestBase {};

    TEST_F(MahjongTouchSizeTest, EveryWindowOfTheMatrixIsVisitedOnceWithItsInsets) {
        size_t visited = 0;
        size_t notches = 0;
        size_t sides = 0;
        size_t plain = 0;
        ForEachMatrixWindow([&](const MatrixWindow& window) {
            const UIMatrixCase& matrixCase = BECore::Tests::UILayoutMatrix()[visited];
            EXPECT_EQ(window.label, matrixCase.label);
            EXPECT_EQ(window.outputWidth, matrixCase.context.outputWidth);
            EXPECT_EQ(window.outputHeight, matrixCase.context.outputHeight);
            EXPECT_GT(window.outputWidth, 0.0f);
            EXPECT_GT(window.outputHeight, 0.0f);
            EXPECT_EQ(window.pixelDensity, 1.0f);
            // The label of the matrix names the simulation, so the two are checked against each other
            EXPECT_EQ(window.label.find("notch") != String::npos, window.simulation == SafeAreaSimulation::TopNotch) << window.label.c_str();
            EXPECT_EQ(window.label.find("side insets") != String::npos, window.simulation == SafeAreaSimulation::SideInsets) << window.label.c_str();
            EXPECT_EQ(window.HasInsets(), window.simulation != SafeAreaSimulation::None);
            window.simulation == SafeAreaSimulation::TopNotch ? ++notches : window.simulation == SafeAreaSimulation::SideInsets ? ++sides : ++plain;
            ++visited;
        });
        EXPECT_EQ(visited, BECore::Tests::UILayoutMatrix().size());
        EXPECT_GT(plain, 0u);
        EXPECT_EQ(notches, plain);
        EXPECT_EQ(sides, plain);
    }

    TEST_F(MahjongTouchSizeTest, AWindowTakesTheViewOfItsShapeAndTheHelpersFollowIt) {
        // The view is the scene's pick over the variants of the file: a window at least as tall as wide gets the portrait view, a square too,
        // a landscape one up to 1.55 the narrow view, one of aspect 2 or more the wide view
        for (const MatrixWindow& window : {WindowOf(1280.0f, 720.0f), WindowOf(1600.0f, 1000.0f), WindowOf(1000.0f, 600.0f)}) {
            EXPECT_EQ(ViewOf(window).index, -1) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).width, kViewWidth) << window.label.c_str();
            EXPECT_EQ(ShapeOf(window), TableShape::Landscape) << window.label.c_str();
        }
        for (const MatrixWindow& window : {WindowOf(1024.0f, 768.0f), WindowOf(721.0f, 720.0f), WindowOf(1500.0f, 1000.0f)}) {
            EXPECT_EQ(ViewOf(window).index, 1) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).width, kNarrowViewWidth) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).height, kNarrowViewHeight) << window.label.c_str();
            EXPECT_EQ(ShapeOf(window), TableShape::Narrow) << window.label.c_str();
        }
        for (const MatrixWindow& window : {WindowOf(2560.0f, 1080.0f), WindowOf(2000.0f, 1000.0f), WindowOf(915.0f, 330.0f)}) {
            EXPECT_EQ(ViewOf(window).index, 2) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).width, kWideViewWidth) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).height, kViewHeight) << window.label.c_str();
            EXPECT_EQ(ShapeOf(window), TableShape::Wide) << window.label.c_str();
        }
        for (const MatrixWindow& window : {WindowOf(720.0f, 1280.0f), WindowOf(480.0f, 480.0f), WindowOf(390.0f, 844.0f)}) {
            EXPECT_EQ(ViewOf(window).index, 0) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).width, kPortraitViewWidth) << window.label.c_str();
            EXPECT_EQ(ViewOf(window).height, kPortraitViewHeight) << window.label.c_str();
            EXPECT_EQ(ShapeOf(window), TableShape::Portrait) << window.label.c_str();
        }
        // The fit, the layout and the layout context are those of that view; the matrix has windows of both shapes
        const MatrixWindow tall = WindowOf(360.0f, 800.0f);
        EXPECT_FLOAT_EQ(TableFit(tall).scale, 360.0f / kPortraitViewWidth);
        EXPECT_FLOAT_EQ(TableFit(tall).scale, FitScale(tall.outputWidth, tall.outputHeight, kPortraitViewWidth, kPortraitViewHeight));
        EXPECT_EQ(ContextOf(tall).sceneViewWidth, kPortraitViewWidth);
        EXPECT_EQ(ContextOf(tall).sceneViewHeight, kPortraitViewHeight);
        EXPECT_EQ(MakeWorstCaseTableLayout(0, tall).shape, TableShape::Portrait);
        EXPECT_EQ(MakeWorstCaseTableLayout(0, WindowOf(1280.0f, 720.0f)).shape, TableShape::Landscape);
        EXPECT_EQ(MakeWorstCaseTableLayout(0, WindowOf(2560.0f, 1080.0f)).shape, TableShape::Wide);
        EXPECT_EQ(MakeWorstCaseTableLayout(0, WindowOf(1024.0f, 768.0f)).shape, TableShape::Narrow);
        EXPECT_EQ(DesignWindowOf(TableShape::Narrow).outputHeight, kNarrowViewHeight);
        EXPECT_EQ(DesignWindowOf(TableShape::Wide).outputWidth, kWideViewWidth);
        EXPECT_EQ(DesignWindowOf(TableShape::Portrait).outputHeight, kPortraitViewHeight);
        size_t portraitMatrixWindows = 0;
        size_t portraitPhones = 0;
        ForEachMatrixWindow([&](const MatrixWindow& window) { portraitMatrixWindows += ShapeOf(window) == TableShape::Portrait ? 1 : 0; });
        for (const MatrixWindow& window : PhoneWindows()) {
            portraitPhones += ShapeOf(window) == TableShape::Portrait ? 1 : 0;
        }
        EXPECT_GT(portraitMatrixWindows, 0u);
        EXPECT_EQ(portraitPhones, 2u) << "390 x 844 at 3 and 360 x 640 at 2";
    }

    TEST_F(MahjongTouchSizeTest, ARectOnTheTableIsFoundAndOneOnABarOrOutsideTheViewIsClear) {
        const TableLayout layout = MakeWorstCaseTableLayout();
        ASSERT_FALSE(layout.slots.empty());

        const Rect& slot = layout.slots.front().rect;
        const Rect inside{slot.x + slot.w * 0.5f, slot.y + slot.h * 0.5f, 2.0f, 2.0f};
        const TileSlot* found = FirstSlotUnder(inside, layout);
        ASSERT_NE(found, nullptr);
        EXPECT_TRUE(Intersects(inside, found->rect));

        EXPECT_EQ(FirstSlotUnder({0.0f, -50.0f, kViewWidth, 40.0f}, layout), nullptr);
        EXPECT_EQ(FirstSlotUnder({0.0f, kViewHeight + 10.0f, kViewWidth, 40.0f}, layout), nullptr);
        EXPECT_EQ(FirstSlotUnder({-50.0f, 0.0f, 40.0f, kViewHeight}, layout), nullptr);
        EXPECT_EQ(FirstSlotUnder({kViewWidth + 10.0f, 0.0f, 40.0f, kViewHeight}, layout), nullptr);
        ExpectClearOfTable({0.0f, kViewHeight + 10.0f, kViewWidth, 40.0f}, layout, "a bar under the table");

        EXPECT_FALSE(Intersects({slot.x + slot.w, slot.y, 10.0f, slot.h}, slot));
        EXPECT_TRUE(Intersects({slot.x + slot.w - 1.0f, slot.y, 10.0f, slot.h}, slot));
    }

    TEST_F(MahjongTouchSizeTest, TheWorstCaseLayoutHoldsEveryZoneAtItsCapacity) {
        const TableLayout layout = MakeWorstCaseTableLayout();
        int roles[5] = {};
        for (const TileSlot& slot : layout.slots) {
            ++roles[static_cast<int>(slot.role)];
        }
        EXPECT_EQ(roles[static_cast<int>(SlotRole::HandTile)], kSeatCount * kMaxConcealedTiles);
        EXPECT_EQ(roles[static_cast<int>(SlotRole::MeldTile)], kSeatCount * kMaxMeldTiles);
        EXPECT_EQ(roles[static_cast<int>(SlotRole::BonusTile)], kSeatCount * kMaxBonusTiles);
        EXPECT_EQ(roles[static_cast<int>(SlotRole::DiscardTile)], 100);
        EXPECT_EQ(roles[static_cast<int>(SlotRole::WallStack)], kWallRingCells);
    }

    TEST_F(MahjongTouchSizeTest, ASceneViewCanvasIsItsOwnRectInViewUnitsInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        auto actions = Canvas("Actions");
        ASSERT_TRUE(actions);

        // The row of buttons at the design size: the canvas units are view units and so is the output
        const MatrixWindow design = DesignWindow();
        const UICanvasResolved resolved = LayOutInWindow(*actions, design);
        EXPECT_EQ(resolved.scale, 1.0f);
        const UIElement* row = Element("Actions", "ActionRow");
        ASSERT_NE(row, nullptr);
        ASSERT_FALSE(row->rect.IsEmpty());
        ExpectSameRect(ToView(row->rect, *actions, design), row->rect, "1280x720");

        // The fit of the table scales a SceneView canvas with the table, so the rect stays the same in any window, bars or not
        for (const MatrixWindow& window : {WindowOf(640.0f, 360.0f), WindowOf(480.0f, 480.0f), WindowOf(480.0f, 853.0f), WindowOf(2560.0f, 1080.0f)}) {
            LayOutInWindow(*actions, window);
            const UIElement* narrow = Element("Actions", "ActionRow");
            ASSERT_NE(narrow, nullptr);
            ExpectSameRect(ToView(narrow->rect, *actions, window), narrow->rect, window.label.c_str());
            EXPECT_FLOAT_EQ(actions->GetLayout().GetResolved().scale, TableFit(window).scale) << "a SceneView canvas has the scale of the table's fit";
        }
    }

    TEST_F(MahjongTouchSizeTest, AScreenCanvasIsItsOwnRectAtTheDesignSizeAndScaledByItsOwnScaleElsewhere) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        // Shown by hand, and no draw after it (a draw would hide it again): the cover is a Screen canvas with a floor on its scale
        CoreManager::GetUIVars().Set("handoffSeat"_intern, StringView("Seat 2 (South)"));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        UICanvasComponent::SetVisibleByName(*scene, "Handoff"_intern, true);
        auto cover = Canvas("Handoff");
        ASSERT_TRUE(cover);

        // 1280 x 720, ScaleWithScreen, user scale 1.0: the scale is 1.0 and the canvas is the view
        const MatrixWindow design = DesignWindow();
        const UICanvasResolved resolved = LayOutInWindow(*cover, design, CanvasScaleMode::ScaleWithScreen, 1.0f);
        EXPECT_EQ(resolved.scale, 1.0f);
        const UIElement* reveal = Element("Handoff", "Reveal");
        ASSERT_NE(reveal, nullptr);
        ASSERT_FALSE(reveal->rect.IsEmpty());
        ExpectSameRect(ToView(reveal->rect, *cover, design), reveal->rect, "1280x720");

        // The same canvas at twice the size of the output: the scale is 2 and so is the fit of the table, so the rect is again its own
        const MatrixWindow big = WindowOf(2560.0f, 1440.0f);
        LayOutInWindow(*cover, big, CanvasScaleMode::ScaleWithScreen, 1.0f);
        ExpectSameRect(ToView(Require(Element("Handoff", "Reveal")).rect, *cover, big), Require(Element("Handoff", "Reveal")).rect, "2560x1440");

        // 480 x 480: the floor of the canvas (`minScale` 0.7) is higher than the table's fit (0.375), so the button is bigger in view units
        const MatrixWindow narrow = WindowOf(480.0f, 480.0f);
        const UICanvasResolved floored = LayOutInWindow(*cover, narrow, CanvasScaleMode::ScaleWithScreen, 1.0f);
        const float fit = TableFit(narrow).scale;
        EXPECT_NEAR(floored.scale, 0.7f, 0.001f);
        EXPECT_NEAR(fit, 0.375f, 0.001f);
        const UIElement* narrowReveal = Element("Handoff", "Reveal");
        ASSERT_NE(narrowReveal, nullptr);
        const Rect view = ToView(narrowReveal->rect, *cover, narrow);
        EXPECT_NEAR(view.w, narrowReveal->rect.w * floored.scale / fit, 0.01f);
        EXPECT_NEAR(view.h, narrowReveal->rect.h * floored.scale / fit, 0.01f);
        // And the pixels agree: the button of 56 units is 0.7 x 56 = 39 px high
        EXPECT_NEAR(view.h * fit, narrowReveal->rect.h * floored.scale, 0.01f);
    }

    TEST_F(MahjongTouchSizeTest, TheLoopDropsTheTouchSizeOnlyWhereTheTestAllowsItAndNothingElse) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto actions = Canvas("Actions");
        ASSERT_TRUE(actions);
        // The fullest window of buttons (all claims, three chows, pass), as the screen test has them: all thirteen do not fit a row
        for (const ButtonKind kind :
             {ButtonKind::ClaimMahjong, ButtonKind::ClaimKong, ButtonKind::ClaimPung, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2, ButtonKind::Pass}) {
            const ButtonSpec& spec = SpecOf(kind);
            ASSERT_TRUE(actions->SetElementVisible(PoolString::Intern(spec.element), true)) << spec.element;
        }

        const auto never = [](const MatrixWindow&) { return false; };
        const auto always = [](const MatrixWindow&) { return true; };
        // With the engine's minimum the buttons are too small in the narrow windows, and that is all that is wrong with them
        const auto strict = MatrixFailuresExceptTouchWhere(*actions, kEngineTouchMinimum, never);
        ASSERT_FALSE(strict.empty());
        for (const BECore::Tests::UIMatrixFailure& failure : strict) {
            for (const UILayoutIssue& issue : failure.issues) {
                EXPECT_EQ(issue.kind, UILayoutIssueKind::TouchTargetTooSmall) << failure.label.c_str();
            }
        }
        EXPECT_TRUE(MatrixFailuresExceptTouchWhere(*actions, kEngineTouchMinimum, always).empty());
        // No landscape window of the matrix has small buttons (the narrow view makes the 4:3 and 3:2 windows 33 px or more, the wide and the
        // landscape one are not below 731 x 411 with a bar), so the `false` (no portrait windows) needs nothing dropped; the portrait window with no
        // bar under the table (1:1 at 480 px: 25.5 px) is the one `ActionsMayBeSmall` names
        EXPECT_TRUE(MatrixFailuresExceptTouchWhere(*actions, kEngineTouchMinimum, never, false).empty());
        EXPECT_TRUE(MatrixFailuresExceptTouchWhere(*actions, kEngineTouchMinimum, ActionsMayBeSmall).empty());
        // Dropping them only where `ActionsMayBeSmall` says no leaves the small windows failing
        const auto roomy = [&](const MatrixWindow& window) { return !ActionsMayBeSmall(window); };
        EXPECT_FALSE(MatrixFailuresExceptTouchWhere(*actions, kEngineTouchMinimum, roomy).empty());
        // The canvas keeps what the file declared
        EXPECT_EQ(actions->GetLayout().params.space, CanvasSpace::SceneView);
    }

    // ----- the hint button -----

    TEST_F(MahjongTouchSizeTest, TheHintButtonOfTheTableIsAControlOf56UnitsClearOfTheWorstCaseTableAndNeedsTheCompactRowWhereItIsSmall) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("HintsButton");
        ASSERT_TRUE(canvas);
        ASSERT_TRUE(canvas->SetElementVisible("HintButton"_intern, true));
        Draw();  // the table publishes its regions to the canvas, the button lies in its own
        canvas->UpdateLayout(kViewWidth, kViewHeight);
        const UIElement* button = Element("HintsButton", "HintButton");
        ASSERT_NE(button, nullptr);
        EXPECT_EQ(canvas->GetLayout().params.space, CanvasSpace::SceneView) << "it lies on the table, scaled with it, where `Actions` is";
        EXPECT_FLOAT_EQ(button->rect.h, kActionButtonHeight) << "the same height as the buttons of `Actions`, so the same boundary of the rule";
        // The strip below the waiting row (the band under the viewer's discards in the portrait table, where the button is as high as the
        // buttons of `Actions` there) holds no tile of the worst-case table
        ForEachTableWindow([&](const MatrixWindow& window) {
            LayOutInWindow(*canvas, WithoutInsets(window));
            ASSERT_FALSE(button->rect.IsEmpty()) << window.label.c_str();
            EXPECT_FLOAT_EQ(button->rect.h, ActionButtonHeightFor(ShapeOf(window))) << window.label.c_str();
            ExpectClearOfTable(button->rect, MakeWorstCaseTableLayout(0, window), window.label.c_str());
        });

        // Under the engine's minimum exactly where the buttons of `Actions` are, and there the rule shows the row of `ActionsCompact` with its own
        // hint button (but in the windows that keep `Actions` at the user scale 1.5, which `ActionsMayBeSmall` names)
        const auto never = [](const MatrixWindow&) { return false; };
        const auto strict = MatrixFailuresExceptTouchWhere(*canvas, kEngineTouchMinimum, never);
        ASSERT_FALSE(strict.empty());
        for (const BECore::Tests::UIMatrixFailure& failure : strict) {
            for (const UILayoutIssue& issue : failure.issues) {
                EXPECT_EQ(issue.kind, UILayoutIssueKind::TouchTargetTooSmall) << failure.label.c_str();
            }
        }
        EXPECT_TRUE(MatrixFailuresExceptTouchWhere(*canvas, kEngineTouchMinimum, [](const MatrixWindow& window) { return IsCompactWindow(window); }, false).empty());
        EXPECT_TRUE(MatrixFailuresExceptTouchWhere(*canvas, kEngineTouchMinimum, ActionsMayBeSmall).empty());
    }

    // ----- the New game button of the HUD -----

    TEST_F(MahjongTouchSizeTest, TheNewGameButtonCoversNoTileWhereTheWindowHasNoInsets) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(menu);
        EXPECT_EQ(EngineTouchMinimum(), kEngineTouchMinimum);  // the size of the button is held by the next test
        EXPECT_EQ(menu->GetLayout().params.space, CanvasSpace::Screen) << "the button is in a Screen canvas";
        EXPECT_EQ(menu->GetLayout().params.scaleMode, CanvasScaleMode::ScaleWithScreen);

        size_t checked = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);  // the table as the window draws it (`TableProfileFor`)
            if (window.HasInsets()) {
                return;  // with insets the button lies nearer the table, as the HUD does
            }
            LayOutInWindow(*menu, window, CanvasScaleMode::ScaleWithScreen, 1.0f);
            const UIElement* button = Element("HudMenu", "NewGame");
            ASSERT_NE(button, nullptr);
            ASSERT_FALSE(button->rect.IsEmpty()) << window.label.c_str();
            ExpectClearOfTable(ToView(button->rect, *menu, window), layout, window.label.c_str());
            ++checked;
        });
        EXPECT_GT(checked, 0u);
    }

    TEST_F(MahjongTouchSizeTest, TheRulesAndOptionsButtonsAreTouchTargetsInEveryWindowCoverNoTileWhereThereAreNoInsetsAndNeverTouchTheOthers) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(menu);
        const float minTouch = EngineTouchMinimum();
        const CanvasScaleMode modes[] = {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize};
        const char* const buttons[] = {"Rules", "Options", "NewGame"};

        size_t checked = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);  // the table as the window draws it (`TableProfileFor`)
            for (const CanvasScaleMode mode : modes) {
                for (const float userScale : {1.0f, 1.5f}) {
                    const String label = Format("{} {} x{}", window.label.c_str(), EnumUtils<CanvasScaleMode>::ToString(mode).data(), userScale).c_str();
                    const UICanvasResolved resolved = LayOutInWindow(*menu, window, mode, userScale);
                    for (const char* name : buttons) {
                        const UIElement* button = Element("HudMenu", name);
                        ASSERT_NE(button, nullptr) << name;
                        ASSERT_FALSE(button->rect.IsEmpty()) << label << " " << name;
                        EXPECT_GE(std::min(button->rect.w, button->rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << name << ": a touch target as the user sees it";
                        for (const char* other : buttons) {
                            if (other != name) {
                                EXPECT_FALSE(Intersects(button->rect, Require(Element("HudMenu", other)).rect)) << label << ": " << name << " touches " << other;
                            }
                        }
                        EXPECT_GE(button->rect.x, resolved.contentBounds.x - 0.01f) << label << " " << name;
                        EXPECT_LE(button->rect.x + button->rect.w, resolved.contentBounds.x + resolved.contentBounds.w + 0.01f) << label << " " << name;
                        EXPECT_LE(button->rect.y + button->rect.h, resolved.contentBounds.y + resolved.contentBounds.h + 0.01f) << label << " " << name;
                    }
                    ++checked;
                }
            }
            if (window.HasInsets()) {
                return;  // with insets the buttons lie nearer the table, as the HUD does
            }
            LayOutInWindow(*menu, window, CanvasScaleMode::ScaleWithScreen, 1.0f);
            for (const char* name : {"Rules", "Options", "NewGame"}) {
                ExpectClearOfTable(ToView(Require(Element("HudMenu", name)).rect, *menu, window), layout, window.label.c_str());
            }
        });
        EXPECT_EQ(checked, (BECore::Tests::UILayoutMatrix().size() + PhoneWindows().size() + NarrowWindows().size()) * 6);
    }

    TEST_F(MahjongTouchSizeTest, TheButtonsOfTheReviewBarAreTouchTargetsInEveryWindowInsideTheBarAndNeverTouchEachOther) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto bar = Canvas("ReviewAction");
        ASSERT_TRUE(bar);
        const float minTouch = EngineTouchMinimum();
        const char* const buttons[] = {"ReviewBack", "ReviewNext", "ReviewClose"};
        for (const char* name : buttons) {
            ASSERT_TRUE(bar->SetElementVisible(PoolString::Intern(name), true)) << name;  // the component hides Back and Next on the ends
        }

        size_t checked = 0;
        ForEachMatrixAndNarrowWindow([&](const MatrixWindow& window) {
            for (const float userScale : {1.0f, 1.5f}) {
                const String label = Format("{} x{}", window.label.c_str(), userScale).c_str();
                const UICanvasResolved resolved = LayOutInWindow(*bar, window, CanvasScaleMode::ScaleWithScreen, userScale);
                for (const char* name : buttons) {
                    const UIElement* button = Element("ReviewAction", name);
                    ASSERT_NE(button, nullptr) << name;
                    ASSERT_FALSE(button->rect.IsEmpty()) << label << " " << name;
                    EXPECT_GE(std::min(button->rect.w, button->rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << name << ": a touch target as the user sees it";
                    EXPECT_GE(button->rect.x, resolved.contentBounds.x - 0.01f) << label << " " << name;
                    EXPECT_LE(button->rect.x + button->rect.w, resolved.contentBounds.x + resolved.contentBounds.w + 0.01f) << label << " " << name;
                    EXPECT_LE(button->rect.y + button->rect.h, resolved.contentBounds.y + resolved.contentBounds.h + 0.01f) << label << " " << name;
                    for (const char* other : buttons) {
                        if (other != name) {
                            EXPECT_FALSE(Intersects(button->rect, Require(Element("ReviewAction", other)).rect)) << label << ": " << name << " touches " << other;
                        }
                    }
                }
                ++checked;
            }
        });
        EXPECT_GT(checked, 0u);
    }

    TEST_F(MahjongTouchSizeTest, WhileThePagesAreOpenTheMenuIsHiddenAndItsButtonsLieUnderTheDimOfThePages) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(menu && menu->TakesInput());
        _game->OpenRules();
        Draw();
        auto rules = Canvas("Rules");
        ASSERT_TRUE(rules);
        EXPECT_TRUE(rules->TakesInput());
        EXPECT_FALSE(menu->TakesInput()) << "a hidden canvas takes no input";
        // In the design window the click at the place of either button is the dim's
        const UIElement* dim = Element("Rules", "Dim");
        ASSERT_NE(dim, nullptr);
        for (const char* name : {"Rules", "Options", "NewGame"}) {
            const UIElement* button = Element("HudMenu", name);
            ASSERT_NE(button, nullptr);
            EXPECT_GE(button->rect.x, dim->rect.x) << name;
            EXPECT_LE(button->rect.x + button->rect.w, dim->rect.x + dim->rect.w) << name;
            EXPECT_GE(button->rect.y, dim->rect.y) << name;
            EXPECT_LE(button->rect.y + button->rect.h, dim->rect.y + dim->rect.h) << name;
        }
        ClickElement("HudMenu", "NewGame");
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    // ----- the seat choice -----

    TEST_F(MahjongTouchSizeTest, TheSeatChoiceKeepsItsRowsInsideThePlateAndTheSafeAreaAndEverySegmentIsATouchTargetInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        // The button beside Start, as it is when a saved match is on offer (the HUD test shows it by a real save)
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        UICanvasComponent::SetElementVisibleByName(*scene, "Continue"_intern, true);
        auto setup = Canvas("Setup");
        ASSERT_TRUE(setup);
        EXPECT_EQ(setup->GetLayout().params.space, CanvasSpace::Screen) << "the seat choice is a Screen canvas";
        EXPECT_EQ(setup->GetLayout().params.scaleMode, CanvasScaleMode::ScaleWithScreen);
        EXPECT_GE(setup->GetLayout().params.minScale, 0.6f) << "a floor keeps a 56 unit control above 32 px";
        EXPECT_EQ(setup->GetLayout().params.maxScale, UICanvasScaleParams{}.maxScale) << "no cap of our own: the scale is in output pixels and does not know the density";
        const float minTouch = EngineTouchMinimum();

        const char* const rows[] = {"TitleRow", "SeatRow0", "SeatRow1", "SeatRow2", "SeatRow3", "HandsRow", "RulesRow", "RulesLine", "Start"};
        const char* const segments[] = {"Seat0Person", "Seat0Computer", "Seat1Person", "Seat1Computer", "Seat2Person",    "Seat2Computer", "Seat3Person", "Seat3Computer", "SeatLevel2",
                                        "SeatLevel3",  "Hands16",       "Hands8",      "SetupRules",    "SetupRulesRead", "Continue",      "SetupClose",  "SetupTutorial"};
        const CanvasScaleMode modes[] = {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize};
        const float userScales[] = {1.0f, 1.5f};
        size_t cases = 0;
        ForEachMatrixWindow([&](const MatrixWindow& window) {
            for (const CanvasScaleMode mode : modes) {
                for (const float userScale : userScales) {
                    const String label = Format("{} {} x{}", window.label.c_str(), EnumUtils<CanvasScaleMode>::ToString(mode).data(), userScale).c_str();
                    const UICanvasResolved resolved = LayOutInWindow(*setup, window, mode, userScale);
                    const UIElement* plate = Element("Setup", "Plate");
                    ASSERT_NE(plate, nullptr);
                    ASSERT_FALSE(plate->rect.IsEmpty()) << label;
                    const Rect& safe = resolved.contentBounds;
                    EXPECT_GE(plate->rect.x, safe.x - 0.01f) << label;
                    EXPECT_GE(plate->rect.y, safe.y - 0.01f) << label;
                    EXPECT_LE(plate->rect.x + plate->rect.w, safe.x + safe.w + 0.01f) << label;
                    EXPECT_LE(plate->rect.y + plate->rect.h, safe.y + safe.h + 0.01f) << label;

                    // The rows lie in the plate, one under the other
                    const UIElement* previous = nullptr;
                    for (const char* name : rows) {
                        const UIElement* row = Element("Setup", name);
                        ASSERT_NE(row, nullptr) << name;
                        ASSERT_FALSE(row->rect.IsEmpty()) << label << " " << name << ": nothing gives way, the title included";
                        EXPECT_GE(row->rect.y, plate->rect.y - 0.01f) << label << " " << name;
                        EXPECT_LE(row->rect.y + row->rect.h, plate->rect.y + plate->rect.h + 0.01f) << label << " " << name;
                        if (previous != nullptr) {
                            EXPECT_GE(row->rect.y, previous->rect.y + previous->rect.h - 0.01f) << label << " " << name << " overlaps the row above";
                        }
                        previous = row;
                    }
                    // Every segment lies in the plate and is a touch target as the user sees it
                    for (const char* name : segments) {
                        const UIElement* segment = Element("Setup", name);
                        ASSERT_NE(segment, nullptr) << name;
                        ASSERT_FALSE(segment->rect.IsEmpty()) << label << " " << name;
                        EXPECT_GE(segment->rect.x, plate->rect.x - 0.01f) << label << " " << name;
                        EXPECT_LE(segment->rect.x + segment->rect.w, plate->rect.x + plate->rect.w + 0.01f) << label << " " << name;
                        EXPECT_GE(std::min(segment->rect.w, segment->rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << name;
                    }
                    const UIElement* start = Element("Setup", "Start");
                    ASSERT_NE(start, nullptr);
                    EXPECT_GE(start->rect.h * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " Start";
                    const UIElement* proceed = Element("Setup", "Continue");
                    ASSERT_NE(proceed, nullptr);
                    EXPECT_LE(proceed->rect.x + proceed->rect.w, start->rect.x + 0.01f) << label << ": Continue and Start do not overlap";
                    ++cases;
                }
            }
        });
        EXPECT_EQ(cases, BECore::Tests::UILayoutMatrix().size() * std::size(modes) * std::size(userScales));
    }

    TEST_F(MahjongTouchSizeTest, TheSeatChoiceIsMainsAnatomyWhereThereIsRoomAndKeepsItsTitleInAShortCanvas) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        auto setup = Canvas("Setup");
        ASSERT_TRUE(setup);

        // The design size: every part reaches the height the file gives it, a group is its caption and its rows, and the plate is its padding,
        // its parts and the gaps between them
        LayOutInWindow(*setup, DesignWindow());
        const auto element = [&](const char* name) -> const UIElement& { return Require(Element("Setup", name)); };
        const auto height = [&](const char* name) { return element(name).rect.h; };
        const auto maxHeight = [&](const char* name) { return Require(element(name).style.rect.maxHeight).value; };
        for (const char* name : {"Plate", "TitleRow", "SeatsGroup", "MatchGroup", "SeatRow0", "SeatRow1", "SeatRow2", "SeatRow3", "HandsRow", "RulesRow", "ButtonRow"}) {
            EXPECT_NEAR(height(name), maxHeight(name), 0.01f) << name;
        }
        for (const char* name : {"SeatsCaptionRow", "MatchCaptionRow", "RulesLine"}) {
            EXPECT_NEAR(height(name), element(name).style.rect.height.value, 0.01f) << name;
        }
        EXPECT_NEAR(height("Start"), height("ButtonRow"), 0.01f) << "Start fills its row";
        EXPECT_NEAR(height("SeatsGroup"), height("SeatsCaptionRow") + height("SeatRow0") + height("SeatRow1") + height("SeatRow2") + height("SeatRow3"), 0.01f);
        EXPECT_NEAR(height("MatchGroup"), height("MatchCaptionRow") + height("HandsRow") + height("RulesRow") + height("RulesLine"), 0.01f);
        const UIStackSpec& stack = element("Plate").style.stack;
        const auto parts = {"TitleRow", "SeatsGroup", "MatchGroup", "StartGap", "ButtonRow"};
        float filled = stack.padding.top + stack.padding.bottom + stack.spacing * static_cast<float>(parts.size() - 1);
        for (const char* name : parts) {
            filled += height(name);
        }
        EXPECT_NEAR(height("Plate"), filled, 0.01f);
        const float captionWidth = element("SeatCaption0").style.rect.width.value;
        EXPECT_NEAR(element("SeatCaption0").rect.w, captionWidth, 0.01f);

        // A canvas of 320 units (a 480 px window at the user scale 1.5): the title stays (the rows still leave it its share),
        // the captions are narrower, the plate has the whole safe width
        const MatrixWindow tight = WindowOf(480.0f, 480.0f);
        LayOutInWindow(*setup, tight, CanvasScaleMode::ConstantPixelSize, 1.5f);
        EXPECT_FALSE(Require(Element("Setup", "Title")).rect.IsEmpty());
        EXPECT_LT(element("SeatCaption0").rect.w, captionWidth);
        EXPECT_NEAR(Require(Element("Setup", "Plate")).rect.w, setup->GetLayout().GetResolved().contentBounds.w, 0.01f);
        for (const char* row : {"SeatRow0", "HandsRow", "RulesRow", "RulesLine", "SetupRules", "SetupRulesRead", "Start"}) {
            EXPECT_GT(Require(Element("Setup", row)).rect.h, 0.0f) << row << ": nothing is dropped";
        }
        EXPECT_TRUE(Require(Element("Setup", "SeatsCaptionRow")).rect.IsEmpty()) << "the captions of the groups give their room to the rows here";
    }

    TEST_F(MahjongTouchSizeTest, TheHomeScreenKeepsItsButtonsAroundTheCentredTableInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        _game->OpenHome();
        Draw();
        auto home = Canvas("Home");
        ASSERT_TRUE(home);
        EXPECT_EQ(home->GetLayout().params.space, CanvasSpace::Screen);
        EXPECT_GE(home->GetLayout().params.minScale, 0.6f) << "a floor keeps a 56 unit control above 33 px";
        const float minTouch = EngineTouchMinimum();

        const CanvasScaleMode modes[] = {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize};
        const float userScales[] = {1.0f, 1.5f};
        size_t withStage = 0;
        // The state of a saved match is what the HUD shows while there is one (`MahjongHomeTest` does it with a real save)
        for (const bool saved : {false, true}) {
            ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomePlay"_intern, !saved));
            ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomeContinue"_intern, saved));
            ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomePlaySmall"_intern, saved));
            const char* const large = saved ? "HomeContinue" : "HomePlay";
            Vector<const char*> names{large, "HomeSetup", "HomeOnline", "HomeLearn", "HomePractice", "HomeRules", "HomeStats", "HomeOptions"};
            if (saved) {
                names.push_back("HomePlaySmall");
            }
            ForEachTableWindow([&](const MatrixWindow& window) {
                for (const CanvasScaleMode mode : modes) {
                    for (const float userScale : userScales) {
                        const String label = Format("{} {} x{}{}", window.label.c_str(), EnumUtils<CanvasScaleMode>::ToString(mode).data(), userScale, saved ? " saved" : "").c_str();
                        const UICanvasResolved resolved = LayOutInWindow(*home, window, mode, userScale);
                        const Rect& safe = resolved.contentBounds;
                        const float middle = safe.x + safe.w * 0.5f;
                        EXPECT_TRUE(Require(Element("Home", saved ? "HomePlay" : "HomeContinue")).rect.IsEmpty()) << label << ": the other large button is hidden";
                        EXPECT_EQ(Require(Element("Home", "HomePlaySmall")).rect.IsEmpty(), !saved) << label;

                        const Rect stage = Require(Element("Home", "Stage")).rect;
                        const Rect primary = Require(Element("Home", large)).rect;
                        EXPECT_NEAR(primary.x + primary.w * 0.5f, middle, 0.5f) << label << ": the large button is in the middle";
                        if (!stage.IsEmpty()) {
                            ++withStage;
                            EXPECT_NEAR(stage.x + stage.w * 0.5f, middle, 0.5f) << label << ": the table is in the middle";
                            EXPECT_GT(stage.w * stage.h, primary.w * primary.h) << label << ": the table is the largest thing";
                        }
                        for (size_t i = 0; i < names.size(); ++i) {
                            const Rect rect = Require(Element("Home", names[i])).rect;
                            ASSERT_FALSE(rect.IsEmpty()) << label << " " << names[i] << ": no button is dropped";
                            EXPECT_GE(rect.x, safe.x - 0.01f) << label << " " << names[i];
                            EXPECT_GE(rect.y, safe.y - 0.01f) << label << " " << names[i];
                            EXPECT_LE(rect.x + rect.w, safe.x + safe.w + 0.01f) << label << " " << names[i];
                            EXPECT_LE(rect.y + rect.h, safe.y + safe.h + 0.01f) << label << " " << names[i];
                            EXPECT_GE(std::min(rect.w, rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << names[i];
                            EXPECT_FALSE(Intersects(rect, stage)) << label << " " << names[i] << " would take the drag of the table";
                            if (i > 0) {
                                EXPECT_GT(primary.w * primary.h, rect.w * rect.h) << label << " " << names[i] << " is not smaller than the large button";
                            }
                            for (size_t j = i + 1; j < names.size(); ++j) {
                                EXPECT_FALSE(Intersects(rect, Require(Element("Home", names[j])).rect)) << label << " " << names[i] << " over " << names[j];
                            }
                        }
                    }
                }
            });
        }
        EXPECT_GT(withStage, 0u);
    }

    TEST_F(MahjongTouchSizeTest, TheHomeScreenGroupsItsButtonsByMeaningAroundTheTableAtTheDesignSizes) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        Draw();
        auto home = Canvas("Home");
        ASSERT_TRUE(home);
        const auto rectOf = [&](const char* name) { return Require(Element("Home", name)).rect; };
        const auto bottom = [](const Rect& rect) { return rect.y + rect.h; };
        const auto right = [](const Rect& rect) { return rect.x + rect.w; };

        LayOutInWindow(*home, DesignWindowOf(TableShape::Landscape));
        Rect stage = rectOf("Stage");
        EXPECT_FALSE(rectOf("TitleRow").IsEmpty());
        EXPECT_LE(bottom(rectOf("TitleRow")), stage.y + 0.01f);
        for (const char* name : {"HomeLearn", "HomePractice", "HomeRules"}) {
            EXPECT_LE(right(rectOf(name)), stage.x + 0.01f) << name << " is left of the table";
        }
        for (const char* name : {"HomeStats", "HomeOptions"}) {
            EXPECT_GE(rectOf(name).x, right(stage) - 0.01f) << name << " is right of the table";
        }
        for (const char* name : {"HomeSetup", "HomePlay", "HomeOnline"}) {
            EXPECT_GE(rectOf(name).y, bottom(stage) - 0.01f) << name << " is under the table";
        }
        EXPECT_LE(right(rectOf("HomeSetup")), rectOf("HomePlay").x + 0.01f);
        EXPECT_GE(rectOf("HomeOnline").x, right(rectOf("HomePlay")) - 0.01f);
        for (const char* group : {"LearnGroup", "PlayGroup", "AppGroup"}) {
            const Rect rect = rectOf(group);
            EXPECT_GT(stage.w * stage.h, rect.w * rect.h) << group;
        }
        const Rect motif = rectOf("StageMotif");
        EXPECT_NEAR(motif.w, motif.h, 0.01f) << "the motif is square";
        EXPECT_LE(motif.h, stage.h + 0.01f);
        EXPECT_GE(rectOf("HomePlay").h, 88.0f) << "the large button is large where there is room";

        LayOutInWindow(*home, DesignWindowOf(TableShape::Portrait));
        stage = rectOf("Stage");
        EXPECT_GT(stage.h, 0.0f);
        for (const char* name : {"HomeLearn", "HomePractice", "HomeRules"}) {
            EXPECT_LE(bottom(rectOf(name)), stage.y + 0.01f) << name << " is over the table";
            EXPECT_NEAR(rectOf(name).y, rectOf("HomeLearn").y, 0.01f) << name << ": one row";
        }
        const Rect play = rectOf("HomePlay");
        EXPECT_GE(play.y, bottom(stage) - 0.01f);
        EXPECT_LE(play.y - bottom(stage), 8.01f) << "the large button is right under the table";
        for (const char* name : {"HomeSetup", "HomeOnline"}) {
            EXPECT_GE(rectOf(name).y, bottom(play) - 0.01f) << name;
        }
        for (const char* name : {"HomeStats", "HomeOptions"}) {
            EXPECT_GE(rectOf(name).y, bottom(rectOf("HomeSetup")) - 0.01f) << name << " is in the last row";
            EXPECT_NEAR(rectOf(name).y, rectOf("HomeStats").y, 0.01f) << name << ": one row";
        }
    }

    TEST_F(MahjongTouchSizeTest, TheButtonsOfThePageOptionsAreOneRowAndRulesGivesWayToThePagesOfTheRules) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        ASSERT_TRUE(ClickElement("HudMenu", "Options"));
        EXPECT_TRUE(_game->IsOptionsOpen());
        Draw();
        auto options = Canvas("Options");
        ASSERT_TRUE(options);

        ForEachMatrixWindow([&](const MatrixWindow& window) {
            LayOutInWindow(*options, window);
            const UIElement* rules = Element("Options", "OptionsRules");
            const UIElement* practice = Element("Options", "OptionsPractice");
            const UIElement* stats = Element("Options", "OptionsStats");
            const UIElement* back = Element("Options", "Back");
            const UIElement* plate = Element("Options", "Plate");
            ASSERT_TRUE(rules != nullptr && practice != nullptr && stats != nullptr && back != nullptr && plate != nullptr);
            const bool narrow = stats->rect.IsEmpty();  // then the statistics have a row of their own
            if (narrow) {
                stats = Element("Options", "OptionsStatsNarrow");
                ASSERT_NE(stats, nullptr);
                EXPECT_LE(stats->rect.y + stats->rect.h, back->rect.y + 0.01f) << window.label.c_str();
            }
            for (const UIElement* other : {practice, back}) {
                EXPECT_NEAR(rules->rect.y, other->rect.y, 0.01f) << window.label.c_str() << ": one row";
                EXPECT_NEAR(rules->rect.h, other->rect.h, 0.01f) << window.label.c_str();
            }
            if (!narrow) {
                EXPECT_NEAR(rules->rect.y, stats->rect.y, 0.01f) << window.label.c_str() << ": one row";
            }
            EXPECT_FALSE(Intersects(rules->rect, practice->rect)) << window.label.c_str();
            EXPECT_FALSE(Intersects(practice->rect, stats->rect)) << window.label.c_str();
            EXPECT_FALSE(Intersects(stats->rect, back->rect)) << window.label.c_str();
            EXPECT_FALSE(Intersects(practice->rect, back->rect)) << window.label.c_str();
            EXPECT_GE(rules->rect.x, plate->rect.x - 0.01f) << window.label.c_str();
            EXPECT_LE(back->rect.x + back->rect.w, plate->rect.x + plate->rect.w + 0.01f) << window.label.c_str();
        });

        // Rules closes the page and opens the rules on their first page; with the page closed it is out of date
        Draw();
        ASSERT_TRUE(ClickElement("Options", "OptionsRules"));
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_TRUE(_game->IsRulesOpen());
        _game->CloseRules();
        _game->OpenSetup();
        EmitAction("MahjongRules");
        EXPECT_FALSE(_game->IsRulesOpen()) << "under the dim of Setup the button of the HUD cannot be pressed: the action is out of date";
    }

    TEST_F(MahjongTouchSizeTest, TheSeatChoiceDimsTheWholeWindowAndTheNewGameButtonUnderItTakesNoClick) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        auto setup = Canvas("Setup");
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(setup && menu);
        ASSERT_TRUE(menu->TakesInput()) << "the HUD button is shown while the seat choice is open";

        // In every window the dim (the whole window, bars included) covers the New game button, which lies on a bar in a narrow window
        ForEachMatrixWindow([&](const MatrixWindow& window) {
            LayOutInWindow(*setup, window);
            LayOutInWindow(*menu, window);
            const UIElement* dim = Element("Setup", "Dim");
            const UIElement* button = Element("HudMenu", "NewGame");
            ASSERT_TRUE(dim != nullptr && button != nullptr);
            const Rect dimOutput = setup->GetLayout().GetResolved().transform.ToOutput(dim->rect.x, dim->rect.y, dim->rect.w, dim->rect.h);
            const Rect buttonOutput = menu->GetLayout().GetResolved().transform.ToOutput(button->rect.x, button->rect.y, button->rect.w, button->rect.h);
            EXPECT_LE(dimOutput.x, 0.01f) << window.label.c_str();
            EXPECT_LE(dimOutput.y, 0.01f) << window.label.c_str();
            EXPECT_GE(dimOutput.x + dimOutput.w, window.outputWidth - 0.01f) << window.label.c_str();
            EXPECT_GE(dimOutput.y + dimOutput.h, window.outputHeight - 0.01f) << window.label.c_str();
            EXPECT_GE(buttonOutput.x, dimOutput.x - 0.01f) << window.label.c_str();
            EXPECT_LE(buttonOutput.x + buttonOutput.w, dimOutput.x + dimOutput.w + 0.01f) << window.label.c_str();
            EXPECT_GE(buttonOutput.y, dimOutput.y - 0.01f) << window.label.c_str();
            EXPECT_LE(buttonOutput.y + buttonOutput.h, dimOutput.y + dimOutput.h + 0.01f) << window.label.c_str();
        });

        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        const SeatSetup pending = MahjongHudComponent::GetActive()->PendingSeats();
        ASSERT_EQ(pending[2], SeatKind::Person);
        ASSERT_TRUE(OnScreen("HudMenu", "NewGame"));
        ClickElement("HudMenu", "NewGame");
        EXPECT_TRUE(Require(Canvas("Setup")).TakesInput());
        EXPECT_EQ(MahjongHudComponent::GetActive()->PendingSeats(), pending) << "New game would have opened the panel again from the seats of the game";
    }

    // ----- the Next hand button of the score table -----

    TEST_F(MahjongTouchSizeTest, TheNextHandButtonIsATouchTargetInEveryWindowAndLiesInTheGapOfThePlateAndCoversNoTile) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        Draw();
        auto plate = Canvas("HandOver");
        auto action = Canvas("HandOverAction");
        ASSERT_TRUE(plate && action);
        ASSERT_TRUE(plate->TakesInput() && action->TakesInput());
        EXPECT_EQ(action->GetLayout().params.space, CanvasSpace::Screen);
        EXPECT_EQ(action->GetLayout().params.scaleMode, CanvasScaleMode::ScaleWithScreen);
        EXPECT_GE(action->GetLayout().params.minScale, 0.6f) << "the floor that keeps the 56 unit button a touch target";
        EXPECT_EQ(EngineTouchMinimum(), kEngineTouchMinimum);
        const UIElement* declared = Element("HandOverAction", "Buttons");  // the row of the buttons is the root's child
        ASSERT_NE(declared, nullptr);
        EXPECT_TRUE(declared->ignoreSafeArea) << "a notch or side insets do not move the button off its gap";

        // The parts of the plate that carry text: the button covers none of them (the gap and the two gaps of 8 around it are free)
        const char* const kTexts[] = {"Headline", "ScoreHeader", "SeatRow0", "SeatRow1", "SeatRow2", "SeatRow3", "WinTiles", "Lines", "HandCoachRow", "Summary"};
        ASSERT_TRUE(plate->SetElementVisible("WinTiles"_intern, true));  // the row of tiles of a win: the nearest thing under the gap
        ASSERT_TRUE(plate->SetElementVisible("HandCoachRow"_intern, true));
        size_t checked = 0;
        size_t inTheGap = 0;
        size_t inThePortraitGap = 0;
        float tallestInTheGap = 0.0f;
        float tallestInThePortraitGap = 0.0f;
        ForEachTableWindow([&](const MatrixWindow& window) {
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);  // the table as the window draws it (`TableProfileFor`)
            // The plate (SceneView) and the button (Screen, ScaleWithScreen, user scale 1.0), both in view units of the table
            LayOutInWindow(*plate, window);
            const UIElement* plateElement = Element("HandOver", "Plate");
            ASSERT_TRUE(plateElement != nullptr);
            ASSERT_FALSE(plateElement->rect.IsEmpty()) << window.label.c_str();
            const Rect plateRect = ToView(plateElement->rect, *plate, window);
            Vector<Rect> texts;
            for (const char* name : kTexts) {
                const UIElement* element = Element("HandOver", name);
                ASSERT_NE(element, nullptr) << name;
                texts.push_back(ToView(element->rect, *plate, window));
            }

            LayOutInWindow(*action, window, CanvasScaleMode::ScaleWithScreen, 1.0f);
            const UIElement* button = Element("HandOverAction", "NextHand");
            ASSERT_NE(button, nullptr);
            ASSERT_FALSE(button->rect.IsEmpty()) << window.label.c_str();
            const Rect buttonRect = ToView(button->rect, *action, window);

            // In the middle of the window, in the gap of the plate: inside the plate's width and touching no text of it
            const bool portrait = ShapeOf(window) == TableShape::Portrait;
            EXPECT_GE(buttonRect.x, plateRect.x) << window.label.c_str();
            EXPECT_LE(buttonRect.x + buttonRect.w, plateRect.x + plateRect.w) << window.label.c_str();
            for (size_t i = 0; i < texts.size(); ++i) {
                EXPECT_FALSE(Intersects(buttonRect, texts[i])) << window.label.c_str() << ": the button covers " << kTexts[i];
            }
            EXPECT_NEAR(buttonRect.x + buttonRect.w * 0.5f, DesignWidthOf(ShapeOf(window)) * 0.5f, 0.01f) << window.label.c_str() << ": centred across the table";
            float& tallest = portrait ? tallestInThePortraitGap : tallestInTheGap;
            tallest = std::max(tallest, buttonRect.h);
            ++(portrait ? inThePortraitGap : inTheGap);

            // Inside the window (the validator says the same for every mode and user scale)
            const Rect output = action->GetLayout().GetResolved().transform.ToOutput(button->rect.x, button->rect.y, button->rect.w, button->rect.h);
            EXPECT_GE(output.x, -0.01f) << window.label.c_str();
            EXPECT_GE(output.y, -0.01f) << window.label.c_str();
            EXPECT_LE(output.x + output.w, window.outputWidth + 0.01f) << window.label.c_str();
            EXPECT_LE(output.y + output.h, window.outputHeight + 0.01f) << window.label.c_str();
            // A touch target as the user sees it (the same rule as New game)
            EXPECT_GE(std::min(output.w, output.h) / window.pixelDensity, EngineTouchMinimum() - 0.01f) << window.label.c_str();

            // The button has ignoreSafeArea, so no inset moves it: every window is checked against the hands, insets included. The plate of
            // the portrait table lies over the middle of the view, where the viewer's discards are: it covers them on purpose, so only the hands count there
            for (const TileSlot& slot : layout.slots) {
                if (portrait && slot.role != SlotRole::HandTile && slot.role != SlotRole::MeldTile && slot.role != SlotRole::BonusTile) {
                    continue;
                }
                EXPECT_FALSE(Intersects(buttonRect, slot.rect)) << window.label.c_str() << ": the button covers role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index "
                                                                << slot.index;
            }
            ++checked;
        });
        EXPECT_GT(checked, 0u);
        EXPECT_GT(inTheGap, 0u);
        EXPECT_GT(inThePortraitGap, 0u);
        // The tallest the button gets in a landscape window of the matrix (32:9, where the window scale outgrows the fit of the table) is what the
        // gap of 64 and the two gaps of 8 around it hold
        EXPECT_GT(tallestInTheGap, kNextHandButtonHeight * kLandscapeScaleRatioFloor) << "the matrix has a 32:9 window";
        EXPECT_LE(tallestInTheGap, kNextHandGapHeight + 2.0f * kModalGap);
        // In a portrait window the scale of the window reaches 1.6 times the table's (the 1:1 window of 480 px, where the floor of the canvas holds):
        // the gap of 112 and the two gaps of 8 hold it
        EXPECT_GT(tallestInThePortraitGap, kNextHandButtonHeight * kLandscapeScaleRatioFloor) << "the matrix has a 1:1 window of 480 px";
        EXPECT_LE(tallestInThePortraitGap, kNextHandPortraitGapHeight + 2.0f * kModalGap);
    }

    TEST_F(MahjongTouchSizeTest, TheReviewButtonStandsBesideNextHandInTheGapAsATouchTargetInEveryWindowAndTheTwoNeverTouch) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        Draw();
        auto plate = Canvas("HandOver");
        auto action = Canvas("HandOverAction");
        ASSERT_TRUE(plate && action);
        ASSERT_TRUE(plate->SetElementVisible("WinTiles"_intern, true));
        ASSERT_TRUE(plate->SetElementVisible("HandCoachRow"_intern, true));
        const char* const kTexts[] = {"Headline", "ScoreHeader", "SeatRow0", "SeatRow1", "SeatRow2", "SeatRow3", "WinTiles", "Lines", "HandCoachRow", "Summary"};

        size_t checked = 0;
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            ASSERT_TRUE(_game->SetLanguage(language));
            Draw();
            ASSERT_TRUE(action->SetElementVisible("ReviewHand"_intern, true));  // the component shows it where the game offers a review
            ForEachTableWindow([&](const MatrixWindow& window) {
                const TableLayout layout = MakeWorstCaseTableLayout(0, window);
                LayOutInWindow(*plate, window);
                const Rect plateRect = ToView(Require(Element("HandOver", "Plate")).rect, *plate, window);
                LayOutInWindow(*action, window, CanvasScaleMode::ScaleWithScreen, 1.0f);
                const UIElement* next = Element("HandOverAction", "NextHand");
                const UIElement* review = Element("HandOverAction", "ReviewHand");
                ASSERT_TRUE(next != nullptr && review != nullptr);
                ASSERT_FALSE(review->rect.IsEmpty()) << window.label.c_str();
                const Rect nextRect = ToView(next->rect, *action, window);
                const Rect reviewRect = ToView(review->rect, *action, window);

                EXPECT_FALSE(Intersects(next->rect, review->rect)) << window.label.c_str() << ": the two buttons touch";
                EXPECT_LT(next->rect.x + next->rect.w, review->rect.x) << window.label.c_str() << ": Review is right of Next hand";
                EXPECT_EQ(next->rect.w, 176.0f) << window.label.c_str() << ": Next hand keeps its size";
                EXPECT_EQ(review->rect.h, next->rect.h) << window.label.c_str();
                EXPECT_NEAR((nextRect.x + reviewRect.x + reviewRect.w) * 0.5f, DesignWidthOf(ShapeOf(window)) * 0.5f, 0.01f) << window.label.c_str() << ": the two stand as a group across the table";
                for (const Rect& rect : {nextRect, reviewRect}) {
                    EXPECT_GE(rect.x, plateRect.x) << window.label.c_str();
                    EXPECT_LE(rect.x + rect.w, plateRect.x + plateRect.w) << window.label.c_str();
                    for (const char* name : kTexts) {
                        EXPECT_FALSE(Intersects(rect, ToView(Require(Element("HandOver", name)).rect, *plate, window))) << window.label.c_str() << ": a button covers " << name;
                    }
                    for (const TileSlot& slot : layout.slots) {
                        // The plate covers the discards and the wall on purpose (so does the group of buttons); no hand, meld or bonus tile
                        if (slot.role != SlotRole::HandTile && slot.role != SlotRole::MeldTile && slot.role != SlotRole::BonusTile) {
                            continue;
                        }
                        EXPECT_FALSE(Intersects(rect, slot.rect)) << window.label.c_str() << ": a button covers role " << static_cast<int>(slot.role) << " seat " << slot.seat;
                    }
                }
                for (const UIElement* button : {next, review}) {
                    const Rect output = action->GetLayout().GetResolved().transform.ToOutput(button->rect.x, button->rect.y, button->rect.w, button->rect.h);
                    EXPECT_GE(output.x, -0.01f) << window.label.c_str();
                    EXPECT_LE(output.x + output.w, window.outputWidth + 0.01f) << window.label.c_str();
                    EXPECT_GE(std::min(output.w, output.h) / window.pixelDensity, EngineTouchMinimum() - 0.01f) << window.label.c_str() << " " << button->name.ToStringView().data();
                }
                ++checked;
            });
        });
        EXPECT_GT(checked, 0u);
    }

    // ----- the action buttons in the narrow windows -----

    class MahjongCompactRowTest : public MahjongTouchSizeTest {
    protected:
        /// Shows the buttons of `kinds` (with their pictures) in the compact canvas and no others, and the hint button, which ends every set
        /// (the hints offer it in a turn and in a claim window); the canvas is shown by hand.
        void ShowCompactButtons(UICanvasComponent& compact, const Vector<ButtonKind>& kinds) {
            ASSERT_TRUE(compact.SetElementVisible("HintButton"_intern, true));
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonSpec& spec = SpecOf(static_cast<ButtonKind>(i));
                const bool shown = std::find(kinds.begin(), kinds.end(), static_cast<ButtonKind>(i)) != kinds.end();
                ASSERT_TRUE(compact.SetElementVisible(PoolString::Intern(spec.element), shown)) << spec.element;
                for (int t = 0; t < spec.maxTiles; ++t) {
                    ASSERT_TRUE(compact.SetElementVisible(PoolString::Intern(TileImageName(static_cast<ButtonKind>(i), t)), shown));
                }
            }
            MahjongTableComponent::NarrowActionButtons(compact, kinds.size() > static_cast<size_t>(kFullWidthButtons));
        }

        /// `rect` (in the units of the canvas) lies inside the output of `window` once the canvas has been laid out in it.
        static void ExpectInsideTheWindow(UICanvasComponent& canvas, const Rect& rect, const MatrixWindow& window, const String& label) {
            const Rect output = canvas.GetLayout().GetResolved().transform.ToOutput(rect.x, rect.y, rect.w, rect.h);
            EXPECT_GE(output.x, -0.01f) << label;
            EXPECT_GE(output.y, -0.01f) << label;
            EXPECT_LE(output.x + output.w, window.outputWidth + 0.01f) << label;
            EXPECT_LE(output.y + output.h, window.outputHeight + 0.01f) << label;
        }

        /// The buttons and pictures of `kinds`, and the hint button, in the compact canvas laid out in the window lie clear of the table and inside the window.
        void ExpectCompactRowClearOfTheTable(UICanvasComponent& compact, const MatrixWindow& window, const Vector<ButtonKind>& kinds, const TableLayout& layout, float userScale = 1.0f) {
            LayOutInWindow(compact, window, CanvasScaleMode::ScaleWithScreen, userScale);
            // The whole row, all its lines: the stack is as high as it is given, and it lies clear of the table
            const UIElement* row = Element("ActionsCompact", "ActionRow");
            ASSERT_NE(row, nullptr);
            ExpectClearOfTable(ToView(row->rect, compact, window), layout, (Format("{} ActionRow", window.label.c_str())).c_str());
            for (const ButtonKind kind : kinds) {
                const ButtonSpec& spec = SpecOf(kind);
                const UIElement* button = Element("ActionsCompact", spec.element);
                ASSERT_NE(button, nullptr) << spec.element;
                ASSERT_FALSE(button->rect.IsEmpty()) << window.label.c_str() << " " << spec.element;
                const String label = Format("{} {}", window.label.c_str(), spec.element);
                ExpectClearOfTable(ToView(button->rect, compact, window), layout, label.c_str());
                for (int t = 0; t < spec.maxTiles; ++t) {
                    const UIElement* picture = Element("ActionsCompact", TileImageName(kind, t).c_str());
                    ASSERT_NE(picture, nullptr);
                    ExpectClearOfTable(ToView(picture->rect, compact, window), layout, label.c_str());
                }
                // Inside the window (the validator says the same for every mode and user scale)
                ExpectInsideTheWindow(compact, button->rect, window, label);
            }
            // The hint button ends the row in every set
            const UIElement* hint = Element("ActionsCompact", "HintButton");
            ASSERT_NE(hint, nullptr);
            ASSERT_FALSE(hint->rect.IsEmpty()) << window.label.c_str() << " HintButton";
            const String hintLabel = Format("{} HintButton", window.label.c_str());
            ExpectClearOfTable(ToView(hint->rect, compact, window), layout, hintLabel.c_str());
            ExpectInsideTheWindow(compact, hint->rect, window, hintLabel);
        }
    };

    TEST_F(MahjongCompactRowTest, TheCompactActionButtonsLieOnTheBarUnderTheTableInsideTheWindowWhereTheRuleShowsThem) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(compact);
        // Hidden in the file; shown by hand, and no draw after it (a draw would hide it again at the design size)
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*TableScene(), "ActionsCompact"_intern, true));

        size_t checked = 0;
        size_t sideInsets = 0;
        for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
            ASSERT_NO_FATAL_FAILURE(ShowCompactButtons(*compact, kinds));
            for (const MatrixWindow& window : CompactWindows()) {
                const TableLayout layout = MakeWorstCaseTableLayout(0, window);  // the table as the window draws it (the view of its shape)
                // The rule is asked at the user scale of the layout: a bigger scale makes the canvas smaller and the row higher
                for (const float userScale : {1.0f, 1.5f}) {
                    if (!IsCompactWindow(window, userScale)) {
                        continue;
                    }
                    if (window.simulation == SafeAreaSimulation::SideInsets) {
                        ++sideInsets;
                    }
                    // In no window does the compact row lie on a tile: the rule takes the inset the safe area lifts the row by
                    ExpectCompactRowClearOfTheTable(*compact, window, kinds, layout, userScale);
                    ++checked;
                }
            }
        }
        EXPECT_GT(checked, 0u);
        EXPECT_GT(sideInsets, 0u);
    }

    TEST_F(MahjongCompactRowTest, TheRuleIsTheHeightOfTheRowTheFileLaysOutInEveryWindowOfTheMatrixAndTheCompactWindowsAtBothUserScales) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(compact);
        size_t compactWindows = 0;
        // The windows (and user scales) where the rule keeps `Actions` under the minimum, each with its number of simulations
        Map<String, size_t> keptWindows;
        const auto visit = [&](const MatrixWindow& window, bool ofTheMatrix) {
            for (const float userScale : {1.0f, 1.5f}) {
                const UICanvasResolved resolved = LayOutInWindow(*compact, window, CanvasScaleMode::ScaleWithScreen, userScale);
                const UIElement* row = Element("ActionsCompact", "ActionRow");
                ASSERT_NE(row, nullptr);
                const String label = Format("{} x{}", String(window.label.c_str()), userScale);
                // The scale and the row height of the rule are those of the engine's layout of the file
                EXPECT_NEAR(resolved.scale, CompactScale(window.outputWidth, window.outputHeight, userScale, window.pixelDensity), 0.0001f) << label;
                EXPECT_FLOAT_EQ(row->rect.h, CompactRowHeight(window.outputWidth / resolved.scale)) << label;
                // The verdict is the comparison of the bar, less the bottom inset that lifts the row, with that row
                const bool fitsTheBar = BarUnderTableOf(window) - BottomInsetOf(window) >= row->rect.h * resolved.scale;
                EXPECT_EQ(IsCompactWindow(window, userScale), ActionButtonsAreUnderTheMinimum(window) && fitsTheBar) << label;
                if (IsCompactWindow(window, userScale)) {
                    ++compactWindows;
                } else if (ofTheMatrix && ActionButtonsAreUnderTheMinimum(window)) {
                    ++keptWindows[Format("{}x{} x{}", static_cast<int>(window.outputWidth), static_cast<int>(window.outputHeight), userScale > 1.0f ? "1.5" : "1.0").c_str()];
                }
            }
        };
        ForEachMatrixWindow([&](const MatrixWindow& window) { visit(window, true); });
        for (const MatrixWindow& window : CompactWindows()) {
            visit(window, false);  // at the user scale 1.5 the row is higher than the bar: `Actions` stays there, as `ActionsMayBeSmall` says
        }
        EXPECT_GT(compactWindows, 0u);
        // A new window that keeps `Actions` under the minimum has to be named here and in CLAUDE.md: the portrait 480 x 480 at both user scales (no
        // bar under the table), in its three simulations (no insets, a notch, side insets)
        const Map<String, size_t> expectedKept{{"480x480 x1.0", 3u}, {"480x480 x1.5", 3u}};
        EXPECT_EQ(keptWindows, expectedKept);
    }

    TEST_F(MahjongCompactRowTest, InAWindowOutsideTheMatrixEitherActionsStaysOrTheCompactRowIsClearOfTheTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto compact = Canvas("ActionsCompact");
        auto actions = Canvas("Actions");
        ASSERT_TRUE(compact && actions);
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*TableScene(), "ActionsCompact"_intern, true));
        // Windows on both sides of the boundaries of the rule. The narrow view (640 x 428 and the 4:3 and 3:2 windows) has buttons big enough from
        // 640 x 480 up, and a bar under the table that holds the row only in a window that is nearly square: 600 x 580 has such a bar, 600 x 570
        // does not, and 620 x 600 has buttons big enough. 480 x 360 and 500 x 400 are narrow and small but their bar is too low: `Actions` stays
        const MatrixWindow windows[] = {WindowOf(731.0f, 411.0f), WindowOf(720.0f, 405.0f), WindowOf(700.0f, 420.0f), WindowOf(1000.0f, 400.0f), WindowOf(640.0f, 360.0f), WindowOf(640.0f, 428.0f),
                                        WindowOf(640.0f, 427.0f), WindowOf(640.0f, 480.0f), WindowOf(600.0f, 420.0f), WindowOf(480.0f, 360.0f),  WindowOf(500.0f, 400.0f), WindowOf(627.0f, 480.0f),
                                        WindowOf(626.0f, 480.0f), WindowOf(600.0f, 700.0f), WindowOf(480.0f, 700.0f), WindowOf(1000.0f, 700.0f), WindowOf(300.0f, 800.0f), WindowOf(320.0f, 900.0f),
                                        WindowOf(610.0f, 600.0f), WindowOf(620.0f, 600.0f), WindowOf(600.0f, 580.0f), WindowOf(600.0f, 570.0f),  WindowOf(560.0f, 550.0f), WindowOf(600.0f, 540.0f)};
        MatrixWindow phone = WindowOf(2532.0f, 1170.0f);  // a landscape phone at density 3 (844 x 390 window units): its buttons are small
        phone.pixelDensity = 3.0f;

        size_t compactWindows = 0;
        size_t actionsWindows = 0;
        auto check = [&](const MatrixWindow& window, float userScale) {
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);  // the table as the window draws it (`TableProfileFor`)
            const String label = Format("{} {}x{} x{}", String(window.label.c_str()), static_cast<int>(window.outputWidth), static_cast<int>(window.outputHeight), userScale);
            const UICanvasResolved resolved = LayOutInWindow(*compact, window, CanvasScaleMode::ScaleWithScreen, userScale);
            const float rowPixels = Require(Element("ActionsCompact", "ActionRow")).rect.h * resolved.scale;
            if (IsCompactWindow(window, userScale)) {
                ++compactWindows;
                EXPECT_GE(BarUnderTableOf(window) - BottomInsetOf(window), rowPixels) << label << ": the bar, less the bottom inset, holds the whole row";
                for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                    ASSERT_NO_FATAL_FAILURE(ShowCompactButtons(*compact, kinds));
                    ExpectCompactRowClearOfTheTable(*compact, window, kinds, layout, userScale);
                }
                return;
            }
            // `Actions` stays: the canvas of the table is clear of every slot (its rect is in view units whatever the window) and the table
            // fills the height or the width, so nothing of the compact row is shown over the viewer's hand
            ++actionsWindows;
            // Either the buttons are big enough or the bar does not hold the row (a bar of a line is not enough: the row is as high as its width makes it)
            if (ActionButtonsAreUnderTheMinimum(window)) {
                EXPECT_LT(BarUnderTableOf(window) - BottomInsetOf(window), rowPixels) << label;
            }
            LayOutInWindow(*actions, window);
            for (int i = 0; i < kButtonCount; ++i) {
                const UIElement* button = Element("Actions", SpecOf(static_cast<ButtonKind>(i)).element);
                ASSERT_NE(button, nullptr);
                ExpectClearOfTable(ToView(button->rect, *actions, window), layout, label.c_str());
            }
        };
        for (const float userScale : {1.0f, 1.5f}) {
            for (const MatrixWindow& window : windows) {
                check(window, userScale);
            }
            check(phone, userScale);
        }

        // The windows are told apart as the rule says
        EXPECT_FALSE(IsCompactWindow(WindowOf(731.0f, 411.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(720.0f, 405.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(700.0f, 420.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(1000.0f, 400.0f)));
        EXPECT_FALSE(IsCompactWindow(phone));
        EXPECT_FALSE(IsCompactWindow(WindowOf(640.0f, 428.0f))) << "narrow: the table fills the height, no bar";
        EXPECT_FALSE(IsCompactWindow(WindowOf(640.0f, 480.0f))) << "narrow: the buttons are big enough";
        EXPECT_FALSE(IsCompactWindow(WindowOf(600.0f, 420.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(480.0f, 360.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(500.0f, 400.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(627.0f, 480.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(650.0f, 500.0f)));
        EXPECT_TRUE(IsCompactWindow(WindowOf(kCompactWindowWidth, kCompactWindowHeight))) << "small buttons and a bar that holds the row";
        EXPECT_FALSE(IsCompactWindow(WindowOf(620.0f, 600.0f))) << "the buttons are big enough";
        EXPECT_TRUE(IsCompactWindow(WindowOf(600.0f, 580.0f))) << "the bar holds the row";
        EXPECT_FALSE(IsCompactWindow(WindowOf(600.0f, 570.0f))) << "the bar is lower than the row";
        EXPECT_TRUE(IsCompactWindow(WindowOf(560.0f, 550.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(600.0f, 540.0f)));
        // The portrait table fills the width of a window, so its buttons are bigger than the landscape table's in the same window: they are big
        // enough in 480 x 700; in 480 x 480 they are small, but there is no bar under the table and `Actions` stays
        EXPECT_FALSE(IsCompactWindow(WindowOf(480.0f, 480.0f)));
        EXPECT_TRUE(ActionButtonsAreUnderTheMinimum(WindowOf(480.0f, 480.0f)));
        EXPECT_FALSE(IsCompactWindow(WindowOf(480.0f, 700.0f)));
        EXPECT_FALSE(ActionButtonsAreUnderTheMinimum(WindowOf(480.0f, 700.0f)));
        // A portrait window as narrow as these has them under the minimum and a bar that holds the row
        EXPECT_TRUE(IsCompactWindow(WindowOf(300.0f, 800.0f)));
        EXPECT_TRUE(IsCompactWindow(WindowOf(320.0f, 900.0f)));
        EXPECT_GT(compactWindows, 0u);
        EXPECT_GT(actionsWindows, 0u);
    }

    TEST_F(MahjongTouchSizeTest, EveryWindowOfTheMatrixKeepsActionsAndOnlyTheNearSquareNarrowWindowsShowTheCompactRow) {
        // The buttons of `Actions` scale with the fit of the table, and the rule says where they are too small and the bar under the table holds
        // the row. No window of the matrix is so small that the landscape, wide or narrow table has small buttons. The portrait table is fitted to
        // the width, so only the 1:1 window has them under the minimum, and the table fills it to the sides and the bottom: no bar, `Actions`
        // stays at both user scales (the known deviation of the portrait table)
        size_t roomyWindows = 0;
        size_t smallWindows = 0;
        ForEachMatrixWindow([&](const MatrixWindow& window) {
            const bool small = ActionButtonsAreUnderTheMinimum(window);
            const bool squareWithoutBar = window.outputWidth == 480.0f && window.outputHeight == 480.0f;
            EXPECT_EQ(small, squareWithoutBar) << window.label.c_str();
            EXPECT_FALSE(IsCompactWindow(window)) << window.label.c_str();
            EXPECT_FALSE(IsCompactWindow(window, 1.5f)) << window.label.c_str() << " x1.5";
            EXPECT_EQ(ActionsStaysSmall(window, 1.0f), squareWithoutBar) << window.label.c_str();
            EXPECT_EQ(ActionsStaysSmall(window, 1.5f), squareWithoutBar) << window.label.c_str() << " x1.5";
            EXPECT_EQ(ActionsMayBeSmall(window), small) << window.label.c_str() << ": the touch size of Actions is left out exactly where its buttons are small";
            ++(small ? smallWindows : roomyWindows);
        });
        EXPECT_GT(roomyWindows, 0u);
        EXPECT_EQ(smallWindows, 3u) << "only the 1:1 window of 480 px keeps Actions small, in its three simulations";

        // The narrow windows the matrix lacks: no button is small
        for (const MatrixWindow& window : NarrowWindows()) {
            EXPECT_EQ(ShapeOf(window), TableShape::Narrow) << window.label.c_str();
            EXPECT_FALSE(ActionButtonsAreUnderTheMinimum(window)) << window.label.c_str();
            EXPECT_FALSE(ActionsMayBeSmall(window)) << window.label.c_str();
        }
        // The compact row is for a window that is nearly square (the narrow table fills its width and leaves a bar of the row's height under it)
        const MatrixWindow compactWindow = MakePhoneWindow(kCompactWindowWidth, kCompactWindowHeight, 1.0f);
        EXPECT_EQ(ShapeOf(compactWindow), TableShape::Narrow);
        EXPECT_TRUE(ActionButtonsAreUnderTheMinimum(compactWindow));
        EXPECT_TRUE(IsCompactWindow(compactWindow));
        EXPECT_FALSE(ActionsStaysSmall(compactWindow, 1.0f));
        EXPECT_TRUE(ActionsMayBeSmall(compactWindow));
        // With side insets the safe area would lift the row out of the bar that holds it without them: `Actions` stays, small as it is, clear of
        // the hand
        const MatrixWindow insetWindow = MakePhoneWindow(kCompactWindowWidth, kCompactWindowHeight, 1.0f, SafeAreaSimulation::SideInsets);
        EXPECT_GT(BottomInsetOf(insetWindow), 0.0f);
        EXPECT_FALSE(IsCompactWindow(insetWindow));
        EXPECT_TRUE(ActionsStaysSmall(insetWindow, 1.0f));
        EXPECT_TRUE(ActionsMayBeSmall(insetWindow));
    }

    // ----- the whole scene -----

    namespace {

        /// The names of the interactive elements (those that take clicks: buttons, toggles, segments) of `element` and below.
        void CollectInteractive(const UIElement& element, Set<String>& names) {
            if (element.IsInteractive()) {
                names.insert(String(element.name.ToStringView().data(), element.name.ToStringView().size()));
            }
            for (const auto& child : element.children) {
                CollectInteractive(*child, names);
            }
        }

        Set<String> InteractiveOf(UICanvasComponent& canvas) {
            Set<String> names;
            CollectInteractive(canvas.GetRoot(), names);
            return names;
        }

        /// The least floor on the scale of a `Screen` canvas that holds a control (56 units are then 33.6 px of the 32 the engine asks for).
        constexpr float kLeastTouchFloor = 0.6f;

    }  // namespace

    TEST_F(MahjongTouchSizeTest, EveryInteractiveElementOfTheSceneIsInAScreenCanvasWithAFloorOrInOneOfTheTwoSceneViewCanvasesTheCompactRowReplaces) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        size_t canvases = 0;
        size_t controls = 0;
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        for (const auto& child : scene->GetRootNode().GetChildren()) {
            const auto canvas = child->GetComponent<UICanvasComponent>();
            if (!canvas) {
                continue;
            }
            ++canvases;
            const String node(child->GetName().ToStringView().data(), child->GetName().ToStringView().size());
            const Set<String> names = InteractiveOf(*canvas);
            controls += names.size();
            if (names.empty()) {
                continue;
            }
            canvas->UpdateLayout(kViewWidth, kViewHeight);  // the settings of the file reach the layout on its first update, shown or not
            const UICanvasScaleParams& params = canvas->GetLayout().params;
            // `Actions` and `HintsButton` are the SceneView canvases the component hides where `ActionsCompact` (a Screen canvas) replaces them
            if (node == "Actions" || node == "HintsButton") {
                EXPECT_EQ(params.space, CanvasSpace::SceneView) << node;
                continue;
            }
            EXPECT_EQ(params.space, CanvasSpace::Screen) << node << " holds " << *names.begin()
                                                         << ": a control of a SceneView canvas is as small as the table in a small window, so it belongs in a Screen canvas with a floor on its scale "
                                                         << "(like HudMenu or ActionsCompact), or in the compact row if it is an action button";
            EXPECT_GE(params.minScale, kLeastTouchFloor) << node << " needs a minScale of at least " << kLeastTouchFloor << ": " << *names.begin();
        }
        EXPECT_GE(canvases, 10u);
        EXPECT_GT(controls, 30u);
    }

    TEST_F(MahjongTouchSizeTest, TheCompactRowHoldsExactlyTheInteractiveElementsOfActionsAndOfTheHintButtonByName) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const auto actions = Canvas("Actions");
        const auto hints = Canvas("HintsButton");
        const auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(actions && hints && compact);
        Set<String> expected = InteractiveOf(*actions);
        const Set<String> hintNames = InteractiveOf(*hints);
        EXPECT_FALSE(hintNames.empty());
        expected.insert(hintNames.begin(), hintNames.end());
        EXPECT_EQ(InteractiveOf(*compact), expected) << "a button added to Actions or to HintsButton needs its copy in ActionsCompact, or the narrow windows lose it";
    }

    TEST_F(MahjongCompactRowTest, TheButtonsOfThePracticeAreTouchTargetsClearOfEachOtherAndEveryTileWithTheirWordsInEveryWindow) {
        constexpr const char* kButtons[] = {"PracticeNext", "PracticeSource", "PracticeClose"};
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const auto actions = Canvas("Actions");
        const auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(actions && compact);
        // All three, which a practice with logs shows once answered; shown by hand, and no draw after it
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*TableScene(), "ActionsCompact"_intern, true));
        for (const char* name : kButtons) {
            ASSERT_TRUE(actions->SetElementVisible(PoolString::Intern(name), true)) << name;
            ASSERT_TRUE(compact->SetElementVisible(PoolString::Intern(name), true)) << name;
        }

        size_t compactWindows = 0;
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            for (const char* word : {"practice.myMatches", "practice.newDeals"}) {
                SCOPED_TRACE(word);
                const String source = Tr(CoreManager::GetUIStrings(), word);
                CoreManager::GetUIVars().Set("practiceSourceWord"_intern, StringView(source));
                ExpectMatrixExceptTouchWhere(*actions, "Actions", EngineTouchMinimum(), ActionsMayBeSmall);
                ExpectPassesTheMatrix("ActionsCompact", EngineTouchMinimum());
                for (const auto& output : kWordOutputs) {
                    ExpectWordsFit("Actions", output.width, output.height, 0.0f);
                    ExpectWordsFit("ActionsCompact", output.width, output.height, 0.0f);
                }
                for (UICanvasComponent* canvas : {actions.Get(), compact.Get()}) {
                    const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(*canvas, 0.0f);
                    EXPECT_TRUE(cut.empty()) << (cut.empty() ? "" : cut.front());
                }
                const auto expectApart = [&](const MatrixWindow& window) {
                    SCOPED_TRACE(window.label.c_str());
                    const bool small = IsCompactWindow(window);
                    compactWindows += small ? 1u : 0u;
                    UICanvasComponent& canvas = small ? *compact : *actions;
                    LayOutInWindow(canvas, window);
                    const TableLayout layout = MakeWorstCaseTableLayout(0, window);
                    Vector<Rect> placed;
                    for (const char* name : kButtons) {
                        const UIElement& button = Require(Element(small ? "ActionsCompact" : "Actions", name));
                        ASSERT_FALSE(button.rect.IsEmpty()) << name;
                        const Rect rect = ToView(button.rect, canvas, window);
                        ExpectClearOfTable(rect, layout, name);
                        for (const Rect& other : placed) {
                            EXPECT_TRUE(Apart(rect, other)) << name;
                        }
                        placed.push_back(rect);
                        if (small) {  // the windows of the compact row, which the matrix has none of
                            const Rect output = canvas.GetLayout().GetResolved().transform.ToOutput(button.rect.x, button.rect.y, button.rect.w, button.rect.h);
                            EXPECT_GE(std::min(output.w, output.h) / window.pixelDensity, EngineTouchMinimum()) << name;
                            ExpectInsideTheWindow(canvas, button.rect, window, String(name));
                        }
                    }
                };
                ForEachTableWindow(expectApart);
                for (const MatrixWindow& window : CompactWindows()) {
                    expectApart(window);
                }
            }
        });
        EXPECT_GT(compactWindows, 0u);
    }

}  // namespace BECore::Mahjong::Tests
