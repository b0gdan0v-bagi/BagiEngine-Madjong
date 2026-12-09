#include <BECore/Clipboard/FakeClipboard.h>
#include <BECore/Lifecycle/AppLifecycle.h>
#include <BECore/UI/UIVars.h>
#include <Common/TestFiles.h>
#include <CoreSDL/SDLEvents.h>
#include <Events/ClipboardEvents.h>
#include <Mahjong/Components/MahjongOnlineComponent.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Online/TextEntry.h>
#include <Rooms/RoomErrors.h>
#include <Rooms/RoomLimits.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kOnline = "Online";
        constexpr const char* kEntry = "OnlineEntry";
        constexpr float kKeyAir = 4.0f;

        void PressKeyboard(SDL_Keycode key, bool shift = false, bool repeat = false) {
            SDLEvents::KeyDownEvent::Emit(key, shift ? SDL_Keymod{SDL_KMOD_LSHIFT} : SDL_Keymod{SDL_KMOD_NONE}, repeat);
        }

        void PressWith(SDL_Keycode key, SDL_Keymod mod) {
            SDLEvents::KeyDownEvent::Emit(key, mod, false);
        }

        /// The system Back; true when a screen took it (an untaken one quits the app).
        bool PressBack() {
            return CoreManager::GetLifecycle().HandleBack();
        }

        void Paste(StringView text) {
            ClipboardEvents::PasteEvent::Emit(text);
        }

    }  // namespace

    class MahjongOnlineSceneTest : public MahjongTableTestBase {
    protected:
        /// `Setup` over a started match, then the panel opened by the button, as a player does it.
        void OpenPanel() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->OpenSetup();
            Draw();
            ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
            Draw();
            ASSERT_TRUE(_game->IsOnlineOpen());
        }

        /// The button again, after the panel was closed (`Setup` is still open).
        void ReopenPanel() {
            ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
            Draw();
            ASSERT_TRUE(_game->IsOnlineOpen());
            ASSERT_EQ(Screens().Page(), OnlinePage::Menu);
        }

        const OnlineScreens& Screens() const {
            return Require(MahjongOnlineComponent::GetActive()).Screens();
        }

        /// Whether the component shows the element (a hidden canvas keeps the rects of its last layout, so the style is asked).
        bool ItemShown(const char* node, const char* element) const {
            const UIElement* found = Element(node, element);
            return found != nullptr && found->style.visible;
        }

        String Text(const char* node, const char* element) const {
            return DisplayText(Element(node, element));
        }

        /// One frame as the application runs it: the scene update, then the draw.
        void Frame() {
            AdvanceTime(kFrameSeconds);
            Draw();
        }

        /// A clipboard in memory instead of the system's, for the rest of the test.
        void UseClipboard(StringView content = {}) {
            _clipboard = New<FakeClipboard>(content);
            _clipboardScope.emplace(_clipboard);
        }

        /// A frame with the clipboard answering first, as the application's input stage does: a read is never answered inside the call that asked.
        void ClipboardFrame() {
            CoreManager::GetClipboard().Update();
            Frame();
        }

        /// The code pad of the Join form, open.
        void OpenTheCodePad() {
            ASSERT_NO_FATAL_FAILURE(OpenPanel());
            ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
            ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
            Draw();
            ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
            ASSERT_EQ(Screens().Focus(), OnlineField::Code);
        }

        void Act(const char* action, const char* value = "") {
            EmitAction(action, value);
            Draw();
        }

        void GoToTheHostForm() {
            Act("MahjongOnlineHost");
            ASSERT_EQ(Screens().Page(), OnlinePage::Host);
        }

        void GoToTheJoinForm() {
            Act("MahjongOnlineJoin");
            ASSERT_EQ(Screens().Page(), OnlinePage::Join);
        }

        /// The canvas as it is passes the matrix, every word fits in the outputs and on the whole matrix.
        void ExpectTheCanvasFits(const char* node, float air = kButtonAir) {
            Draw();
            ExpectPassesTheMatrix(node, EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit(node, output.width, output.height, air);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(node)), air);
            EXPECT_TRUE(cut.empty()) << node << ": " << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            Draw();  // the checks laid the canvas out for other windows: the next click needs the rects of this one
        }

        IntrusivePtr<FakeClipboard> _clipboard;
        Optional<ScopedClipboardBackend> _clipboardScope;
    };

    TEST_F(MahjongOnlineSceneTest, TheOnlineButtonOpensThePanelOverSetupAndClosingItGivesSetupBack) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(Text("Setup", "SetupOnline"), "Online");
        EXPECT_FALSE(CanvasShown(kOnline));

        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Draw();
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->IsSetupOpen()) << "the panel is over Setup, which stays open under it";
        EXPECT_TRUE(CanvasShown(kOnline));
        EXPECT_FALSE(CanvasShown(kEntry));
        EXPECT_TRUE(_game->IsTablePaused());
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);

        ASSERT_TRUE(ClickElement(kOnline, "OnlineClose"));
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_FALSE(CanvasShown(kOnline));
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_TRUE(CanvasShown("Setup")) << "the seat choice is back as it was";
    }

    TEST_F(MahjongOnlineSceneTest, TheTableIsNotPlayedWhileThePanelIsOpen) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        Lay(MakeModel(SpecOf(kPlainHand, "9p"), kSeat0));
        Draw();
        const String before = Snapshot(Hand());
        ClickHandTile(0);
        EmitAction("MahjongPass");
        EmitAction("MahjongWin");
        AdvanceTime(kComputerStepSeconds * 4.0f);
        EXPECT_EQ(Snapshot(Hand()), before);
    }

    TEST_F(MahjongOnlineSceneTest, TheActionsOfThePanelAreIgnoredWhileItIsClosedAndTheButtonWhileSetupIsClosed) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        EmitAction("MahjongOnline");
        EXPECT_FALSE(_game->IsOnlineOpen()) << "the button lives on Setup";
        EmitAction("MahjongOnlineHost");
        EmitAction("MahjongOnlineCreate");
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Closed);

        _game->OpenSetup();
        Draw();
        EmitAction("MahjongOnlineHost");
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Closed) << "an event of a panel that is not open is out of date";
        EXPECT_FALSE(CanvasShown(kOnline));
    }

    TEST_F(MahjongOnlineSceneTest, EachPageShowsExactlyItsElements) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EXPECT_TRUE(ItemShown(kOnline, "OnlineTitleMenu"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineMenuHost"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineMenuJoin"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineMenuReturn")) << "no session is kept";
        EXPECT_FALSE(ItemShown(kOnline, "OnlineNameRow"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineButtons"));

        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        EXPECT_TRUE(ItemShown(kOnline, "OnlineTitleHost"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineTitleMenu"));
        for (const char* name : {"OnlineNameRow", "OnlineHandsRow", "OnlineLevelRow", "OnlineLevelRatingLine", "OnlineHintsRow", "OnlineTurnRow", "OnlineButtons", "OnlineCreate"}) {
            EXPECT_TRUE(ItemShown(kOnline, name)) << name;
        }
        for (const char* name : {"OnlineCodeRow", "OnlineEnter", "OnlineStart", "OnlineLeave", "OnlineSeatRow0"}) {
            EXPECT_FALSE(ItemShown(kOnline, name)) << name;
        }

        Act("MahjongOnlineClose");
        ASSERT_NO_FATAL_FAILURE(ReopenPanel());  // the panel opens on the Menu again
        EXPECT_TRUE(ItemShown(kOnline, "OnlineTitleMenu"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineTitleHost"));
    }

    TEST_F(MahjongOnlineSceneTest, TheJoinFormShowsTheCodeAndTheHostFormTheOptionsAsTheScreensHoldThem) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        EXPECT_TRUE(ItemShown(kOnline, "OnlineCodeRow"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineEnter"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineHandsRow"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineHintsRow"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineTurnRow"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineLevelRatingLine"));
        EXPECT_EQ(Var("onlineCode"), "");
        EXPECT_EQ(Var("onlineName"), "Player");

        Act("MahjongOnlineEnter");
        EXPECT_EQ(Screens().Page(), OnlinePage::Join) << "a code that is not complete sends nothing";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineNotice"));
        EXPECT_NE(Var("onlineNotice"), "");

        Act("MahjongOnlineClose");
        ASSERT_NO_FATAL_FAILURE(ReopenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        EXPECT_EQ(Var("onlineHands"), "16");
        EXPECT_EQ(Var("onlineLevel"), "3");
        Act("MahjongOnlineHands", "8");
        Act("MahjongOnlineLevel", "7");
        Act("MahjongOnlineHands", "12");  // not offered
        Act("MahjongOnlineLevel", "11");
        EXPECT_EQ(Var("onlineHands"), "8");
        EXPECT_EQ(Var("onlineLevel"), "7");
        EXPECT_EQ(Var("onlineLevelRating"), "Level 7 plays like a rating of 1900") << "the caption follows the level";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineLevelRatingLine"));
        EXPECT_TRUE(Require(Element(kOnline, "OnlineHands8")).selected);

        EXPECT_EQ(Var("onlineHints"), "off") << "hints are not allowed unless the host says so";
        EXPECT_TRUE(Require(Element(kOnline, "OnlineHintsOff")).selected);
        Act("MahjongOnlineHints", "allowed");
        EXPECT_EQ(Var("onlineHints"), "allowed");
        EXPECT_TRUE(Require(Element(kOnline, "OnlineHintsAllowed")).selected);
        EXPECT_FALSE(Require(Element(kOnline, "OnlineHintsOff")).selected);
        Act("MahjongOnlineHints", "coach");  // not offered
        Act("MahjongOnlineHints", "");
        EXPECT_EQ(Var("onlineHints"), "allowed");
        Act("MahjongOnlineHints", "off");
        EXPECT_EQ(Var("onlineHints"), "off");

        EXPECT_EQ(Var("onlineTurn"), "60");
        EXPECT_TRUE(Require(Element(kOnline, "OnlineTurn60")).selected);
        Act("MahjongOnlineTurn", "30");
        Act("MahjongOnlineTurn", "45");  // not offered
        Act("MahjongOnlineTurn", "none");
        EXPECT_EQ(Var("onlineTurn"), "30");
        EXPECT_TRUE(Require(Element(kOnline, "OnlineTurn30")).selected);
        EXPECT_FALSE(Require(Element(kOnline, "OnlineTurn60")).selected);
        EXPECT_EQ(_game->StoredOnline().turnLimitSeconds, 30) << "the pick is the game's at once";
    }

    TEST_F(MahjongOnlineSceneTest, TheNameIsTypedOnThePadAndOnTheKeyboardAndKeptByTheGame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        EXPECT_TRUE(CanvasShown(kEntry));
        EXPECT_FALSE(CanvasShown(kOnline)) << "the pad has a dim of its own";
        EXPECT_TRUE(ItemShown(kEntry, "EntryCaptionName"));
        EXPECT_FALSE(ItemShown(kEntry, "EntryCaptionCode"));
        EXPECT_EQ(Var("onlineEntryValue"), "Player");
        EXPECT_EQ(Var("padKey0"), "A");

        // The pad: the keys the model lists are shown and the others are not
        const size_t keys = Screens().Pad().size();
        ASSERT_GT(keys, 0u);
        ASSERT_LE(keys, TextEntry::kPadMaxKeys);
        EXPECT_TRUE(ItemShown(kEntry, Format("PadKey{}", keys - 1).c_str()));
        if (keys < TextEntry::kPadMaxKeys) {
            EXPECT_FALSE(ItemShown(kEntry, Format("PadKey{}", keys).c_str()));
        }
        for (int i = 0; i < 6; ++i) {
            Act("MahjongOnlineBackspace");
        }
        EXPECT_EQ(Var("onlineEntryValue"), "");
        Act("MahjongOnlineKey", "0");
        EXPECT_EQ(Var("onlineEntryValue"), "A");
        Act("MahjongOnlineKey", "999");
        Act("MahjongOnlineKey", "x");
        EXPECT_EQ(Var("onlineEntryValue"), "A") << "a key the pad does not have types nothing";

        // The keyboard: a Latin letter with and without Shift, a digit; an Enter of a held key does nothing, Backspace repeats
        PressKeyboard(SDLK_B);
        PressKeyboard(SDLK_C, true);
        PressKeyboard(SDLK_7);
        PressKeyboard(SDLK_F1);
        PressKeyboard(SDLK_D, false, true);
        Draw();
        EXPECT_EQ(Var("onlineEntryValue"), "AbC7");
        PressKeyboard(SDLK_BACKSPACE, false, true);
        Draw();
        EXPECT_EQ(Var("onlineEntryValue"), "AbC");
        PressKeyboard(SDLK_RETURN, false, true);
        EXPECT_EQ(Screens().Page(), OnlinePage::Entry);

        PressKeyboard(SDLK_RETURN);
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Host);
        EXPECT_FALSE(CanvasShown(kEntry));
        EXPECT_TRUE(CanvasShown(kOnline));
        EXPECT_EQ(Var("onlineName"), "AbC");
        EXPECT_EQ(_game->StoredOnline().name, "AbC") << "the game keeps the name the player typed";
    }

    TEST_F(MahjongOnlineSceneTest, TheCodeIsTypedInUpperCaseOfTheRoomAlphabet) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        EXPECT_TRUE(ItemShown(kEntry, "EntryCaptionCode"));
        constexpr size_t kCodeKeys = RoomLimits::kRoomCodeAlphabet.size();
        EXPECT_EQ(Screens().Pad().size(), kCodeKeys);
        EXPECT_TRUE(ItemShown(kEntry, Format("PadKey{}", kCodeKeys - 1).c_str()));
        EXPECT_FALSE(ItemShown(kEntry, Format("PadKey{}", kCodeKeys).c_str()));
        EXPECT_FALSE(ItemShown(kEntry, "PadRow4")) << "the rows with no key are hidden";
        EXPECT_TRUE(ItemShown(kEntry, "PadRow3"));

        for (const SDL_Keycode key : {SDLK_K, SDLK_7, SDLK_M, SDLK_2, SDLK_Q, SDLK_A}) {
            PressKeyboard(key);
        }
        PressKeyboard(SDLK_O);  // not in the alphabet
        Draw();
        EXPECT_EQ(Var("onlineEntryValue"), "K7M2Q") << "five characters at most, upper case";
        Act("MahjongOnlineDone");
        EXPECT_EQ(Var("onlineCode"), "K7M2Q");
        EXPECT_EQ(Screens().Page(), OnlinePage::Join);
    }

    TEST_F(MahjongOnlineSceneTest, ACodePastedOnTheJoinFormFillsTheFieldAndATextWithNoCodeSaysSoInTheNoticeLine) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        Paste("  ab3k9 ");
        Frame();
        EXPECT_EQ(Screens().Page(), OnlinePage::Join) << "the pad stays shut";
        EXPECT_EQ(Screens().Code().Text(), "AB3K9");
        EXPECT_EQ(Var("onlineCode"), "AB3K9");

        Paste("hello world");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "AB3K9") << "a text with no code changes nothing";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineNotice"));
        EXPECT_EQ(Var("onlineNotice"), "No room code in the text");
        Paste("Join my mahjong room mm7nn, please");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "MM7NN");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineNotice")) << "a paste that worked is a move of the player";
    }

    TEST_F(MahjongOnlineSceneTest, APasteGoesNowhereOnTheMenuTheHostFormOrWithTheOnlinePanelClosed) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        Paste("ab3k9");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "") << "the Menu";
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        Paste("ab3k9");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "") << "the Host form has no code";
        Act("MahjongOnlineClose");
        ASSERT_FALSE(_game->IsOnlineOpen());
        Paste("ab3k9");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "") << "a closed panel";
    }

    TEST_F(MahjongOnlineSceneTest, ThePasteKeyIsOnTheCodePadOnlyAndTheNoteShowsOnlyWhileAPasteHasSaidSomething) {
        ASSERT_NO_FATAL_FAILURE(OpenTheCodePad());
        EXPECT_TRUE(ItemShown(kEntry, "EntryPaste"));
        EXPECT_EQ(Text(kEntry, "EntryPaste"), "Paste");
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));

        Paste("ab3k9");
        Frame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9");
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
        Paste("hello world");
        Frame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9") << "garbage changes nothing";
        EXPECT_TRUE(ItemShown(kEntry, "EntryNote"));
        EXPECT_EQ(Text(kEntry, "EntryNote"), "No room code in the text");

        PressKeyboard(SDLK_A);  // the code is full, but a key is a move
        Frame();
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
        Paste("hello world");
        Frame();
        ASSERT_TRUE(ItemShown(kEntry, "EntryNote"));
        PressKeyboard(SDLK_BACKSPACE);
        Frame();
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K");

        // The name pad: no Paste key, no note, and a paste is not for it
        Act("MahjongOnlineDone");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
        Draw();
        ASSERT_EQ(Screens().Focus(), OnlineField::Name);
        EXPECT_FALSE(ItemShown(kEntry, "EntryPaste"));
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
        Paste("ab3k9");
        Frame();
        EXPECT_EQ(Screens().Code().Text(), "AB3K");
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
    }

    TEST_F(MahjongOnlineSceneTest, ThePasteKeyFillsTheCodeFromTheClipboardAtTheNextUpdateAndSaysWhyWhenItCannot) {
        ASSERT_NO_FATAL_FAILURE(OpenTheCodePad());
        UseClipboard("  ab3-k9\n");
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        Draw();
        EXPECT_EQ(Var("onlineEntryValue"), "") << "a read is answered from the clipboard's Update, not inside the click";
        ClipboardFrame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9");
        EXPECT_EQ(_clipboard->ReadCount(), 1);
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));

        // A clipboard that holds no code: the field stays, the note says it
        _clipboard->SetContent("only words here");
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9");
        EXPECT_EQ(Text(kEntry, "EntryNote"), "No room code in the text");

        // Empty
        _clipboard->SetContent("");
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9");
        EXPECT_EQ(Text(kEntry, "EntryNote"), "Nothing to paste");

        // Refused (Safari outside a gesture, a denied permission), and no clipboard at all
        _clipboard->SetContent("mm7nn");
        _clipboard->SetRefuse(true);
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        EXPECT_EQ(Var("onlineEntryValue"), "AB3K9");
        EXPECT_EQ(Text(kEntry, "EntryNote"), "Cannot paste here. Type the code");
        _clipboard->SetRefuse(false);
        _clipboard->SetAvailable(false);
        PressKeyboard(SDLK_BACKSPACE);
        Frame();
        ASSERT_FALSE(ItemShown(kEntry, "EntryNote"));
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        EXPECT_EQ(Text(kEntry, "EntryNote"), "Cannot paste here. Type the code");

        // A read that takes a few updates still lands, and the note of a refused one goes with the success
        _clipboard->SetAvailable(true);
        _clipboard->SetDeferred(2);
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        int frames = 0;
        while (Var("onlineEntryValue") != "MM7NN" && frames < 10) {
            ClipboardFrame();
            ++frames;
        }
        EXPECT_EQ(Var("onlineEntryValue"), "MM7NN");
        EXPECT_GT(frames, 1) << "the read was deferred";
        EXPECT_FALSE(ItemShown(kEntry, "EntryNote"));
    }

    TEST_F(MahjongOnlineSceneTest, AReadStillPendingWhenTheSceneIsTornDownCallsNothing) {
        ASSERT_NO_FATAL_FAILURE(OpenTheCodePad());
        UseClipboard("ab3k9");
        _clipboard->SetDeferred(3);
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        ASSERT_TRUE(CoreManager::GetClipboard().HasPending());

        GameManager::GetInstance().Shutdown();
        EngineEnvironment::UseSceneManager({});
        _manager.Reset();
        ASSERT_EQ(MahjongOnlineComponent::GetActive(), nullptr) << "the component is gone, the read is not";
        ASSERT_TRUE(CoreManager::GetClipboard().HasPending());

        // A new scene with its own component and the same code pad open: only the token tells it from the one that asked
        ASSERT_NO_FATAL_FAILURE(SetUp());
        ASSERT_NO_FATAL_FAILURE(OpenTheCodePad());
        ASSERT_NE(MahjongOnlineComponent::GetActive(), nullptr);
        ASSERT_TRUE(CoreManager::GetClipboard().HasPending());
        for (int count = 0; count < 6; ++count) {
            CoreManager::GetClipboard().Update();
        }
        Frame();
        EXPECT_FALSE(CoreManager::GetClipboard().HasPending());
        EXPECT_EQ(_clipboard->ReadCount(), 1);
        EXPECT_EQ(Var("onlineEntryValue"), "") << "the answer to a question of a scene that is gone is not for this one";
    }

    TEST_F(MahjongOnlineSceneTest, ControlOrCommandWithAKeyTypesNothingIntoTheCodeOrTheName) {
        ASSERT_NO_FATAL_FAILURE(OpenTheCodePad());
        PressKeyboard(SDLK_V);
        EXPECT_EQ(Var("onlineEntryValue"), "") << "V alone is a letter of the alphabet";
        Frame();
        EXPECT_EQ(Var("onlineEntryValue"), "V");
        for (const SDL_Keymod mod : {SDL_KMOD_LCTRL, SDL_KMOD_RCTRL, SDL_KMOD_LGUI, SDL_KMOD_RGUI}) {
            PressWith(SDLK_V, mod);
            PressWith(SDLK_A, mod);
        }
        PressWith(SDLK_V, static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT));
        Frame();
        EXPECT_EQ(Var("onlineEntryValue"), "V");

        Act("MahjongOnlineDone");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
        Draw();
        ASSERT_EQ(Screens().Focus(), OnlineField::Name);
        const String name = Var("onlineEntryValue");
        PressWith(SDLK_V, SDL_KMOD_LCTRL);
        PressWith(SDLK_A, SDL_KMOD_LGUI);
        Frame();
        EXPECT_EQ(Var("onlineEntryValue"), name);
    }

    TEST_F(MahjongOnlineSceneTest, EscapeGoesOnePageBackAndTheLastOneClosesThePanelOnly) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);

        PressKeyboard(SDLK_ESCAPE, false, true);
        EXPECT_EQ(Screens().Page(), OnlinePage::Entry) << "a held Escape is not a second press";
        PressKeyboard(SDLK_ESCAPE);
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Join);
        EXPECT_TRUE(CanvasShown(kOnline));
        EXPECT_FALSE(CanvasShown(kEntry));
        PressKeyboard(SDLK_ESCAPE);
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
        PressKeyboard(SDLK_ESCAPE);
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_FALSE(CanvasShown(kOnline));
        EXPECT_TRUE(_game->IsSetupOpen()) << "Escape gave the panel up, not Setup under it";
        EXPECT_TRUE(CanvasShown("Setup"));
        PressKeyboard(SDLK_ESCAPE);
        EXPECT_TRUE(_game->IsHomeOpen()) << "with no panel up, Escape is Setup's again: it goes back to Home";
        PressKeyboard(SDLK_ESCAPE);
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineSceneTest, BackGoesOnePageBackAsEscapeDoesAndAfterThePanelClosesSetup) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);

        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Join);
        EXPECT_TRUE(CanvasShown(kOnline));
        EXPECT_FALSE(CanvasShown(kEntry));
        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_TRUE(PressBack());
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_FALSE(CanvasShown(kOnline));
        EXPECT_TRUE(_game->IsSetupOpen()) << "Back gave the panel up, not Setup under it";
        EXPECT_TRUE(CanvasShown("Setup"));
        EXPECT_TRUE(PressBack());
        EXPECT_TRUE(_game->IsHomeOpen()) << "with no panel up, Back is Setup's again: it goes back to Home";
        Draw();
        EXPECT_TRUE(PressBack());
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineSceneTest, ASecondBackBeforeTheFrameThatClosesThePanelIsTakenAndSetupStays) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());

        EXPECT_TRUE(PressBack());
        EXPECT_TRUE(PressBack()) << "the panel is still up: an untaken Back would quit";
        Draw();

        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineSceneTest, BackIsThePanelsAlsoWhenSetupCameUpAfterIt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenOnline();
        Draw();
        _game->OpenSetup();  // the HUD's Back handler is now the newer of the two
        Draw();

        EXPECT_TRUE(PressBack());
        Draw();

        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineSceneTest, AFrameInWhichNothingMovedSetsNoVariableOnAnyPage) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        const auto expectQuiet = [&](const char* label) {
            SCOPED_TRACE(label);
            Frame();
            const uint64_t version = CoreManager::GetUIVars().GetVersion();
            const uint64_t strings = CoreManager::GetUIStrings().GetVersion();
            for (int i = 0; i < 3; ++i) {
                Frame();
            }
            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
            EXPECT_EQ(CoreManager::GetUIStrings().GetVersion(), strings);
        };
        expectQuiet("menu");
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        expectQuiet("host");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        expectQuiet("entry");
        Act("MahjongOnlineDone");
        Act("MahjongOnlineClose");
        ASSERT_NO_FATAL_FAILURE(ReopenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        expectQuiet("join");
        Act("MahjongOnlineClose");
        expectQuiet("closed");
    }

    TEST_F(MahjongOnlineSceneTest, ThePanelSpeaksTheLanguageOfTheGameAndAFormerNameFollowsItUntilTheNameIsTheirs) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        EXPECT_EQ(Text(kOnline, "OnlineTitleHost"), "Host a room");
        EXPECT_EQ(Var("onlineName"), "Player");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineTitleHost"), "Создать комнату");
        EXPECT_EQ(Text(kOnline, "OnlineCreate"), "Создать");
        EXPECT_EQ(Var("onlineName"), "Игрок") << "the default name is a word of the language";

        ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        EXPECT_EQ(Var("padKey0"), "А") << "the pad lists the letters of the language";
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();
        EXPECT_EQ(Var("padKey0"), "A") << "a language switch with the pad up makes the pad again";
        EXPECT_EQ(Text(kEntry, "EntryDone"), "Done");
        Act("MahjongOnlineKey", "1");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        Act("MahjongOnlineDone");
        EXPECT_EQ(Var("onlineName"), "PlayerB") << "a name the player has touched stays";
    }

    TEST_F(MahjongOnlineSceneTest, EveryPagePassesTheSizeMatrixInBothLanguages) {
        UseClipboard();
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Act("MahjongOnlineClose");
            ASSERT_NO_FATAL_FAILURE(ReopenPanel());
            {
                SCOPED_TRACE("menu");
                ExpectTheCanvasFits(kOnline);
            }
            ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
            {
                SCOPED_TRACE("host");
                ExpectTheCanvasFits(kOnline);
            }
            ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
            Draw();
            ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
            {
                SCOPED_TRACE("entry, the name");
                ExpectTheCanvasFits(kEntry, kKeyAir);
            }
            Act("MahjongOnlineDone");
            Act("MahjongOnlineClose");
            ASSERT_NO_FATAL_FAILURE(ReopenPanel());
            ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
            {
                SCOPED_TRACE("join");
                ExpectTheCanvasFits(kOnline);
            }
            ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
            Draw();
            ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
            {
                SCOPED_TRACE("entry, the code");
                ExpectTheCanvasFits(kEntry, kKeyAir);
                ASSERT_TRUE(ItemShown(kEntry, "EntryPaste"));
            }
            {
                SCOPED_TRACE("entry, the code, with a note");
                Paste("hello world");
                Frame();
                ASSERT_TRUE(ItemShown(kEntry, "EntryNote"));
                ExpectTheCanvasFits(kEntry, kKeyAir);
                _clipboard->SetContent("");
                ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
                ClipboardFrame();
                ASSERT_EQ(Text(kEntry, "EntryNote"), Tr(CoreManager::GetUIStrings(), kOnlinePasteEmptyKey).c_str());
                ExpectTheCanvasFits(kEntry, kKeyAir);
                _clipboard->SetRefuse(true);
                ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
                ClipboardFrame();
                ASSERT_EQ(Text(kEntry, "EntryNote"), Tr(CoreManager::GetUIStrings(), kOnlinePasteRefusedKey).c_str());
                ExpectTheCanvasFits(kEntry, kKeyAir);
                _clipboard->SetRefuse(false);
            }
            Act("MahjongOnlineDone");
            Act("MahjongOnlineClose");
        });
    }

    // ----- A room played through the screens, over the real hub -----

    /// The game of the scene in a room on the in-memory hub: the slot `online` of its save folder is written by the HUD's flush.
    class MahjongOnlineRoomTest : public MahjongHubSceneLayer<MahjongOnlineSceneTest> {
    protected:
        /// Frames of the scene and of the other people of the room until @p done.
        template <typename Done>
        bool PumpUntil(Done done, const Vector<HubPlayer*>& others = {}) {
            return PumpFrames(done, others);
        }

        /// Only the others read what came: the scene shows what it showed. False when @p done did not come true within the limit.
        template <typename Done>
        bool LetOthersRun(const Vector<HubPlayer*>& others, Done done) {
            return RunHubUntil(_world, others, done, kPumpLimit);
        }

        void Join(HubPlayer& player, const String& code, const char* name, const Vector<HubPlayer*>& others) {
            ASSERT_TRUE(player.Client().Join(kUrl, String(code.c_str()), name));
            ASSERT_TRUE(PumpUntil([&] { return player.Client().Stage() == OnlineStage::Lobby; }, others));
        }

        /// The name is typed on the pad page and the form is back.
        void TypeName(const char* name) {
            ASSERT_TRUE(ClickElement(kOnline, "OnlineName"));
            Draw();
            ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
            for (size_t i = 0; i < RoomLimits::kMaxNameBytes; ++i) {
                EmitAction("MahjongOnlineBackspace");
            }
            for (const char* at = name; *at != 0; ++at) {
                const bool upper = *at >= 'A' && *at <= 'Z';
                PressKeyboard(static_cast<SDL_Keycode>(upper ? *at - 'A' + 'a' : *at), upper);
            }
            Act("MahjongOnlineDone");
            ASSERT_NE(Screens().Page(), OnlinePage::Entry);
        }

        /// The Join form: the code is typed on the keyboard of the pad page and Enter is clicked; the name stays the default one.
        void EnterByTheCode(const String& code) {
            ASSERT_NO_FATAL_FAILURE(OpenPanel());
            ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
            ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
            Draw();
            for (const char letter : code) {
                PressKeyboard(static_cast<SDL_Keycode>(letter >= 'A' && letter <= 'Z' ? letter - 'A' + 'a' : letter));
            }
            Act("MahjongOnlineDone");
            ASSERT_EQ(Var("onlineCode"), code);
            ASSERT_TRUE(ClickElement(kOnline, "OnlineEnter"));
        }

        String SeatText(size_t seat) const {
            return Var(Format("onlineSeat{}", seat).c_str());
        }

        String Notice() const {
            return ItemShown(kOnline, "OnlineNotice") ? Var("onlineNotice") : String();
        }

        /// The game object made again, as a restart of the program does: the scene stays, the game starts on the same folder and its client on a new transport.
        void RestartTheGame() {
            GameManager::GetInstance().Shutdown();
            _links.links.clear();
            GameManager::GetInstance().Initialize();
            _game = MahjongGame::GetActive();
            ASSERT_NE(_game, nullptr);
            ASSERT_TRUE(_game->SetOnlineSettings(ClientSettings()));
        }
    };

    TEST_F(MahjongOnlineRoomTest, AHostCreatesARoomThroughTheClicksThreePeopleJoinAndTheStartedGameIsShown) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_NO_FATAL_FAILURE(TypeName("Anna"));
        Act("MahjongOnlineHands", "8");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));

        // The lobby: the code, the host on the first seat, the rest empty and free to take
        const String code = Var("onlineRoom");
        ASSERT_EQ(code.size(), RoomLimits::kRoomCodeLength);
        EXPECT_EQ(code, String(_game->GetOnline().Room().c_str()));
        EXPECT_EQ(Text(kOnline, "OnlineTitleLobby"), Format("Room {}", code));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineTitleLobby"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineNameRow"));
        EXPECT_EQ(SeatText(0), "Anna (you)");
        for (size_t seat = 1; seat < 4; ++seat) {
            EXPECT_EQ(SeatText(seat), "Empty") << seat;
            EXPECT_TRUE(ItemShown(kOnline, Format("OnlineSit{}", seat).c_str())) << seat;
        }
        EXPECT_FALSE(ItemShown(kOnline, "OnlineSit0")) << "the own seat is not offered";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineStart"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineLeave"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineWaiting"));
        EXPECT_TRUE(_game->StoredOnline().session.IsValid()) << "the session is kept as soon as there is one";

        // Two people join by the code: each takes the lowest free seat and the seat rows name them
        HubPlayer bo(_world);
        HubPlayer cy(_world);
        HubPlayer di(_world);
        ASSERT_NO_FATAL_FAILURE(Join(bo, code, "Bo", {&bo}));
        ASSERT_NO_FATAL_FAILURE(Join(cy, code, "Cy", {&bo, &cy}));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(2) == "Cy"; }, {&bo, &cy}));
        EXPECT_EQ(SeatText(1), "Bo");
        EXPECT_EQ(SeatText(3), "Empty");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineSit1"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineSit2"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineSit3"));

        // The seat click: the host moves to the free seat, and the seat it left is free
        ASSERT_TRUE(ClickElement(kOnline, "OnlineSit3"));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(3) == "Anna (you)"; }, {&bo, &cy}));
        EXPECT_EQ(SeatText(0), "Empty");
        EXPECT_TRUE(ItemShown(kOnline, "OnlineSit0"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineSit3"));
        EXPECT_EQ(Notice(), "");

        // The last one fills the room: it takes the seat the host left
        ASSERT_NO_FATAL_FAILURE(Join(di, code, "Di", {&bo, &cy, &di}));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(0) == "Di"; }, {&bo, &cy, &di}));
        EXPECT_EQ(SeatText(3), "Anna (you)");
        for (size_t seat = 0; seat < 4; ++seat) {
            EXPECT_FALSE(ItemShown(kOnline, Format("OnlineSit{}", seat).c_str())) << "the room is full";
        }

        // Start: the table of the room takes the screen, the panel and Setup close
        ASSERT_TRUE(ItemShown(kOnline, "OnlineStart"));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineStart"));
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }, {&bo, &cy, &di}));
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Game);
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_FALSE(CanvasShown(kOnline));
        EXPECT_FALSE(Screens().IsOpen());
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineRoomTest, AHostWhoPickedNoLimitReadsNoTurnTime) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        Act("MahjongOnlineTurn", "0");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Rules: Classic. Hints and the coach are not allowed in this room");
    }

    TEST_F(MahjongOnlineRoomTest, TheRoomOfTheFormHasThePickedTurnTimeAndAFormAfterARestartOffersIt) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        Act("MahjongOnlineTurn", "30");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        EXPECT_EQ(_game->GetOnline().Lobby().turnLimitSeconds, 30);

        ASSERT_NO_FATAL_FAILURE(RestartTheGame());
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        EXPECT_EQ(Var("onlineTurn"), "30");
    }

    TEST_F(MahjongOnlineRoomTest, TheLobbyTakesBackAndGivesUpNoSeat) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        Frame();
        const String code = Var("onlineRoom");
        const String seat = SeatText(0);

        EXPECT_TRUE(PressBack()) << "a stray press must not quit out of the room";
        Frame();
        Frame();

        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_EQ(Screens().Page(), OnlinePage::Lobby);
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Lobby);
        EXPECT_EQ(Var("onlineRoom"), code);
        EXPECT_EQ(SeatText(0), seat);
    }

    TEST_F(MahjongOnlineRoomTest, ARoomMadeWithHintsAllowedSaysSoToTheHostInTheLobbyAndToTheSecondPlayerAtTheTable) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        Act("MahjongOnlineHands", "8");
        Act("MahjongOnlineHints", "allowed");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));

        // The slot of "Waiting for the host" says what the host decided, in the language of the game
        EXPECT_TRUE(ItemShown(kOnline, "OnlineHostLine"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineWaiting"));
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Rules: Classic. Turn: 60 s. Hints and the coach are allowed in this room");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Правила: Классика. Ход: 60 с. В комнате разрешены советы и тренер");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Rules: Classic. Turn: 60 s. Hints and the coach are allowed in this room");
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            ExpectTheCanvasFits(kOnline);
        });
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();

        // The second player joins, the host starts: both tables carry the choice
        const String code = Var("onlineRoom");
        HubPlayer bo(_world);
        ASSERT_NO_FATAL_FAILURE(Join(bo, code, "Bo", {&bo}));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(1) == "Bo"; }, {&bo}));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineStart"));
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable() && bo.Client().HasTable(); }, {&bo}));
        EXPECT_TRUE(bo.Table().hintsAllowed);
        EXPECT_TRUE(_game->GetOnline().Table().hintsAllowed);
    }

    TEST_F(MahjongOnlineRoomTest, TheCopyButtonAndTheTitleOfTheLobbyPutTheRoomCodeOnTheClipboardAndTheButtonSaysHowItWent) {
        UseClipboard("not the code");
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        const String code = Var("onlineRoom");
        ASSERT_EQ(code.size(), RoomLimits::kRoomCodeLength);

        ASSERT_TRUE(ItemShown(kOnline, "OnlineCopy"));
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copy code");
        EXPECT_EQ(_clipboard->WriteCount(), 0);

        // The button: exactly the code on the clipboard
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCopy"));
        Frame();
        EXPECT_EQ(String(_clipboard->Content()), code);
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copied");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineNotice")) << "the notice line is not used";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineHostLine")) << "the line of the host stays";
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            ExpectTheCanvasFits(kOnline);
        });
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copied");

        // The next move of the player puts the words back
        ASSERT_TRUE(ClickElement(kOnline, "OnlineSit1"));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(1) == "Anna (you)" || SeatText(1) == "Player (you)"; }));
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copy code");

        // The title does the same
        _clipboard->SetContent("not the code");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineTitleLobby"));
        Frame();
        EXPECT_EQ(String(_clipboard->Content()), code);
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copied");

        // A refusal and a missing clipboard are words, not a crash
        _clipboard->SetContent("not the code");
        _clipboard->SetRefuse(true);
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCopy"));
        Frame();
        EXPECT_EQ(String(_clipboard->Content()), "not the code");
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Cannot copy");
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            ExpectTheCanvasFits(kOnline);
        });
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        _clipboard->SetRefuse(false);
        _clipboard->SetAvailable(false);
        ASSERT_TRUE(ClickElement(kOnline, "OnlineTitleLobby"));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Cannot copy");
        _clipboard->SetAvailable(true);
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCopy"));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copied");

        // Leaving the room ends it
        ASSERT_TRUE(ClickElement(kOnline, "OnlineLeave"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Menu; }));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineCopy"));
        EXPECT_EQ(Screens().CopyState(), OnlineCopyState::None);
    }

    TEST_F(MahjongOnlineRoomTest, AGuestCopiesTheCodeToo) {
        UseClipboard();
        ASSERT_NO_FATAL_FAILURE(OpenPanel());

        // Another person keeps the room alive; the game's player enters by the code with the Join form and the pasted code
        HubPlayer bo(_world);
        ASSERT_TRUE(bo.Client().Host(kUrl, "Bo", OnlineRoomOptions{}));
        ASSERT_TRUE(PumpUntil([&] { return bo.Client().Stage() == OnlineStage::Lobby; }, {&bo}));
        const String boRoom(bo.Client().Room().c_str());
        _clipboard->SetContent(Format("Join my room {}, please", boRoom).c_str());
        ASSERT_NO_FATAL_FAILURE(GoToTheJoinForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCode"));
        Draw();
        ASSERT_TRUE(ClickElement(kEntry, "EntryPaste"));
        ClipboardFrame();
        ASSERT_EQ(Var("onlineEntryValue"), boRoom);
        Act("MahjongOnlineDone");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineEnter"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }, {&bo}));
        EXPECT_EQ(Var("onlineRoom"), boRoom);

        EXPECT_FALSE(ItemShown(kOnline, "OnlineStart")) << "a guest has no Start";
        ASSERT_TRUE(ItemShown(kOnline, "OnlineCopy"));
        _clipboard->SetContent("");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCopy"));
        Frame();
        EXPECT_EQ(String(_clipboard->Content()), boRoom);
        EXPECT_EQ(Text(kOnline, "OnlineCopy"), "Copied");
    }

    TEST_F(MahjongOnlineRoomTest, ARoomMadeWithoutAChoiceSaysNotAllowedToTheHostAndTheGuestKeepsHisWaitingLine) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineHostLine"));
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Rules: Classic. Turn: 60 s. Hints and the coach are not allowed in this room");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Правила: Классика. Ход: 60 с. В комнате советы и тренер запрещены");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();

        // Leaving forgets the choice: the next lobby of this client as a guest has no such line
        Act("MahjongOnlineLeave");
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Idle; }));
        EXPECT_EQ(_game->GetOnline().HostedOptions(), nullptr);
        EXPECT_FALSE(ItemShown(kOnline, "OnlineHostLine"));
    }

    TEST_F(MahjongOnlineRoomTest, AGuestReadsInTheLobbyThatTheHostAllowedHints) {
        HubPlayer host(_world);
        ASSERT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel, true}));
        ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }, {&host}));
        const String code(host.Client().Room().c_str());

        ASSERT_NO_FATAL_FAILURE(EnterByTheCode(code));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }, {&host}));
        ASSERT_TRUE(_game->GetOnline().Lobby().hintsAllowed.has_value());
        EXPECT_TRUE(*_game->GetOnline().Lobby().hintsAllowed);
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineWaiting"), "Rules: Classic. Waiting for the host. Hints and the coach are allowed");
    }

    TEST_F(MahjongOnlineRoomTest, AGuestEntersByTheCodeSeesTheWaitingLineAndTheLobbyPassesTheSizeMatrixInBothLanguages) {
        HubPlayer host(_world);
        ASSERT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }, {&host}));
        const String code(host.Client().Room().c_str());

        ASSERT_NO_FATAL_FAILURE(EnterByTheCode(code));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }, {&host}));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(1) == "Player (you)"; }, {&host}));
        EXPECT_EQ(SeatText(0), "Hanna");
        EXPECT_TRUE(ItemShown(kOnline, "OnlineWaiting"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineHostLine")) << "the host's line is the host's: a guest reads the setting on the waiting line";
        EXPECT_FALSE(ItemShown(kOnline, "OnlineStart")) << "only the host starts";
        EXPECT_EQ(Text(kOnline, "OnlineWaiting"), "Rules: Classic. Waiting for the host. Hints and the coach are off") << "the lobby carries the host's setting";

        // A seat that was taken meanwhile: the screen has not heard of it yet, the server refuses, and the notice says so once
        HubPlayer cy(_world);
        ASSERT_NO_FATAL_FAILURE(Join(cy, code, "Cy", {&host, &cy}));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(2) == "Cy"; }, {&host, &cy}));
        ASSERT_TRUE(ItemShown(kOnline, "OnlineSit3"));
        ASSERT_TRUE(cy.Client().ChooseSeat(3));
        cy.Sync();
        ASSERT_TRUE(LetOthersRun({&host, &cy}, [&] { return host.Client().Lobby().seats[3].kind == BECore::SeatKind::Human; })) << "the host did not hear that Cy took seat 3";
        ASSERT_TRUE(ItemShown(kOnline, "OnlineSit3")) << "the screen was not drawn since";
        ASSERT_TRUE(ClickElement(kOnline, "OnlineSit3"));
        ASSERT_TRUE(PumpUntil([&] { return !Notice().empty(); }, {&host, &cy}));
        EXPECT_EQ(Notice(), String(OnlineNoticeText(CoreManager::GetUIStrings(), OnlineErrorKey(RoomErrors::kSeatTaken)).c_str()));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(3) == "Cy"; }, {&host, &cy}));
        EXPECT_EQ(SeatText(1), "Player (you)") << "the seat of the guest did not move";
        EXPECT_TRUE(ItemShown(kOnline, "OnlineSit2")) << "the seat Cy left is free";
        const String notice = Notice();
        for (int i = 0; i < 5; ++i) {
            Frame();
        }
        EXPECT_EQ(Notice(), notice) << "the notice stays until the player moves";
        ASSERT_TRUE(ClickElement(kOnline, "OnlineSit2"));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(2) == "Player (you)"; }, {&host, &cy}));
        EXPECT_EQ(Notice(), "") << "the next move of the player clears it";

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            ExpectTheCanvasFits(kOnline);
        });
    }

    TEST_F(MahjongOnlineRoomTest, AConnectionLostInTheLobbyShowsTheReconnectLineAndTheLobbyStaysAsItWas) {
        HubPlayer host(_world);
        ASSERT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }, {&host}));
        const String code(host.Client().Room().c_str());
        ASSERT_NO_FATAL_FAILURE(EnterByTheCode(code));
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Lobby && SeatText(1) == "Player (you)"; }, {&host}));

        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return ItemShown(kOnline, "OnlineStatus"); }, {&host}));
        EXPECT_EQ(Var("onlineStatus"), "The connection was lost. Reconnecting...");
        EXPECT_EQ(Screens().Page(), OnlinePage::Lobby);
        EXPECT_EQ(SeatText(0), "Hanna");
        EXPECT_EQ(SeatText(1), "Player (you)");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineNotice")) << "a lost connection is a status, not an error";
        EXPECT_FALSE(ItemShown(kOnline, "OnlineWaiting"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineLeave"));
        for (const PoolString language : {PoolString("ru"_intern), PoolString("en"_intern)}) {
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            ExpectTheCanvasFits(kOnline);
        }
    }

    TEST_F(MahjongOnlineRoomTest, AStartedGameIsReturnedToAfterTheGameObjectIsMadeAgainAndARoomThatIsGoneSaysSoAndForgetsTheSession) {
        // A game of two people and a computer pair: the room outlives the host's connection
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_NO_FATAL_FAILURE(TypeName("Anna"));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        const String code = Var("onlineRoom");
        HubPlayer bo(_world);
        ASSERT_NO_FATAL_FAILURE(Join(bo, code, "Bo", {&bo}));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineStart"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Game; }, {&bo}));
        const RoomSession kept = _game->GetOnline().SessionToKeep();
        ASSERT_TRUE(kept.IsValid());
        Frame();
        EXPECT_TRUE(_game->StoredOnline().session.IsValid());
        EXPECT_EQ(_game->StoredOnline().name, "Anna");
        EXPECT_TRUE(BECore::Tests::PathExists(_folder / "online.save")) << "the slot is written by the flush of the frame";

        // The program ends, the host's connection with it; the room goes on with Bo in it
        ASSERT_NO_FATAL_FAILURE(RestartTheGame());
        EXPECT_EQ(_game->StoredOnline().name, "Anna");
        ASSERT_TRUE(_game->StoredOnline().session.IsValid());
        EXPECT_TRUE(_game->StoredOnline().session.token == kept.token) << "the token came back from the slot";

        // The first screen again: the Online button, the Menu offers Return to the room of the slot
        Draw();
        ASSERT_TRUE(_game->IsSetupOpen());
        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_TRUE(ItemShown(kOnline, "OnlineMenuReturn"));
        EXPECT_EQ(Text(kOnline, "OnlineMenuReturn"), Format("Return to room {}", code));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineMenuReturn"));
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }, {&bo}));
        EXPECT_FALSE(Screens().IsOpen()) << "the table of the room, not the lobby";
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->GetSession().IsRemote());
        EXPECT_EQ(Notice(), "");
        ExpectJudgedClean(_world.Judge());

        // Leave: the session is forgotten and the slot goes with it; the local game is back behind Setup
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }, {&bo}));
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->StoredOnline().session.IsValid());
    }

    TEST_F(MahjongOnlineRoomTest, ARoomThatIsGoneIsReportedOnReturnAndTheStoredSessionIsForgotten) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        const String code = Var("onlineRoom");
        Frame();
        ASSERT_TRUE(_game->StoredOnline().session.IsValid());

        // Alone in a lobby: the room goes with the connection, the session stays in the slot
        _game->GetOnline().Disconnect();
        ASSERT_TRUE(PumpUntil([&] { return Screens().Page() == OnlinePage::Menu; }));
        ASSERT_TRUE(ItemShown(kOnline, "OnlineMenuReturn"));
        EXPECT_EQ(Text(kOnline, "OnlineMenuReturn"), Format("Return to room {}", code));

        ASSERT_TRUE(ClickElement(kOnline, "OnlineMenuReturn"));
        ASSERT_TRUE(PumpUntil([&] { return !Notice().empty(); }));
        EXPECT_EQ(Notice(), String(OnlineNoticeText(CoreManager::GetUIStrings(), OnlineErrorKey(RoomClientCloseReasons::kRoomGone)).c_str()));
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_FALSE(ItemShown(kOnline, "OnlineMenuReturn")) << "there is no room to return to";
        EXPECT_FALSE(_game->StoredOnline().session.IsValid());
        EXPECT_FALSE(_game->GetOnline().SessionToKeep().IsValid());
        Frame();
        EXPECT_FALSE(BECore::Tests::PathExists(_folder / "online.save")) << "no name and no session: the slot is gone";
    }

    // ----- The open rooms, listed and joined through the clicks -----

    /// The game of the scene beside people who host open rooms on the same hub.
    class MahjongOnlineRoomsPageTest : public MahjongOnlineRoomTest {
    protected:
        /// A person hosts a room that others can list; true when it is in its lobby.
        bool HostOpen(HubPlayer& host, const char* name, bool hintsAllowed, const Vector<HubPlayer*>& pumped) {
            OnlineRoomOptions options;
            options.hands = kShortMatchHands;
            options.level = 3;
            options.hintsAllowed = hintsAllowed;
            options.isPublic = true;
            if (!host.Client().Host(kUrl, name, options)) {
                return false;
            }
            return PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }, pumped);
        }

        /// The panel on the `Rooms` page with the first list on it.
        void OpenTheRooms(const Vector<HubPlayer*>& pumped) {
            ASSERT_NO_FATAL_FAILURE(OpenPanel());
            Act("MahjongOnlineRooms");
            ASSERT_EQ(Screens().Page(), OnlinePage::Rooms);
            ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }, pumped));
            Frame();
        }
    };

    TEST_F(MahjongOnlineRoomsPageTest, ARoomWithATurnTimeSaysItOnItsRowInItsLobbyAndToAGuestWhoBecomesTheHost) {
        HubPlayer ann(_world);
        const Vector<HubPlayer*> all = {&ann};
        OnlineRoomOptions options;
        options.hands = kShortMatchHands;
        options.level = 3;
        options.isPublic = true;
        options.turnLimitSeconds = 30;
        ASSERT_TRUE(ann.Client().Host(kUrl, "Ann", options));
        ASSERT_TRUE(PumpUntil([&] { return ann.Client().Stage() == OnlineStage::Lobby; }, all));

        ASSERT_NO_FATAL_FAILURE(OpenTheRooms(all));
        EXPECT_EQ(Var("onlineListRow0"), "Ann: 3 free, Classic, 30 s a turn, 8 hands, level 3");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Var("onlineListRow0"), "Ann: своб. 3, Классика, ход 30 с, 8 раздач, ур. 3");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();

        ASSERT_TRUE(ClickElement(kOnline, "OnlineRoomRow0"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby && SeatText(0) == "Ann"; }, all));
        EXPECT_EQ(Text(kOnline, "OnlineWaiting"), "Rules: Classic. Turn: 30 s. Waiting for the host. Hints and the coach are off");

        // The host leaves the lobby: the role passes, and the new host reads the same turn time
        ASSERT_TRUE(ann.Client().Leave());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().IsHost(); }, all));
        Frame();
        ASSERT_TRUE(ItemShown(kOnline, "OnlineHostLine"));
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Rules: Classic. Turn: 30 s. Hints and the coach are not allowed in this room");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Text(kOnline, "OnlineHostLine"), "Правила: Классика. Ход: 30 с. В комнате советы и тренер запрещены");
    }

    TEST_F(MahjongOnlineRoomsPageTest, TheMenuOpensTheRoomsPageThatListsTheOpenRoomsAndATapOnARowJoinsTheLobbyACodeGives) {
        HubPlayer ann(_world);
        HubPlayer bo(_world);
        HubPlayer hidden(_world);
        const Vector<HubPlayer*> all = {&ann, &bo, &hidden};
        ASSERT_TRUE(HostOpen(ann, "Ann", false, all));
        ASSERT_TRUE(HostOpen(bo, "Bo", true, all));
        ASSERT_TRUE(hidden.Client().Host(kUrl, "Hidden", OnlineRoomOptions{}));
        ASSERT_TRUE(PumpUntil([&] { return hidden.Client().Stage() == OnlineStage::Lobby; }, all));

        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EXPECT_TRUE(ItemShown(kOnline, "OnlineMenuRooms"));
        EXPECT_EQ(Text(kOnline, "OnlineMenuRooms"), "Open rooms");
        Act("MahjongOnlineRooms");
        ASSERT_EQ(Screens().Page(), OnlinePage::Rooms);
        EXPECT_TRUE(ItemShown(kOnline, "OnlineTitleRooms"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineMenuRooms"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineNameRow"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineStatus")) << "until the first answer";
        EXPECT_EQ(Var("onlineStatus"), "Looking for rooms...");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow0"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }, all));
        Frame();

        EXPECT_FALSE(ItemShown(kOnline, "OnlineStatus"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomRow0"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomRow1"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow2")) << "the private room is not listed";
        EXPECT_EQ(Var("onlineListRow0"), "Ann: 3 free, Classic, 8 hands, level 3");
        EXPECT_EQ(Var("onlineListRow1"), "Bo: 3 free, Classic, 8 hands, level 3, hints");
        EXPECT_EQ(Text(kOnline, "OnlineRoomRow1"), "Bo: 3 free, Classic, 8 hands, level 3, hints");
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRefresh"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomsBack"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineMore")) << "one page";
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomsHost")) << "the list is not empty";

        // The name is the page's (the pad returns to the list), then the tap: the guest sits in the lobby of that room
        ASSERT_NO_FATAL_FAILURE(TypeName("Zed"));
        ASSERT_EQ(Screens().Page(), OnlinePage::Rooms);
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomRow1")) << "the list stayed";
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRoomRow1"));
        EXPECT_EQ(Screens().Page(), OnlinePage::Lobby);
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }, all));
        EXPECT_EQ(Var("onlineRoom"), String(bo.Client().Room().c_str()));
        ASSERT_TRUE(PumpUntil([&] { return SeatText(1) == "Zed (you)"; }, all));
        EXPECT_EQ(SeatText(0), "Bo");
        EXPECT_EQ(_game->StoredOnline().name, "Zed") << "a name sent from the list is stored as on Enter";
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineRoomsPageTest, ARoomGoneBetweenTheListAndTheTapShowsTheNoticeAndTheListWithoutItAndEscapeEndsTheBrowsing) {
        HubPlayer gone(_world);
        HubPlayer stays(_world);
        const Vector<HubPlayer*> all = {&gone, &stays};
        ASSERT_TRUE(HostOpen(gone, "Gone", false, all));
        ASSERT_TRUE(HostOpen(stays, "Stays", false, all));
        ASSERT_NO_FATAL_FAILURE(OpenTheRooms(all));
        ASSERT_TRUE(ItemShown(kOnline, "OnlineRoomRow1"));

        ASSERT_TRUE(gone.Client().Leave());
        ASSERT_TRUE(PumpUntil([&] { return gone.Client().Stage() == OnlineStage::Idle; }, all));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRoomRow0"));
        ASSERT_TRUE(PumpUntil([&] { return !Notice().empty() && _game->GetOnline().Rooms().loaded && !_game->GetOnline().Rooms().pending; }, all));
        EXPECT_EQ(Screens().Page(), OnlinePage::Rooms);
        EXPECT_EQ(Notice(), String(OnlineNoticeText(CoreManager::GetUIStrings(), OnlineErrorKey(RoomErrors::kUnknownRoom)).c_str()));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow1"));
        ASSERT_TRUE(ItemShown(kOnline, "OnlineRoomRow0"));
        EXPECT_EQ(Var("onlineListRow0"), "Stays: 3 free, Classic, 8 hands, level 3");

        // Escape: the Menu, the connection closed; once more: the panel closes and Setup is left under it
        PressKeyboard(SDLK_ESCAPE);
        Draw();
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Idle);
        EXPECT_TRUE(ItemShown(kOnline, "OnlineMenuRooms"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow0"));
        EXPECT_EQ(Notice(), "");
        PressKeyboard(SDLK_ESCAPE);
        Draw();
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineRoomsPageTest, BackGoesFromTheListToTheMenuAndEndsTheBrowsing) {
        ASSERT_NO_FATAL_FAILURE(OpenTheRooms({}));
        ASSERT_NE(_game->GetOnline().Stage(), OnlineStage::Idle);

        EXPECT_TRUE(PressBack());
        Draw();

        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_EQ(Screens().Page(), OnlinePage::Menu);
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Idle);
    }

    TEST_F(MahjongOnlineRoomsPageTest, AnEmptyListOffersToHostAndRefreshAsksAgain) {
        HubPlayer late(_world);
        const Vector<HubPlayer*> all = {&late};
        ASSERT_NO_FATAL_FAILURE(OpenTheRooms(all));
        EXPECT_EQ(Var("onlineStatus"), "No open rooms. Host one.");
        EXPECT_TRUE(ItemShown(kOnline, "OnlineStatus"));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomsHost"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow0"));

        ASSERT_TRUE(HostOpen(late, "Late", false, all));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRefresh"));
        ASSERT_TRUE(PumpUntil([&] { return !_game->GetOnline().Rooms().pending; }, all));
        Frame();
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomRow0"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomsHost"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineStatus"));

        // Back to an empty world: the offer hosts, on the form
        ASSERT_TRUE(late.Client().Leave());
        ASSERT_TRUE(PumpUntil([&] { return late.Client().Stage() == OnlineStage::Idle; }, all));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRefresh"));
        ASSERT_TRUE(PumpUntil([&] { return !_game->GetOnline().Rooms().pending; }, all));
        Frame();
        ASSERT_TRUE(ItemShown(kOnline, "OnlineRoomsHost"));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRoomsHost"));
        EXPECT_EQ(Screens().Page(), OnlinePage::Host);
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Idle);
    }

    TEST_F(MahjongOnlineRoomsPageTest, MoreThanThreeRoomsPageByThePageButtonAndTheVisibilityChoiceMakesARoomThatOthersList) {
        Vector<UniquePtr<HubPlayer>> hosts;
        Vector<HubPlayer*> all;
        for (const char* name : {"Ann", "Bo", "Cy", "Di"}) {
            hosts.push_back(MakeUnique<HubPlayer>(_world));
            all.push_back(hosts.back().get());
            ASSERT_TRUE(HostOpen(*hosts.back(), name, false, all));
        }
        ASSERT_NO_FATAL_FAILURE(OpenTheRooms(all));
        EXPECT_TRUE(ItemShown(kOnline, "OnlineRoomRow2"));
        ASSERT_TRUE(ItemShown(kOnline, "OnlineMore"));
        EXPECT_EQ(Text(kOnline, "OnlineMore"), "Page 1/2");
        EXPECT_EQ(Var("onlineListRow0"), "Ann: 3 free, Classic, 8 hands, level 3");
        ASSERT_TRUE(ClickElement(kOnline, "OnlineMore"));
        Draw();
        EXPECT_EQ(Text(kOnline, "OnlineMore"), "Page 2/2");
        EXPECT_EQ(Var("onlineListRow0"), "Di: 3 free, Classic, 8 hands, level 3");
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow1"));
        EXPECT_FALSE(ItemShown(kOnline, "OnlineRoomRow2"));
        ASSERT_TRUE(ClickElement(kOnline, "OnlineMore"));
        Draw();
        EXPECT_EQ(Text(kOnline, "OnlineMore"), "Page 1/2") << "the page after the last is the first";
        ASSERT_TRUE(ClickElement(kOnline, "OnlineRoomsBack"));
        Draw();
        ASSERT_EQ(Screens().Page(), OnlinePage::Menu);

        // The host form: by code, unless Open room is chosen
        ASSERT_NO_FATAL_FAILURE(GoToTheHostForm());
        EXPECT_TRUE(ItemShown(kOnline, "OnlineOpenRow"));
        EXPECT_EQ(Var("onlineOpen"), "code");
        EXPECT_TRUE(Require(Element(kOnline, "OnlineOpenCode")).selected);
        Act("MahjongOnlineOpen", "everyone");  // not offered
        Act("MahjongOnlineOpen", "");
        EXPECT_EQ(Var("onlineOpen"), "code");
        Act("MahjongOnlineOpen", "open");
        EXPECT_EQ(Var("onlineOpen"), "open");
        EXPECT_TRUE(Require(Element(kOnline, "OnlineOpenOpen")).selected);
        ASSERT_TRUE(ClickElement(kOnline, "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }, all));
        const String code = Var("onlineRoom");

        HubPlayer seeker(_world);
        all.push_back(&seeker);
        ASSERT_TRUE(seeker.Client().Browse(kUrl));
        ASSERT_TRUE(PumpUntil([&] { return seeker.Client().Rooms().loaded; }, all));
        bool listed = false;
        for (const OnlineListedRoom& room : seeker.Client().Rooms().rooms) {
            listed = listed || String(room.code.c_str()) == code;
        }
        EXPECT_TRUE(listed) << "an Open room is on the list of others";
    }

    TEST_F(MahjongOnlineRoomsPageTest, TheRoomsPageAndTheHostFormPassTheSizeMatrixInBothLanguagesAndAQuietFrameSetsNothing) {
        Vector<UniquePtr<HubPlayer>> hosts;
        Vector<HubPlayer*> all;
        for (const char* name : {"Ann", "Bo", "Cy", "Di"}) {
            hosts.push_back(MakeUnique<HubPlayer>(_world));
            all.push_back(hosts.back().get());
            ASSERT_TRUE(HostOpen(*hosts.back(), name, true, all));
        }
        ASSERT_NO_FATAL_FAILURE(OpenTheRooms(all));
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Frame();
            {
                SCOPED_TRACE("rooms, three rows and the page button");
                ExpectTheCanvasFits(kOnline);
            }
            const uint64_t version = CoreManager::GetUIVars().GetVersion();
            for (int i = 0; i < 3; ++i) {
                Frame();
            }
            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "a frame in which nothing moved sets no variable";
        });
        ASSERT_TRUE(ClickElement(kOnline, "OnlineMore"));
        Draw();
        {
            SCOPED_TRACE("rooms, the last page");
            ExpectTheCanvasFits(kOnline);
        }
    }

}  // namespace BECore::Mahjong::Tests
