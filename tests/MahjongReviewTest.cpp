#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIVars.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Components/CardPublish.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Table/ReviewPage.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/CoachCardTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The review screen of the shipped scene (`Review` and `ReviewAction`, `Components/MahjongHudComponent.h`): the page of each decision of a
 * hand just played as `FormatReviewPage` words it, the pager, the open and closed state, and that the pages pass the size matrix.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kButtonAir = 8.0f;
        constexpr int kHandTiles = kReviewMaxHandTiles;
        constexpr int kOpenTiles = kReviewMaxOpenTiles;
        constexpr const char* kCardPrefix = "reviewCard";
        /// Output sizes the words are asked in: the design size, a small window, the narrowest windows and a wide short one.
        struct Output {
            float width;
            float height;
        };
        constexpr Output kOutputs[] = {{1280.0f, 720.0f}, {731.0f, 411.0f}, {480.0f, 480.0f}, {480.0f, 853.0f}, {1707.0f, 480.0f}};

        String StdString(StringView text) {
            return String(text.data(), text.size());
        }

    }  // namespace

    class MahjongReviewTest : public MahjongTableTestBase {
    protected:
        bool ReviewShown() const {
            const auto canvas = Canvas("Review");
            return canvas && canvas->TakesInput();
        }

        bool BarShown() const {
            const auto canvas = Canvas("ReviewAction");
            return canvas && canvas->TakesInput();
        }

        MahjongHudComponent* Hud() const {
            return MahjongHudComponent::GetActive();
        }

        String Text(const char* node, const char* element) const {
            return DisplayText(Element(node, element), "<none>");
        }

        String SpriteOf(const char* element) const {
            const UIElement* found = Element("Review", element);
            const auto* image = found != nullptr ? found->GetComponent<UIImageComponent>() : nullptr;
            return image != nullptr ? StdString(image->sprite.ToStringView()) : String("<none>");
        }

        /// The person at seat 0 plays the hand on: the computers run, and each turn of the person takes the first action on offer.
        void PlayHandAsPerson() {
            TableSession& session = _game->GetSession();
            for (int guard = 0; guard < 600 && session.GetPhase() == SessionPhase::Playing; ++guard) {
                session.RunComputers();
                if (session.GetPhase() != SessionPhase::Playing) {
                    break;
                }
                const TableView view = MakeTableView(Hand(), session.Actor());
                ASSERT_FALSE(view.legal.empty());
                ASSERT_TRUE(session.PerformPerson(view.legal.front()).has_value());
            }
            ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
        }

        /// A match with the people of `seats`, the first hand played to its end by them and the review of it open.
        void OpenAfterAHand(const SeatSetup& seats = kDefaultSeatSetup) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Draw();
            ASSERT_NO_FATAL_FAILURE(PlayHandAsPerson());
            Draw();
            ASSERT_TRUE(_game->CanReview());
            _game->OpenReview();
            Draw();
            ASSERT_TRUE(_game->IsReviewOpen());
            ASSERT_GE(ReviewPageCount(*_game->GetReview()), 3);
        }

        ReviewPage PageOf(int index) const {
            return FormatReviewPage(CoreManager::GetUIStrings(), *_game->GetReview(), index, SeatWho(_game->GetSession()));
        }

        /// The first page whose move differs from the computer's (or agrees), -1 for none.
        int FirstPageWhere(bool differs) const {
            for (int index = 0; index < ReviewPageCount(*_game->GetReview()); ++index) {
                if (PageOf(index).differs == differs) {
                    return index;
                }
            }
            return -1;
        }

        void PressBar(const char* button) {
            ASSERT_TRUE(ClickElement("ReviewAction", button)) << button;
            Draw();
        }

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_KMOD_NONE, false);
            Draw();
        }

        /// The screen shows the page `page`: the variables, the pictures, the card and the buttons are what `FormatReviewPage` makes now.
        void ExpectPageShown(int page) {
            const ReviewPage expected = PageOf(page);
            EXPECT_EQ(Var("reviewTitle"), StdString(expected.title));
            EXPECT_EQ(Var("reviewPager"), StdString(expected.pager));
            EXPECT_EQ(Var("reviewVerdict"), StdString(expected.verdict));
            EXPECT_EQ(Text("Review", "Title"), StdString(expected.title));
            EXPECT_EQ(Text("Review", "PagerChip"), StdString(expected.pager));
            EXPECT_EQ(Text("Review", "ReviewVerdict"), StdString(expected.verdict));
            EXPECT_TRUE(SameColor(Require(Element("Review", "ReviewVerdict")).color, PaletteColor(expected.differs ? "danger" : "surfaceRaised"))) << "page " << page;

            EXPECT_EQ(OnScreen("Review", "ReviewHandTray"), !expected.hand.empty());
            EXPECT_EQ(OnScreen("Review", "ReviewOpenTray"), !expected.open.empty());
            const auto expectTiles = [&](const char* prefix, const Vector<Tile>& tiles, int capacity) {
                for (int i = 0; i < capacity; ++i) {
                    const String name = Format("{}{}", prefix, i);
                    const bool has = i < static_cast<int>(tiles.size());
                    EXPECT_EQ(OnScreen("Review", name.c_str()), has) << name << " of page " << page;
                    if (has) {
                        EXPECT_EQ(SpriteOf(name.c_str()), String(SpriteName(tiles[static_cast<size_t>(i)]).c_str())) << name << " of page " << page;
                    }
                }
            };
            expectTiles("ReviewHand", expected.hand, kHandTiles);
            expectTiles("ReviewOpen", expected.open, kOpenTiles);

            EXPECT_EQ(CardVars(kCardPrefix), CardTexts(expected.card)) << "page " << page;
            EXPECT_EQ(OnScreen("Review", "ReviewCoachCard"), !expected.card.title.empty()) << "page " << page;
            EXPECT_EQ(OnScreen("Review", "ReviewCardHead"), !expected.card.rows.empty());
            for (size_t row = 0; row < kMaxCardRows; ++row) {
                const bool has = row < expected.card.rows.size();
                EXPECT_EQ(OnScreen("Review", Format("ReviewCardRow{}", row).c_str()), has) << "row " << row << " of page " << page;
                for (size_t tile = 0; tile < kMaxCardTiles; ++tile) {
                    const String name = Format("ReviewCard{}Tile{}", row, tile);
                    const bool shown = has && expected.card.rows[row].tiles[tile].IsValid();
                    EXPECT_EQ(OnScreen("Review", name.c_str()), shown) << name << " of page " << page;
                    if (shown) {
                        EXPECT_EQ(SpriteOf(name.c_str()), String(SpriteName(expected.card.rows[row].tiles[tile]).c_str())) << name;
                    }
                }
            }
            EXPECT_EQ(OnScreen("ReviewAction", "ReviewBack"), page > 0) << "Back is hidden on the first page";
            EXPECT_EQ(OnScreen("ReviewAction", "ReviewNext"), page + 1 < ReviewPageCount(*_game->GetReview())) << "Next is hidden on the last page";
            EXPECT_TRUE(OnScreen("ReviewAction", "ReviewClose"));
        }

        /// Turns the open review to `page` by the actions of the bar and draws.
        void GoToPage(int page) {
            const int count = ReviewPageCount(*_game->GetReview());
            for (int step = 0; Hud()->CurrentReviewPage() < page; ++step) {
                ASSERT_LT(step, count) << "Next does not reach page " << page;
                EmitAction("MahjongReviewNext");
            }
            for (int step = 0; Hud()->CurrentReviewPage() > page; ++step) {
                ASSERT_LT(step, count) << "Back does not reach page " << page;
                EmitAction("MahjongReviewBack");
            }
            Draw();
            ASSERT_EQ(Hud()->CurrentReviewPage(), page);
        }

        /// Shows every element a page can show, with the longest text of each cell of every page of the review in the current language (and the
        /// longest title, pager and verdict the language has), to read what the node does with the worst page.
        void ShowTheWorstPage() {
            const UIStrings& strings = CoreManager::GetUIStrings();
            Vector<String> titles;
            Vector<String> pagers;
            Vector<String> verdicts;
            Vector<HintCard> cards;
            const SeatWho who(kTwoPeople);
            for (int index = 0; index < ReviewPageCount(*_game->GetReview()); ++index) {
                const ReviewPage page = PageOf(index);
                titles.push_back(page.title);
                pagers.push_back(page.pager);
                verdicts.push_back(page.verdict);
                cards.push_back(page.card);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                titles.push_back(Tr(strings, "review.title", {{"seat", SeatLabel(strings, seat, who)}}));
            }
            pagers.push_back(Tr(strings, "review.pager", {{"n", "14"}, {"total", "14"}}));
            for (const char* key : {"review.verdict.same", "review.verdict.differs", "review.verdict.none"}) {
                verdicts.push_back(Tr(strings, key));
            }
            UIVars& vars = CoreManager::GetUIVars();
            vars.Set("reviewTitle"_intern, StringView(LongestText(titles)));
            vars.Set("reviewPager"_intern, StringView(LongestText(pagers)));
            vars.Set("reviewVerdict"_intern, StringView(LongestText(verdicts)));
            SetLongestCardTexts(cards, kCardPrefix);
            auto canvas = Canvas("Review");
            ASSERT_TRUE(canvas);
            const auto show = [&](const String& name) { ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(name), true)) << name.c_str(); };
            for (const char* name : {"ReviewHandTray", "ReviewOpenTray", "ReviewCoachCard", "ReviewCardHead"}) {
                show(name);
            }
            for (int i = 0; i < kHandTiles; ++i) {
                show(Format("ReviewHand{}", i));
            }
            for (int i = 0; i < kOpenTiles; ++i) {
                show(Format("ReviewOpen{}", i));
            }
            for (size_t row = 0; row < kMaxCardRows; ++row) {
                show(Format("ReviewCardRow{}", row));
                for (size_t tile = 0; tile < kMaxCardTiles; ++tile) {
                    show(Format("ReviewCard{}Tile{}", row, tile));
                }
            }
        }
    };

    // ----- opening, turning and closing -----

    TEST_F(MahjongReviewTest, TheScreenIsHiddenAtTheStartAndOpensOnTheFirstDecision) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        EXPECT_FALSE(ReviewShown());
        EXPECT_FALSE(BarShown());
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);

        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());

        EXPECT_TRUE(ReviewShown());
        EXPECT_TRUE(BarShown());
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);
        EXPECT_FALSE(OnScreen("ReviewAction", "ReviewBack"));
        ExpectPageShown(0);
    }

    TEST_F(MahjongReviewTest, NextGoesToTheLastDecisionAndBackReturnsAndBothClamp) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        const int count = ReviewPageCount(*_game->GetReview());

        for (int page = 1; page < count; ++page) {
            ASSERT_NO_FATAL_FAILURE(PressBar("ReviewNext"));
            EXPECT_EQ(Hud()->CurrentReviewPage(), page);
            ExpectPageShown(page);
        }
        EmitAction("MahjongReviewNext");
        Draw();
        EXPECT_EQ(Hud()->CurrentReviewPage(), count - 1) << "the page is clamped";

        for (int page = count - 2; page >= 0; --page) {
            ASSERT_NO_FATAL_FAILURE(PressBar("ReviewBack"));
            EXPECT_EQ(Hud()->CurrentReviewPage(), page);
            ExpectPageShown(page);
        }
        EmitAction("MahjongReviewBack");
        Draw();
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0) << "the page is clamped";
    }

    TEST_F(MahjongReviewTest, CloseAndEscapeCloseTheReviewAndTheNextOpeningStartsOnTheFirstPage) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        ASSERT_NO_FATAL_FAILURE(PressBar("ReviewNext"));
        ASSERT_EQ(Hud()->CurrentReviewPage(), 1);

        ASSERT_NO_FATAL_FAILURE(PressBar("ReviewClose"));
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_FALSE(ReviewShown());
        EXPECT_FALSE(BarShown());
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);
        EXPECT_FALSE(_game->IsTablePaused());

        _game->OpenReview();
        Draw();
        ASSERT_TRUE(ReviewShown());
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);
        ExpectPageShown(0);

        PressEscape();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_FALSE(ReviewShown());
        EXPECT_FALSE(BarShown());
    }

    TEST_F(MahjongReviewTest, AReviewOpenedOnAnotherHandBeforeAFrameIsDrawnShowsThatHand) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        const ReviewPage before = PageOf(0);

        _game->CloseReview();
        ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHandAsPerson());
        _game->OpenReview();
        ASSERT_TRUE(_game->IsReviewOpen());
        ASSERT_NE(PageOf(0).hand, before.hand) << "the two first pages must differ for the case to say anything";

        Draw();
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);
        ExpectPageShown(0);
    }

    TEST_F(MahjongReviewTest, TheActionsAreIgnoredWhileTheReviewIsClosed) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        for (const char* action : {"MahjongReviewNext", "MahjongReviewBack", "MahjongReviewClose"}) {
            EmitAction(action);
            Draw();
            EXPECT_FALSE(_game->IsReviewOpen()) << action;
            EXPECT_EQ(Hud()->CurrentReviewPage(), 0) << action;
            EXPECT_FALSE(ReviewShown()) << action;
        }

        // After a control action closed the screen the page does not move under the next opening
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        ASSERT_NO_FATAL_FAILURE(PressBar("ReviewNext"));
        _game->CloseReview();
        EmitAction("MahjongReviewNext");
        Draw();
        EXPECT_EQ(Hud()->CurrentReviewPage(), 0);
        EXPECT_FALSE(_game->IsReviewOpen());
    }

    TEST_F(MahjongReviewTest, AControlActionThatClosesTheReviewHidesTheScreen) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        ASSERT_TRUE(PerformActionText(*_game->AsControllable(), NextHandText()).has_value());
        Draw();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_FALSE(ReviewShown());
        EXPECT_FALSE(BarShown());
    }

    // ----- what a page shows -----

    TEST_F(MahjongReviewTest, EveryPageIsShownAsFormattedInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            for (int page = 0; page < ReviewPageCount(*_game->GetReview()); ++page) {
                ASSERT_NO_FATAL_FAILURE(GoToPage(page));
                ASSERT_NO_FATAL_FAILURE(ExpectPageShown(page));
            }
        });
    }

    TEST_F(MahjongReviewTest, ADifferingPageShowsItsVerdictInTheDangerFillAndTheAdvicesTileAndAnAgreeingOneTheRaisedFill) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        const UIStrings& strings = CoreManager::GetUIStrings();

        const int differing = FirstPageWhere(true);
        ASSERT_GE(differing, 0) << "the first action on offer is not the computer's choice at every turn";
        ASSERT_NO_FATAL_FAILURE(GoToPage(differing));
        ASSERT_NO_FATAL_FAILURE(ExpectPageShown(differing));
        EXPECT_EQ(Var("reviewVerdict"), StdString(Tr(strings, "review.verdict.differs")));
        const ReviewPage page = PageOf(differing);
        bool adviceShown = false;
        for (size_t row = 0; row < page.card.rows.size(); ++row) {
            if (page.card.rows[row].kind == CardRowKind::Best && page.card.rows[row].tiles[0].IsValid()) {
                EXPECT_EQ(SpriteOf(Format("ReviewCard{}Tile0", row).c_str()), String(SpriteName(page.card.rows[row].tiles[0]).c_str()));
                adviceShown = true;
            }
        }
        EXPECT_TRUE(adviceShown) << "the card of a note shows the advice's tile";

        if (const int agreeing = FirstPageWhere(false); agreeing >= 0) {
            ASSERT_NO_FATAL_FAILURE(GoToPage(agreeing));
            ASSERT_NO_FATAL_FAILURE(ExpectPageShown(agreeing));
        }
    }

    TEST_F(MahjongReviewTest, AnUnchangedFrameSetsNothingAndALanguageSwitchRewordsThePage) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        ASSERT_NO_FATAL_FAILURE(PressBar("ReviewNext"));
        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);

        const String english = Var("reviewTitle");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_NE(Var("reviewTitle"), english);
        EXPECT_EQ(Hud()->CurrentReviewPage(), 1) << "the page stays";
        ExpectPageShown(1);
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Draw();
        EXPECT_EQ(Var("reviewTitle"), english);
    }

    TEST_F(MahjongReviewTest, WhileTheReviewIsOpenNothingMovesBehindIt) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        const uint64_t version = _game->GetSession().Version();
        const String snapshot = Snapshot(Hand());

        EmitAction("MahjongDeclare", "on");
        EmitAction("MahjongPass");
        Draw();

        EXPECT_EQ(_game->GetSession().Version(), version);
        EXPECT_EQ(Snapshot(Hand()), snapshot);
        EXPECT_FALSE(_table->DeclareNext());
    }

    // ----- the size matrix and the word fit -----

    TEST_F(MahjongReviewTest, TheWorstPageInEveryLanguagePassesTheSizeMatrixAndEveryWordFits) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Draw();
            ASSERT_NO_FATAL_FAILURE(ShowTheWorstPage());
            // The page is text and pictures (no control), the bar holds the buttons: the engine's touch minimum for both
            ExpectPassesTheMatrix("Review", EngineTouchMinimum());
            ExpectPassesTheMatrix("ReviewAction", EngineTouchMinimum());
            for (const Output& output : kOutputs) {
                ExpectWordsFit("Review", output.width, output.height, kButtonAir);
                ExpectWordsFit("ReviewAction", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Review")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            Draw();
        });
    }

    TEST_F(MahjongReviewTest, EveryPageInEveryLanguageFitsAndThePlateIsClearOfTheBarInEveryWindowOfTheMatrixWithoutInsets) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        auto plate = Canvas("Review");
        auto bar = Canvas("ReviewAction");
        ASSERT_TRUE(plate && bar);
        size_t checked = 0;
        ForEachMatrixAndNarrowWindow([&](const MatrixWindow& window) {
            if (window.HasInsets()) {
                return;
            }
            LayOutInWindow(*plate, window);
            const UIElement* plateElement = Element("Review", "Plate");
            ASSERT_NE(plateElement, nullptr);
            ASSERT_FALSE(plateElement->rect.IsEmpty()) << window.label.c_str();
            const Rect plateRect = ToView(plateElement->rect, *plate, window);
            LayOutInWindow(*bar, window, CanvasScaleMode::ScaleWithScreen, 1.0f);
            const UIElement* barElement = Element("ReviewAction", "Bar");
            const UIElement* buttons = Element("ReviewAction", "Buttons");
            ASSERT_TRUE(barElement != nullptr && buttons != nullptr);
            ASSERT_FALSE(barElement->rect.IsEmpty()) << window.label.c_str();
            EXPECT_FALSE(Intersects(ToView(barElement->rect, *bar, window), plateRect)) << window.label.c_str() << ": the bar touches the plate";
            EXPECT_FALSE(Intersects(ToView(buttons->rect, *bar, window), plateRect)) << window.label.c_str() << ": the buttons touch the plate";
            ++checked;
        });
        EXPECT_GT(checked, 0u);
    }

    TEST_F(MahjongReviewTest, ThePagesTilesStandInTheMiddleOfTheirTraysAndTheNodeHoldsNoControl) {
        ASSERT_NO_FATAL_FAILURE(OpenAfterAHand());
        const UIElement* tray = Element("Review", "ReviewHandTray");
        const UIElement* first = Element("Review", "ReviewHand0");
        ASSERT_TRUE(tray != nullptr && first != nullptr);
        const ReviewPage page = PageOf(0);
        const UIElement* last = Element("Review", Format("ReviewHand{}", page.hand.size() - 1).c_str());
        ASSERT_NE(last, nullptr);
        const float left = first->rect.x - tray->rect.x;
        const float right = tray->rect.x + tray->rect.w - (last->rect.x + last->rect.w);
        EXPECT_NEAR(left, right, 1.0f);
        EXPECT_GT(left, 0.0f);

        Vector<const UIElement*> controls;
        CollectTextControls(Require(Canvas("Review")).GetRoot(), controls);
        for (const UIElement* control : controls) {
            EXPECT_FALSE(control->IsInteractive()) << control->name.ToStringView().data() << ": the page is text, the buttons are in ReviewAction";
        }
        EXPECT_EQ(ButtonAction(Element("ReviewAction", "ReviewBack")), "MahjongReviewBack"_intern);
        EXPECT_EQ(ButtonAction(Element("ReviewAction", "ReviewNext")), "MahjongReviewNext"_intern);
        EXPECT_EQ(ButtonAction(Element("ReviewAction", "ReviewClose")), "MahjongReviewClose"_intern);
    }

}  // namespace BECore::Mahjong::Tests
