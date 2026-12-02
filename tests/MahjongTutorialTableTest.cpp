#include <BECore/Lifecycle/AppLifecycle.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Table/ActionButtons.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/TutorialTestSupport.h>

/**
 * The tutorial of the game in the shipped scene (`Components/CLAUDE.md`, "The table" and "The HUD"): the hand is played by the pointer as
 * the script has it, a held table waits, nothing begun on another table reaches it, and the HUD, Escape and Back offer no way around it.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// Far more than the actions of the scripted hand: a loop that needs them stands still
        constexpr int kMostTutorialActions = 100;
        /// Long enough for one step of a computer, whatever it spent of the pause
        constexpr float kPastOnePause = kComputerStepSeconds * 1.5f;
        constexpr float kPartOfAPause = kComputerStepSeconds * 0.5f;
        /// Longer than the rest of a pause begun `kPartOfAPause` ago, shorter than a whole one
        constexpr float kRestOfThatPause = kComputerStepSeconds * 0.75f;
        constexpr float kLongWait = kComputerStepSeconds * 20.0f;

        class MahjongTutorialTableTest : public MahjongTableTestBase {
        protected:
            /// The tutorial on the table, released and drawn.
            void Open() {
                ASSERT_TRUE(_game->OpenTutorial(_script));
                Draw();
                SettleTransitions();
            }

            TutorialTable& Tutorial() {
                return _game->GetTutorialTable();
            }

            const TableSession& Session() const {
                return _game->GetSession();
            }

            void Release() {
                Tutorial().SetHeld(false);
                Draw();
            }

            HandAction NextMove() {
                const Optional<HandAction> next = Tutorial().NextPersonMove();
                EXPECT_TRUE(next.has_value());
                return next.value_or(HandAction{});
            }

            const char* ActionsNodeShown() const {
                return CanvasShown("Actions") ? "Actions" : "ActionsCompact";
            }

            bool PressButton(ButtonKind kind) {
                return ClickElement(ActionsNodeShown(), SpecOf(kind).element);
            }

            /// The shown buttons are those of the person's next move and no other: none for a plain discard, the switch for a declaring one.
            void ExpectOnlyTheButtonsOfTheNextMove() {
                const HandAction next = NextMove();
                const ActionButtons& buttons = _table->GetButtons();
                int shown = 0;
                for (int i = 0; i < kButtonCount; ++i) {
                    const ButtonKind kind = static_cast<ButtonKind>(i);
                    if (!buttons[kind].shown) {
                        continue;
                    }
                    ++shown;
                    if (next.kind == ActionKind::Discard) {
                        EXPECT_EQ(kind, ButtonKind::Declare);
                    } else {
                        EXPECT_TRUE(buttons[kind].action == next) << SpecOf(kind).element;
                    }
                }
                EXPECT_EQ(shown, next.kind == ActionKind::Discard && !next.declareCalling ? 0 : 1);
                EXPECT_FALSE(buttons[ButtonKind::Pass].shown);
            }

            /// The one button that makes the person's next move, which is no discard.
            Optional<ButtonKind> ButtonOfNextMove() {
                const HandAction next = NextMove();
                const ActionButtons& buttons = _table->GetButtons();
                for (int i = 0; i < kButtonCount; ++i) {
                    const ButtonKind kind = static_cast<ButtonKind>(i);
                    if (buttons[kind].shown && kind != ButtonKind::Declare && buttons[kind].action == next) {
                        return kind;
                    }
                }
                return std::nullopt;
            }

            /// The person's next move by the pointer, on a released table at the person's turn; a tap on a tile only selects it first.
            void MakeTheNextMove(bool touch) {
                SettleTransitions();
                ASSERT_NO_FATAL_FAILURE(ExpectOnlyTheButtonsOfTheNextMove());
                const HandAction next = NextMove();
                const uint64_t version = Session().Version();
                if (next.kind != ActionKind::Discard) {
                    const Optional<ButtonKind> kind = ButtonOfNextMove();
                    ASSERT_TRUE(kind.has_value());
                    ASSERT_TRUE(PressButton(*kind));
                } else {
                    if (next.declareCalling && !_table->DeclareNext()) {
                        ASSERT_TRUE(PressButton(ButtonKind::Declare));
                        Draw();
                        SettleTransitions();
                        ASSERT_TRUE(_table->DeclareNext());
                    }
                    const int index = IndexOf(kTutorialPerson, next.tile);
                    ASSERT_GE(index, 0);
                    if (touch) {
                        TapHandTile(index);
                        Draw();
                        ASSERT_EQ(Session().Version(), version) << "the first tap selects";
                        ASSERT_EQ(_table->SelectedHandIndex(), Optional<int>(index));
                        TapHandTile(index);
                    } else {
                        ClickHandTile(index);
                    }
                }
                ASSERT_GT(Session().Version(), version) << "after " << Tutorial().MovesDone() << " moves";
                ASSERT_TRUE(Tutorial().Held()) << "an accepted action holds the table";
                Draw();
                EXPECT_TRUE(_table->GetButtons() == ActionButtons{}) << "a held table offers nothing";
            }

            /// The table released and played on, the computers by the clock and the person by the pointer, until `done` at a drawn frame; a
            /// failure when the hand ends or stands still first.
            template <typename Done>
            void PlayUntil(Done done, bool touch = false) {
                for (int action = 0; action < kMostTutorialActions; ++action) {
                    Release();
                    if (done()) {
                        return;
                    }
                    ASSERT_EQ(Session().GetPhase(), SessionPhase::Playing);
                    if (Session().ActorIsPerson()) {
                        ASSERT_NO_FATAL_FAILURE(MakeTheNextMove(touch));
                    } else {
                        const uint64_t version = Session().Version();
                        Elapse(kPastOnePause);
                        ASSERT_GT(Session().Version(), version) << "the computer stands after " << Tutorial().MovesDone() << " moves";
                    }
                }
                FAIL() << "not reached after " << kMostTutorialActions << " actions";
            }

            /// Played up to the person's turn whose move is of `kind`; `declaring`: of a declaring discard.
            void PlayToThePersonsMove(ActionKind kind, bool declaring = false) {
                PlayUntil([&] { return Session().ActorIsPerson() && NextMove().kind == kind && NextMove().declareCalling == declaring; });
            }

            void PlayToTheEnd(bool touch = false) {
                PlayUntil([&] { return Session().GetPhase() == SessionPhase::HandOver; }, touch);
            }

            const TutorialScript _script = ShippedTutorialScript();
        };

    }  // namespace

    TEST_F(MahjongTutorialTableTest, ThePersonAndTheScriptedComputersPlayTheHandByClicks) {
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        EXPECT_EQ(Tutorial().MovesDone(), _script.moves.size());
        EXPECT_TRUE(_game->IsTutorialOpen());
    }

    TEST_F(MahjongTutorialTableTest, ByTapsTheFirstSelectsAndTheSecondDiscards) {
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd(true));
        EXPECT_EQ(Tutorial().MovesDone(), _script.moves.size());
    }

    TEST_F(MahjongTutorialTableTest, AnotherTileAPassAndAToggledOffDeclareChangeNothing) {
        ASSERT_NO_FATAL_FAILURE(Open());
        const HandAction first = NextMove();
        ASSERT_EQ(first.kind, ActionKind::Discard);
        int other = 0;
        while (Hand().GetHand(kTutorialPerson).concealed[static_cast<size_t>(other)] == first.tile) {
            ++other;
        }
        uint64_t version = Session().Version();
        ClickHandTile(other);
        Draw();
        ClickHandTile(other);
        Draw();
        EXPECT_EQ(Session().Version(), version) << "another tile";

        ASSERT_NO_FATAL_FAILURE(PlayToThePersonsMove(ActionKind::Claim));
        SettleTransitions();
        version = Session().Version();
        const ButtonSpec& pass = SpecOf(ButtonKind::Pass);
        EmitAction(pass.action, pass.value);
        Draw();
        ClickHandTile(0);
        Draw();
        EXPECT_EQ(Session().Version(), version) << "a pass, or a tile in a claim window";
        EXPECT_FALSE(Tutorial().Held());

        ASSERT_NO_FATAL_FAILURE(PlayToThePersonsMove(ActionKind::Discard, true));
        SettleTransitions();
        version = Session().Version();
        const int index = IndexOf(kTutorialPerson, NextMove().tile);
        ClickHandTile(index);
        Draw();
        EXPECT_EQ(Session().Version(), version) << "without the declaration";
        ASSERT_TRUE(PressButton(ButtonKind::Declare));
        Draw();
        SettleTransitions();
        const ButtonSpec& declare = SpecOf(ButtonKind::Declare);
        EmitAction(declare.action, kDeclareOff.data());
        Draw();
        EXPECT_FALSE(_table->DeclareNext());
        ClickHandTile(index);
        Draw();
        EXPECT_EQ(Session().Version(), version) << "the declaration switched off again";
        ASSERT_NO_FATAL_FAILURE(MakeTheNextMove(false));
        EXPECT_TRUE(Hand().GetHand(kTutorialPerson).callingDeclared);
    }

    TEST_F(MahjongTutorialTableTest, AHeldTableWaitsHoweverLongTheClockRuns) {
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(MakeTheNextMove(false));
        ASSERT_FALSE(Session().ActorIsPerson());
        const uint64_t version = Session().Version();
        Elapse(kLongWait);
        Draw();
        EXPECT_EQ(Session().Version(), version);

        // Held in the middle of a pause as well
        Release();
        Elapse(kPartOfAPause);
        Tutorial().SetHeld(true);
        Elapse(kLongWait);
        EXPECT_EQ(Session().Version(), version);
        Release();
        Elapse(kPastOnePause);
        EXPECT_GT(Session().Version(), version);
    }

    TEST_F(MahjongTutorialTableTest, TheDeclarationOutlivesAHoldAndTheButtonsComeBack) {
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(PlayToThePersonsMove(ActionKind::Discard, true));
        SettleTransitions();
        ASSERT_TRUE(PressButton(ButtonKind::Declare));
        Draw();
        ASSERT_TRUE(_table->DeclareNext());

        Tutorial().SetHeld(true);
        Draw();
        EXPECT_TRUE(_table->GetButtons() == ActionButtons{});
        EXPECT_TRUE(_table->DeclareNext());

        Release();
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);
        EXPECT_TRUE(_table->DeclareNext());

        // The flag is that turn's: another hand does not start with it
        ASSERT_NO_FATAL_FAILURE(Open());
        EXPECT_FALSE(_table->DeclareNext());
    }

    TEST_F(MahjongTutorialTableTest, AComputerStepPendingOnTheLocalTableIsNotAppliedToTheTutorial) {
        // Both tables are brought to the same `StartCount()` and `Version()`, a computer to act on each: only the session tells them apart
        ASSERT_NO_FATAL_FAILURE(Open());
        _game->EndTutorial();
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        Elapse(kPartOfAPause);
        const uint64_t version = _game->GetLocalSession().Version();
        const uint64_t starts = _game->GetLocalSession().StartCount();
        ASSERT_FALSE(_game->GetLocalSession().ActorIsPerson());

        ASSERT_TRUE(_game->OpenTutorial(_script));
        ASSERT_TRUE(Tutorial().Perform(NextMove()).has_value());
        Tutorial().SetHeld(false);
        ASSERT_FALSE(Session().ActorIsPerson());
        ASSERT_EQ(Session().Version(), version);
        ASSERT_EQ(Session().StartCount(), starts);

        Elapse(kRestOfThatPause);
        EXPECT_EQ(Session().Version(), version) << "a pause of its own, and a step of its own";
        Elapse(kPartOfAPause);
        EXPECT_GT(Session().Version(), version);
        // The script goes on: the table reaches the person's next move
        ASSERT_NO_FATAL_FAILURE(PlayToThePersonsMove(ActionKind::Claim));
        EXPECT_EQ(_game->GetLocalSession().Version(), version);
    }

    TEST_F(MahjongTutorialTableTest, TheHudOffersNoWayAroundIt) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_TRUE(StepUntil([&] { return _game->GetSession().ActorIsPerson(); }));
        Draw();
        SettleTransitions();
        ASSERT_TRUE(CanvasShown("HudMenu"));
        ASSERT_TRUE(OnScreen("HintsButton", "HintButton"));

        ASSERT_NO_FATAL_FAILURE(Open());
        const auto expectNoWayAround = [&] {
            SettleTransitions();
            EXPECT_FALSE(CanvasShown("HudMenu"));
            EXPECT_FALSE(CanvasShown("HintsButton") && OnScreen("HintsButton", "HintButton"));
            EXPECT_FALSE(CanvasShown("ActionsCompact") && OnScreen("ActionsCompact", "HintButton"));
            const uint64_t version = Session().Version();
            for (const char* action : {"MahjongNextHand", "MahjongNewGame", "MahjongOptions", "MahjongReview"}) {
                EmitAction(action);
                Draw();
                EXPECT_TRUE(_game->IsTutorialOpen()) << action;
                EXPECT_FALSE(_game->IsSetupOpen()) << action;
                EXPECT_FALSE(_game->IsOptionsOpen()) << action;
                EXPECT_FALSE(_game->IsReviewOpen()) << action;
                EXPECT_EQ(Session().Version(), version) << action;
            }
        };
        ASSERT_NO_FATAL_FAILURE(expectNoWayAround());

        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        Draw();
        ASSERT_NO_FATAL_FAILURE(expectNoWayAround());
        EXPECT_TRUE(CanvasShown("HandOver"));
        EXPECT_FALSE(CanvasShown("HandOverAction"));
        EXPECT_FALSE(OnScreen("HandOver", "HandCoachRow")) << "no tally of the coach";

        _game->EndTutorial();
        Draw();
        EXPECT_TRUE(SetupShown());
        _game->CloseSetup();
        Draw();
        SettleTransitions();
        EXPECT_TRUE(CanvasShown("HudMenu"));
        EXPECT_FALSE(CanvasShown("HandOver"));

        // The score table of the local match has its buttons again
        for (int guard = 0; guard < kActionLimit && _game->GetSession().GetPhase() == SessionPhase::Playing; ++guard) {
            _game->GetSession().RunComputers();
            if (_game->GetSession().GetPhase() == SessionPhase::Playing) {
                ASSERT_TRUE(_game->GetSession().PerformPerson(Hand().LegalActions(_game->GetSession().Actor()).front()).has_value());
            }
        }
        Draw();
        SettleTransitions();
        EXPECT_TRUE(CanvasShown("HandOverAction"));
    }

    TEST_F(MahjongTutorialTableTest, EscapeAndBackEndItAtTheNextUpdate) {
        QuitCounter quits;
        const auto escape = [] { SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false); };
        const auto back = [] { EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack()); };
        const auto expectEnds = [&](const auto& press, const char* where) {
            Draw();
            press();
            EXPECT_TRUE(_game->IsTutorialOpen()) << where << ": not inside the press";
            Elapse(kPartOfAPause);
            EXPECT_FALSE(_game->IsTutorialOpen()) << where;
            EXPECT_TRUE(_game->IsSetupOpen()) << where;
            EXPECT_EQ(quits.quits, 0) << where;
        };

        ASSERT_NO_FATAL_FAILURE(Open());
        expectEnds(escape, "Escape in the hand");
        ASSERT_NO_FATAL_FAILURE(Open());
        expectEnds(back, "Back in the hand");

        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        expectEnds(escape, "Escape on the score table");
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        expectEnds(back, "Back on the score table");
    }

}  // namespace BECore::Mahjong::Tests
