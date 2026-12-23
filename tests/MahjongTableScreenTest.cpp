#include <BECore/Text/Utf8.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIToggleComponent.h>
#include <BECore/UI/UIVars.h>
#include <Mahjong/Table/SeatName.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The canvases of the shipped scene that belong to the table (`Actions`, `Handoff`): both pass the size matrix once per language, and the buttons lie where no tile of any game can.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// The height of an action button of `Actions` in view units (the one place is `kActionButtonHeight`): a touch target from the
        /// window `kSmallestActionsWindowWidth` x `kSmallestActionsWindowHeight` up; in a smaller one the buttons are in `ActionsCompact`.
        constexpr float kButtonHeight = kActionButtonHeight;
        /// The smallest window of the design aspect that keeps `Actions`: the first whole pixels above the boundary of
        /// `NeedsCompactActions`.
        constexpr float kSmallestActionsWindowWidth = 732.0f;
        constexpr float kSmallestActionsWindowHeight = 412.0f;
        /// The height of the line of the word at the top of a button; the pictures of tiles lie below it.
        constexpr float kWordLineHeight = 24.0f;
        /// The width of an action button in view units.
        constexpr float kButtonWidth = 104.0f;
        /// The smallest tile picture in view units (the 3:4 of an atlas cell), so a tile can be told at the smallest window of the matrix.
        constexpr float kLeastTileWidth = 20.0f;
        constexpr float kLeastTileHeight = 26.0f;
        /// The windows the words of the compact canvas are asked in: the design size, the windows below the rule (640 x 480, 480 x 480,
        /// 480 x 853: `NeedsCompactActions` is true there), two that are not and the widest (1707 x 480).
        constexpr ViewSize kCompactOutputs[] = {{1280.0f, 720.0f}, {640.0f, 480.0f}, {853.0f, 480.0f}, {480.0f, 480.0f}, {480.0f, 853.0f}, {1707.0f, 480.0f}};
        constexpr float kTileShape = 3.0f / 4.0f;
        constexpr float kShapeTolerance = 0.02f;
        /// The gap between the buttons of a row, and the width of a row of four buttons of 104 with three gaps (the row wraps at it).
        constexpr float kButtonGap = 8.0f;
        constexpr float kRowWidth = 4.0f * kButtonWidth + 3.0f * kButtonGap;
        constexpr float kRegionTolerance = 0.01f;  // a region is fitted in floats

        /// The role of the colour of a button (an entry of `kUiPaletteNames`), by what the button does.
        const char* RoleOf(ButtonKind kind) {
            switch (kind) {
                case ButtonKind::Win:
                case ButtonKind::ClaimMahjong:
                    return "primary";
                case ButtonKind::ClaimPung:
                case ButtonKind::ClaimPung1:
                case ButtonKind::ClaimKong:
                case ButtonKind::ClaimChow0:
                case ButtonKind::ClaimChow1:
                case ButtonKind::ClaimChow2:
                case ButtonKind::ClaimChow3:
                case ButtonKind::ClaimChow4:
                    return "secondary";
                case ButtonKind::Pass:
                    return "danger";
                case ButtonKind::ConcealedKong0:
                case ButtonKind::ConcealedKong1:
                case ButtonKind::ConcealedKong2:
                case ButtonKind::UpgradeKong:
                case ButtonKind::UpgradeKong1:
                case ButtonKind::UpgradeKong2:
                case ButtonKind::AbortDraw:
                case ButtonKind::Declare:
                    return "neutral";
            }
            return "";
        }

        /// The one sentence of a button that `HintOf` gives only under other rules than the classic.
        String DeclareSentenceWithoutTheNeed() {
            RuleSet optional;
            optional.play.callingRequired = false;
            return HintOf(CoreManager::GetUIStrings(), ButtonKind::Declare, optional);
        }

    }  // namespace

    class MahjongTableScreenTest : public MahjongTableTestBase {
    protected:
        /// The names of all the elements of the canvas on `node` that have one.
        Set<String> ElementNamesOf(const char* node) const {
            Set<String> names;
            const auto canvas = Canvas(node);
            EXPECT_TRUE(canvas) << node;
            Vector<const UIElement*> pending;
            if (canvas) {
                pending.push_back(&canvas->GetRoot());
            }
            while (!pending.empty()) {
                const UIElement* element = pending.back();
                pending.pop_back();
                const String name = element->name.ToStringView().data();
                if (!name.empty()) {
                    names.insert(name);
                }
                for (const auto& child : element->children) {
                    pending.push_back(child.Get());
                }
            }
            return names;
        }

        /// Every button of the canvas on `node` is at least `buttonWidth` x `kButtonHeight` units and holds its pictures below the line of
        /// the word, side by side, in the shape of a tile, at least 20 x 26 units (laid out at the design size: a Screen canvas of the
        /// scene has the scale 1 there).
        void ExpectPicturesInTheirButtons(const char* node, float buttonWidth) {
            for (int i = 0; i < kButtonCount; ++i) {
                ASSERT_NO_FATAL_FAILURE(SetShown(static_cast<ButtonKind>(i), true, node));
            }
            auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*TableScene(), PoolString::Intern(node), true));
            canvas->UpdateLayout(kViewWidth, kViewHeight);

            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                const ButtonSpec& spec = SpecOf(kind);
                const UIElement* button = Element(node, spec.element);
                ASSERT_NE(button, nullptr) << spec.element;
                const Rect& outer = button->rect;
                EXPECT_GE(outer.w, buttonWidth) << spec.element;
                EXPECT_GE(outer.h, kButtonHeight) << spec.element;
                const UIElement* previous = nullptr;
                for (int t = 0; t < spec.maxTiles; ++t) {
                    const String name = TileImageName(kind, t).c_str();
                    const UIElement* picture = Element(node, name.c_str());
                    ASSERT_NE(picture, nullptr) << name;
                    const Rect& r = picture->rect;
                    EXPECT_GE(r.x, outer.x) << name;
                    EXPECT_LE(r.x + r.w, outer.x + outer.w) << name;
                    EXPECT_GE(r.y, outer.y + kWordLineHeight) << name << " lies below the line of the word";
                    EXPECT_LE(r.y + r.h, outer.y + outer.h) << name;
                    EXPECT_GE(r.w, kLeastTileWidth) << name;
                    EXPECT_GE(r.h, kLeastTileHeight) << name;
                    EXPECT_NEAR(r.w / r.h, kTileShape, kShapeTolerance) << name;
                    if (previous != nullptr) {
                        EXPECT_GE(r.x, previous->rect.x + previous->rect.w) << name << " does not overlap the tile before it";
                    }
                    previous = picture;
                }
            }
        }

        /// The longer of the two words of `Declare` in the current language: the table publishes the word of its rules only when it draws.
        static void SetLongestDeclareWord() {
            RuleSet riichi;
            riichi.callingStake = 1;
            const UIStrings& strings = CoreManager::GetUIStrings();
            CoreManager::GetUIVars().Set("declareWord"_intern, StringView(LongestText({WordOf(strings, ButtonKind::Declare, RuleSet{}), WordOf(strings, ButtonKind::Declare, riichi)})));
        }

        /// Shows the buttons of `kinds` and no others on `node`, narrowed where the table narrows them.
        void ShowSet(const Vector<ButtonKind>& kinds, const char* node = "Actions") {
            for (int i = 0; i < kButtonCount; ++i) {
                ASSERT_NO_FATAL_FAILURE(SetShown(static_cast<ButtonKind>(i), false, node));
            }
            for (const ButtonKind kind : kinds) {
                ASSERT_NO_FATAL_FAILURE(SetShown(kind, true, node));
            }
            MahjongTableComponent::NarrowActionButtons(Require(Canvas(node)), kinds.size() > static_cast<size_t>(kFullWidthButtons));
        }

        /// The width the file gives `button` in the view it was laid out in, capped where it is narrowed.
        static float WidthOf(const UIElement& button) {
            const float width = button.active.rect.width.value;
            return button.active.rect.maxWidth ? std::min(width, button.active.rect.maxWidth->value) : width;
        }

        /// Shows or hides a button of the canvas on `node` (`Actions` or `ActionsCompact`) with all the pictures of its tiles.
        void SetShown(ButtonKind kind, bool shown, const char* node = "Actions") {
            const ButtonSpec& spec = SpecOf(kind);
            auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(spec.element), shown)) << spec.element;
            for (int t = 0; t < spec.maxTiles; ++t) {
                ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(TileImageName(kind, t)), shown)) << spec.element;
            }
        }
    };

    TEST_F(MahjongTableScreenTest, EveryButtonOfTheComponentIsInTheSceneFileWithItsActionAndValue) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonSpec& spec = SpecOf(kind);
            const UIElement* element = Element("Actions", spec.element);
            ASSERT_NE(element, nullptr) << spec.element;
            if (kind == ButtonKind::Declare) {
                // The declaration is a toggle row: it emits the state it asks for, `on` or `off` (`kDeclareOn`, `kDeclareOff`)
                const auto* toggle = element->GetComponent<UIToggleComponent>();
                ASSERT_NE(toggle, nullptr);
                EXPECT_EQ(toggle->action, PoolString::Intern(spec.action));
                EXPECT_EQ(toggle->onValue, PoolString::Intern(kDeclareOn.data()));
                EXPECT_EQ(toggle->offValue, PoolString::Intern(kDeclareOff.data()));
                EXPECT_EQ(toggle->bind, "declareNext"_intern);
                EXPECT_EQ(ElementText(Element("Actions", "DeclareCaption")), "{declareWord}") << "the word follows the rules: riichi where the declaration is a bet";
                continue;
            }
            const UIElement* button = element;
            ASSERT_TRUE(IsButton(button)) << spec.element;
            EXPECT_EQ(ButtonAction(button), PoolString::Intern(spec.action)) << spec.element;
            EXPECT_EQ(ButtonValue(button), PoolString::Intern(spec.value)) << spec.element;
            EXPECT_EQ(ElementText(button), Format("{{#{}}}", spec.wordKey)) << spec.element << " says a word of the string table";
            int images = 0;
            for (const auto& child : button->children) {
                EXPECT_NE(child->GetComponent<UIImageComponent>(), nullptr) << spec.element << " has only pictures as children";
                ++images;
            }
            EXPECT_EQ(images, spec.maxTiles) << spec.element;
            for (int t = 0; t < kMaxButtonTiles; ++t) {
                const String name = TileImageName(kind, t).c_str();
                EXPECT_EQ(Element("Actions", name.c_str()) != nullptr, t < spec.maxTiles) << name;
            }
        }
        EXPECT_NE(Element("Handoff", "Reveal"), nullptr);
        EXPECT_EQ(ButtonAction(Element("Handoff", "Reveal")), "MahjongReveal"_intern);
        EXPECT_EQ(ElementText(Element("Handoff", "Reveal")), String("{#cover.show}"));
        EXPECT_EQ(Require(Require(Element("Handoff", "HandoffText")).GetComponent<UITextComponent>()).text, String("{#cover.text}"));
    }

    TEST_F(MahjongTableScreenTest, EveryActionButtonHasTheColourOfItsRoleAndTheRowKeepsTheGapOfTheGrid) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonSpec& spec = SpecOf(kind);
            const UIElement* element = ResolvedElement("Actions", spec.element);
            ASSERT_NE(element, nullptr) << spec.element;
            EXPECT_TRUE(SameColor(element->color, PaletteColor(RoleOf(kind)))) << spec.element << " is a " << RoleOf(kind) << " button";
        }

        const UIElement* row = Element("Actions", "ActionRow");
        ASSERT_NE(row, nullptr);
        EXPECT_EQ(row->style.stack.spacing, kButtonGap);
        Draw();                                                                          // the table publishes its regions to the canvas
        ASSERT_TRUE(Require(Canvas("Actions")).SetElementVisible("Hint"_intern, true));  // a hidden element has no rect
        Require(Canvas("Actions")).UpdateLayout(kViewWidth, kViewHeight);
        EXPECT_EQ(row->rect.w, kRowWidth) << "the row fills its region: four buttons and three gaps";
        const UIElement* hint = ResolvedElement("Actions", "Hint");
        ASSERT_NE(hint, nullptr);
        EXPECT_TRUE(SameColor(hint->color, PaletteColor("scrim")));
    }

    TEST_F(MahjongTableScreenTest, EveryElementNameOfTheActionsCanvasIsUniqueAndNoLabelVariableIsLeft) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);
        Set<String> names;
        Vector<const UIElement*> pending{&canvas->GetRoot()};
        while (!pending.empty()) {
            const UIElement* element = pending.back();
            pending.pop_back();
            const String name = element->name.ToStringView().data();
            if (!name.empty()) {
                EXPECT_TRUE(names.insert(name).second) << "duplicate name " << name;
            }
            if (const auto* label = element->GetComponent<UITextComponent>()) {
                // The hint and the source button of the practice follow a variable (`{name}`); the words of the others are keys of the string table (`{#key}`)
                const String text = label->text.c_str();
                bool hasVariable = false;
                for (size_t at = text.find('{'); at != String::npos && !hasVariable; at = text.find('{', at + 1)) {
                    hasVariable = at + 1 >= text.size() || text[at + 1] != '#';
                }
                EXPECT_EQ(hasVariable, name == "Hint" || name == "PracticeSource" || name == "DeclareCaption") << name << " and its variable";
            }
            for (const auto& child : element->children) {
                pending.push_back(child.Get());
            }
        }
    }

    TEST_F(MahjongTableScreenTest, TheActionButtonsPassTheSizeMatrixInEveryLanguageWithTheirWordsAndPicturesAndEveryButtonIsATouchTarget) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);

        // Every button with all its pictures, once per language of the table (a language added to the file is covered without touching the test)
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            SetLongestDeclareWord();
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
                // The touch size is held where the rule keeps `Actions` (but for the windows of 640 x 480 and 720 x 480, see `ActionsMayBeSmall`); elsewhere `ActionsCompact` holds it (below)
                ExpectMatrixExceptTouchWhere(*canvas, "Actions", EngineTouchMinimum(), ActionsMayBeSmall);
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit("Actions", output.width, output.height, 0.0f);
                }
            }
        });
    }

    TEST_F(MahjongTableScreenTest, EveryTilePictureLiesInsideItsButtonBelowTheWordAndKeepsTheShapeOfATile) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        // The step the component gives the pictures back after it narrowed them is the file's
        for (const char* node : {"Actions", "ActionsCompact"}) {
            EXPECT_FLOAT_EQ(Require(Element(node, "Chow4Tile0")).style.rect.x.value, -kChowPictureStep) << node;
            EXPECT_FLOAT_EQ(Require(Element(node, "Chow4Tile2")).style.rect.x.value, kChowPictureStep) << node;
        }
        ExpectPicturesInTheirButtons("Actions", kButtonWidth);
    }

    TEST_F(MahjongTableScreenTest, EveryTilePictureOfTheCompactButtonsLiesInsideItsButtonBelowTheWordAndKeepsTheShapeOfATile) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ExpectPicturesInTheirButtons("ActionsCompact", kCompactButtonWidth);
    }

    TEST_F(MahjongTableScreenTest, EveryActionButtonIsATouchTargetFromTheSmallestWindowThatKeepsTheActionsCanvas) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const float minTouch = EngineTouchMinimum();
        ASSERT_FALSE(NeedsCompactActions(kSmallestActionsWindowWidth, kSmallestActionsWindowHeight, 1.0f, minTouch));
        // One pixel narrower is too small; the window is taller here, so the bar under the table holds the compact row
        ASSERT_TRUE(NeedsCompactActions(kSmallestActionsWindowWidth - 1.0f, 2000.0f, 1.0f, minTouch));

        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);
        for (int i = 0; i < kButtonCount; ++i) {
            canvas->SetElementVisible(PoolString::Intern(SpecOf(static_cast<ButtonKind>(i)).element), true);
        }
        canvas->UpdateLayout(kViewWidth, kViewHeight);

        const float fit = FitScale(kSmallestActionsWindowWidth, kSmallestActionsWindowHeight);  // the scale of the table, and of this canvas, there
        for (int i = 0; i < kButtonCount; ++i) {
            const UIElement* element = Element("Actions", SpecOf(static_cast<ButtonKind>(i)).element);
            ASSERT_NE(element, nullptr);
            EXPECT_FLOAT_EQ(element->rect.h, kActionButtonHeight) << SpecOf(static_cast<ButtonKind>(i)).element << ": the scene file and TouchRegime.h agree";
            EXPECT_GE(element->rect.h * fit, minTouch) << SpecOf(static_cast<ButtonKind>(i)).element;
        }
    }

    TEST_F(MahjongTableScreenTest, InThePortraitViewTheButtonsAreInOneRowInTheBandUnderTheWaitingRow) {
        // The portrait view is 720 wide: a button of kPortraitActionButtonHeight is a touch target from a window 339 px wide
        constexpr float kPortraitSmallestWindowWidth = 339.0f;
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const float minTouch = EngineTouchMinimum();
        ASSERT_FALSE(NeedsCompactActions(kPortraitSmallestWindowWidth, 2000.0f, 1.0f, minTouch, 1.0f, kPortraitViewWidth, kPortraitViewHeight));
        ASSERT_TRUE(NeedsCompactActions(kPortraitSmallestWindowWidth - 1.0f, 2000.0f, 1.0f, minTouch, 1.0f, kPortraitViewWidth, kPortraitViewHeight));

        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);
        const MatrixWindow window = DesignWindowOf(TableShape::Portrait);
        const TableLayout layout = MakeWorstCaseTableLayout(0, window);
        Rect band;  // the free ground of the buttons: under the waiting row and above the plate of the viewer
        for (const TableRegion& region : MakeTableRegions(layout)) {
            if (region.name == kActionsRegionName) {
                band = region.rect;
            }
        }
        ASSERT_FALSE(band.IsEmpty());
        for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
            ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
            LayOutInWindow(*canvas, window);
            const UIElement* row = Element("Actions", "ActionRow");
            ASSERT_NE(row, nullptr);
            EXPECT_GE(row->rect.x, 0.0f);
            EXPECT_LE(row->rect.x + row->rect.w, kPortraitViewWidth);
            EXPECT_GE(row->rect.y, band.y - kRegionTolerance);
            EXPECT_LE(row->rect.y + row->rect.h, band.y + band.h + kRegionTolerance);
            EXPECT_LE(row->rect.y + row->rect.h, layout.zones.seatPlates[0].y - kGridUnit) << "above the plate of the viewer";
            float width = 0.0f;
            for (const ButtonKind kind : kinds) {
                const UIElement* button = Element("Actions", SpecOf(kind).element);
                ASSERT_NE(button, nullptr);
                ASSERT_FALSE(button->rect.IsEmpty()) << SpecOf(kind).element;
                EXPECT_FLOAT_EQ(button->rect.h, kPortraitActionButtonHeight) << SpecOf(kind).element << ": the scene file and TouchRegime.h agree";
                EXPECT_FLOAT_EQ(button->rect.y, row->rect.y) << SpecOf(kind).element << ": one row";
                EXPECT_FLOAT_EQ(button->rect.w, WidthOf(*button)) << SpecOf(kind).element << ": the row does not squeeze it";
                EXPECT_GE(button->rect.x, row->rect.x);
                EXPECT_LE(button->rect.x + button->rect.w, row->rect.x + row->rect.w);
                ExpectClearOfTable(button->rect, layout, SpecOf(kind).element);
                width += button->rect.w;
            }
            EXPECT_LE(width + kButtonGap * static_cast<float>(kinds.size() - 1), row->rect.w) << "the set fits the row without wrapping";
        }
        EXPECT_GE(kPortraitActionButtonHeight * kPortraitSmallestWindowWidth / kPortraitViewWidth, minTouch) << "a touch target in the smallest window that keeps `Actions`";
    }

    TEST_F(MahjongTableScreenTest, InTheNarrowViewTheButtonsAreInTwoLinesRightOfTheBottomDiscardsAndTheHintLiesLeftOfThem) {
        constexpr float kNarrowRowLines = 2.0f;
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);
        ASSERT_TRUE(canvas->SetElementVisible("Hint"_intern, true));

        const MatrixWindow design = DesignWindowOf(TableShape::Narrow);
        const TableLayout layout = MakeWorstCaseTableLayout(0, design);
        ASSERT_EQ(layout.shape, TableShape::Narrow);
        const Rect& block = layout.zones.discards[0];  // the viewer's discards, the row's neighbour on the left
        for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
            ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
            LayOutInWindow(*canvas, design);
            const UIElement* row = Element("Actions", "ActionRow");
            ASSERT_NE(row, nullptr);
            // The width of every button but `UpgradeKong`, whose words need more
            const UIElement* plain = Element("Actions", SpecOf(ButtonKind::Pass).element);
            ASSERT_NE(plain, nullptr);
            const float plainWidth = plain->active.rect.width.value;
            EXPECT_EQ(row->rect.w, 4.0f * plainWidth + 3.0f * kButtonGap) << "four buttons and three gaps make a line";
            EXPECT_GE(row->rect.x, block.x + block.w + kPlatePadding) << "right of the bottom discards";
            EXPECT_LE(row->rect.x + row->rect.w, layout.viewWidth);
            EXPECT_GE(row->rect.y, layout.zones.wall.y + layout.zones.wall.h);
            // The row ends above the viewer's bonus tiles and melds (their top is the least y of the viewer's meld and bonus slots)
            float rowOfTilesTop = layout.viewHeight;
            for (const TileSlot& slot : layout.slots) {
                if (slot.seat == 0 && (slot.role == SlotRole::MeldTile || slot.role == SlotRole::BonusTile)) {
                    rowOfTilesTop = std::min(rowOfTilesTop, slot.rect.y);
                }
            }
            EXPECT_LE(row->rect.y + row->rect.h, rowOfTilesTop - kGridUnit);
            EXPECT_EQ(row->rect.h, kNarrowRowLines * kActionButtonHeight + (kNarrowRowLines - 1.0f) * kButtonGap) << "two lines of buttons";
            for (const ButtonKind kind : kinds) {
                const UIElement* button = Element("Actions", SpecOf(kind).element);
                ASSERT_NE(button, nullptr);
                ASSERT_FALSE(button->rect.IsEmpty()) << SpecOf(kind).element;
                EXPECT_FLOAT_EQ(button->rect.w, WidthOf(*button)) << SpecOf(kind).element << ": the row does not squeeze it";
                // `Add to pung` is wider at full width, and no narrowed set holds it
                if (kind != ButtonKind::UpgradeKong && kind != ButtonKind::UpgradeKong1 && kind != ButtonKind::UpgradeKong2 && kind != ButtonKind::AbortDraw) {
                    EXPECT_FLOAT_EQ(button->rect.w, std::min(plainWidth, WidthOf(*button))) << SpecOf(kind).element;
                }
                EXPECT_FLOAT_EQ(button->rect.h, kActionButtonHeight) << SpecOf(kind).element << ": the scene file and TouchRegime.h agree";
                EXPECT_GE(button->rect.x, row->rect.x) << SpecOf(kind).element;
                EXPECT_LE(button->rect.x + button->rect.w, row->rect.x + row->rect.w) << SpecOf(kind).element;
                EXPECT_LE(button->rect.y + button->rect.h, row->rect.y + row->rect.h) << SpecOf(kind).element << " lies inside the two lines of the row";
            }
        }

        // The longest sentence in the hint, the fullest turn and window shown: every word of the canvas fits in every narrow window of every language
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Vector<String> sentences;
            for (int i = 0; i < kButtonCount; ++i) {
                sentences.push_back(HintOf(CoreManager::GetUIStrings(), static_cast<ButtonKind>(i), RuleSet{}));
            }
            sentences.push_back(DeclareSentenceWithoutTheNeed());
            CoreManager::GetUIVars().Set("actionHint"_intern, StringView(LongestText(sentences)));
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
                const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(*canvas, 0.0f, TableShape::Narrow);
                for (const String& line : cut) {
                    ADD_FAILURE() << line;
                }
            }
        });

        ExpectMatrixExceptTouchWhere(*canvas, "Actions", EngineTouchMinimum(), ActionsMayBeSmall);
        for (const MatrixWindow& window : NarrowWindows()) {
            ASSERT_EQ(ShapeOf(window), TableShape::Narrow) << window.label.c_str();
            const TableLayout worst = MakeWorstCaseTableLayout(0, window);
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
                LayOutOnTheTable({"Actions"}, window);
                for (const char* name : {"ActionRow", "Hint"}) {
                    ExpectClearOfTable(Require(Element("Actions", name)).rect, worst, window.label.c_str());
                }
            }
            ASSERT_NO_FATAL_FAILURE(ShowSet(FullestButtonSets()[1]));
            LayOutOnTheTable({"Actions"}, window);
            for (const char* name : {"ActionRow", "Hint"}) {
                ExpectClearOfTable(Require(Element("Actions", name)).rect, worst, window.label.c_str());
            }
            EXPECT_TRUE(Apart(Require(Element("Actions", "Hint")).rect, Require(Element("Actions", "ActionRow")).rect)) << window.label.c_str();
        }
    }

    // ----- the compact canvas -----

    TEST_F(MahjongTableScreenTest, TheCompactCanvasHoldsTheSameButtonsAsTheActionsCanvasWithTheSameActionsValuesWordsAndPictures) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const auto actions = Canvas("Actions");
        const auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(actions && compact);
        compact->UpdateLayout(kViewWidth, kViewHeight);  // the reflected fields of the component reach the layout on its first update
        EXPECT_EQ(compact->GetLayout().params.space, CanvasSpace::Screen);
        EXPECT_EQ(compact->GetLayout().params.scaleMode, CanvasScaleMode::ScaleWithScreen);
        // The scale settings that `CompactScale` (and so the rule) assumes are the ones of the file
        EXPECT_FLOAT_EQ(compact->GetLayout().params.referenceWidth, kCompactReferenceWidth);
        EXPECT_FLOAT_EQ(compact->GetLayout().params.referenceHeight, kCompactReferenceHeight);
        EXPECT_FLOAT_EQ(compact->GetLayout().params.match, 0.5f);
        EXPECT_FLOAT_EQ(compact->GetLayout().params.minScale, kCompactMinScale);
        // The buttons are the width and the row the spacing the variants below are counted with
        const UIElement* row = Element("ActionsCompact", "ActionRow");
        ASSERT_NE(row, nullptr);
        EXPECT_FLOAT_EQ(row->style.stack.spacing, kCompactSpacing);
        EXPECT_FLOAT_EQ(row->style.rect.height.value, kActionButtonHeight);
        for (const char* name : {"Win", "Pung", "Chow2", "Pass", "HintButton"}) {
            EXPECT_FLOAT_EQ(Require(Element("ActionsCompact", name)).style.rect.width.value, kCompactButtonWidth) << name;
        }
        EXPECT_FLOAT_EQ(Require(Element("ActionsCompact", "Declare")).style.rect.width.value, kCompactDeclareWidth);
        // The rule counts the buttons of the fullest window at full width, and the hint button that the hints offer with it
        EXPECT_EQ(static_cast<size_t>(kFullWidthButtons), FullestButtonSets()[1].size());
        EXPECT_EQ(kCompactButtonCount, kFullWidthButtons + 1);
        // The row ends with the hint button and then the wide `Declare` switch, so that the switch ends a line (the turn never needs more lines
        // than the claim window)
        ASSERT_GE(row->children.size(), 2u);
        EXPECT_EQ(row->children[row->children.size() - 2]->name, "HintButton"_intern);
        EXPECT_EQ(row->children.back()->name, "Declare"_intern);

        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonSpec& spec = SpecOf(kind);
            const UIElement* wide = Element("Actions", spec.element);
            const UIElement* narrow = Element("ActionsCompact", spec.element);
            ASSERT_TRUE(wide != nullptr && narrow != nullptr) << spec.element;
            EXPECT_TRUE(SameColor(narrow->color, wide->color)) << spec.element;
            if (kind == ButtonKind::Declare) {
                const auto* a = wide->GetComponent<UIToggleComponent>();
                const auto* b = narrow->GetComponent<UIToggleComponent>();
                ASSERT_TRUE(a != nullptr && b != nullptr);
                EXPECT_EQ(b->action, a->action);
                EXPECT_EQ(b->onValue, a->onValue);
                EXPECT_EQ(b->offValue, a->offValue);
                EXPECT_EQ(b->bind, a->bind);
                EXPECT_EQ(ElementText(Element("ActionsCompact", "DeclareCaption")), ElementText(Element("Actions", "DeclareCaption")));
                continue;
            }
            const UIElement* a = wide;
            const UIElement* b = narrow;
            ASSERT_TRUE(IsButton(a) && IsButton(b)) << spec.element;
            EXPECT_EQ(ButtonAction(b), ButtonAction(a)) << spec.element;
            EXPECT_EQ(ButtonValue(b), ButtonValue(a)) << spec.element;
            EXPECT_EQ(ButtonAction(b), PoolString::Intern(spec.action)) << spec.element;
            EXPECT_EQ(ButtonValue(b), PoolString::Intern(spec.value)) << spec.element;
            EXPECT_EQ(ElementText(b), Format("{{#{}}}", spec.wordKey)) << spec.element << " says a word of the string table";
            EXPECT_EQ(b->children.size(), a->children.size()) << spec.element;
            for (int t = 0; t < kMaxButtonTiles; ++t) {
                const String name = TileImageName(kind, t).c_str();
                EXPECT_EQ(Element("ActionsCompact", name.c_str()) != nullptr, t < spec.maxTiles) << name;
            }
        }
        // And nothing else: the same names, except the hint label that only the canvas with a pointer has and the hint button of the hints,
        // which is in the node `HintsButton` on the table and in the row here
        Set<String> wideNames = ElementNamesOf("Actions");
        const Set<String> narrowNames = ElementNamesOf("ActionsCompact");
        EXPECT_EQ(wideNames.erase("Hint"), 1u);
        wideNames.insert("HintButton");
        EXPECT_EQ(wideNames, narrowNames);
        // The hint button of the row is the one of the table: the action, the word and the colour; it has no pictures
        const UIElement* tableHint = ResolvedElement("HintsButton", "HintButton");
        const UIElement* rowHint = ResolvedElement("ActionsCompact", "HintButton");
        ASSERT_TRUE(tableHint != nullptr && rowHint != nullptr);
        ASSERT_TRUE(IsButton(tableHint) && IsButton(rowHint));
        EXPECT_EQ(ButtonAction(rowHint), "MahjongHintAdvice"_intern);
        EXPECT_EQ(ButtonAction(rowHint), ButtonAction(tableHint));
        EXPECT_EQ(ElementText(rowHint), ElementText(tableHint));
        EXPECT_EQ(ElementText(rowHint), "{#hints.adviseButton}");
        EXPECT_TRUE(SameColor(rowHint->color, PaletteColor("neutral")));
        EXPECT_TRUE(SameColor(rowHint->color, tableHint->color));
        EXPECT_TRUE(rowHint->children.empty());
        EXPECT_EQ(Element("ActionsCompact", "Hint"), nullptr) << "a touch screen has no hover";
    }

    TEST_F(MahjongTableScreenTest, TheHeightVariantsOfTheCompactRowAreTheLinesTheWidthNeedsRoundedUp) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const auto compact = Canvas("ActionsCompact");
        ASSERT_TRUE(compact);
        compact->UpdateLayout(kViewWidth, kViewHeight);
        const Vector<UIVariant>& variants = compact->GetLayout().variants;

        // k buttons to a line need k * width + (k - 1) * spacing of the safe area, which is at least `kCompactSafeShare` of the canvas. A canvas up to
        // the width where k buttons stop fitting holds k - 1 to a line, so the claim window's buttons make ceil(count / (k - 1)) lines, and a stack has
        // the height it is given. The variants run from the widest threshold to the narrowest (a later one wins); the file's own height is
        // the one line of a canvas wide enough for all of them. The table of `TouchRegime.h` (what the rule measures) is held to the file
        // and to this arithmetic, so the rule and the scene cannot drift.
        constexpr int kStopsFitting[] = {kCompactButtonCount, 4, 3, 2};
        ASSERT_EQ(variants.size(), std::size(kStopsFitting));
        ASSERT_EQ(std::size(kCompactRowVariants), std::size(kStopsFitting));
        EXPECT_FLOAT_EQ(Require(Element("ActionsCompact", "ActionRow")).style.rect.height.value, kActionButtonHeight) << "one line in the file";
        EXPECT_FLOAT_EQ(CompactRowHeight(kCompactRowVariants[0].maxWidth + 1.0f), kActionButtonHeight);
        for (size_t i = 0; i < std::size(kStopsFitting); ++i) {
            const int fits = kStopsFitting[i];
            const int lines = (kCompactButtonCount + fits - 2) / (fits - 1);  // ceil(count / (fits - 1))
            const float neededSafe = static_cast<float>(fits) * kCompactButtonWidth + static_cast<float>(fits - 1) * kCompactSpacing;
            const float threshold = std::ceil(neededSafe / kCompactSafeShare * 100.0f) / 100.0f;
            EXPECT_NEAR(variants[i].when.maxWidth, threshold, 0.006f) << i << ": " << neededSafe << " / " << kCompactSafeShare;
            EXPECT_GE(variants[i].when.maxWidth, neededSafe / kCompactSafeShare) << i << ": rounded up, never down";
            ASSERT_EQ(variants[i].overrides.size(), 1u);
            EXPECT_EQ(variants[i].overrides[0].element, "ActionRow"_intern);
            ASSERT_TRUE(variants[i].overrides[0].height.has_value());
            const float height = static_cast<float>(lines) * kActionButtonHeight + static_cast<float>(lines - 1) * kCompactSpacing;
            EXPECT_FLOAT_EQ(variants[i].overrides[0].height->value, height) << i;
            EXPECT_FLOAT_EQ(kCompactRowVariants[i].maxWidth, variants[i].when.maxWidth) << i;
            EXPECT_FLOAT_EQ(kCompactRowVariants[i].height, variants[i].overrides[0].height->value) << i;
        }
    }

    TEST_F(MahjongTableScreenTest, TheCompactButtonsPassTheSizeMatrixInEveryLanguageWithTheEnginesTouchMinimumAndTheirWordsFit) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("ActionsCompact");
        ASSERT_TRUE(canvas);
        // Hidden in the file; shown by hand and not drawn after it (a draw would hide it again: the window is big)
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*TableScene(), "ActionsCompact"_intern, true));

        const float minTouch = EngineTouchMinimum();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            SetLongestDeclareWord();
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds, "ActionsCompact"));
                ASSERT_TRUE(canvas->SetElementVisible("HintButton"_intern, true)) << "the hint button ends every set";
                ExpectPassesTheMatrix("ActionsCompact", minTouch);
                for (const ViewSize& output : kCompactOutputs) {
                    ExpectWordsFit("ActionsCompact", output.width, output.height, 0.0f);
                }
            }
        });
    }

    TEST_F(MahjongTableScreenTest, TheHintTakesNoInputLiesInTheViewClearOfTheButtonsAndHoldsTheLongestSentenceOfEveryLanguageInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto canvas = Canvas("Actions");
        ASSERT_TRUE(canvas);
        const UIElement* hint = Element("Actions", "Hint");
        ASSERT_NE(hint, nullptr);
        EXPECT_FALSE(OnScreen("Actions", "Hint")) << "hidden in the file";
        EXPECT_FALSE(hint->IsHitTestable()) << "a tooltip never takes a click";
        EXPECT_EQ(hint->style.rect.region, PoolString::Intern(kHintRegionName)) << "the label names the free ground of the table that is its place";
        ASSERT_TRUE(canvas->SetElementVisible("Hint"_intern, true));

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Vector<String> sentences;
            for (int i = 0; i < kButtonCount; ++i) {
                sentences.push_back(HintOf(CoreManager::GetUIStrings(), static_cast<ButtonKind>(i), RuleSet{}));
            }
            sentences.push_back(DeclareSentenceWithoutTheNeed());
            const String longest = LongestText(sentences);
            EXPECT_LE(Utf8::CountCodePoints(longest), kMaxHintLength);
            CoreManager::GetUIVars().Set("actionHint"_intern, StringView(longest));
            // With the fullest turn and the fullest window under it, as the matrix test of the buttons has them
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
                // The touch size is held where the rule keeps `Actions` (but for the windows of 640 x 480 and 720 x 480, see `ActionsMayBeSmall`); elsewhere `ActionsCompact` holds it (below)
                ExpectMatrixExceptTouchWhere(*canvas, "Actions", EngineTouchMinimum(), ActionsMayBeSmall);
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit("Actions", output.width, output.height, 0.0f);
                }
            }
        });

        // In the view of each shape the hint lies inside it, apart from the row it explains, and over no tile or plate of the table: a tooltip in the
        // gutter of the landscape table, in the free ground right of the viewer's discards in the portrait one, one grid unit clear of the plates
        // in every window of the table, the phone layouts included (`ActionsCompact` holds the buttons where `Actions` is hidden, and its `Hint` with them)
        ForEachTableWindow([&](const MatrixWindow& window) {
            if (IsCompactWindow(window)) {
                return;
            }
            LayOutOnTheTable({"Actions"}, window);
            const Rect plate = hint->rect;
            for (const TableRegion& region : MakeTableRegions(MakeWorstCaseTableLayout(0, window))) {
                if (region.name == kHintRegionName) {
                    EXPECT_GE(plate.x, region.rect.x - kRegionTolerance) << window.label.c_str() << ": inside its region";
                    EXPECT_GE(plate.y, region.rect.y - kRegionTolerance) << window.label.c_str();
                    EXPECT_LE(plate.x + plate.w, region.rect.x + region.rect.w + kRegionTolerance) << window.label.c_str();
                    EXPECT_LE(plate.y + plate.h, region.rect.y + region.rect.h + kRegionTolerance) << window.label.c_str();
                }
            }
            EXPECT_GE(plate.x, 0.0f) << window.label.c_str();
            EXPECT_GE(plate.y, 0.0f) << window.label.c_str();
            EXPECT_LE(plate.x + plate.w, ViewOf(window).width) << window.label.c_str();
            EXPECT_LE(plate.y + plate.h, ViewOf(window).height) << window.label.c_str();
            EXPECT_TRUE(Apart(plate, Require(Element("Actions", "ActionRow")).rect)) << window.label.c_str() << ": the hint does not lie over the buttons it explains";
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            for (const TileSlot& slot : layout.slots) {
                EXPECT_TRUE(Apart(slot.rect, plate)) << window.label.c_str() << ": the hint covers role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
            }
            const Vector<Rect> plates = ZonePlates(layout);
            for (size_t i = 0; i < plates.size(); ++i) {
                EXPECT_TRUE(Apart(plates[i], Grown(plate, kGridUnit))) << window.label.c_str() << ": the hint is less than one grid unit from plate " << i;
            }
            for (size_t i = 0; i < layout.zones.seatPlates.size(); ++i) {
                EXPECT_TRUE(Apart(layout.zones.seatPlates[i], Grown(plate, kGridUnit))) << window.label.c_str() << ": the hint is less than one grid unit from the plate of seat " << i;
            }
        });
    }

    TEST_F(MahjongTableScreenTest, TheCoverPassesTheSizeMatrixInEveryLanguageWithTheLongestSeatName) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        UICanvasComponent::SetVisibleByName(*scene, "Handoff"_intern, true);

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            // The longest name any seat can have, from the real function: every seat with every wind
            Vector<String> names;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (int wind = 0; wind < kSeatCount; ++wind) {
                    names.push_back(SeatName(CoreManager::GetUIStrings(), seat, static_cast<Wind>(wind)));
                }
            }
            CoreManager::GetUIVars().Set("handoffSeat"_intern, StringView(LongestText(names)));

            ExpectPassesTheMatrix("Handoff", EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("Handoff", output.width, output.height, 0.0f);
            }
        });
    }

    TEST_F(MahjongTableScreenTest, TheCoverFollowsTheModalAnatomy) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        UICanvasComponent::SetVisibleByName(*scene, "Handoff"_intern, true);
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Vector<String> names;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (int wind = 0; wind < kSeatCount; ++wind) {
                    names.push_back(SeatName(CoreManager::GetUIStrings(), seat, static_cast<Wind>(wind)));
                }
            }
            CoreManager::GetUIVars().Set("handoffSeat"_intern, StringView(LongestText(names)));
            Draw();
            Require(Canvas("Handoff")).UpdateLayout(kViewWidth, kViewHeight);

            const UIElement* plate = Element("Handoff", "Plate");
            const UIElement* text = Element("Handoff", "HandoffText");
            const UIElement* reveal = Element("Handoff", "Reveal");
            ASSERT_TRUE(plate != nullptr && text != nullptr && reveal != nullptr);
            EXPECT_TRUE(SameColor(plate->color, PaletteColor("surface")));
            EXPECT_TRUE(SameColor(text->color, PaletteColor("header")));
            EXPECT_TRUE(SameColor(reveal->color, PaletteColor("primary")));
            EXPECT_EQ(reveal->rect.h, kMainButtonHeight);
            EXPECT_EQ(text->rect.y, plate->rect.y + kModalPadding);
            EXPECT_EQ(reveal->rect.y - (text->rect.y + text->rect.h), kModalSectionGap);
            EXPECT_EQ(reveal->rect.y + reveal->rect.h, plate->rect.y + plate->rect.h - kModalPadding) << "the plate holds the band and the button and nothing more";
        });
    }

    TEST_F(MahjongTableScreenTest, TheButtonsLieInTheFreeCornerOfTheTableAndCoverNoTile) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        // In every window where `Actions` is shown (the desktop table, the phone ones and the wide ones, whose view puts the row a wing further
        // right): the row, and the buttons of the fullest turn and of the fullest claim window, lie inside it and so clear of every slot
        size_t windows = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            if (IsCompactWindow(window)) {
                return;
            }
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            for (const Vector<ButtonKind>& kinds : FullestButtonSets()) {
                ASSERT_NO_FATAL_FAILURE(ShowSet(kinds));
                LayOutOnTheTable({"Actions"}, window);
                const UIElement* row = Element("Actions", "ActionRow");
                ASSERT_NE(row, nullptr);
                const String label = window.label.c_str();
                for (const TileSlot& slot : layout.slots) {
                    EXPECT_TRUE(Apart(slot.rect, row->rect)) << label << ": role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                }
                for (const ButtonKind kind : kinds) {
                    const UIElement* button = Element("Actions", SpecOf(kind).element);
                    ASSERT_NE(button, nullptr) << SpecOf(kind).element;
                    const Rect& r = button->rect;
                    EXPECT_GE(r.x, row->rect.x) << label << ": " << SpecOf(kind).element;
                    EXPECT_GE(r.y, row->rect.y) << label << ": " << SpecOf(kind).element;
                    EXPECT_LE(r.x + r.w, row->rect.x + row->rect.w) << label << ": " << SpecOf(kind).element;
                    EXPECT_LE(r.y + r.h, row->rect.y + row->rect.h) << label << ": " << SpecOf(kind).element << " lies below the row";
                    for (const TileSlot& slot : layout.slots) {
                        EXPECT_TRUE(Apart(slot.rect, r)) << label << ": " << SpecOf(kind).element << " covers role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                    }
                }
            }
            ++windows;
        });
        EXPECT_GT(windows, 0u);
    }

}  // namespace BECore::Mahjong::Tests
