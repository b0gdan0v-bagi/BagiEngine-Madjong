#include <BECore/Lifecycle/AppLifecycle.h>
#include <Common/TempPath.h>
#include <Events/SDLEvents.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Components/MahjongTutorialComponent.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/RulesText.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/ShippedThemes.h>

/**
 * The home screen on the shipped scene (`Components/MahjongHudComponent.h`): what shows it, what each button does, how the form `Setup` and the
 * pages over it lead back to it, and Escape and Back on it. The sizes of the screen: `MahjongHudTest.cpp` and `MahjongTouchSizeTest.cpp`; the
 * state of the game it rests on: `MahjongHomeGameTest.cpp`.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        }

        size_t BackHandlers() {
            return CoreManager::GetLifecycle().GetBackHandlerCount();
        }

        /// The rules of `name` put into the game's settings, as a match started with them has them.
        MahjongSettings WithPreset(const MahjongGame& game, StringView name) {
            MahjongSettings settings = game.GetSettings();
            const RulePreset* preset = FindRulePreset(name);
            if (preset == nullptr) {
                ADD_FAILURE() << "no preset " << String(name).c_str();
                return settings;
            }
            ApplyPreset(settings, *preset);
            return settings;
        }

        String FirstRulesLine(const MahjongSettings& settings, int page) {
            const RulesPage text = FormatRulesPage(CoreManager::GetUIStrings(), settings, page);
            return text.lines.empty() ? String() : text.lines.front();
        }

    }  // namespace

    /// A game on a save folder of its own, so that a test can have a match to continue.
    class MahjongHomeTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory("BagiMahjongHomeTest");
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            MahjongTableTestBase::SetUp();
        }

        void TearDown() override {
            MahjongTableTestBase::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
            EXPECT_EQ(BackHandlers(), 0u) << "a scene torn down leaves no Back handler, whatever it showed";
        }

        /// A saved match is on offer: a game of its own wrote it, and this one starts on the folder.
        void StartWithASavedMatch() {
            {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
                saver->FlushSave();
            }
            _game->Start();
            Draw();
            ASSERT_TRUE(_game->CanContinue());
        }

        void ForgetTheSavedMatch() {
            BECore::Tests::RemoveDirectory(_folder);
        }

        /// The root menu on its page Home, drawn, with the match of `Start(seats)` behind it.
        void OpenHomeOver(const SeatSetup& seats) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            _game->OpenHome();
            Draw();
            ASSERT_TRUE(HomeShown());
        }

        void Press(const char* node, const char* element) {
            SettleTransitions();
            ASSERT_TRUE(ClickElement(node, element)) << node << " " << element;
            Draw();
        }

        static MahjongHudComponent& Hud() {
            return Require(MahjongHudComponent::GetActive());
        }

        /// Whether the button is not hidden by the component (a hidden canvas keeps the rects of its last layout, so `OnScreen` says nothing there).
        bool Visible(const char* node, const char* element) const {
            const UIElement* found = Element(node, element);
            return found != nullptr && found->style.visible;
        }

    private:
        Path _folder;
    };

    TEST_F(MahjongHomeTest, HomeIsShownAndTheFormIsNotWhileTheRootMenuIsOnItsHomePage) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(_game->IsTablePaused());
        EXPECT_FALSE(Visible("Home", "HomeContinue")) << "nothing to continue";
        for (const char* name : {"HomePlay", "HomeSetup", "HomeOnline", "HomeLearn", "HomePractice", "HomeStats", "HomeRules", "HomeOptions"}) {
            EXPECT_TRUE(OnScreen("Home", name)) << name;
        }

        _game->OpenSetup();
        Draw();
        EXPECT_TRUE(SetupShown());
        EXPECT_FALSE(HomeShown());

        _game->OpenHome();
        Draw();
        EXPECT_TRUE(HomeShown());
        EXPECT_FALSE(SetupShown());

        _game->CloseSetup();
        Draw();
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(SetupShown());
    }

    TEST_F(MahjongHomeTest, TheGameStartsOnHomeOverADealtTableThatNothingIsLostWithout) {
        _game->Start();
        Draw();

        EXPECT_TRUE(HomeShown());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_FALSE(Visible("Home", "HomeContinue"));
        EXPECT_TRUE(_game->NothingToLose()) << "the table dealt behind it has not been played";
    }

    TEST_F(MahjongHomeTest, ContinueIsShownOnHomeExactlyWhileASavedMatchIsOnOfferAndTakesTheSavedMatch) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        _game->OpenHome();
        Draw();
        ASSERT_TRUE(HomeShown());
        EXPECT_TRUE(OnScreen("Home", "HomeContinue"));
        EXPECT_EQ(DisplayText(Element("Home", "HomeContinue")), "Continue");

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeContinue"));
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_EQ(_game->GetLocalMatch().GetPhase(), MatchPhase::InHand) << "the saved match is on the table";

        _game->OpenHome();
        Draw();
        EXPECT_FALSE(Visible("Home", "HomeContinue")) << "the offer is used up";
    }

    TEST_F(MahjongHomeTest, WhileASavedMatchIsOnOfferContinueIsTheLargeButtonAndPlayAFollowingSmallOneElsePlayIsTheLargeOne) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        EXPECT_TRUE(Visible("Home", "HomePlay"));
        EXPECT_FALSE(Visible("Home", "HomeContinue"));
        EXPECT_FALSE(Visible("Home", "HomePlaySmall"));

        _game->CloseSetup();
        Draw();
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        _game->OpenHome();
        Draw();
        ASSERT_TRUE(HomeShown());
        EXPECT_TRUE(Visible("Home", "HomeContinue"));
        EXPECT_TRUE(Visible("Home", "HomePlaySmall"));
        EXPECT_FALSE(Visible("Home", "HomePlay"));
        EXPECT_GT(Require(Element("Home", "HomeContinue")).rect.h, Require(Element("Home", "HomePlaySmall")).rect.h);
        EXPECT_EQ(DisplayText(Element("Home", "HomePlaySmall")), "Play");

        // The offer is used up: the large Play is back
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeContinue"));
        _game->OpenHome();
        Draw();
        EXPECT_TRUE(Visible("Home", "HomePlay"));
        EXPECT_FALSE(Visible("Home", "HomeContinue"));
        EXPECT_FALSE(Visible("Home", "HomePlaySmall"));
    }

    TEST_F(MahjongHomeTest, TheSmallPlayBesideContinueStartsANewMatchLikeThePlayItStandsFor) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        _game->OpenHome();
        Draw();
        ASSERT_TRUE(Visible("Home", "HomePlaySmall"));
        const uint64_t starts = _game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlaySmall"));

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts + 1);
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_EQ(_game->GetLocalSession().PersonCount(), 1);
    }

    TEST_F(MahjongHomeTest, HomeCoversTheWholeWindowWithAnOpaqueBackdropInEveryWindowLanguageAndTheme) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        SettleTransitions();
        const auto home = Canvas("Home");
        ASSERT_TRUE(home);
        ASSERT_FALSE(home->_elements.empty());
        EXPECT_EQ(home->_elements.front()->name, "Backdrop"_intern) << "the backdrop is under everything of Home";

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            for (const char* theme : kShippedThemeIds) {
                SCOPED_TRACE(Format("{} {}", language.ToStringView().data(), theme).c_str());
                ASSERT_TRUE(_game->SetTheme(PoolString::Intern(StringView(theme))));
                ForEachTableWindow([&](const MatrixWindow& window) {
                    SetWindow(*_renderer, window);
                    CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
                    Draw();
                    const UIElement* backdrop = Element("Home", "Backdrop");
                    ASSERT_NE(backdrop, nullptr) << window.label.c_str();
                    const Rect covered = home->GetLayout().GetResolved().transform.ToOutput(backdrop->rect.x, backdrop->rect.y, backdrop->rect.w, backdrop->rect.h);
                    EXPECT_LE(covered.x, 0.5f) << window.label.c_str();
                    EXPECT_LE(covered.y, 0.5f) << window.label.c_str();
                    EXPECT_GE(covered.x + covered.w, window.outputWidth - 0.5f) << window.label.c_str() << ": the bars of the window too";
                    EXPECT_GE(covered.y + covered.h, window.outputHeight - 0.5f) << window.label.c_str();
                    EXPECT_EQ(backdrop->color.a, 255) << window.label.c_str();
                    EXPECT_EQ(backdrop->box.gradientColor.a, 255) << window.label.c_str();
                    EXPECT_NE(backdrop->box.gradientDirection, UIGradientDirection::None);
                    EXPECT_TRUE(backdrop->blocksInput);
                });
            }
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_TRUE(_game->SetTheme("classic"_intern));
    }

    TEST_F(MahjongHomeTest, APressAndAMotionOverTheTableWhereHomeHasNoButtonAreTakenByHomeAndMoveNothingOfIt) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        SettleTransitions();
        const auto home = Canvas("Home");
        ASSERT_TRUE(home);
        const uint64_t version = _game->GetSession().Version();
        const uint64_t starts = _game->GetLocalSession().StartCount();
        size_t points = 0;

        ForEachTableWindow([&](const MatrixWindow& window) {
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            Draw();

            // The places of what the table has under Home: a hand tile, a seat plate, the button of the HUD and the middle of the wall ring
            const ViewTransform fit = TableFit(window);
            const auto centreOf = [&](const Rect& view) {
                const Rect output = fit.ToOutput(view.x, view.y, view.w, view.h);
                return Pair<float, float>{output.x + output.w * 0.5f, output.y + output.h * 0.5f};
            };
            const TileSlot* tile = HandSlot(0);
            const UIElement* newGame = Element("HudMenu", "NewGame");
            ASSERT_TRUE(tile != nullptr && newGame != nullptr) << window.label.c_str();
            const TableZones& zones = _table->GetLayout().zones;
            const Pair<float, float> where[] = {centreOf(tile->rect), centreOf(zones.seatPlates[1]), OutputCenterOf(Require(Canvas("HudMenu")), *newGame), centreOf(zones.centerPanel)};

            // A point on a button of Home is the button's: it acts, and the test leaves it
            Vector<Pair<float, float>> free;
            for (const Pair<float, float>& point : where) {
                const ViewTransform& canvasFit = home->GetLayout().GetResolved().transform;
                const UIElement* hit = home->GetLayout().HitTest(canvasFit.ToViewX(point.first), canvasFit.ToViewY(point.second));
                EXPECT_NE(hit, nullptr) << window.label.c_str() << ": Home takes the point";
                if (hit != nullptr && !hit->IsInteractive()) {
                    free.push_back(point);
                }
            }
            for (const Pair<float, float>& point : free) {
                EXPECT_TRUE(HoverAt(point.first, point.second)) << window.label.c_str() << " motion at " << point.first << "," << point.second;
            }
            Draw();
            EXPECT_FALSE(Visible("TileHover", "TileHoverPlate")) << window.label.c_str() << ": no name of a tile under Home";
            for (const Pair<float, float>& point : free) {
                EXPECT_TRUE(Click(point.first, point.second)) << window.label.c_str() << " press at " << point.first << "," << point.second;
                ++points;
            }
            EXPECT_TRUE(HomeShown()) << window.label.c_str();
            EXPECT_EQ(_game->GetSession().Version(), version) << window.label.c_str() << ": the table did not move";
            EXPECT_EQ(_game->GetLocalSession().StartCount(), starts) << window.label.c_str();
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(points, 0u);
    }

    TEST_F(MahjongHomeTest, PlayStartsAMatchWithTheKeptSeatsLevelsHandsAndRulesAndChangesNoOtherChoice) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        const SeatSetup seats{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        _game->SetSeats(seats);
        SeatLevels levels = UniformLevels(kDefaultLevel);
        levels[2] = ComputerLevel{kMinLevel};
        _game->SetLevels(levels);
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kShortMatchHands;
        _game->SetSettings(settings);
        ASSERT_TRUE(_game->ChooseRules("hong-kong"));
        _game->OpenHome();
        Draw();
        const uint64_t starts = _game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlay"));

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts + 1);
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_EQ(_game->GetSeats(), seats);
        EXPECT_EQ(_game->GetLevels(), levels);
        EXPECT_EQ(_game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_EQ(_game->GetLocalMatch().GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_EQ(String(_game->GetLocalMatch().GetSettings().rulesName.ToStringView()), "hong-kong");
        EXPECT_EQ(_game->GetChosenRules(), "hong-kong");
        EXPECT_EQ(_game->GetLocalSession().PersonCount(), 1);
    }

    TEST_F(MahjongHomeTest, PlayIgnoresWhatTheFormHoldsPendingAndWithTwoKeptPeopleItDealsAMatchOfTwo) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        _game->OpenSetup();
        Draw();
        ASSERT_NO_FATAL_FAILURE(Press("Setup", "Seat1Computer"));
        ASSERT_NO_FATAL_FAILURE(Press("Setup", "Hands8"));
        ASSERT_NE(Hud().PendingSeats(), kTwoPeople);
        ASSERT_NO_FATAL_FAILURE(Press("Setup", "SetupClose"));
        ASSERT_TRUE(HomeShown());

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlay"));

        EXPECT_EQ(_game->GetSeats(), kTwoPeople) << "the form's pending choices were never applied";
        EXPECT_EQ(_game->GetLocalMatch().GetSettings().handsPerMatch, kFullMatchHands);
        EXPECT_EQ(_game->GetLocalSession().PersonCount(), 2);
    }

    TEST_F(MahjongHomeTest, ANewPlayerPlaysOnePersonAgainstThreeComputersWithTheClassicRules) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        const IntrusivePtr<MahjongGame> fresh = New<MahjongGame>();
        EXPECT_EQ(fresh->GetSeats(), kDefaultSeatSetup);
        EXPECT_EQ(fresh->GetChosenRules(), kClassicRulesName);
        _game->SetSeats(fresh->GetSeats());
        _game->OpenHome();
        Draw();
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlay"));
        EXPECT_EQ(_game->GetLocalSession().PersonCount(), 1);
        EXPECT_TRUE(_game->GetLocalMatch().GetSettings().rulesName.Empty());
    }

    TEST_F(MahjongHomeTest, APlayThatTheGameRefusesLeavesHomeAndTheSettingsAsTheyWere) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        MahjongSettings broken = _game->GetSettings();
        broken.handsPerMatch = 3;  // not a multiple of the rounds of a match
        _game->SetSettings(broken);
        Draw();
        const uint64_t starts = _game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlay"));

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts);
        EXPECT_TRUE(HomeShown());
        EXPECT_EQ(_game->GetSettings().handsPerMatch, 3);
    }

    TEST_F(MahjongHomeTest, SetUpMatchShowsTheFormWithTheGamesChoicesAndItsCrossAndEscapeGoBackToHomeWithTheOfferOfContinue) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        _game->OpenHome();
        Draw();
        const SeatSetup seats = _game->GetSeats();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeSetup"));
        EXPECT_TRUE(SetupShown());
        EXPECT_FALSE(HomeShown());
        EXPECT_EQ(Hud().PendingSeats(), seats);
        EXPECT_TRUE(Visible("Setup", "Continue"));

        ASSERT_NO_FATAL_FAILURE(Press("Setup", "SetupClose"));
        EXPECT_TRUE(HomeShown());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(_game->CanContinue());
        EXPECT_TRUE(Visible("Home", "HomeContinue"));

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeSetup"));
        PressEscape();
        Draw();
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(_game->CanContinue());
        EXPECT_TRUE(Visible("Home", "HomeContinue"));
    }

    TEST_F(MahjongHomeTest, TheFormStillBeginsTheMatchOfItsPendingChoicesFromHome) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeSetup"));
        ASSERT_NO_FATAL_FAILURE(Press("Setup", "Hands8"));
        const uint64_t starts = _game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Press("Setup", "Start"));

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts + 1);
        EXPECT_EQ(_game->GetLocalMatch().GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(HomeShown());
    }

    TEST_F(MahjongHomeTest, OptionsOpensOverHomeAndItsBackLandsOnHome) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeOptions"));
        EXPECT_TRUE(_game->IsOptionsOpen());
        EXPECT_TRUE(OptionsShown());
        EXPECT_TRUE(_game->IsHomeOpen());

        ASSERT_NO_FATAL_FAILURE(Press("Options", "Back"));
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHomeTest, RulesOpenOverHomeOnTheChosenRulesAndEscapeLandsOnHomeAndDropsThePreview) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_TRUE(_game->ChooseRules("hong-kong"));
        const MahjongSettings chosen = WithPreset(*_game, "hong-kong");
        const MahjongSettings table = _game->GetLocalMatch().GetSettings();
        ASSERT_NE(FirstRulesLine(chosen, 0), FirstRulesLine(table, 0)) << "the test needs a page that differs";
        _game->OpenHome();
        Draw();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeRules"));
        ASSERT_TRUE(_game->IsRulesOpen());
        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_EQ(Var("rulesLine0"), FirstRulesLine(chosen, 0)) << "Home shows the rules of the player's choice, not those of the match behind it";

        PressEscape();
        Draw();
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_TRUE(HomeShown());

        // The preview is gone: the rules opened from `Options` are the table's
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeOptions"));
        ASSERT_NO_FATAL_FAILURE(Press("Options", "OptionsRules"));
        ASSERT_TRUE(_game->IsRulesOpen());
        EXPECT_EQ(Var("rulesLine0"), FirstRulesLine(table, 0));
    }

    TEST_F(MahjongHomeTest, PracticeOpensFromHomeAndItsEndLandsOnHome) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePractice"));
        ASSERT_TRUE(_game->IsPracticeOpen());
        EXPECT_FALSE(HomeShown());

        PressEscape();
        Draw();
        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHomeTest, StatisticsOpenOverHomeAndTheirBackLandsOnHome) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeStats"));
        EXPECT_TRUE(_game->IsStatsOpen());
        EXPECT_TRUE(CanvasShown("Stats"));
        EXPECT_TRUE(_game->IsHomeOpen()) << "Home stays open under the page";

        ASSERT_NO_FATAL_FAILURE(Press("Stats", "Back"));
        EXPECT_FALSE(_game->IsStatsOpen());
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHomeTest, TheStatisticsButtonIsOutOfDateUnderTheFormAndBehindTheRulesOfHome) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        EmitAction("MahjongStats");
        Draw();
        EXPECT_FALSE(_game->IsStatsOpen()) << "the form has no such button";

        _game->OpenHome();
        _game->OpenRules();
        Draw();
        EmitAction("MahjongStats");
        Draw();
        EXPECT_FALSE(_game->IsStatsOpen()) << "the rules lie over Home";
        EXPECT_TRUE(_game->IsRulesOpen());
    }

    TEST_F(MahjongHomeTest, TheOnlinePanelOpensOverHomeAndItsCrossLandsOnHomeWithTheOfferOfContinue) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        _game->OpenHome();
        Draw();
        ASSERT_TRUE(HomeShown());
        ASSERT_TRUE(Visible("Home", "HomeOnline")) << "a desktop build has the server's address";

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeOnline"));
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_TRUE(CanvasShown("Online"));
        EXPECT_TRUE(_game->IsHomeOpen());

        ASSERT_NO_FATAL_FAILURE(Press("Online", "OnlineClose"));
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(Visible("Home", "HomeContinue"));
        EXPECT_TRUE(_game->CanContinue());
    }

    TEST_F(MahjongHomeTest, TheOnlineButtonIsOutOfDateBehindOptionsAndClosingTheRootLeavesThePanelOpen) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        _game->OpenOptions();
        Draw();
        EmitAction("MahjongOnline");
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen()) << "Options lies over Home";
        _game->CloseOptions();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeOnline"));
        ASSERT_TRUE(_game->IsOnlineOpen());
        _game->CloseSetup();
        Draw();
        EXPECT_TRUE(_game->IsOnlineOpen()) << "CloseSetup does not close the panel";
    }

    TEST_F(MahjongHomeTest, TheFormsActionsAreIgnoredWhileHomeIsUpAndHomesWhileItIsNot) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        const SeatSetup pendingSeats = Hud().PendingSeats();
        const int pendingHands = Hud().PendingHands();
        const String pendingRules = String(Hud().PendingRules());
        const uint64_t starts = _game->GetLocalSession().StartCount();

        EmitAction("MahjongSetSeat2", "computer");
        EmitAction("MahjongSetSeatLevel1", "3");
        EmitAction("MahjongSetHands", "8");
        EmitAction("MahjongSetRules", "hong-kong");
        EmitAction("MahjongSetupRules");
        EmitAction("MahjongStart");
        Draw();

        EXPECT_EQ(Hud().PendingSeats(), pendingSeats);
        EXPECT_EQ(Hud().PendingHands(), pendingHands);
        EXPECT_EQ(String(Hud().PendingRules()), pendingRules);
        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts);
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_TRUE(HomeShown());

        _game->OpenSetup();
        Draw();
        EmitAction("MahjongPlay");
        EmitAction("MahjongHomeSetup");
        Draw();
        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts) << "Play is Home's";
        EXPECT_TRUE(SetupShown());

        _game->CloseSetup();
        Draw();
        EmitAction("MahjongPlay");
        EmitAction("MahjongHomeSetup");
        Draw();
        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts) << "nothing happens with the root menu closed";
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHomeTest, ThePagesOverHomeHideItsButtonsFromTheActions) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        _game->OpenOptions();
        Draw();
        const uint64_t starts = _game->GetLocalSession().StartCount();

        EmitAction("MahjongPlay");
        EmitAction("MahjongHomeSetup");
        Draw();

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts);
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(_game->IsOptionsOpen());
        EXPECT_TRUE(_game->IsHomeOpen());
    }

    TEST_F(MahjongHomeTest, ContinueAndLearnAreOutOfDateWhileAPageLiesOverHome) {
        ASSERT_NO_FATAL_FAILURE(StartWithASavedMatch());
        ASSERT_NE(MahjongTutorialComponent::GetActive(), nullptr) << "the scene has the tutorial's component";
        _game->OpenHome();
        _game->OpenOptions();
        Draw();

        EmitAction("MahjongContinue");
        EmitAction("MahjongTutorial");
        Draw();

        EXPECT_TRUE(_game->IsOptionsOpen());
        EXPECT_TRUE(_game->IsSetupOpen()) << "Continue would have closed the root menu";
        EXPECT_TRUE(_game->CanContinue());
        EXPECT_FALSE(_game->IsTutorialOpen());
    }

    TEST_F(MahjongHomeTest, EscapeOnHomeClosesTheRootMenuOverTheTableAndLeavesTheMatchAsItWas) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        const uint64_t version = _game->GetLocalSession().Version();

        PressEscape();
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_EQ(_game->GetLocalSession().Version(), version);
    }

    TEST_F(MahjongHomeTest, BackOnHomeIsTheSystemsWhereNothingIsLostAndTheHomesWhereAHandIsInPlay) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOver(kDefaultSeatSetup));
        ASSERT_FALSE(_game->NothingToLose()) << "a hand is in play";
        const QuitCounter counter;

        EXPECT_EQ(BackHandlers(), 1u);
        EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack());
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(counter.quits, 0);

        _game->CloseSetup();
        ForgetTheSavedMatch();  // the frames above saved it, and `Start()` would take it up instead of dealing
        _game->Start();
        Draw();
        _game->OpenHome();
        Draw();
        ASSERT_TRUE(_game->NothingToLose()) << "the table dealt behind the menu has not been seen";
        EXPECT_EQ(BackHandlers(), 0u);
        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(counter.quits, 1);
        EXPECT_TRUE(HomeShown());

        PressEscape();
        Draw();
        EXPECT_FALSE(HomeShown()) << "Escape closes it anyway";
    }

    TEST_F(MahjongHomeTest, NewGameInTheMiddleOfAMatchOpensHomeWithoutContinueAndEscapeGivesTheMatchBackAsItWas) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const uint64_t version = _game->GetLocalSession().Version();

        ASSERT_NO_FATAL_FAILURE(Press("HudMenu", "NewGame"));

        EXPECT_TRUE(HomeShown());
        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_FALSE(Visible("Home", "HomeContinue"));
        EXPECT_FALSE(_game->NothingToLose()) << "a hand is in play";

        PressEscape();
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(_game->GetLocalSession().Version(), version);
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_FALSE(HomeShown());
    }

    TEST_F(MahjongHomeTest, PlayAfterNewGameStartsANewMatch) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(Press("HudMenu", "NewGame"));
        const uint64_t starts = _game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomePlay"));

        EXPECT_EQ(_game->GetLocalSession().StartCount(), starts + 1);
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
    }

    TEST_F(MahjongHomeTest, NewGameOnTheStandingsOpensHomeOverThemAndEscapeLeavesThemUp) {
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kShortMatchHands;
        _game->SetSettings(settings);
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        for (int hand = 0; hand < kFullMatchHands && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++hand) {
            _game->GetSession().RunComputers();
            ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        }
        ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        Draw();
        ASSERT_TRUE(CanvasShown("MatchOver"));

        ASSERT_NO_FATAL_FAILURE(Press("MatchOver", "NewGame"));

        EXPECT_TRUE(HomeShown());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(CanvasShown("MatchOver"));
        EXPECT_FALSE(_game->CanContinue());

        PressEscape();
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_TRUE(CanvasShown("MatchOver"));
        EXPECT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
    }

}  // namespace BECore::Mahjong::Tests
