#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>

/** The pace of the table on the table itself (`Components/MahjongTableComponent.h`, "Pace"; the factors are `Table/AnimationSpeed.h`): the control API does not wait at any speed. */
namespace BECore::Mahjong::Tests {

    namespace {

        /// Not quite the whole of a pause, then the rest of it with some to spare.
        constexpr float kMostOf = 0.9f;
        constexpr float kTheRest = 0.2f;
        constexpr float kSettleFrame = 0.125f;
        /// A frame short beside any flight, and more of them than the longest pause takes.
        constexpr float kShortFrame = 0.005f;
        constexpr int kShortFrames = 1000;

    }  // namespace

    class MahjongTableSpeedTest : public MahjongTableTestBase {
    protected:
        /// A match with seat 1 (a computer) to act on a plain hand, drawn.
        void StartWithComputerToAct(AnimationSpeed speed) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->SetAnimationSpeed(speed);
            // The table's clock counts the pause of the computers across matches, and the loops of these cases start a match each time with
            // a computer waiting at the end of the last: a clock already past the fast pause plays at once, a second time inside the window
            // of a flight. A frame with a person to act is what clears it.
            Lay(MakeModel(SpecOf(kPlainHand, "9p"), kSeat0));
            Elapse(kSettleFrame);
            Lay(MakeModel(SpecOf(kPlainHand, "9p"), kSeat1));
            Draw();
        }
    };

    TEST_F(MahjongTableSpeedTest, AComputerWaitsItsPauseAtTheSpeedOfTheGame) {
        for (const AnimationSpeed speed : EnumUtils<AnimationSpeed>::Values()) {
            SCOPED_TRACE(SpeedText(speed).data());
            ASSERT_NO_FATAL_FAILURE(StartWithComputerToAct(speed));
            const float pause = ScaledSeconds(kComputerStepSeconds, speed);
            const uint64_t version = _game->GetSession().Version();

            Elapse(pause * kMostOf);
            EXPECT_EQ(_game->GetSession().Version(), version) << "the pause is not over";
            Elapse(pause * kTheRest);
            EXPECT_EQ(_game->GetSession().Version(), version + 1) << "exactly one action once it is";
        }
    }

    TEST_F(MahjongTableSpeedTest, ATileFliesForTheFlightTimeAtTheSpeedOfTheGame) {
        for (const AnimationSpeed speed : EnumUtils<AnimationSpeed>::Values()) {
            SCOPED_TRACE(SpeedText(speed).data());
            ASSERT_NO_FATAL_FAILURE(StartWithComputerToAct(speed));
            UseFlights();
            // The move gets the time of the frame it is made in, so the pause has to end in a short one
            const uint64_t version = _game->GetSession().Version();
            for (int frame = 0; frame < kShortFrames && _game->GetSession().Version() == version; ++frame) {
                Elapse(kShortFrame);
            }
            Draw();
            ASSERT_GT(_table->FlightCount(), 0u) << "the discard flies";

            const float flight = ScaledSeconds(kTileFlightSeconds, speed);
            Elapse(flight * kMostOf);
            Draw();
            EXPECT_GT(_table->FlightCount(), 0u) << "still in the air before the scaled time";
            Elapse(flight * kTheRest);
            Draw();
            EXPECT_EQ(_table->FlightCount(), 0u) << "landed once the scaled time is over";
        }
    }

    TEST_F(MahjongTableSpeedTest, TheSetJustLaidBlinksAndEndsAtTheSpeedOfTheGame) {
        for (const AnimationSpeed speed : EnumUtils<AnimationSpeed>::Values()) {
            SCOPED_TRACE(SpeedText(speed).data());
            ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
            _game->SetAnimationSpeed(speed);
            Draw();
            Lay(OpenPungModel(kSeat1Hand));
            Draw();
            ASSERT_EQ(RectsOf(kClaimHighlight).size(), 1u) << "on at the moment of the move";

            // The mark lasts four blink periods; a little into the last one it is still running and on
            const float period = ScaledSeconds(kClaimBlinkSeconds, speed);
            const float total = ScaledSeconds(kClaimHighlightSeconds, speed);
            ASSERT_FLOAT_EQ(total, 4.0f * period) << "the blink and the mark scale together";
            Elapse(total - period + period * 0.1f);
            Draw();
            EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u) << "still blinking in the last period";
            Elapse(period * 0.2f);
            Draw();
            EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u) << "and still on (half a period on)";
            Elapse(period * 0.5f);
            Draw();
            EXPECT_EQ(RectsOf(kClaimHighlight).size(), 0u) << "gone with the scaled time (or in its off half)";
            Elapse(period);
            Draw();
            EXPECT_EQ(RectsOf(kClaimHighlight).size(), 0u) << "over for good";
        }
    }

    TEST_F(MahjongTableSpeedTest, TheControlApiPlaysTheComputersAtOnceAtEverySpeed) {
        for (const AnimationSpeed speed : EnumUtils<AnimationSpeed>::Values()) {
            SCOPED_TRACE(SpeedText(speed).data());
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->SetAnimationSpeed(speed);
            EXPECT_GT(_game->GetSession().RunComputers(), 0);
            EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver) << "no clock is needed";
        }
    }

}  // namespace BECore::Mahjong::Tests
