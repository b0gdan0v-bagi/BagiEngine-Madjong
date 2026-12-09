#include <BECore/Lifecycle/AppLifecycle.h>
#include <CoreSDL/SDLEvents.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <tests/MahjongTableTestSupport.h>

/**
 * Escape and the system Back on the screens of a hand, on the rules and on the practice (`Components/CLAUDE.md`, "Back is Escape"): the rules
 * and the practice close, the score table and the standings do what their button does, the hot-seat cover takes the press and stays. Those cases run once with each of the two.
 * `Setup` and Home over a finished match are where the two part: Escape leaves them, Back is left to the system and quits.
 */
namespace BECore::Mahjong::Tests {

    CORE_ENUM(PressWay, uint8_t, Escape, Back)

    namespace {

        constexpr int kHandLimit = 60;  // hands of a short match with replayed draws

        size_t BackHandlers() {
            return CoreManager::GetLifecycle().GetBackHandlerCount();
        }

    }  // namespace

    class MahjongBackScreensFixture : public MahjongTableTestBase {
    protected:
        void TearDown() override {
            MahjongTableTestBase::TearDown();
            EXPECT_EQ(BackHandlers(), 0u) << "a scene torn down leaves no Back handler, whatever it showed";
        }

        void StartShortMatch(const SeatSetup& seats) {
            MahjongSettings settings = _game->GetSettings();
            settings.handsPerMatch = kRoundsPerMatch;
            _game->SetSettings(settings);
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Draw();
        }

        /// The hand is played to its end: the computers step, a person takes the first action on offer.
        void PlayHandOver() {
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
            ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
            Draw();
        }

        void PlayMatchToTheEnd() {
            for (int hand = 0; hand < kHandLimit && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++hand) {
                _game->GetSession().RunComputers();
                ASSERT_TRUE(_game->GetSession().NextHand().has_value());
            }
            ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
            Draw();
        }

        int RulesPageShown() const {
            return Require(MahjongHudComponent::GetActive()).CurrentRulesPage();
        }

        QuitCounter _quits;
    };

    class MahjongBackScreensTest : public MahjongBackScreensFixture, public ::testing::WithParamInterface<PressWay> {
    protected:
        /// One press with no frame after it. A Back must be taken: one that is not quits the app.
        void PressNoDraw() {
            if (GetParam() == PressWay::Back) {
                EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack());
            } else {
                SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
            }
            EXPECT_EQ(_quits.quits, 0);
        }

