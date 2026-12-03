#include <BECore/File/File.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/AppLifecycle.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIInputClicker.h>
#include <BECore/UI/UIVars.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The screen `Statistics` of the shipped scene (`config/nodes/MahjongStats.xml`, `MahjongStatsComponent`) over the numbers of
 * `golden/stats/stats_online.save` (the device's numbers of `stats.save` and online ones beside them), read from a temporary save folder
 * as the executable reads its own.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kNode = "Stats";
        constexpr const char* kStatsFile = "stats.save";
        constexpr const char* kGoldenFile = "stats_online.save";
        constexpr int kGoldenOnlineMatches = 2;
        constexpr int kGoldenOnlineRecent = 2;
        constexpr int kGoldenClassicMatches = 3;
        constexpr int kGoldenBestTiles = 14;
        constexpr int kGoldenRecentMatches = 4;
        constexpr int kPagesOfTheGolden = static_cast<int>(StatsSection::Recent) - static_cast<int>(StatsSection::Matches) + (kGoldenRecentMatches + kStatsMatchesPerPage - 1) / kStatsMatchesPerPage;

        constexpr const char* kButtons[] = {"StatsSource", "StatsFilterPrev", "StatsFilterNext", "StatsPagePrev", "StatsPageNext", "StatsReset", "Back"};
        constexpr const char* kBands[] = {"Title", "FilterRow", "Page", "PagerRow", "ButtonRow"};

        String Numbered(const char* base, int index) {
            return Format("{}{}", base, index);
        }

        MatrixWindow StatsWindow(float width, float height) {
            MatrixWindow window;
            window.label = Format("{}x{}", static_cast<int>(width), static_cast<int>(height));
            window.outputWidth = width;
            window.outputHeight = height;
            return window;
        }

    }  // namespace

    class MahjongStatsSceneTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            _folder = BECore::Tests::TestTempDirectory("BagiMahjongStatsSceneTest");
            BECore::Tests::MakeEmptyDirectory(_folder);
            BECore::Tests::WriteFile(_folder / kStatsFile, BECore::Tests::ReadFile(Path(__FILE__).Parent() / "golden" / "stats" / kGoldenFile));
            SetMatchSaveDirectory(_folder);
            MahjongTableTestBase::SetUp();
        }

        void TearDown() override {
            MahjongTableTestBase::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        void OpenScreen() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->CloseSetup();
            Draw();
            ASSERT_FALSE(_game->GetStats().recent.empty()) << "the golden numbers were read";
            ASSERT_NO_FATAL_FAILURE(OpenFromOptions());
        }

        void OpenFromOptions() {
            ASSERT_TRUE(ClickElement("HudMenu", "Options"));
            Draw();
            ASSERT_TRUE(ClickElement("Options", "OptionsStats"));
            Draw();
            ASSERT_TRUE(CanvasShown(kNode));
        }

        void Press(const char* element) {
            ASSERT_TRUE(ClickElement(kNode, element)) << element;
            Draw();
        }

        void TapOn(const char* element) {
            SettleTransitions();
            const Rect rect = Require(Element(kNode, element)).rect;
            ASSERT_TRUE(Tap(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f)) << element;
            Draw();
        }

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
            Draw();
        }

        String Text(const char* element) const {
            return DropdownAwareText(Element(kNode, element));
        }

        bool Shown(const char* element) const {
            return !Require(Element(kNode, element)).rect.IsEmpty();
        }

        bool Disabled(const char* element) const {
            return Require(Element(kNode, element)).IsDisabled();
        }

        int RowsShown() const {
            int shown = 0;
            for (int i = 0; i < kStatsRows; ++i) {
                shown += Shown(Numbered("StatsRow", i).c_str()) ? 1 : 0;
            }
            return shown;
        }

        int TilesShown() const {
            if (!Shown("StatsTiles")) {
                return 0;
            }
            int shown = 0;
            for (int i = 0; i < kMaxWinningTiles; ++i) {
                shown += Shown(Numbered("StatsTile", i).c_str()) ? 1 : 0;
            }
            return shown;
        }

        /// The page as it is now holds its layout and its words on the size matrix.
        void ExpectFits(const char* state) {
            SCOPED_TRACE(state);
            ExpectPassesTheMatrix(kNode, EngineTouchMinimum());
            for (const auto& output : kWordOutputs) {
                ExpectWordsFit(kNode, output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(kNode)), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front().c_str());
            Draw();
        }

        Path _folder;
    };

    TEST_F(MahjongStatsSceneTest, TheFileHasAsManyRowsAndTilePicturesAsAPageCanHold) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        const auto canvas = Canvas(kNode);
        ASSERT_TRUE(canvas);
        EXPECT_EQ(canvas->GetLayout().params.space, CanvasSpace::Screen);
        for (int i = 0; i < kStatsRows; ++i) {
            EXPECT_NE(Element(kNode, Numbered("StatsRow", i).c_str()), nullptr) << i;
        }
        EXPECT_EQ(Element(kNode, Numbered("StatsRow", kStatsRows).c_str()), nullptr);
        for (int i = 0; i < kMaxWinningTiles; ++i) {
            EXPECT_NE(Element(kNode, Numbered("StatsTile", i).c_str()), nullptr) << i;
        }
        EXPECT_EQ(Element(kNode, Numbered("StatsTile", kMaxWinningTiles).c_str()), nullptr);
    }

    TEST_F(MahjongStatsSceneTest, TheButtonOfOptionsOpensTheFirstPageOverThePausedTable) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());

        EXPECT_TRUE(_game->IsStatsOpen());
        EXPECT_TRUE(_game->IsTablePaused());
        EXPECT_FALSE(OptionsShown());
        const UIStrings& strings = CoreManager::GetUIStrings();
        EXPECT_EQ(Text("Title"), Tr(strings, "stats.title.matches"));
        EXPECT_EQ(Text("StatsFilter"), Tr(strings, "stats.filter.all"));
        EXPECT_EQ(Text("StatsCaption0"), Tr(strings, "stats.row.matches"));
        EXPECT_EQ(Text("StatsValue0"), "4");
        EXPECT_EQ(RowsShown(), kStatsRows);
        EXPECT_EQ(TilesShown(), 0);
        EXPECT_FALSE(Shown("StatsNote"));
        EXPECT_FALSE(Shown("StatsConfirm"));
        EXPECT_FALSE(Disabled("StatsFilterNext"));
        EXPECT_TRUE(Disabled("StatsPagePrev"));
        EXPECT_FALSE(Disabled("StatsPageNext"));
        EXPECT_FALSE(Disabled("StatsReset"));
    }

    TEST_F(MahjongStatsSceneTest, ClicksAndTapsStepTheFilterAndThePages) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        const UIStrings& strings = CoreManager::GetUIStrings();

        ASSERT_NO_FATAL_FAILURE(Press("StatsFilterNext"));
        EXPECT_NE(Text("StatsFilter"), Tr(strings, "stats.filter.all"));
        EXPECT_EQ(Text("StatsValue0"), Format("{}", kGoldenClassicMatches));

        ASSERT_NO_FATAL_FAILURE(TapOn("StatsPageNext"));
        EXPECT_EQ(Text("Title"), Tr(strings, "stats.title.hands"));
        EXPECT_EQ(RowsShown(), kStatsRows - 1);

        ASSERT_NO_FATAL_FAILURE(Press("StatsPageNext"));
        EXPECT_EQ(Text("Title"), Tr(strings, "stats.title.best"));
        EXPECT_EQ(TilesShown(), kGoldenBestTiles);
        const UIImageComponent* first = Require(Element(kNode, "StatsTile0")).GetComponent<UIImageComponent>();
        ASSERT_NE(first, nullptr);
        EXPECT_EQ(first->sprite, PoolString::Intern(SpriteName(T("1p"))));

        ASSERT_NO_FATAL_FAILURE(Press("StatsPageNext"));
        EXPECT_EQ(Text("Title"), Tr(strings, "stats.title.recent"));
        EXPECT_EQ(Text("StatsFilter"), Tr(strings, "stats.filter.all"));
        EXPECT_TRUE(Disabled("StatsFilterNext"));
        EXPECT_EQ(RowsShown(), kStatsMatchesPerPage * kStatsRowsPerMatch);
        EXPECT_TRUE(Shown("StatsValue2"));
        EXPECT_FALSE(Shown("StatsValue1")) << "the points have the whole row";
        EXPECT_GT(Require(Element(kNode, "StatsCaption1")).rect.w, Require(Element(kNode, "StatsCaption2")).rect.w);
        EXPECT_EQ(TilesShown(), 0);

        ASSERT_NO_FATAL_FAILURE(TapOn("StatsPageNext"));
        EXPECT_EQ(_game->GetStatsScreen().Page(), kPagesOfTheGolden - 1);
        EXPECT_EQ(RowsShown(), (kGoldenRecentMatches - kStatsMatchesPerPage) * kStatsRowsPerMatch);
        EXPECT_TRUE(Disabled("StatsPageNext"));

        ASSERT_NO_FATAL_FAILURE(TapOn("StatsPagePrev"));
        EXPECT_EQ(_game->GetStatsScreen().Page(), kPagesOfTheGolden - 2);

        const uint64_t published = CoreManager::GetUIVars().GetVersion();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), published) << "a frame at rest publishes nothing";
    }

    TEST_F(MahjongStatsSceneTest, TheSourceButtonSwitchesBetweenTheDeviceAndTheOnlineNumbers) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        const UIStrings& strings = CoreManager::GetUIStrings();
        EXPECT_EQ(Text("StatsSource"), Tr(strings, "stats.source.local"));
        EXPECT_EQ(Text("StatsValue0"), "4");
        EXPECT_LT(Require(Element(kNode, "StatsSource")).rect.x, Require(Element(kNode, "StatsFilterPrev")).rect.x);
        ASSERT_NO_FATAL_FAILURE(Press("StatsFilterNext"));

        ASSERT_NO_FATAL_FAILURE(Press("StatsSource"));
        EXPECT_EQ(Text("StatsSource"), Tr(strings, "stats.source.online"));
        EXPECT_EQ(Text("StatsFilter"), Tr(strings, "stats.filter.all"));
        ASSERT_NO_FATAL_FAILURE(Press("StatsPageNext"));  // past the rating
        EXPECT_EQ(Text("StatsValue0"), Format("{}", kGoldenOnlineMatches));

        _game->GetStatsScreen().StepPage(_game->GetStats(), static_cast<int>(StatsSection::Recent));
        Draw();
        EXPECT_EQ(RowsShown(), kGoldenOnlineRecent * kStatsRowsPerMatch);
        EXPECT_EQ(Text("StatsCaption2"), Tr(strings, "stats.recent.online"));

        SettleTransitions();
        ASSERT_NO_FATAL_FAILURE(TapOn("StatsSource"));
        EXPECT_EQ(_game->GetStatsScreen().Source(), StatsSource::Device);
        EXPECT_EQ(Text("StatsSource"), Tr(strings, "stats.source.local"));
        EXPECT_NE(Text("StatsCaption2"), Tr(strings, "stats.recent.online"));
    }

    TEST_F(MahjongStatsSceneTest, ResetAsksFirstAndCancelKeepsTheNumbers) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        const MahjongStatsSave before = _game->GetStats();

        ASSERT_NO_FATAL_FAILURE(Press("StatsReset"));
        EXPECT_TRUE(Shown("StatsConfirm"));
        EXPECT_EQ(RowsShown(), 0);
        for (const char* hidden : {"StatsSource", "StatsFilterPrev", "StatsFilter", "StatsFilterNext", "StatsPagePrev", "StatsPager", "StatsPageNext", "StatsReset"}) {
            EXPECT_FALSE(Shown(hidden)) << hidden;
        }
        EXPECT_TRUE(Shown("Back"));
        EXPECT_EQ(_game->GetStats(), before) << "the question erases nothing";

        ASSERT_NO_FATAL_FAILURE(Press("StatsCancel"));
        EXPECT_FALSE(Shown("StatsConfirm"));
        EXPECT_EQ(RowsShown(), kStatsRows);
        EXPECT_TRUE(Shown("StatsReset"));
        EXPECT_EQ(_game->GetStats(), before);
    }

    TEST_F(MahjongStatsSceneTest, EraseEmptiesTheNumbersOfBothSourcesAndTheirSlotAndKeepsTheSource) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        ASSERT_NO_FATAL_FAILURE(Press("StatsSource"));
        ASSERT_NO_FATAL_FAILURE(Press("StatsPageNext"));
        ASSERT_NO_FATAL_FAILURE(Press("StatsReset"));

        ASSERT_NO_FATAL_FAILURE(TapOn("StatsErase"));

        EXPECT_FALSE(HasStats(_game->GetStats()));
        EXPECT_EQ(_game->GetStatsScreen().Source(), StatsSource::Online);
        EXPECT_TRUE(_game->IsStatsOpen());
        EXPECT_FALSE(Shown("StatsConfirm"));
        EXPECT_EQ(_game->GetStatsScreen().Page(), 0);
        EXPECT_TRUE(Disabled("StatsReset")) << "erasing says nothing of the rating";
        EXPECT_TRUE(Disabled("StatsFilterNext"));
        ASSERT_NO_FATAL_FAILURE(Press("StatsPageNext"));
        EXPECT_EQ(RowsShown(), 0);
        EXPECT_EQ(Text("StatsNote"), Tr(CoreManager::GetUIStrings(), "stats.empty"));
        EXPECT_FALSE(Disabled("StatsSource"));
        EXPECT_TRUE(Disabled("StatsReset"));
        EXPECT_TRUE(Disabled("StatsFilterNext"));

        _game->FlushSave();
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(_folder));
        const auto stored = store.LoadStats();
        ASSERT_TRUE(stored.has_value());
        EXPECT_FALSE(HasStats(*stored));
    }

    TEST_F(MahjongStatsSceneTest, BackAndEscapeTakeTheQuestionDownAndThenCloseTheScreen) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());

        ASSERT_NO_FATAL_FAILURE(Press("StatsReset"));
        PressEscape();
        EXPECT_FALSE(_game->GetStatsScreen().IsConfirmingReset());
        EXPECT_TRUE(CanvasShown(kNode));

        ASSERT_NO_FATAL_FAILURE(Press("StatsReset"));
        ASSERT_NO_FATAL_FAILURE(Press("Back"));
        EXPECT_FALSE(_game->GetStatsScreen().IsConfirmingReset());
        EXPECT_TRUE(CanvasShown(kNode));
        EXPECT_TRUE(HasStats(_game->GetStats()));

        ASSERT_NO_FATAL_FAILURE(Press("Back"));
        EXPECT_FALSE(_game->IsStatsOpen());
        EXPECT_FALSE(CanvasShown(kNode));
        EXPECT_FALSE(OptionsShown()) << "back to the table";
        EXPECT_FALSE(_game->IsTablePaused());

        SettleTransitions();
        ASSERT_NO_FATAL_FAILURE(OpenFromOptions());
        EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack());
        Draw();
        EXPECT_FALSE(_game->IsStatsOpen());
    }

    TEST_F(MahjongStatsSceneTest, ActionsOfAClosedScreenAndOfWhatLiesUnderItAreIgnored) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        EmitAction("MahjongStats");
        EXPECT_FALSE(_game->IsStatsOpen()) << "the button of Options with the page closed";
        const uint64_t turned = _game->GetStatsScreen().Version();
        for (const char* action : {"MahjongStatsSource", "MahjongStatsPageNext", "MahjongStatsFilterNext", "MahjongStatsReset", "MahjongStatsErase", "MahjongStatsBack"}) {
            EmitAction(action);
        }
        EXPECT_EQ(_game->GetStatsScreen().Version(), turned);
        EXPECT_TRUE(HasStats(_game->GetStats()));

        ASSERT_NO_FATAL_FAILURE(OpenFromOptions());
        EmitAction("MahjongStatsErase");
        EXPECT_TRUE(HasStats(_game->GetStats())) << "nothing was asked";
        for (const char* action : {"MahjongOptions", "MahjongRules", "MahjongPractice"}) {
            EmitAction(action);
        }
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_TRUE(_game->IsStatsOpen());
    }

    TEST_F(MahjongStatsSceneTest, ANewMatchAndTheSeatChoiceTakeTheScreenAway) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        _game->OpenSetup();
        Draw();
        EXPECT_FALSE(CanvasShown(kNode));
        EXPECT_TRUE(SetupShown());

        _game->CloseSetup();
        ASSERT_TRUE(_game->OpenStats());
        Draw();
        ASSERT_TRUE(CanvasShown(kNode));
        ASSERT_TRUE(_game->StartMatch(kSeed).has_value());
        Draw();
        EXPECT_FALSE(CanvasShown(kNode));
    }

    TEST_F(MahjongStatsSceneTest, ThePlateIsTheModalAnatomyAndASmallCanvasLowersTheButtonsAndShrinksTheTiles) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        _game->GetStatsScreen().StepPage(_game->GetStats(), static_cast<int>(StatsSection::BestHand) - static_cast<int>(StatsSection::Matches));
        Draw();
        auto canvas = Canvas(kNode);
        ASSERT_TRUE(canvas);
        const auto element = [&](const char* name) -> const UIElement& { return Require(Element(kNode, name)); };

        LayOutInWindow(*canvas, StatsWindow(kViewWidth, kViewHeight));
        const Rect plate = element("Plate").rect;
        EXPECT_NEAR(plate.h, Require(element("Plate").style.rect.maxHeight).value, 0.01f) << "the roomy plate is the sum of its rows";
        EXPECT_EQ(element("Title").rect.h, kModalTitleHeight);
        EXPECT_EQ(element("Back").rect.h, kMainButtonHeight);
        EXPECT_EQ(GapBelow(element("PagerRow").rect, element("ButtonRow").rect), kModalSectionGap);
        EXPECT_EQ(element("ButtonRow").rect.y + element("ButtonRow").rect.h, plate.y + plate.h - kModalPadding);
        EXPECT_LT(element("StatsReset").rect.x, element("Back").rect.x) << "Back is the last";
        EXPECT_TRUE(SameColor(element("StatsReset").color, PaletteColor("danger")));
        EXPECT_TRUE(SameColor(element("Back").color, PaletteColor("primary")));
        const float roomyTile = element("StatsTile0").rect.w;
        EXPECT_NEAR(element("StatsTile0").rect.y, element("StatsTile13").rect.y, 0.01f) << "a hand of fourteen tiles is one line";

        // A canvas of 320 units (a 480 px window at the user scale 1.5): no title, lower buttons, smaller tiles in two lines
        LayOutInWindow(*canvas, StatsWindow(480.0f, 480.0f), CanvasScaleMode::ConstantPixelSize, 1.5f);
        EXPECT_TRUE(element("Title").rect.IsEmpty());
        EXPECT_LT(element("Back").rect.h, kMainButtonHeight);
        EXPECT_LT(element("StatsTile0").rect.w, roomyTile);
        EXPECT_GT(element("StatsTile13").rect.y, element("StatsTile0").rect.y);
        const Rect page = element("Page").rect;
        for (const char* name : {"StatsRow0", "StatsRow2", "StatsTile0", "StatsTile13"}) {
            const Rect& rect = element(name).rect;
            EXPECT_GE(rect.y, page.y - 0.01f) << name;
            EXPECT_LE(rect.y + rect.h, page.y + page.h + 0.01f) << name << " lies in the page";
        }
    }

    TEST_F(MahjongStatsSceneTest, EveryPageAndTheQuestionFitEveryWindowInEveryLanguageAndEveryButtonIsATouchTarget) {
        ASSERT_NO_FATAL_FAILURE(OpenScreen());
        const float minTouch = EngineTouchMinimum();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            _game->GetStatsScreen().Restart();
            Draw();
            ExpectFits("matches");

            ForEachMatrixWindow([&](const MatrixWindow& window) {
                for (const CanvasScaleMode mode : {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize}) {
                    for (const float userScale : {1.0f, 1.5f}) {
                        const UICanvasResolved resolved = LayOutInWindow(Require(Canvas(kNode)), window, mode, userScale);
                        const Rect* previous = nullptr;
                        for (const char* name : kBands) {
                            const Rect& band = Require(Element(kNode, name)).rect;
                            if (band.IsEmpty()) {
                                EXPECT_STREQ(name, "Title") << window.label.c_str() << ": only the title gives way";
                                continue;
                            }
                            if (previous != nullptr) {
                                EXPECT_GE(band.y, previous->y + previous->h - 0.01f) << window.label.c_str() << " " << name;
                            }
                            previous = &band;
                        }
                        const Rect& plate = Require(Element(kNode, "Plate")).rect;
                        ASSERT_NE(previous, nullptr);
                        EXPECT_LE(previous->y + previous->h, plate.y + plate.h + 0.01f) << window.label.c_str();
                        for (const char* name : kButtons) {
                            const Rect& button = Require(Element(kNode, name)).rect;
                            EXPECT_GE(std::min(button.w, button.h) * resolved.scale / window.pixelDensity, minTouch - 0.01f) << window.label.c_str() << " " << name;
                        }
                    }
                }
            });
            Draw();

            _game->GetStatsScreen().StepPage(_game->GetStats(), 1);
            Draw();
            ExpectFits("hands");

            _game->GetStatsScreen().StepPage(_game->GetStats(), 1);
            Draw();
            // The longest hand: four kongs and the pair
            for (int i = 0; i < kMaxWinningTiles; ++i) {
                Require(Canvas(kNode)).SetElementVisible(PoolString::Intern(Numbered("StatsTile", i)), true);
            }
            Draw();
            ExpectFits("best hand");

            _game->GetStatsScreen().StepPage(_game->GetStats(), 1);
            Draw();
            // The longest words a recent match can have
            const UIStrings& strings = CoreManager::GetUIStrings();
            UIVars& vars = CoreManager::GetUIVars();
            vars.Set("statsCaption0"_intern, StringView(Tr(strings, "stats.recent.head", {{"date", "2026-11-28"}, {"rules", Tr(strings, "preset.classicFlowers.name")}})));
            vars.Set("statsCaption1"_intern, StringView("[-12000]  14000  12000  -6000"));
            vars.Set("statsCaption2"_intern, StringView(Tr(strings, "stats.recent.levels", {{"levels", "10, 10, 10"}})));
            vars.Set("statsValue2"_intern, StringView(Tr(strings, "stats.recent.place", {{"place", "4"}})));
            Draw();
            ExpectFits("recent");
            vars.Set("statsCaption2"_intern, StringView(Tr(strings, "stats.recent.online")));
            Draw();
            ExpectFits("recent online");

            // The wider of the two faces of the source beside the longest names of a filter
            vars.Set("statsSource"_intern, StringView(Tr(strings, "stats.source.local")));
            for (const RulePresetWords& words : OfferedRulePresets()) {
                vars.Set("statsFilter"_intern, StringView(RulePresetName(strings, words.preset)));
                Draw();
                ExpectFits(String(words.preset.data(), words.preset.size()).c_str());
            }

            _game->GetStatsScreen().AskReset(_game->GetStats());
            Draw();
            ExpectFits("the question");

            // Every sentence the page of the rating can have (the rows of a record: `MahjongOnlineRatingSceneTest`)
            _game->GetStatsScreen().Restart(StatsSource::Online);
            Draw();
            for (const OnlineRatingState state : EnumUtils<OnlineRatingState>::Values()) {
                if (state == OnlineRatingState::Rated) {
                    continue;
                }
                vars.Set("statsNote"_intern, StringView(FormatStatsPage(strings, _game->GetStats(), _game->GetStatsScreen(), StatsRating{state}).note));
                Draw();
                ExpectFits(EnumUtils<OnlineRatingState>::ToString(state).data());
            }
        });
        _game->ResetStats();
        _game->GetStatsScreen().Restart();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            ExpectFits("nothing counted");
        });
    }

}  // namespace BECore::Mahjong::Tests
