#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MatchLogWriter.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/CoachCardTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The practice on the screen (`Components/MahjongTableComponent.h`, `Components/MahjongPracticeComponent.h`, `PracticeTable.h`): what the table
 * draws, takes and marks of a position, what the node `Practice` says of it, and the way back to the local table.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// Positions looked through for one with a trait the case asks for.
        constexpr uint32_t kPositionsToSearch = 100;
        /// Several pauses of the computers.
        constexpr float kPauses = 5.0f * kComputerStepSeconds;
        /// A practice seed whose first position lets the seat declare a kong besides discarding.
        constexpr uint32_t kSeedWithAKong = 224;
        /// Seat 0 waits on Rd (a single); drawing 9p it may declare the calling hand.
        constexpr const char* kWaitingHand = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
        /// The seed of the match whose log gives the positions of a person.
        constexpr uint32_t kLogSeed = 41;
        constexpr const char* kLogName = "2026-11-01T10-00-00_seed41.jsonl";

        /// The first practice seed from 1 whose first position `fits`.
        template <typename TFits>
        uint32_t SeedWhere(TFits fits) {
            for (uint32_t seed = 1; seed <= kPositionsToSearch; ++seed) {
                SeedPracticeSource source(seed);
                if (const Optional<PracticePuzzle> puzzle = source.Next(); puzzle.has_value() && fits(*puzzle)) {
                    return seed;
                }
            }
            ADD_FAILURE() << "no such position";
            return 1;
        }

        /// What the page of the practice says now, in the language of the strings.
        PracticePage PageOf(const MahjongGame& game) {
            return FormatPractice(CoreManager::GetUIStrings(), game.GetPractice());
        }

        bool IsPlainDiscard(const HandAction& action) {
            return action.kind == ActionKind::Discard && !action.declareCalling;
        }

    }  // namespace

    class MahjongPracticeTest : public MahjongTableTestBase {
    protected:
        /// A practice over `seed` on the table, a frame drawn. `Setup`, which the game starts under, is closed first.
        void StartPractice(uint32_t seed = kSeed) {
            _game->CloseSetup();
            ASSERT_TRUE(_game->OpenPractice(seed));
            Draw();
        }

        const PracticePuzzle& Puzzle() const {
            return *_game->GetPractice().Current();
        }

        Tile Advised() const {
            return Puzzle().explained.Action().tile;
        }

        /// The index of a tile of the hand on show that is the computer's, or (`right` false) another the view lets the seat discard.
        int AnswerIndex(bool right) const {
            for (const HandAction& action : Puzzle().view.legal) {
                if (IsPlainDiscard(action) && (action.tile == Advised()) == right) {
                    return IndexOf(Puzzle().view.seat, action.tile);
                }
            }
            ADD_FAILURE() << "no such tile";
            return 0;
        }

        bool AnyButtonShown() const {
            for (int kind = 0; kind < kButtonCount; ++kind) {
                if (_table->GetButtons()[static_cast<ButtonKind>(kind)].shown) {
                    return true;
                }
            }
            return false;
        }

        /// Every concealed tile of the viewer is drawn face up, every other hand tile as a back.
        void ExpectFacesOfTheViewerOnly() const {
            const TableLayout& layout = _table->GetLayout();
            const Seat viewer = Puzzle().view.seat;
            EXPECT_EQ(layout.viewer, viewer);
            const Vector<DrawCall> tiles = TileCalls();
            ASSERT_EQ(tiles.size(), layout.slots.size());
            int faces = 0;
            for (size_t i = 0; i < tiles.size(); ++i) {
                const TileSlot& slot = layout.slots[i];
                if (slot.role != SlotRole::HandTile) {
                    continue;
                }
                if (slot.seat == viewer) {
                    EXPECT_TRUE(SameSource(tiles[i], SourceRect(Puzzle().view.own.concealed[static_cast<size_t>(slot.index)]))) << "tile " << slot.index;
                    ++faces;
                } else {
                    EXPECT_TRUE(SameSource(tiles[i], BackRect())) << "seat " << slot.seat << ", tile " << slot.index;
                }
            }
            EXPECT_EQ(faces, static_cast<int>(Puzzle().view.own.concealed.size()));
        }

        /// A frame of four bars on every tile of the viewer's hand that is the computer's, and on no other.
        void ExpectTheComputersTileFramed() const {
            const Vector<Rect> bars = RectsOf(kAdvisedFrame);
            size_t framed = 0;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.role != SlotRole::HandTile || slot.seat != Puzzle().view.seat || Puzzle().view.own.concealed[static_cast<size_t>(slot.index)] != Advised()) {
                    continue;
                }
                ++framed;
                const auto onTop = [&](const Rect& bar) { return bar.x == slot.rect.x && bar.y == slot.rect.y && bar.w == slot.rect.w; };
                EXPECT_EQ(eastl::count_if(bars.begin(), bars.end(), onTop), 1) << "tile " << slot.index;
            }
            EXPECT_GT(framed, 0u);
            EXPECT_EQ(bars.size(), 4u * framed);
        }
    };

    TEST_F(MahjongPracticeTest, TheTableShowsThePositionWithTheFacesOfItsViewerOnly) {
        for (uint32_t seed = 1; seed <= 4; ++seed) {
            _game->ClosePractice();
            ASSERT_NO_FATAL_FAILURE(StartPractice(seed));
            ASSERT_NO_FATAL_FAILURE(ExpectFacesOfTheViewerOnly()) << "seed " << seed;
            ASSERT_TRUE(_game->AnswerPractice(Advised()));
            Draw();
            ASSERT_NO_FATAL_FAILURE(ExpectFacesOfTheViewerOnly()) << "seed " << seed << ", answered";
        }
    }

    TEST_F(MahjongPracticeTest, AClickAnswersWithThatTileAndASecondChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const uint64_t localVersion = _game->GetLocalSession().Version();
        const String local = Snapshot(_game->GetLocalMatch().Hand());
        for (const bool right : {false, true}) {
            _game->ClosePractice();
            ASSERT_NO_FATAL_FAILURE(StartPractice());
            const Vector<Tile> held = Hand().GetHand(Puzzle().view.seat).concealed;
            const size_t discards = Hand().Discards().size();

            EXPECT_FALSE(ClickHandTile(AnswerIndex(right))) << "the table takes the click";

            ASSERT_TRUE(_game->GetPractice().Answered()) << right;
            EXPECT_EQ(_game->GetPractice().Note().has_value(), !right);
            EXPECT_EQ(_game->GetPractice().Score(), (PracticeScore{1, right ? 1 : 0}));
            Draw();
            ClickHandTile(AnswerIndex(!right));
            Draw();
            EXPECT_EQ(_game->GetPractice().Score(), (PracticeScore{1, right ? 1 : 0}));
            EXPECT_EQ(Hand().GetHand(Puzzle().view.seat).concealed, held) << "an answer is no move";
            EXPECT_EQ(Hand().Discards().size(), discards);
        }
        EXPECT_EQ(_game->GetLocalSession().Version(), localVersion);
        EXPECT_EQ(Snapshot(_game->GetLocalMatch().Hand()), local);
    }

    TEST_F(MahjongPracticeTest, ATouchSelectsTheTileAndTheSecondTapAnswers) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        const int index = AnswerIndex(true);

        TapHandTile(index);
        Draw();
        EXPECT_FALSE(_game->GetPractice().Answered());
        EXPECT_EQ(_table->SelectedHandIndex(), Optional<int>(index));

        TapHandTile(index);
        Draw();
        EXPECT_TRUE(_game->GetPractice().Answered());
        EXPECT_EQ(_game->GetPractice().Score(), (PracticeScore{1, 1}));
        EXPECT_FALSE(_table->SelectedHandIndex().has_value());
        TapHandTile(AnswerIndex(false));
        Draw();
        EXPECT_FALSE(_table->SelectedHandIndex().has_value()) << "an answered position takes no tap";
    }

    TEST_F(MahjongPracticeTest, TheComputersTileIsFramedOnlyOnceThePositionIsAnswered) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        for (const bool right : {false, true}) {
            AdvanceTime(kPauses);
            Draw();
            EXPECT_TRUE(RectsOf(kAdvisedFrame).empty()) << "nothing says the answer before it";

            ASSERT_TRUE(ClickHandTile(AnswerIndex(right)) || _game->GetPractice().Answered());
            Draw();
            ASSERT_NO_FATAL_FAILURE(ExpectTheComputersTileFramed()) << right;

            ASSERT_TRUE(_game->NextPractice());
            Draw();
        }
        EXPECT_TRUE(RectsOf(kAdvisedFrame).empty()) << "the next position starts unmarked";
    }

    TEST_F(MahjongPracticeTest, NoButtonNoHintNoCardAndNoComputerStep) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(StartPractice(kSeedWithAKong));
        const Vector<HandAction>& legal = Puzzle().view.legal;
        ASSERT_FALSE(eastl::all_of(legal.begin(), legal.end(), IsPlainDiscard)) << "a live table would show a button here";
        const uint64_t version = _game->GetSession().Version();
        const String hand = Snapshot(Hand());

        for (const bool answered : {false, true}) {
            if (answered) {
                ASSERT_TRUE(_game->AnswerPractice(Puzzle().view.own.concealed[static_cast<size_t>(AnswerIndex(false))]));
            }
            EmitAction("MahjongHintAdvice");
            AdvanceTime(kPauses);
            SettleTransitions();

            EXPECT_FALSE(AnyButtonShown()) << answered;
            EXPECT_FALSE(OnScreen("HintsButton", "HintButton")) << answered;
            EXPECT_FALSE(OnScreen("HintsWhy", "CoachCard")) << answered;
            EXPECT_FALSE(_game->GetCoach().Note().has_value()) << answered;
            EXPECT_EQ(_game->GetSession().Version(), version) << answered;
            EXPECT_EQ(Snapshot(Hand()), hand) << answered;
        }
    }

    TEST_F(MahjongPracticeTest, TheLocalComputersWaitAndClosingGivesTheTurnBack) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"), kSeat1)));
        ASSERT_FALSE(_game->GetSession().ActorIsPerson());
        UseFlights();
        const uint64_t version = _game->GetLocalSession().Version();
        const size_t slots = _table->GetLayout().slots.size();
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        EXPECT_EQ(_table->FlightCount(), 0u);

        AdvanceTime(kPauses);
        Draw();
        EXPECT_EQ(_game->GetLocalSession().Version(), version) << "no computer of the local match plays behind the practice";

        _game->ClosePractice();
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        EXPECT_EQ(_table->GetLayout().slots.size(), slots);
        AdvanceTime(kPauses);
        EXPECT_GT(_game->GetLocalSession().Version(), version);
    }

    TEST_F(MahjongPracticeTest, ClosingInAClaimWindowGivesItsButtonsBack) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimPung].shown);
        UseFlights();

        ASSERT_NO_FATAL_FAILURE(StartPractice());
        EXPECT_FALSE(AnyButtonShown());
        EXPECT_EQ(_table->FlightCount(), 0u);
        EXPECT_TRUE(_table->GetChowTakes().count == 0);

        _game->ClosePractice();
        Draw();
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::ClaimPung].shown);
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongPracticeTest, ClosingOnTheScoreTableShowsItAgain) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        UseFlights();
        SettleTransitions();
        ASSERT_TRUE(CanvasShown("HandOver"));

        ASSERT_NO_FATAL_FAILURE(StartPractice());
        SettleTransitions();
        EXPECT_FALSE(CanvasShown("HandOver"));
        EXPECT_EQ(_table->FlightCount(), 0u);

        _game->ClosePractice();
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        SettleTransitions();
        EXPECT_TRUE(CanvasShown("HandOver"));
    }

    // The local table and the practice count versions and starts each on its own, so the two may hold the very same numbers
    TEST_F(MahjongPracticeTest, TablesWithTheSameCountsAreStillTwoTables) {
        const uint32_t seed = SeedWhere([](const PracticePuzzle& puzzle) { return puzzle.view.seat == kSeat0 && puzzle.handsPlayed == 0; });
        _game->CloseSetup();
        ASSERT_TRUE(_game->OpenPractice(seed));  // the first table of the practice pair: the one opened below is its second
        _game->ClosePractice();
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->GetMatch().Hand() = MakeModel(SpecOf(kWaitingHand, "9p"), kSeat0);  // laid with no new version
        UseFlights();
        Draw();
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);
        const TableSession& local = _game->GetLocalSession();

        ASSERT_NO_FATAL_FAILURE(StartPractice(seed));

        ASSERT_EQ(_game->GetSession().Version(), local.Version()) << "the premise of the case";
        ASSERT_EQ(_game->GetSession().StartCount(), local.StartCount()) << "the premise of the case";
        ASSERT_EQ(_game->GetSession().Actor(), local.Actor()) << "the premise of the case";
        EXPECT_FALSE(AnyButtonShown());
        EXPECT_EQ(_table->FlightCount(), 0u);

        _game->ClosePractice();
        Draw();
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongPracticeTest, ASelectionDoesNotCrossFromOneTableToTheOther) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"), kSeat0)));
        TapHandTile(0);
        Draw();
        ASSERT_TRUE(_table->SelectedHandIndex().has_value());

        ASSERT_NO_FATAL_FAILURE(StartPractice());
        EXPECT_FALSE(_table->SelectedHandIndex().has_value());
        TapHandTile(0);
        Draw();
        ASSERT_TRUE(_table->SelectedHandIndex().has_value());

        _game->ClosePractice();
        Draw();
        EXPECT_FALSE(_table->SelectedHandIndex().has_value());
    }

    // ----- the words of the node `Practice` -----

    TEST_F(MahjongPracticeTest, TheScreenAsksBeforeTheAnswerAndSaysTheVerdictWithTheCardAfterItInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        EXPECT_FALSE(OnScreen("Practice", "PracticePanel"));
        for (const bool right : {false, true}) {
            _game->ClosePractice();
            ASSERT_NO_FATAL_FAILURE(StartPractice());
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                Draw();
                const PracticePage page = PageOf(*_game);
                ASSERT_FALSE(page.prompt.empty());
                EXPECT_TRUE(OnScreen("Practice", "PracticePanel"));
                EXPECT_FALSE(OnScreen("Practice", "PracticeCoachCard")) << "nothing says the answer before it";
                EXPECT_EQ(Var("practicePrompt"), page.prompt);
                EXPECT_EQ(Var("practiceScore"), page.score);
                EXPECT_EQ(CardVars("practiceCard"), CardTexts(HintCard{}));
            });

            ASSERT_TRUE(_game->AnswerPractice(Puzzle().view.own.concealed[static_cast<size_t>(AnswerIndex(right))]));

            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                Draw();
                const PracticePage page = PageOf(*_game);
                ASSERT_TRUE(page.card.has_value());
                EXPECT_EQ(Var("practicePrompt"), page.prompt);
                EXPECT_EQ(Var("practiceScore"), page.score);
                EXPECT_EQ(CardVars("practiceCard"), CardTexts(*page.card));
                EXPECT_TRUE(OnScreen("Practice", "PracticeCoachCard"));
                EXPECT_TRUE(OnScreen("Practice", "PracticeCardRow1"));
                EXPECT_FALSE(OnScreen("HintsWhy", "CoachCard"));
            });
        }

        ASSERT_TRUE(_game->NextPractice());
        Draw();
        EXPECT_FALSE(OnScreen("Practice", "PracticeCoachCard")) << "the next position has no card";
        EXPECT_EQ(CardVars("practiceCard"), CardTexts(HintCard{}));

        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        Draw();
        _game->ClosePractice();
        Draw();
        EXPECT_FALSE(OnScreen("Practice", "PracticePanel"));
        EXPECT_FALSE(OnScreen("Practice", "PracticeCoachCard"));
        EXPECT_EQ(Var("practicePrompt"), String());
        EXPECT_EQ(CardVars("practiceCard"), CardTexts(HintCard{}));
    }

    TEST_F(MahjongPracticeTest, AFrameAtRestSetsNoVariable) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        for (const bool answered : {false, true}) {
            if (answered) {
                ASSERT_TRUE(_game->AnswerPractice(Advised()));
            }
            Draw();
            Draw();
            const uint64_t version = CoreManager::GetUIVars().GetVersion();
            Draw();
            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << answered;
        }
    }

    TEST_F(MahjongPracticeTest, ThePanelLiesClearOfEveryTileAndTheCardOnTheWallRingInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        ASSERT_TRUE(_game->AnswerPractice(Puzzle().view.own.concealed[static_cast<size_t>(AnswerIndex(false))]));
        Draw();
        size_t looked = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            LayOutOnTheTable({"Practice"}, window);
            const TableLayout full = MakeWorstCaseTableLayout(kSeat0, window);
            const UIElement& panel = Require(Element("Practice", "PracticePanel"));
            const UIElement& card = Require(Element("Practice", "PracticeCoachCard"));
            ASSERT_FALSE(panel.rect.IsEmpty());
            ASSERT_FALSE(card.rect.IsEmpty());
            ExpectClearOfTable(panel.rect, full, "PracticePanel");
            EXPECT_TRUE(Holds(full.zones.wall, card.rect, 0.01f)) << "on the ring";
            for (const TileSlot& slot : full.slots) {
                if (slot.role != SlotRole::WallStack) {
                    EXPECT_TRUE(Apart(slot.rect, card.rect)) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat;
                    ++looked;
                }
            }
            for (const char* name : {"PracticeCardTitle", "PracticeCardHead", "PracticeCardRow0", "PracticeCardRow1", "PracticeCardFoot0"}) {
                const UIElement& part = Require(Element("Practice", name));
                ASSERT_GT(part.rect.w, 0.0f) << name;
                EXPECT_TRUE(Holds(card.rect, part.rect, 0.01f)) << name;
                EXPECT_FALSE(part.IsHitTestable()) << name << " takes no input";
            }
            EXPECT_FALSE(panel.IsHitTestable());
            EXPECT_FALSE(card.IsHitTestable());
        });
        EXPECT_GT(looked, 0u);
    }

    TEST_F(MahjongPracticeTest, TheLongestWordsOfThePracticeFitOnTheSizeMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        ASSERT_TRUE(_game->AnswerPractice(Puzzle().view.own.concealed[static_cast<size_t>(AnswerIndex(false))]));

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();  // the words of the language
            const UIStrings& strings = CoreManager::GetUIStrings();
            // The cards of many positions, answered with the computer's tile and with another
            Vector<HintCard> cards;
            Vector<String> prompts{Tr(strings, "practice.noPositions")};
            Vector<String> scores{Tr(strings, "practice.score", {{"right", "999"}, {"total", "999"}})};
            for (uint32_t seed = 1; seed <= 12; ++seed) {
                SeedPracticeSource source(seed);
                PracticeSession session;
                ASSERT_TRUE(session.Start(source));
                prompts.push_back(FormatPractice(strings, session).prompt);
                for (const bool right : {false, true}) {
                    ASSERT_TRUE(right ? session.Next() : true);
                    const Tile advised = session.Current()->explained.Action().tile;
                    const Vector<HandAction>& legal = session.Current()->view.legal;
                    const auto answer = eastl::find_if(legal.begin(), legal.end(), [&](const HandAction& action) { return IsPlainDiscard(action) && (action.tile == advised) == right; });
                    ASSERT_NE(answer, legal.end());
                    ASSERT_TRUE(session.Answer(*answer));
                    const PracticePage page = FormatPractice(strings, session);
                    prompts.push_back(page.prompt);
                    cards.push_back(*page.card);
                }
            }
            ASSERT_TRUE(OnScreen("Practice", "PracticeCoachCard"));
            SetLongestCardTexts(cards, "practiceCard");
            CoreManager::GetUIVars().Set("practicePrompt"_intern, StringView(LongestText(prompts)));
            CoreManager::GetUIVars().Set("practiceScore"_intern, StringView(LongestText(scores)));
            Draw();
            ExpectPassesTheMatrix("Practice", EngineTouchMinimum());
            for (const auto& output : kWordOutputs) {
                ExpectWordsFit("Practice", output.width, output.height, 0.0f);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Practice")), 0.0f);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
    }

    // ----- the buttons -----

    /// The practice over a log folder of the case's own, empty until it writes into it.
    class MahjongPracticeButtonsTest : public MahjongPracticeTest {
    protected:
        void SetUp() override {
            MahjongPracticeTest::SetUp();
            _logsBefore = MatchLogDirectory();
            SetMatchLogDirectory(Path(_logs.PathOf("")));
        }

        void TearDown() override {
            SetMatchLogDirectory(_logsBefore);
            MahjongPracticeTest::TearDown();
        }

        /// Two frames: the node `Practice` shows a button after the canvas of the buttons has drawn.
        void DrawButtons() {
            Draw();
            Draw();
        }

        /// Which of `PracticeNext`, `PracticeSource` and `PracticeClose` are on screen in the canvas on `node`.
        void ExpectButtons(bool next, bool source, bool close, const char* node = "Actions") const {
            EXPECT_EQ(CanvasShown(node) && OnScreen(node, "PracticeNext"), next) << node;
            EXPECT_EQ(CanvasShown(node) && OnScreen(node, "PracticeSource"), source) << node;
            EXPECT_EQ(CanvasShown(node) && OnScreen(node, "PracticeClose"), close) << node;
        }

        String SourceWord() const {
            const UIElement& button = Require(Element("Actions", "PracticeSource"));
            return DisplayText(&button, "");
        }

        BECore::Tests::TestTempFolder _logs{"bagi-mahjong-practice-scene-logs"};

    private:
        Path _logsBefore;
    };

    TEST_F(MahjongPracticeButtonsTest, CloseIsUpWhileThePracticeIsOpenAndNextOnceItIsAnswered) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        SetMatchLogDirectory(Path());  // the match just started has a log in the case's folder
        DrawButtons();
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, false, false));
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        DrawButtons();
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, false, true));
        const TableView first = Puzzle().view;

        EmitAction("MahjongPracticeNext");
        EXPECT_TRUE(Puzzle().view == first) << "no next position before the answer";

        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        DrawButtons();
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(true, false, true));

        ASSERT_TRUE(ClickElement("Actions", "PracticeNext"));
        DrawButtons();
        EXPECT_FALSE(_game->GetPractice().Answered());
        EXPECT_FALSE(Puzzle().view == first);
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, false, true));

        ASSERT_TRUE(ClickElement("Actions", "PracticeClose"));
        DrawButtons();
        EXPECT_FALSE(_game->IsPracticeOpen());
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, false, false));
        EXPECT_FALSE(OnScreen("Practice", "PracticePanel"));
    }

    TEST_F(MahjongPracticeButtonsTest, TheCompactRowHoldsTheSameButtonsInASmallWindow) {
        SetWindow(*_renderer, CompactWindows().front());
        ASSERT_TRUE(IsCompactWindow(CompactWindows().front()));
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        DrawButtons();
        SettleTransitions();

        ASSERT_NO_FATAL_FAILURE(ExpectButtons(true, false, true, "ActionsCompact"));
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, false, false, "Actions"));
        const auto [x, y] = OutputCenterOf(Require(Canvas("ActionsCompact")), Require(Element("ActionsCompact", "PracticeNext")));
        ASSERT_TRUE(Click(x, y));
        EXPECT_FALSE(_game->GetPractice().Answered());
    }

    TEST_F(MahjongPracticeButtonsTest, TheActionsAreIgnoredWhileThePracticeIsClosedOrTheTableIsPaused) {
        _logs.Write(kLogName, LogText(PlayLog({.seed = kLogSeed, .seats = kLogPersonFirst})));
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (const char* action : {"MahjongPracticeNext", "MahjongPracticeSource", "MahjongPracticeClose"}) {
            EmitAction(action);
        }
        EXPECT_FALSE(_game->IsPracticeOpen());

        ASSERT_NO_FATAL_FAILURE(StartPractice());
        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        const uint64_t version = _game->GetPractice().Version();
        _game->OpenRules();
        for (const char* action : {"MahjongPracticeNext", "MahjongPracticeSource", "MahjongPracticeClose"}) {
            EmitAction(action);
        }
        EXPECT_TRUE(_game->IsPracticeOpen());
        EXPECT_EQ(_game->GetPractice().Version(), version);
        EXPECT_FALSE(_game->PracticeFromLogs());
    }

    TEST_F(MahjongPracticeButtonsTest, TheSourceButtonSwitchesBetweenTheLogsAndTheDealsAndSaysTheOtherOne) {
        _logs.Write(kLogName, LogText(PlayLog({.seed = kLogSeed, .seats = kLogPersonFirst})));
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        DrawButtons();
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, true, true));
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            DrawButtons();
            EXPECT_EQ(SourceWord(), Tr(CoreManager::GetUIStrings(), "practice.myMatches"));
        });
        DrawButtons();

        ASSERT_TRUE(ClickElement("Actions", "PracticeSource"));
        DrawButtons();
        EXPECT_TRUE(_game->PracticeFromLogs());
        EXPECT_EQ(SourceWord(), Tr(CoreManager::GetUIStrings(), "practice.newDeals"));
        EXPECT_EQ(Var("practicePrompt"), PageOf(*_game).prompt);

        ASSERT_TRUE(ClickElement("Actions", "PracticeSource"));
        DrawButtons();
        EXPECT_FALSE(_game->PracticeFromLogs());
        EXPECT_EQ(SourceWord(), Tr(CoreManager::GetUIStrings(), "practice.myMatches"));
    }

    TEST_F(MahjongPracticeButtonsTest, LogsWithNoPositionKeepTheSourceAndThePromptSaysSoUntilTheNextChange) {
        _logs.Write(kLogName, "not a log\n");
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        DrawButtons();
        ASSERT_NO_FATAL_FAILURE(ExpectButtons(false, true, true));
        const TableView shown = Puzzle().view;

        ASSERT_TRUE(ClickElement("Actions", "PracticeSource"));
        DrawButtons();

        EXPECT_FALSE(_game->PracticeFromLogs());
        EXPECT_TRUE(Puzzle().view == shown);
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            EXPECT_EQ(Var("practicePrompt"), Tr(CoreManager::GetUIStrings(), "practice.noPositions"));
        });

        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        Draw();
        EXPECT_EQ(Var("practicePrompt"), PageOf(*_game).prompt);
    }

    TEST_F(MahjongPracticeTest, AClickBeforeTheNewPositionIsDrawnIsNoAnswer) {
        ASSERT_NO_FATAL_FAILURE(StartPractice());
        ASSERT_TRUE(_game->AnswerPractice(Advised()));
        ASSERT_TRUE(_game->NextPractice());

        ClickHandTile(0);  // at a tile of the position before

        EXPECT_FALSE(_game->GetPractice().Answered());
        Draw();
        ClickHandTile(AnswerIndex(true));
        EXPECT_TRUE(_game->GetPractice().Answered());
    }

    class MahjongPracticeRoomSceneTest : public MahjongOnlineTableTestBase {};

    TEST_F(MahjongPracticeRoomSceneTest, TheRoomsOptionsPageHasNoPracticeButtonAndTheLocalOneHasItAgain) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(_game->IsOnlineTable());
        _game->OpenOptions();
        Draw();
        SettleTransitions();
        EXPECT_FALSE(OnScreen("Options", "OptionsPractice"));
        EXPECT_TRUE(OnScreen("Options", "OptionsRules"));
        EmitAction("MahjongPractice");
        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_TRUE(_game->IsOptionsOpen());

        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PlayUntil([&] { return !_game->IsOnlineTable(); }));
        _game->CloseOnline();
        _game->CloseSetup();
        _game->OpenOptions();
        Draw();
        SettleTransitions();
        EXPECT_TRUE(OnScreen("Options", "OptionsPractice"));
    }

}  // namespace BECore::Mahjong::Tests
