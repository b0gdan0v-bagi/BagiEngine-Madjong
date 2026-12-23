#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/AppLifecycle.h>
#include <BECore/Time/FrameDemand.h>
#include <Events/SDLEvents.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/TutorialTestSupport.h>

/**
 * The score table waits behind a hand that was seen won (`Components/CLAUDE.md`, "The HUD"). Hands are built on fixed walls: East
 * holds four pungs of honours, declares and draws its winning tile on its second turn.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// Comfortably inside and past a time, against the rounding of the frames
        constexpr float kMargin = 0.125f;
        /// Far more seeds than it takes for four computers to win a first hand
        constexpr int kResetSeeds = 20;
        /// Frames of the loop on demand in which whatever a change started has run out
        constexpr int kRestFrames = 64;

    }  // namespace

    class MahjongWinHoldTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            MahjongTableTestBase::SetUp();
            if (HasFatalFailure()) {
                return;
            }
            _pace->SetWinHoldSeconds(kWinHoldSeconds);
        }

        TableSession& Session() const {
            return _game->GetSession();
        }

        /// The frame that sees the win, and the next update. A hold starts waiting for the winning tile to land, and takes no time from a
        /// frame until an update has found the tile down.
        void SeeTheWin() {
            Draw();
            UpdateScene();
        }

        /// The person at seat 0 says it has won, by its button.
        void PersonWins() {
            ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
            EmitAction("MahjongWin");
            ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
            SeeTheWin();
        }

        /// The score table is held back, the table and its menu are as they were.
        void ExpectHeld() const {
            EXPECT_TRUE(_pace->HandOverHeld());
            EXPECT_FALSE(CanvasShown("HandOver"));
            EXPECT_FALSE(CanvasShown("HandOverAction"));
            EXPECT_TRUE(CanvasShown("HudMenu"));
        }

        void ExpectScoreTable() const {
            EXPECT_FALSE(_pace->HandOverHeld());
            EXPECT_TRUE(CanvasShown("HandOver"));
            EXPECT_TRUE(CanvasShown("HandOverAction"));
            EXPECT_FALSE(CanvasShown("HudMenu"));
        }

        /// The hold that runs now ends after `seconds` of table time and not before.
        void ExpectHoldOf(float seconds) {
            AdvanceTime(seconds - kMargin);
            Draw();
            ExpectHeld();
            AdvanceTime(2.0f * kMargin);
            Draw();
            ExpectScoreTable();
        }
    };

    TEST_F(MahjongWinHoldTest, AComputersWinHoldsTheScoreTable) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, AboutToWinTheLimit()));
        AdvanceTime(kComputerStepSeconds);
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        SeeTheWin();
        ExpectHeld();
        ExpectHoldOf(kWinHoldSeconds);
    }

    TEST_F(MahjongWinHoldTest, APersonsWinHoldsTheScoreTable) {
        ASSERT_NO_FATAL_FAILURE(PersonWins());
        ExpectHeld();
        ExpectHoldOf(kWinHoldSeconds);
    }

    TEST_F(MahjongWinHoldTest, AControlClientsWinSeenLiveHoldsTheScoreTable) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
        ASSERT_TRUE(PerformActionText(*_game->AsControllable(), R"({"type": "win"})").has_value());
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        SeeTheWin();
        ExpectHeld();
        ExpectHoldOf(kWinHoldSeconds);
    }

    TEST_F(MahjongWinHoldTest, TheHoldOfAWinOnADiscardCountsFromTheLandingOfTheTile) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, ContestedWindow()));
        // The steps take no table time here, so the whole flight of the winning tile is still ahead
        ASSERT_TRUE(StepUntil([&] { return Session().GetPhase() == SessionPhase::HandOver; }));
        ASSERT_EQ(Hand().Result()->source, WinSource::Discard);
        SeeTheWin();
        ASSERT_GT(_table->FlightCount(), 0u);
        AdvanceTime(kHalfFlight);
        Draw();
        ExpectHeld();
        AdvanceTime(kHalfFlight);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        ExpectHoldOf(kWinHoldSeconds);
    }

    TEST_F(MahjongWinHoldTest, TheHoldOfAWinAPersonClaimedCountsFromTheLandingOfTheTile) {
        // The claim is made between two updates, so the flight of the winning tile is planned by the one that follows it
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ModelToWinOnADiscard()));
        EmitAction("MahjongClaimMahjong");
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_EQ(Hand().Result()->winner, kSeat1);
        SeeTheWin();
        ASSERT_GT(_table->FlightCount(), 0u);
        AdvanceTime(kHalfFlight);
        Draw();
        ExpectHeld();
        AdvanceTime(kHalfFlight);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        ExpectHoldOf(kWinHoldSeconds);
    }

    TEST_F(MahjongWinHoldTest, TheSpeedOfTheTableScalesTheHold) {
        for (const AnimationSpeed speed : {AnimationSpeed::Slow, AnimationSpeed::Fast}) {
            SCOPED_TRACE(String(SpeedText(speed)).c_str());
            _game->SetAnimationSpeed(speed);
            ASSERT_NO_FATAL_FAILURE(PersonWins());
            ExpectHoldOf(ScaledSeconds(kWinHoldSeconds, speed));
        }
    }

    TEST_F(MahjongWinHoldTest, ADrawnHandIsNotHeld) {
        FixedWallSpec spec = QuietSpec();
        spec.live = "9m";
        spec.liveAfterDeal = 1;
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        ASSERT_FALSE(ClickHandTile(IndexOf(kSeat0, T("9m"))));
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_EQ(Hand().Result()->kind, ResultKind::Drawn);
        Draw();
        ExpectScoreTable();
    }

    TEST_F(MahjongWinHoldTest, AHandFirstSeenWonIsNotHeld) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        // Four computers play the hand to its end inside the call; a seed whose first hand is won
        bool won = false;
        for (int seed = 1; seed <= kResetSeeds && !won; ++seed) {
            ASSERT_TRUE(ResetText(*_game->AsControllable(), Format(R"({{"seed": {}, "seats": "CCCC"}})", seed)).has_value());
            ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
            won = Hand().Result()->kind == ResultKind::Win;
        }
        ASSERT_TRUE(won);
        Draw();
        ExpectScoreTable();
    }

    TEST_F(MahjongWinHoldTest, AResumedWonHandIsNotHeld) {
        SessionTable played;
        MatchLog log;
        played.session.SetLogSink(&log);
        FixedStart state;
        state.deal = MakeFixedDeal(LimitHandSpec());
        state.scores = {2000, 2000, 2000, 2000};
        ASSERT_TRUE(played.session.StartMatch(MahjongSettings{}, kSessionSeed, kAllPeople, UniformLevels(kDefaultLevel), state).has_value());
        ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDiscard(T("Gd"), true)).has_value());
        for (const char* tile : {"Wd", "1p", "9s"}) {
            ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDiscard(T(tile))).has_value()) << tile;
        }
        ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDeclareWin()).has_value());

        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        // What `Continue` does with a saved match
        ASSERT_TRUE(Session().ResumeMatch(log.Events(), kDefaultSeatSetup, kDefaultLevel).has_value());
        ASSERT_EQ(Hand().Result()->kind, ResultKind::Win);
        Draw();
        ExpectScoreTable();
    }

    TEST_F(MahjongWinHoldTest, TheTutorialsWinIsNotHeld) {
        ASSERT_TRUE(_game->OpenTutorial(ShippedTutorialScript()));
        Draw();
        while (PlayTutorialAction(_game->GetTutorialTable())) {
            Draw();
        }
        Draw();
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_EQ(Hand().Result()->kind, ResultKind::Win);
        EXPECT_FALSE(_pace->HandOverHeld());
        EXPECT_TRUE(CanvasShown("HandOver"));
    }

    TEST_F(MahjongWinHoldTest, WithABeatenClaimOfThePersonTheLongerHoldCountsNotTheSum) {
        ASSERT_GT(kClaimLostSeconds, kWinHoldSeconds);
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ContestedWindow()));
        EmitAction("MahjongClaimChow", "0");
        AdvanceTime(kComputerStepSeconds);
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_EQ(Hand().Result()->winner, kSeat2);
        SeeTheWin();
        ExpectHeld();
        ExpectHoldOf(kClaimLostSeconds);
    }

    TEST_F(MahjongWinHoldTest, TheHoldStandsStillWhileTheTableIsPaused) {
        for (const bool rules : {false, true}) {
            SCOPED_TRACE(rules ? "rules" : "setup");
            ASSERT_NO_FATAL_FAILURE(PersonWins());
            AdvanceTime(kWinHoldSeconds - kMargin);
            if (rules) {
                _game->OpenRules();
            } else {
                _game->OpenSetup();
            }
            AdvanceTime(5.0f);
            EXPECT_TRUE(_pace->HandOverHeld());
            if (rules) {
                _game->CloseRules();
            } else {
                _game->CloseSetup();
            }
            AdvanceTime(2.0f * kMargin);
            Draw();
            ExpectScoreTable();
        }
    }

    TEST_F(MahjongWinHoldTest, EscapeAndBackAreTakenWhileTheScoreTableWaits) {
        AppLifecycle& lifecycle = CoreManager::GetLifecycle();
        ASSERT_NO_FATAL_FAILURE(PersonWins());
        const size_t settled = _game->GetMatch().History().size();
        const QuitCounter counter;
        EXPECT_TRUE(lifecycle.HandleBack()) << "the plate is not up yet, and a Back nobody takes would quit";
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        EXPECT_EQ(_game->GetMatch().History().size(), settled);

        AdvanceTime(kWinHoldSeconds + kMargin);
        Draw();
        EXPECT_TRUE(lifecycle.HandleBack());
        EXPECT_EQ(_game->GetMatch().History().size(), settled + 1);
        EXPECT_EQ(counter.quits, 0);
    }

    TEST_F(MahjongWinHoldTest, ANewMatchVoidsTheHold) {
        ASSERT_NO_FATAL_FAILURE(PersonWins());
        ASSERT_TRUE(_pace->HandOverHeld());
        _game->Reset();
        EXPECT_FALSE(_pace->HandOverHeld()) << "no frame has passed";
        Draw();
        EXPECT_FALSE(_pace->HandOverHeld());
        EXPECT_FALSE(CanvasShown("HandOver"));
    }

    TEST_F(MahjongWinHoldTest, OnDemandTheHoldAsksForFramesAndEndsWithNoInput) {
        FrameDemand& demand = CoreManager::GetFrameDemand();
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        const FrameDemand::Clock::time_point now{};
        constexpr float kShortFrame = 1.0f / 32.0f;
        // One frame of the loop; whether another one is asked for after it
        const auto frame = [&] {
            static_cast<void>(demand.Plan(now, {}));
            demand.BeginFrame(now);
            AdvanceTime(kShortFrame);
            Draw();
            demand.EndFrame();
            return demand.Plan(now, {}).kind == FramePlanKind::Frame;
        };

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
        for (int i = 0; i < kRestFrames; ++i) {
            static_cast<void>(frame());
        }
        EXPECT_FALSE(frame()) << "the table waits for the person";

        EmitAction("MahjongWin");
        Draw();
        ASSERT_TRUE(_pace->HandOverHeld());
        // The loop runs exactly as long as it is asked: the hold has to end before it stops asking
        int frames = 0;
        while (_pace->HandOverHeld()) {
            ASSERT_TRUE(frame()) << "the loop sleeps on a held score table after " << frames << " frames";
            ASSERT_LT(++frames, kRestFrames * 4);
        }
        EXPECT_GE(static_cast<float>(frames) * kShortFrame, kWinHoldSeconds);
        for (int i = 0; i < kRestFrames; ++i) {
            static_cast<void>(frame());
        }
        EXPECT_TRUE(CanvasShown("HandOver"));
        EXPECT_FALSE(frame()) << "nothing moves any more";
        demand.Reset();
    }

}  // namespace BECore::Mahjong::Tests
