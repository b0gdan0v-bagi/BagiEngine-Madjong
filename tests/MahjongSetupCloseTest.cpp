#include <BECore/Lifecycle/AppLifecycle.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>

/**
 * Leaving a panel over the table without applying anything: the cross of the form `Setup` (its place in the title band too), the Escape key and
 * the system Back, which lead from the form to Home, and from Home (and from `Options`) back to the table. The choices the game keeps and the match
 * on the table stay as they were. On the bare table, and on the first `Setup` or Home of a visit with no saved match, Back is nobody's and the app
 * quits. The screens of a hand, the rules and `Setup` over a finished match: `MahjongBackScreensTest.cpp`; Home's own buttons: `MahjongHomeTest.cpp`.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        void PressKey(SDL_Keycode key, bool repeat = false) {
            SDLEvents::KeyDownEvent::Emit(key, SDL_Keymod{SDL_KMOD_NONE}, repeat);
        }

        bool PressBack() {
            return CoreManager::GetLifecycle().HandleBack();
        }

        size_t BackHandlers() {
            return CoreManager::GetLifecycle().GetBackHandlerCount();
        }

        /// What a close must not move: the choices the game keeps for the next match and the match on the table.
        struct GameFacts {
            SeatSetup seats;
            SeatLevels levels;
            int hands;
            uint64_t version;
            size_t starts;

            bool operator==(const GameFacts&) const = default;
        };

    }  // namespace

    class MahjongSetupCloseTest : public MahjongTableTestBase {
    protected:
        void TearDown() override {
            MahjongTableTestBase::TearDown();
            EXPECT_EQ(BackHandlers(), 0u) << "a scene torn down leaves no Back handler, whatever it showed";
        }

        GameFacts FactsOfTheGame() const {
            return {_game->GetSeats(), _game->GetLevels(), _game->GetSettings().handsPerMatch, _game->GetSession().Version(), _game->GetSession().StartCount()};
        }
    };

    TEST_F(MahjongSetupCloseTest, TheCrossLeadsBackToHomeAndLeavesTheGameAndItsChoicesAsTheyWere) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());
        const GameFacts before = FactsOfTheGame();

        // A pending choice that Start would have applied
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        Draw();
        ASSERT_NE(MahjongHudComponent::GetActive()->PendingSeats(), before.seats);

        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        Draw();

        EXPECT_TRUE(_game->IsSetupOpen()) << "the root menu stays up";
        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());
        EXPECT_TRUE(_game->IsTablePaused());
        EXPECT_EQ(FactsOfTheGame(), before) << "no match began and nothing the panel offered was applied";

        // The next visit starts from the choices of the game, not from the abandoned ones
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(MahjongHudComponent::GetActive()->PendingSeats(), before.seats);
        EXPECT_EQ(MahjongHudComponent::GetActive()->PendingHands(), before.hands);
    }

    TEST_F(MahjongSetupCloseTest, TheCrossOfTheStartPanelGoesBackToTheTableDealtBehindIt) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const GameFacts before = FactsOfTheGame();

        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        Draw();

        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());
        EXPECT_EQ(FactsOfTheGame(), before);
        PressKey(SDLK_ESCAPE);
        Draw();
        EXPECT_FALSE(HomeShown());
        EXPECT_TRUE(OnScreen("HudMenu", "NewGame")) << "the way back to the panel is there";
        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();
        EXPECT_TRUE(SetupShown());
        EXPECT_TRUE(PressBack()) << "the dealt table has been seen and can be played";
        Draw();
        EXPECT_FALSE(SetupShown());
    }

    TEST_F(MahjongSetupCloseTest, EscapeDoesTheSameAsTheCrossAndOnHomeItClosesTheRootMenu) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        Draw();
        const GameFacts before = FactsOfTheGame();

        PressKey(SDLK_ESCAPE);
        Draw();

        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());
        EXPECT_EQ(FactsOfTheGame(), before);

        PressKey(SDLK_ESCAPE);
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_EQ(FactsOfTheGame(), before);
    }

    TEST_F(MahjongSetupCloseTest, OtherKeysAndAHeldEscapeCloseNothingAndEscapeOnTheBareTableDoesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();

        PressKey(SDLK_RETURN);
        PressKey(SDLK_SPACE);
        PressKey(SDLK_ESCAPE, true);
        Draw();
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_TRUE(SetupShown());

        _game->CloseSetup();
        Draw();
        const GameFacts before = FactsOfTheGame();
        PressKey(SDLK_ESCAPE);
        Draw();
        EXPECT_FALSE(_game->IsTablePaused()) << "nothing opens";
        EXPECT_EQ(FactsOfTheGame(), before);
    }

    TEST_F(MahjongSetupCloseTest, EscapeClosesThePageOptionsThatTheHudButtonOpenedOverTheTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        ASSERT_TRUE(ClickElement("HudMenu", "Options"));
        Draw();
        ASSERT_TRUE(OptionsShown());
        EXPECT_FALSE(_game->IsSetupOpen()) << "the page is not a part of the seat choice";

        PressKey(SDLK_ESCAPE);
        Draw();
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(OptionsShown());
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongSetupCloseTest, BackDoesTheSameAsTheCrossAndOnHomeItClosesTheRootMenu) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        Draw();
        const GameFacts before = FactsOfTheGame();
        const QuitCounter counter;

        EXPECT_TRUE(PressBack());
        Draw();

        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());
        EXPECT_EQ(FactsOfTheGame(), before);

        EXPECT_TRUE(PressBack());
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_EQ(counter.quits, 0);
    }

    TEST_F(MahjongSetupCloseTest, BackClosesThePageOptionsOverThePanelFirstThenThePanelThenHome) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        _game->OpenOptions();
        Draw();
        ASSERT_TRUE(OptionsShown());
        ASSERT_TRUE(SetupShown());
        const QuitCounter counter;

        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(OptionsShown());
        EXPECT_TRUE(SetupShown()) << "one press, one step";

        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());

        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
        EXPECT_EQ(counter.quits, 0);
    }

    TEST_F(MahjongSetupCloseTest, OnTheBareTableBackIsNobodysAndTheAppQuits) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        PressKey(SDLK_ESCAPE);
        Draw();
        ASSERT_FALSE(_game->IsSetupOpen());
        const QuitCounter counter;

        EXPECT_EQ(BackHandlers(), 0u);
        EXPECT_FALSE(PressBack());
        EXPECT_EQ(counter.quits, 1);
    }

    TEST_F(MahjongSetupCloseTest, OnTheFirstPanelOfAVisitBackQuitsWhileEscapeLeavesItAndAfterThatBackIsThePanelsAgain) {
        _game->Start();
        Draw();
        ASSERT_TRUE(HomeShown());
        const QuitCounter counter;

        EXPECT_EQ(BackHandlers(), 0u);
        EXPECT_FALSE(PressBack());
        Draw();
        EXPECT_EQ(counter.quits, 1);
        ASSERT_TRUE(HomeShown());

        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        EXPECT_EQ(BackHandlers(), 0u) << "the form has nothing to lose either";
        EXPECT_FALSE(PressBack());
        EXPECT_EQ(counter.quits, 2);

        PressKey(SDLK_ESCAPE);
        Draw();
        ASSERT_FALSE(SetupShown());
        ASSERT_TRUE(HomeShown());
        EXPECT_FALSE(PressBack());
        EXPECT_EQ(counter.quits, 3);

        PressKey(SDLK_ESCAPE);
        Draw();
        ASSERT_FALSE(HomeShown());

        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();
        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(SetupShown());
        EXPECT_EQ(counter.quits, 3);
    }

    TEST_F(MahjongSetupCloseTest, TheOnlinePanelOverTheFirstHomeTakesOneBackAndTheNextQuits) {
        _game->Start();
        _game->OpenOnline();
        Draw();
        const QuitCounter counter;

        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen());
        ASSERT_TRUE(HomeShown());
        EXPECT_EQ(counter.quits, 0);

        EXPECT_FALSE(PressBack());
        EXPECT_EQ(counter.quits, 1);
    }

    TEST_F(MahjongSetupCloseTest, FramesWithThePanelUpDoNotPutItsBackHandlerOnTopAgain) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        int asked = 0;
        const uint32_t probe = CoreManager::GetLifecycle().AddBackHandler([&asked] {
            ++asked;
            return false;
        });
        for (int frame = 0; frame < 3; ++frame) {
            Draw();
        }

        EXPECT_TRUE(PressBack());
        EXPECT_EQ(asked, 1) << "a handler added over the panel stays over it";
        CoreManager::GetLifecycle().RemoveBackHandler(probe);
    }

    TEST_F(MahjongSetupCloseTest, ASceneTornDownWithTheScreensOpenLeavesNoBackHandler) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        _game->OpenOnline();
        Draw();
        EXPECT_EQ(BackHandlers(), 2u) << "the HUD's and the online panel's; `TearDown` looks again once the scene is gone";
    }

    TEST_F(MahjongSetupCloseTest, TheHudButtonOptionsIsOutOfDateUnderThePanelAndTheRules) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        EmitAction("MahjongOptions");
        Draw();
        EXPECT_FALSE(_game->IsOptionsOpen()) << "the dim of the seat choice covers the HUD button";

        _game->CloseSetup();
        _game->OpenRules();
        EmitAction("MahjongOptions");
        EXPECT_FALSE(_game->IsOptionsOpen()) << "the rules screen hides the HUD button";
        EmitAction("MahjongSetupClose");
        EXPECT_TRUE(_game->IsRulesOpen()) << "nothing of the panel works while it is closed";
    }

    TEST_F(MahjongSetupCloseTest, TheCrossSitsAtTheRightEndOfTheTitleBandAndTheTitleStaysCentredInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Vector<String> words;
        for (const char* language : {"en", "ru"}) {
            SCOPED_TRACE(language);
            ASSERT_TRUE(_game->SetLanguage(PoolString::Intern(language)));
            Draw();
            const UIElement* band = Element("Setup", "TitleRow");
            const UIElement* cross = Element("Setup", "SetupClose");
            const UIElement* title = Element("Setup", "Title");
            ASSERT_TRUE(band != nullptr && cross != nullptr && title != nullptr);
            EXPECT_EQ(cross->rect.x + cross->rect.w, band->rect.x + band->rect.w);
            EXPECT_EQ(cross->rect.h, band->rect.h);
            EXPECT_EQ(cross->rect.w, cross->rect.h) << "a square";
            EXPECT_NEAR(title->rect.x + title->rect.w * 0.5f, band->rect.x + band->rect.w * 0.5f, 0.01f);

            ASSERT_TRUE(IsButton(cross));
            EXPECT_EQ(ButtonAction(cross), "MahjongSetupClose"_intern);
            // A cross has no word on it: the tooltip says what it does.
            const String tip = ShownTooltip(cross);
            const auto expected = Tr(CoreManager::GetUIStrings(), "setup.close");
            EXPECT_EQ(tip, String(expected.c_str(), expected.size()));
            EXPECT_NE(tip, "setup.close") << "the key is in the table";
            words.push_back(tip);
        }
        ASSERT_EQ(words.size(), 2u);
        EXPECT_NE(words[0], words[1]) << "the tooltip follows the language";
    }

}  // namespace BECore::Mahjong::Tests