        void Press() {
            PressNoDraw();
            Draw();
        }
    };

    class MahjongBackQuitsTest : public MahjongBackScreensFixture {
    protected:
        /// A finished match with `Setup` over it, opened by a Back on the standings; no frame since that press.
        void BackFromTheStandings() {
            ASSERT_NO_FATAL_FAILURE(StartShortMatch(kAllComputers));
            ASSERT_NO_FATAL_FAILURE(PlayMatchToTheEnd());
            ASSERT_TRUE(CoreManager::GetLifecycle().HandleBack());
            ASSERT_TRUE(_game->IsSetupOpen());
            ASSERT_EQ(_quits.quits, 0);
        }
    };

    TEST_P(MahjongBackScreensTest, TheRulesCloseFromAnyPageAndOnTheBareTableBackQuitsAgain) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        ASSERT_TRUE(ClickElement("HudMenu", "Rules"));
        Draw();
        ASSERT_TRUE(ClickElement("RulesAction", "RulesNext"));
        Draw();
        ASSERT_TRUE(ClickElement("RulesAction", "RulesNext"));
        Draw();
        ASSERT_EQ(RulesPageShown(), 2);

        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, true);
        Draw();
        EXPECT_TRUE(_game->IsRulesOpen()) << "a held Escape is not a new press";

        Press();
        EXPECT_FALSE(_game->IsRulesOpen()) << "the whole screen, not one page back";
        EXPECT_FALSE(CanvasShown("Rules"));
        EXPECT_FALSE(CanvasShown("RulesAction"));

        ASSERT_TRUE(ClickElement("HudMenu", "Rules"));
        Draw();
        EXPECT_EQ(RulesPageShown(), 0);

        Press();
        EXPECT_EQ(BackHandlers(), 0u);
        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(_quits.quits, 1);
    }

    TEST_P(MahjongBackScreensTest, TheStatisticsCloseToTheTableAndBackQuitsAgain) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        _game->CloseSetup();
        ASSERT_TRUE(_game->OpenStats());
        Draw();

        Press();
        EXPECT_FALSE(_game->IsStatsOpen());
        EXPECT_FALSE(CanvasShown("Stats"));
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_EQ(BackHandlers(), 0u);
        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(_quits.quits, 1);
    }

    TEST_P(MahjongBackScreensTest, TheRulesOverTheSeatChoiceCloseFirstThenThePanelThenHome) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        _game->OpenSetup();
        _game->OpenRules();
        Draw();

        Press();
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_TRUE(_game->IsSetupOpen()) << "one press, one step";
        EXPECT_TRUE(SetupShown());

        Press();
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_TRUE(HomeShown());

        Press();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(HomeShown());
    }

    TEST_P(MahjongBackScreensTest, TheScoreTableSettlesTheHandAsItsButtonDoesUpToTheStandings) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kAllComputers));
        const Match& match = _game->GetMatch();
        for (int hand = 0; hand < kHandLimit && match.GetPhase() != MatchPhase::Finished; ++hand) {
            SCOPED_TRACE(hand);
            ASSERT_NO_FATAL_FAILURE(PlayHandOver());
            ASSERT_TRUE(CanvasShown("HandOverAction"));
            const HandSettlement expected = SettleHand(Hand());
            SeatScores totals = match.Scores();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                totals[seat] += expected.deltas[seat];
            }
            const size_t settled = match.History().size();

            Press();

            ASSERT_EQ(match.History().size(), settled + 1);
            EXPECT_EQ(match.History().back().deltas, expected.deltas);
            EXPECT_EQ(match.Scores(), totals);
            EXPECT_FALSE(CanvasShown("HandOver"));
        }
        ASSERT_EQ(match.GetPhase(), MatchPhase::Finished) << "the last press finishes the match";
        EXPECT_TRUE(CanvasShown("MatchOver"));
        EXPECT_FALSE(_game->IsSetupOpen()) << "one press, one step";
    }

    TEST_P(MahjongBackScreensTest, TheReviewOverTheScoreTableClosesFirstAndTheHandIsSettledAtTheNextPress) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(PlayHandOver());
        _game->OpenReview();
        Draw();
        ASSERT_TRUE(_game->IsReviewOpen());
        const size_t settled = _game->GetMatch().History().size();

        Press();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_EQ(_game->GetMatch().History().size(), settled);
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_TRUE(CanvasShown("HandOverAction"));

        Press();
        EXPECT_EQ(_game->GetMatch().History().size(), settled + 1);
    }

    TEST_P(MahjongBackScreensTest, TheStandingsOpenTheSeatChoiceAndStayUnderItWhenItIsClosed) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kAllComputers));
        ASSERT_NO_FATAL_FAILURE(PlayMatchToTheEnd());
        ASSERT_TRUE(CanvasShown("MatchOver"));
        const uint64_t version = _game->GetSession().Version();

        Press();
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_TRUE(SetupShown());

        // Back is left to the system on a form or on Home over a finished match, so the cross and Escape leave them in both cases
        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        Draw();
        EXPECT_TRUE(HomeShown());
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_TRUE(CanvasShown("MatchOver"));
        EXPECT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(_game->GetSession().Version(), version);

        _game->OpenRules();
        Draw();
        Press();
        EXPECT_FALSE(_game->IsRulesOpen()) << "the rules lie over the standings";
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_P(MahjongBackScreensTest, TheCoverOfAHotSeatTakesThePressAndShowsNoHand) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kTwoPeople, MakeModel(SpecOf(kPlainHand, "9p"))));
        TableSession& session = _game->GetSession();
        ASSERT_TRUE(session.HandoffPending());
        const uint64_t version = session.Version();

        for (int press = 0; press < 3; ++press) {
            SCOPED_TRACE(press);
            Press();
            EXPECT_EQ(session.Version(), version);
            EXPECT_TRUE(session.HandoffPending());
            EXPECT_EQ(session.Viewer(), kNoSeat);
            EXPECT_TRUE(CoverShown());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(FaceUpHandTiles(seat), 0) << "seat " << seat;
            }
        }

        _game->OpenSetup();
        Draw();
        Press();
        EXPECT_TRUE(HomeShown());
        Press();
        EXPECT_FALSE(_game->IsSetupOpen()) << "the panel lies over the cover";
        EXPECT_TRUE(CoverShown());

        ASSERT_TRUE(ClickElement("Handoff", "Reveal"));
        Draw();
        ASSERT_FALSE(session.HandoffPending());
        EXPECT_EQ(BackHandlers(), 0u) << "the bare table";
    }

    TEST_P(MahjongBackScreensTest, ASecondPressRightAfterTheScoreTableOfAHotSeatIsTakenByTheCover) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kTwoPeople));
        HandModel won = RedDragonWinModel();
        ASSERT_TRUE(won.DeclareWin(kSeat0).has_value());
        Lay(won);
        Draw();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);

        PressNoDraw();
        ASSERT_TRUE(_game->GetSession().HandoffPending()) << "a person deals the next hand and nobody has seen it";
        const uint64_t version = _game->GetSession().Version();
        PressNoDraw();
        EXPECT_EQ(_game->GetSession().Version(), version);
        Draw();
        EXPECT_TRUE(CoverShown());
    }

    TEST_P(MahjongBackScreensTest, ThePracticeClosesFirstAndTheScoreTableUnderItTakesNoPress) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(PlayHandOver());
        const size_t settled = _game->GetMatch().History().size();
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        Draw();

        Press();

        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_EQ(_game->GetMatch().History().size(), settled);
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_TRUE(CanvasShown("HandOverAction"));
        Press();
        EXPECT_EQ(_game->GetMatch().History().size(), settled + 1);
    }

    TEST_P(MahjongBackScreensTest, ThePracticeOverTheCoverOfAHotSeatClosesBackToTheCover) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kTwoPeople, MakeModel(SpecOf(kPlainHand, "9p"))));
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        Draw();
        EXPECT_FALSE(CoverShown());

        Press();

        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_TRUE(CoverShown());
        EXPECT_TRUE(_game->GetSession().HandoffPending());
    }

    TEST_P(MahjongBackScreensTest, OnAnAnsweredPracticeOverTheBareTableOnePressClosesItAndBackQuitsAgain) {
        ASSERT_NO_FATAL_FAILURE(StartShortMatch(kDefaultSeatSetup));
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        ASSERT_TRUE(_game->AnswerPractice(_game->GetPractice().Current()->explained.Action().tile));
        Draw();

        Press();

        EXPECT_FALSE(_game->IsPracticeOpen());
        EXPECT_EQ(BackHandlers(), 0u);
    }

    TEST_F(MahjongBackQuitsTest, BackOnTheSeatChoiceOverAFinishedMatchQuitsWithThePanelUp) {
        ASSERT_NO_FATAL_FAILURE(BackFromTheStandings());
        Draw();
        ASSERT_TRUE(SetupShown());
        EXPECT_EQ(BackHandlers(), 0u);

        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        Draw();
        EXPECT_EQ(_quits.quits, 1);
        EXPECT_TRUE(SetupShown());
    }

    TEST_F(MahjongBackQuitsTest, BackOnHomeOverAFinishedMatchQuitsWithHomeUp) {
        ASSERT_NO_FATAL_FAILURE(BackFromTheStandings());
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        Draw();
        ASSERT_TRUE(HomeShown());
        EXPECT_EQ(BackHandlers(), 0u);

        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        Draw();
        EXPECT_EQ(_quits.quits, 1);
        EXPECT_TRUE(HomeShown());
    }

    TEST_F(MahjongBackQuitsTest, ASecondBackBeforeAFrameQuitsToo) {
        ASSERT_NO_FATAL_FAILURE(BackFromTheStandings());

        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(_quits.quits, 1);
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongBackQuitsTest, TheRulesOverThatSeatChoiceTakeOneBackAndTheNextQuits) {
        ASSERT_NO_FATAL_FAILURE(BackFromTheStandings());
        _game->OpenRules();
        Draw();

        EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_EQ(_quits.quits, 0);

        Draw();
        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(_quits.quits, 1);
    }

    INSTANTIATE_TEST_SUITE_P(MahjongBackScreens, MahjongBackScreensTest, ::testing::Values(PressWay::Escape, PressWay::Back),
                             [](const ::testing::TestParamInfo<PressWay>& info) { return info.param == PressWay::Back ? "Back" : "Escape"; });

}  // namespace BECore::Mahjong::Tests
