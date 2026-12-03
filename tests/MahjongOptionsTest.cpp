#include <BECore/UI/UIDropdown.h>
#include <BECore/UI/UISegmented.h>
#include <BECore/UI/UIVars.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The page `Options` of the shipped scene (`config/nodes/MahjongOptions.xml`) as a modal over the table: its rows of segments (language,
 * hints, speed, sound, theme) and what each changes in the game at once, and its layout and words over the size matrix and the languages.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// A row of segments of the page: the names in the file, the width of its caption, the action and variable it carries, its segments
        /// with the value each one sets, and the segment a fresh game starts on. The rows are listed in the order of the file.
        struct PageRow {
            static constexpr size_t kMaxSegments = 3;
            const char* row;
            const char* caption;
            float captionWidth;
            const char* group;
            const char* variable;
            const char* action;
            size_t count;
            const char* segments[kMaxSegments];
            const char* values[kMaxSegments];
            size_t defaultSegment;
        };

        constexpr PageRow kRows[] = {
            {"LanguageRow", "LanguageCaption", 112.0f, "Language", "language", "MahjongSetLanguage", 2, {"LanguageEn", "LanguageRu"}, {"en", "ru"}, 0},
            {"HintsRow", "HintsCaption", 112.0f, "HintsChoice", "hintsChoice", "MahjongSetHints", 3, {"HintsOff", "HintsHints", "HintsCoach"}, {"off", "hints", "coach"}, 1},
            {"SpeedRow", "SpeedCaption", 96.0f, "SpeedChoice", "speedChoice", "MahjongSetSpeed", 3, {"SpeedSlow", "SpeedNormal", "SpeedFast"}, {"slow", "normal", "fast"}, 1},
            {"SoundRow", "SoundCaption", 96.0f, "SoundChoice", "soundChoice", "MahjongSetSound", 3, {"SoundOff", "SoundQuiet", "SoundFull"}, {"off", "quiet", "full"}, 2},
            {"ThemeRow", "ThemeCaption", 96.0f, "ThemeChoice", "themeChoice", "MahjongSetTheme", 2, {"ThemeClassic", "ThemeNavy"}, {"classic", "navy"}, 0},
        };
        constexpr size_t kRowCount = std::size(kRows);

        /// The row of the speed is also checked against its enum: the segments in the order of `EnumUtils<AnimationSpeed>::Values()`.
        constexpr const PageRow& kSpeed = kRows[2];
        static_assert(StringView(kSpeed.row) == StringView("SpeedRow"));
        static_assert(kSpeed.count == EnumUtils<AnimationSpeed>::Count());

        /// Everything that takes input or shows a word on the page, for the matrix tests.
        Vector<const char*> Controls() {
            Vector<const char*> names;
            for (const PageRow& row : kRows) {
                names.insert(names.end(), row.segments, row.segments + row.count);
            }
            names.push_back("OptionsRules");
            names.push_back("OptionsPractice");
            names.push_back("Back");
            return names;
        }

        /// The button of the statistics is one of two elements, by the width of the canvas
        constexpr const char* kStatsButtons[] = {"OptionsStats", "OptionsStatsNarrow"};

        constexpr float kRowPadding = 4.0f;
        /// The height of a row where the page has room (`MahjongOptions.xml`)
        constexpr float kRowHeight = 64.0f;
        constexpr float kRoomyPlateHeight = kModalPadding * 2.0f + kModalTitleHeight + kRowHeight * kRowCount + kMainButtonHeight + kModalGap * (kRowCount + 2);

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

    }  // namespace

    class MahjongOptionsTest : public MahjongTableTestBase {
    protected:
        /// A started game with the page opened by the HUD button over the table, drawn.
        void OpenPage() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->CloseSetup();
            Draw();
            ASSERT_TRUE(ClickElement("HudMenu", "Options"));
            Draw();
            ASSERT_TRUE(OptionsShown());
        }

        String Text(const char* element) const {
            return DropdownAwareText(Element("Options", element));
        }
    };

    // ----- the shape -----

    TEST_F(MahjongOptionsTest, ThePageIsHiddenUntilItIsOpenAndShownExactlyWhileTheGameSaysSo) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        EXPECT_FALSE(OptionsShown());
        _game->OpenSetup();
        Draw();
        EXPECT_FALSE(OptionsShown()) << "Setup does not show the page";
        EXPECT_EQ(Element("Setup", "OptionsRow"), nullptr) << "nor leads to it";
        _game->CloseSetup();
        _game->OpenOptions();
        Draw();
        EXPECT_TRUE(OptionsShown());
        EXPECT_FALSE(SetupShown());
        _game->CloseOptions();
        Draw();
        EXPECT_FALSE(OptionsShown());
    }

    TEST_F(MahjongOptionsTest, ThePageIsAModalScreenCanvasOverTheTableAndHasEveryRowOfTheList) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        const auto page = Canvas("Options");
        ASSERT_TRUE(page);
        EXPECT_EQ(page->GetLayout().params.space, CanvasSpace::Screen);
        EXPECT_EQ(page->GetLayout().params.scaleMode, CanvasScaleMode::ScaleWithScreen);
        EXPECT_GE(page->GetLayout().params.minScale, 0.6f) << "a floor keeps a 56 unit control above 32 px";
        EXPECT_EQ(page->GetLayout().params.maxScale, UICanvasScaleParams{}.maxScale);
        for (const PageRow& row : kRows) {
            for (const char* name : {row.row, row.caption, row.group}) {
                EXPECT_NE(Element("Options", name), nullptr) << name;
            }
            const UIElement* found = Element("Options", row.group);
            const auto* group = found != nullptr ? found->Cast<UISegmented>() : nullptr;
            ASSERT_NE(group, nullptr) << row.group;
            EXPECT_EQ(group->bind, PoolString::Intern(row.variable)) << row.group;
            ASSERT_EQ(group->children.size(), row.count) << row.group;
            for (size_t index = 0; index < row.count; ++index) {
                const UIElement* button = group->children[index].Get();
                ASSERT_NE(button, nullptr) << row.segments[index];
                EXPECT_EQ(button->name.ToStringView(), row.segments[index]);
                EXPECT_EQ(ButtonAction(button), PoolString::Intern(row.action)) << row.segments[index];
                EXPECT_EQ(ButtonValue(button).ToStringView(), row.values[index]) << row.segments[index];
            }
        }
        for (size_t index = 0; index < kSpeed.count; ++index) {
            EXPECT_EQ(StringView(kSpeed.values[index]), SpeedText(EnumUtils<AnimationSpeed>::Values()[index]).data()) << "one segment per speed, slowest first";
        }
        ASSERT_TRUE(IsButton(Element("Options", "Back")));
        EXPECT_EQ(ButtonAction(Element("Options", "Back")), "MahjongOptionsBack"_intern);
        ASSERT_TRUE(IsButton(Element("Options", "OptionsRules")));
        EXPECT_EQ(ButtonAction(Element("Options", "OptionsRules")), "MahjongRules"_intern);
        ASSERT_TRUE(IsButton(Element("Options", "OptionsPractice")));
        EXPECT_EQ(ButtonAction(Element("Options", "OptionsPractice")), "MahjongPractice"_intern);
        for (const char* name : kStatsButtons) {
            ASSERT_TRUE(IsButton(Element("Options", name))) << name;
            EXPECT_EQ(ButtonAction(Element("Options", name)), "MahjongStats"_intern) << name;
        }
        EXPECT_EQ(ButtonAction(Element("HudMenu", "Options")), "MahjongOptions"_intern);
    }

    TEST_F(MahjongOptionsTest, ThePagePassesTheSizeMatrixInEveryLanguageAndEveryWordFitsAndEveryControlIsATouchTarget) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            Require(Canvas("Options")).UpdateLayout(kViewWidth, kViewHeight);
            for (const char* name : Controls()) {
                const UIElement* control = Element("Options", name);
                ASSERT_NE(control, nullptr) << name;
                EXPECT_GE(control->rect.h, kMinControlHeight) << name;
            }
            ExpectPassesTheMatrix("Options", EngineTouchMinimum());
            for (const auto& output : kWordOutputs) {
                ExpectWordsFit("Options", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Options")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
    }

    TEST_F(MahjongOptionsTest, ThePageShowsTheWordsOfTheTableInTheLanguageOfTheGame) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            const UIStrings& strings = CoreManager::GetUIStrings();
            Draw();
            EXPECT_EQ(Text("Title"), Tr(strings, "options.title").c_str());
            EXPECT_EQ(Text("Back"), Tr(strings, "options.back").c_str());
            EXPECT_EQ(Text("OptionsPractice"), Tr(strings, "options.practice").c_str());
            EXPECT_EQ(Text("OptionsStats"), Tr(strings, "options.statistics").c_str());
            EXPECT_EQ(Text("LanguageCaption"), Tr(strings, "setup.language").c_str());
            EXPECT_EQ(Text("HintsCaption"), Tr(strings, "setup.hints").c_str());
            EXPECT_EQ(Text("HintsOff"), Tr(strings, "setup.off").c_str());
            EXPECT_EQ(Text("HintsHints"), Tr(strings, "options.hintsHints").c_str());
            EXPECT_EQ(Text("HintsCoach"), Tr(strings, "options.hintsCoach").c_str());
            EXPECT_EQ(Text(kSpeed.caption), Tr(strings, "options.speed").c_str());
            EXPECT_EQ(Text("SpeedSlow"), Tr(strings, "options.speedSlow").c_str());
            EXPECT_EQ(Text("SpeedNormal"), Tr(strings, "options.speedNormal").c_str());
            EXPECT_EQ(Text("SpeedFast"), Tr(strings, "options.speedFast").c_str());
            EXPECT_EQ(Text("SoundCaption"), Tr(strings, "options.sound").c_str());
            EXPECT_EQ(Text("SoundOff"), Tr(strings, "setup.off").c_str());
            EXPECT_EQ(Text("SoundQuiet"), Tr(strings, "options.soundQuiet").c_str());
            EXPECT_EQ(Text("SoundFull"), Tr(strings, "options.soundFull").c_str());
            EXPECT_EQ(Text("ThemeCaption"), Tr(strings, "options.theme").c_str());
            EXPECT_EQ(Text("ThemeClassic"), Tr(strings, "options.themeClassic").c_str());
            EXPECT_EQ(Text("ThemeNavy"), Tr(strings, "options.themeNavy").c_str());
        });
    }

    TEST_F(MahjongOptionsTest, ThePlateLiesInTheSafeAreaAndTheRowsInThePlateOneUnderTheOtherAndEveryControlIsATouchTargetInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        auto page = Canvas("Options");
        ASSERT_TRUE(page);
        const float minTouch = EngineTouchMinimum();
        Vector<const char*> bands{"Title"};
        for (const PageRow& row : kRows) {
            bands.push_back(row.row);
        }
        bands.push_back("ButtonRow");

        const CanvasScaleMode modes[] = {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize};
        const float userScales[] = {1.0f, 1.5f};
        size_t cases = 0;
        ForEachMatrixWindow([&](const MatrixWindow& window) {
            for (const CanvasScaleMode mode : modes) {
                for (const float userScale : userScales) {
                    const String label = Format("{} {} x{}", window.label.c_str(), EnumUtils<CanvasScaleMode>::ToString(mode).data(), userScale).c_str();
                    const UICanvasResolved resolved = LayOutInWindow(*page, window, mode, userScale);
                    const UIElement* plate = Element("Options", "Plate");
                    ASSERT_NE(plate, nullptr);
                    ASSERT_FALSE(plate->rect.IsEmpty()) << label;
                    const Rect& safe = resolved.contentBounds;
                    EXPECT_GE(plate->rect.x, safe.x - 0.01f) << label;
                    EXPECT_GE(plate->rect.y, safe.y - 0.01f) << label;
                    EXPECT_LE(plate->rect.x + plate->rect.w, safe.x + safe.w + 0.01f) << label;
                    EXPECT_LE(plate->rect.y + plate->rect.h, safe.y + safe.h + 0.01f) << label;

                    const UIElement* previous = nullptr;
                    for (const char* name : bands) {
                        const UIElement* band = Element("Options", name);
                        ASSERT_NE(band, nullptr) << name;
                        if (band->rect.IsEmpty()) {
                            EXPECT_STREQ(name, "Title") << label << ": only the title may give way";
                            continue;
                        }
                        EXPECT_GE(band->rect.y, plate->rect.y - 0.01f) << label << " " << name;
                        EXPECT_LE(band->rect.y + band->rect.h, plate->rect.y + plate->rect.h + 0.01f) << label << " " << name;
                        if (previous != nullptr) {
                            EXPECT_GE(band->rect.y, previous->rect.y + previous->rect.h - 0.01f) << label << " " << name << " overlaps the one above";
                        }
                        previous = band;
                    }
                    for (const char* name : Controls()) {
                        const UIElement* control = Element("Options", name);
                        ASSERT_NE(control, nullptr) << name;
                        ASSERT_FALSE(control->rect.IsEmpty()) << label << " " << name;
                        EXPECT_GE(control->rect.x, plate->rect.x - 0.01f) << label << " " << name;
                        EXPECT_LE(control->rect.x + control->rect.w, plate->rect.x + plate->rect.w + 0.01f) << label << " " << name;
                        EXPECT_GE(std::min(control->rect.w, control->rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << name;
                    }
                    int statisticsButtons = 0;
                    for (const char* name : kStatsButtons) {
                        const UIElement* control = Element("Options", name);
                        ASSERT_NE(control, nullptr) << name;
                        if (control->rect.IsEmpty()) {
                            continue;
                        }
                        ++statisticsButtons;
                        EXPECT_GE(std::min(control->rect.w, control->rect.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << label << " " << name;
                        EXPECT_LE(control->rect.y + control->rect.h, plate->rect.y + plate->rect.h + 0.01f) << label << " " << name;
                    }
                    EXPECT_EQ(statisticsButtons, 1) << label;
                    ++cases;
                }
            }
        });
        EXPECT_EQ(cases, BECore::Tests::UILayoutMatrix().size() * std::size(modes) * std::size(userScales));
    }

    TEST_F(MahjongOptionsTest, ThePageIsTheModalAnatomyWhereThereIsRoomAndTheTwoVariantsGiveWayInASmallCanvas) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        auto page = Canvas("Options");
        ASSERT_TRUE(page);

        LayOutInWindow(*page, DesignWindow());
        const Rect plate = Require(Element("Options", "Plate")).rect;
        EXPECT_NEAR(plate.h, kRoomyPlateHeight, 0.01f);
        EXPECT_NEAR(plate.h, Require(Require(Element("Options", "Plate")).style.rect.maxHeight).value, 0.01f);
        EXPECT_TRUE(SameColor(Require(Element("Options", "Plate")).color, PaletteColor("surface")));
        EXPECT_TRUE(SameColor(Require(Element("Options", "Dim")).color, PaletteColor("scrim")));
        const UIElement* title = Element("Options", "Title");
        ASSERT_NE(title, nullptr);
        EXPECT_NEAR(title->rect.h, kModalTitleHeight, 0.01f);
        EXPECT_TRUE(SameColor(title->color, PaletteColor("header")));
        EXPECT_EQ(title->rect.x, plate.x + kModalPadding);
        EXPECT_EQ(title->rect.y, plate.y + kModalPadding);

        const Rect* above = &title->rect;
        for (const PageRow& entry : kRows) {
            SCOPED_TRACE(entry.row);
            const UIElement* row = Element("Options", entry.row);
            ASSERT_NE(row, nullptr);
            EXPECT_NEAR(row->rect.h, kRowHeight, 0.01f);
            EXPECT_TRUE(SameColor(row->color, PaletteColor("surfaceRaised")));
            EXPECT_EQ(GapBelow(*above, row->rect), kModalGap);
            above = &row->rect;
            const UIElement* caption = Element("Options", entry.caption);
            const UIElement* group = Element("Options", entry.group);
            ASSERT_TRUE(caption != nullptr && group != nullptr);
            EXPECT_NEAR(caption->rect.w, entry.captionWidth, 0.01f);
            EXPECT_TRUE(SameColor(Require(caption->GetComponent<UITextComponent>()).textColor, PaletteColor("textMuted")));
            EXPECT_EQ(caption->rect.x, row->rect.x + kRowPadding);
            EXPECT_EQ(group->rect.x, caption->rect.x + caption->rect.w + kModalGap);
            EXPECT_EQ(group->rect.x + group->rect.w, row->rect.x + row->rect.w - kRowPadding);
            EXPECT_EQ(group->rect.y, row->rect.y + kRowPadding);
            EXPECT_EQ(group->rect.y + group->rect.h, row->rect.y + row->rect.h - kRowPadding);
            for (const char* name : Span<const char* const>(entry.segments, entry.count)) {
                const auto* segment = Element("Options", name);
                ASSERT_NE(segment, nullptr) << name;
                EXPECT_TRUE(SameColor(segment->selectedColor, PaletteColor("primary"))) << name;
                EXPECT_TRUE(SameColor(segment->color, PaletteColor("neutral"))) << name;
                EXPECT_EQ(segment->rect.h, group->rect.h) << name;
            }
        }
        const UIElement* back = Element("Options", "Back");
        ASSERT_NE(back, nullptr);
        EXPECT_TRUE(SameColor(back->color, PaletteColor("primary")));
        EXPECT_EQ(back->rect.h, kMainButtonHeight);
        EXPECT_EQ(GapBelow(*above, back->rect), kModalSectionGap);
        const UIElement* rules = Element("Options", "OptionsRules");
        ASSERT_NE(rules, nullptr);
        EXPECT_EQ(rules->rect.h, kMainButtonHeight);
        const UIElement* practice = Element("Options", "OptionsPractice");
        ASSERT_NE(practice, nullptr);
        EXPECT_EQ(practice->rect.h, kMainButtonHeight);
        const UIElement* stats = Element("Options", "OptionsStats");
        ASSERT_NE(stats, nullptr);
        EXPECT_EQ(stats->rect.h, kMainButtonHeight);
        EXPECT_EQ(rules->rect.y, back->rect.y) << "the buttons are one row";
        EXPECT_EQ(practice->rect.y, back->rect.y);
        EXPECT_EQ(stats->rect.y, back->rect.y);
        EXPECT_EQ(rules->rect.x, plate.x + kModalPadding);
        EXPECT_NEAR(practice->rect.x, rules->rect.x + rules->rect.w + kModalGap, 0.01f);
        EXPECT_NEAR(stats->rect.x, practice->rect.x + practice->rect.w + kModalGap, 0.01f);
        EXPECT_NEAR(back->rect.x, stats->rect.x + stats->rect.w + kModalGap, 0.01f);
        EXPECT_EQ(back->rect.x + back->rect.w, plate.x + plate.w - kModalPadding);
        EXPECT_EQ(back->rect.y + back->rect.h, plate.y + plate.h - kModalPadding) << "the plate holds the row of the buttons and nothing more";

        // A canvas of 320 units (a 480 px window at the user scale 1.5): no title, narrower captions, the plate the whole safe width
        LayOutInWindow(*page, WindowOf(480.0f, 480.0f), CanvasScaleMode::ConstantPixelSize, 1.5f);
        EXPECT_TRUE(Require(Element("Options", "Title")).rect.IsEmpty());
        EXPECT_TRUE(Require(Element("Options", kSpeed.caption)).rect.IsEmpty()) << "the caption of the speed gives its room to the three words";
        EXPECT_TRUE(Require(Element("Options", "ThemeCaption")).rect.IsEmpty()) << "and so does the theme's";
        EXPECT_NEAR(Require(Element("Options", "Plate")).rect.w, page->GetLayout().GetResolved().contentBounds.w, 0.01f);
        for (const PageRow& row : kRows) {
            EXPECT_GT(Require(Element("Options", row.row)).rect.h, 0.0f) << row.row << ": nothing but the title is dropped";
        }
        EXPECT_GT(Require(Element("Options", "Back")).rect.h, 0.0f);
        EXPECT_TRUE(Require(Element("Options", "OptionsStats")).rect.IsEmpty());
        const Rect& narrow = Require(Element("Options", "OptionsStatsNarrow")).rect;
        EXPECT_LE(narrow.y + narrow.h, Require(Element("Options", "ButtonRow")).rect.y) << "the statistics have a row of their own over the buttons";

        // A canvas that is only narrow keeps the title
        LayOutInWindow(*page, WindowOf(480.0f, 853.0f), CanvasScaleMode::ConstantPixelSize, 1.5f);
        EXPECT_FALSE(Require(Element("Options", "Title")).rect.IsEmpty());
        EXPECT_TRUE(Require(Element("Options", "HintsCaption")).rect.IsEmpty()) << "the three words of the hints need the room of the caption";
        EXPECT_LT(Require(Element("Options", "LanguageCaption")).rect.w, kRows[0].captionWidth);
    }

    TEST_F(MahjongOptionsTest, ThePageIsACardWithTheThreeGroupsOnRaisedRowsAndTheButtonsOfTheirRoles) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        LayOutInWindow(Require(Canvas("Options")), DesignWindow());

        const UIElement* plate = Element("Options", "Plate");
        ASSERT_NE(plate, nullptr);
        EXPECT_EQ(plate->box.cornerRadius.topLeft, static_cast<float>(kCornerLarge));
        EXPECT_GT(plate->box.borderWidth, 0.0f);

        const UIElement* title = Element("Options", "Title");
        ASSERT_NE(title, nullptr);
        EXPECT_EQ(title->box.cornerRadius.topLeft, static_cast<float>(kCornerMiddle));
        EXPECT_EQ(Require(title->GetComponent<UITextComponent>()).fontFamily, PoolString::Intern(kFontFamilyDisplay)) << "the headline is in the display font";

        for (const PageRow& entry : kRows) {
            const char* name = entry.row;
            const UIElement* row = Element("Options", name);
            ASSERT_NE(row, nullptr) << name;
            EXPECT_EQ(row->box.cornerRadius.topLeft, static_cast<float>(kCornerSmall)) << name;
            EXPECT_GT(row->box.borderWidth, 0.0f) << name << ": a raised row";
        }
        for (const char* name : {"OptionsRules", "OptionsPractice", "OptionsStats", "Back"}) {
            const UIElement* button = Element("Options", name);
            ASSERT_NE(button, nullptr) << name;
            EXPECT_EQ(button->box.cornerRadius.topLeft, static_cast<float>(kCornerMiddle)) << name;
            EXPECT_EQ(Require(button->GetComponent<UITextComponent>()).fontWeight, kFontWeightBold) << name;
        }
        EXPECT_TRUE(SameColor(Require(Element("Options", "OptionsRules")).color, PaletteColor("neutral")));
        EXPECT_TRUE(SameColor(Require(Element("Options", "OptionsPractice")).color, PaletteColor("neutral")));
        EXPECT_TRUE(SameColor(Require(Element("Options", "OptionsStats")).color, PaletteColor("neutral")));
        EXPECT_TRUE(SameColor(Require(Element("Options", "Back")).color, PaletteColor("primary")));
    }

    // ----- the practice -----

    TEST_F(MahjongOptionsTest, PracticeClosesThePageAndTheMenuIsHiddenUntilThePracticeCloses) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        const Match* local = &_game->GetMatch();

        ASSERT_TRUE(ClickElement("Options", "OptionsPractice"));
        Draw();

        EXPECT_TRUE(_game->IsPracticeOpen());
        EXPECT_FALSE(OptionsShown());
        EXPECT_FALSE(CanvasShown("HudMenu"));
        EmitAction("MahjongOptions");
        EXPECT_FALSE(_game->IsOptionsOpen()) << "its button is hidden: the action is out of date";

        ASSERT_TRUE(ClickElement("Actions", "PracticeClose"));
        Draw();
        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_EQ(&_game->GetMatch(), local);
        EXPECT_TRUE(CanvasShown("HudMenu"));
        EXPECT_FALSE(OptionsShown()) << "closing returns to the table";
    }

    TEST_F(MahjongOptionsTest, ThePracticeActionIsIgnoredWhileThePageIsClosed) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        EmitAction("MahjongPractice");
        EXPECT_FALSE(_game->IsPracticeOpen()) << "under Setup";
        _game->CloseSetup();
        EmitAction("MahjongPractice");
        EXPECT_FALSE(_game->IsPracticeOpen()) << "on the bare table";
    }

    TEST_F(MahjongOptionsTest, AReviewActionInThePracticeOpensNothingOverAHandOverOfTheLocalTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        TableSession& session = _game->GetSession();
        for (int guard = 0; guard < kActionLimit && session.GetPhase() == SessionPhase::Playing; ++guard) {
            session.RunComputers();
            if (session.GetPhase() != SessionPhase::Playing) {
                break;
            }
            const Vector<HandAction> actions = Hand().LegalActions(session.Actor());
            ASSERT_FALSE(actions.empty());
            ASSERT_TRUE(session.PerformPerson(actions.front()).has_value());
        }
        Draw();
        ASSERT_TRUE(_game->ReviewOffered());
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        Draw();

        EmitAction("MahjongReview");

        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_TRUE(_game->IsPracticeOpen());
    }

    // ----- nothing behind the page takes input -----

    TEST_F(MahjongOptionsTest, TheDimCoversTheWindowSoTheButtonsOfTheHudUnderItTakeNoClick) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        auto page = Canvas("Options");
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(page && menu);

        ForEachMatrixWindow([&](const MatrixWindow& window) {
            LayOutInWindow(*page, window);
            const UIElement* dim = Element("Options", "Dim");
            ASSERT_NE(dim, nullptr);
            const Rect dimOutput = page->GetLayout().GetResolved().transform.ToOutput(dim->rect.x, dim->rect.y, dim->rect.w, dim->rect.h);
            EXPECT_LE(dimOutput.x, 0.01f) << window.label.c_str();
            EXPECT_LE(dimOutput.y, 0.01f) << window.label.c_str();
            EXPECT_GE(dimOutput.x + dimOutput.w, window.outputWidth - 0.01f) << window.label.c_str();
            EXPECT_GE(dimOutput.y + dimOutput.h, window.outputHeight - 0.01f) << window.label.c_str();
        });

        // In the design window a click on the place of a HUD button is the dim's
        for (const auto& canvas : {page, menu}) {
            LayOutInWindow(*canvas, DesignWindow());
        }
        ASSERT_TRUE(menu->TakesInput());
        ClickElement("HudMenu", "NewGame");
        ClickElement("HudMenu", "Options");
        EXPECT_TRUE(OptionsShown());
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    // ----- what the rows do -----

    TEST_F(MahjongOptionsTest, EachRowChangesTheGameAndItsVariableAndSelectsItsSegment) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        ASSERT_TRUE(_game->HintsOn());
        ASSERT_EQ(_game->GetLanguage(), "en"_intern);

        ASSERT_EQ(_game->GetHintsMode(), HintsMode::Hints);
        EXPECT_TRUE(Selected("Options", "HintsHints"));
        for (const HintsMode mode : {HintsMode::Off, HintsMode::Coach, HintsMode::Hints, HintsMode::Off}) {
            SCOPED_TRACE(HintsModeText(mode).data());
            const char* segment = mode == HintsMode::Off ? "HintsOff" : (mode == HintsMode::Hints ? "HintsHints" : "HintsCoach");
            ASSERT_TRUE(ClickElement("Options", segment));
            Draw();
            EXPECT_EQ(_game->GetHintsMode(), mode);
            EXPECT_EQ(Var("hintsChoice"), HintsModeText(mode).data());
            for (const char* other : {"HintsOff", "HintsHints", "HintsCoach"}) {
                EXPECT_EQ(Selected("Options", other), StringView(other) == segment) << other;
            }
        }
        EXPECT_FALSE(_game->HintsOn());

        ASSERT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Normal);
        EXPECT_TRUE(Selected("Options", "SpeedNormal"));
        for (size_t index = 0; index < EnumUtils<AnimationSpeed>::Count(); ++index) {
            const AnimationSpeed speed = EnumUtils<AnimationSpeed>::Values()[index];
            SCOPED_TRACE(SpeedText(speed).data());
            ASSERT_TRUE(ClickElement("Options", kSpeed.segments[index]));
            Draw();
            EXPECT_EQ(_game->GetAnimationSpeed(), speed);
            EXPECT_EQ(Var("speedChoice"), SpeedText(speed).data());
            EXPECT_TRUE(Selected("Options", kSpeed.segments[index]));
        }
        EXPECT_FALSE(Selected("Options", "SpeedNormal"));
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Fast);

        ASSERT_TRUE(ClickElement("Options", "LanguageRu"));
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(Var("language"), "ru");
        EXPECT_TRUE(Selected("Options", "LanguageRu"));
        EXPECT_EQ(Text("Back"), Tr(CoreManager::GetUIStrings(), "options.back").c_str()) << "the page is in the new language at once";

        // And back: every row, both ways, goes through the one list
        for (const PageRow& row : kRows) {
            const char* segment = row.segments[row.defaultSegment];
            ASSERT_TRUE(ClickElement("Options", segment)) << segment;
            Draw();
            EXPECT_TRUE(Selected("Options", segment)) << segment;
            EXPECT_EQ(Var(row.variable), row.values[row.defaultSegment]) << row.variable;
        }
        EXPECT_TRUE(_game->HintsOn());
        EXPECT_EQ(_game->GetLanguage(), "en"_intern);
    }

    TEST_F(MahjongOptionsTest, TheHintsRowTakesOnlyItsThreeIdsAndOnlyWhileThePageIsOpen) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        for (const char* value : {"", "on", "coach ", "Coach", "HINTS", "1", "warp"}) {
            EmitAction("MahjongSetHints", value);
            EXPECT_EQ(_game->GetHintsMode(), HintsMode::Hints) << "'" << value << "'";
        }
        EmitAction("MahjongSetHints", "coach");
        EXPECT_EQ(_game->GetHintsMode(), HintsMode::Coach);
        EXPECT_TRUE(_game->HintsOn()) << "the coach includes the hints";
        ASSERT_TRUE(ClickElement("Options", "Back"));
        EmitAction("MahjongSetHints", "off");
        EXPECT_EQ(_game->GetHintsMode(), HintsMode::Coach) << "the page is closed: the event is out of date";
    }

    TEST_F(MahjongOptionsTest, TheSpeedTakesEffectAtOnceIsKeptByANewMatchAndAnUnknownSpeedIsIgnored) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        EmitAction("MahjongSetSpeed", "slow");
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Slow);
        EmitAction("MahjongSetSpeed", "warp");
        EmitAction("MahjongSetSpeed", "");
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Slow) << "text that is no speed changes nothing";
        ASSERT_TRUE(ClickElement("Options", "Back"));
        EmitAction("MahjongSetSpeed", "fast");
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Slow) << "the page is closed: the event is out of date";
        EmitAction("MahjongStart");
        ASSERT_TRUE(_game->GetMatch().GetPhase() != MatchPhase::NotStarted);
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Slow);
        ASSERT_TRUE(_game->StartMatch(7).has_value());
        EXPECT_EQ(_game->GetAnimationSpeed(), AnimationSpeed::Slow) << "a match does not reset the speed";
    }

    TEST_F(MahjongOptionsTest, ThePageOpensOnWhatTheGameHasNow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        _game->SetAnimationSpeed(AnimationSpeed::Slow);
        CoreManager::GetUIVars().Set("speedChoice"_intern, "fast");
        CoreManager::GetUIVars().Set("language"_intern, "ru");
        _game->OpenOptions();
        Draw();
        EXPECT_EQ(Var("language"), "en");
        EXPECT_EQ(Var("speedChoice"), "slow");
        EXPECT_TRUE(Selected("Options", "SpeedSlow"));
        EXPECT_TRUE(Selected("Options", "LanguageEn"));
        EXPECT_TRUE(Selected("Options", "HintsHints")) << "the hints component publishes while the page is open";
    }

    TEST_F(MahjongOptionsTest, ThePageOpensOnTheThemeOfTheGame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        CoreManager::GetUIVars().Set("themeChoice"_intern, "classic");
        _game->OpenOptions();
        Draw();
        EXPECT_EQ(Var("themeChoice"), "navy");
        EXPECT_TRUE(Selected("Options", "ThemeNavy"));
        EXPECT_FALSE(Selected("Options", "ThemeClassic"));
    }

    TEST_F(MahjongOptionsTest, ThePageHasOneSegmentPerShippedTheme) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        const UIElement* found = Element("Options", "ThemeChoice");
        const auto* group = found != nullptr ? found->Cast<UISegmented>() : nullptr;
        ASSERT_NE(group, nullptr);
        Vector<String> segmentIds;
        for (const auto& child : group->children) {
            ASSERT_NE(child.Get(), nullptr);
            segmentIds.push_back(String(ButtonValue(child.Get()).ToStringView()));
            // The picture tool names a segment `Theme` + the id with a capital
            String expectedName = Format("Theme{}", ButtonValue(child.Get()).ToStringView());
            expectedName[5] = static_cast<char>(std::toupper(static_cast<unsigned char>(expectedName[5])));
            EXPECT_EQ(String(child->name.ToStringView()), expectedName);
        }
        Vector<String> themeIds;
        for (const PoolString theme : CoreManager::GetUIThemes().GetThemes()) {
            themeIds.push_back(String(theme.ToStringView()));
        }
        std::sort(segmentIds.begin(), segmentIds.end());
        std::sort(themeIds.begin(), themeIds.end());
        EXPECT_EQ(segmentIds, themeIds) << "a theme without a segment, or a segment without a theme";
    }

    TEST_F(MahjongOptionsTest, TheThemeTakesEffectAtOnceAndOnlyAnIdOfTheTableWhileThePageIsOpen) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        ASSERT_EQ(_game->GetTheme(), "classic"_intern);
        EXPECT_TRUE(Selected("Options", "ThemeClassic"));
        ASSERT_TRUE(ClickElement("Options", "ThemeNavy"));
        Draw();
        EXPECT_EQ(_game->GetTheme(), "navy"_intern);
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), "navy"_intern);
        EXPECT_EQ(Var("themeChoice"), "navy");
        EXPECT_TRUE(Selected("Options", "ThemeNavy"));
        EXPECT_FALSE(Selected("Options", "ThemeClassic"));

        for (const char* value : {"nope", "", "Navy", "NAVY ", "1"}) {
            EmitAction("MahjongSetTheme", value);
            EXPECT_EQ(_game->GetTheme(), "navy"_intern) << "'" << value << "'";
            EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), "navy"_intern) << "'" << value << "'";
            EXPECT_EQ(Var("themeChoice"), "navy") << "the variable shows what the game has: '" << value << "'";
        }

        ASSERT_TRUE(ClickElement("Options", "Back"));
        Draw();
        EmitAction("MahjongSetTheme", "classic");
        EXPECT_EQ(_game->GetTheme(), "navy"_intern) << "the page is closed: the event is out of date";
        EXPECT_EQ(CoreManager::GetUIThemes().GetTheme(), "navy"_intern);
    }

    // ----- Back and the end of Setup -----

    TEST_F(MahjongOptionsTest, BackGoesBackToTheTableAndOpensNoSetup) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        EXPECT_FALSE(_game->IsSetupOpen()) << "the page lies over the table, not over the seat choice";
        ASSERT_TRUE(ClickElement("Options", "Back"));
        Draw();

        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(OptionsShown());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(_game->IsTablePaused());
    }

    TEST_F(MahjongOptionsTest, TheTablePausesWhileThePageIsOpenAndThePageClosesWithSetup) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        EXPECT_TRUE(_game->IsTablePaused());
        _game->CloseSetup();
        Draw();
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(OptionsShown());
        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(_game->IsTablePaused());
    }

    TEST_F(MahjongOptionsTest, AStartWhileThePageIsOpenClosesBothAndAClickOfTheClosedPageChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(OpenPage());
        ASSERT_TRUE(_game->StartMatch(7).has_value());  // a control client: the match begins and every page is closed
        Draw();
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(OptionsShown());
        const PoolString language = _game->GetLanguage();
        EmitAction("MahjongSetLanguage", language == "ru"_intern ? "en" : "ru");
        EXPECT_EQ(_game->GetLanguage(), language);
    }

}  // namespace BECore::Mahjong::Tests
