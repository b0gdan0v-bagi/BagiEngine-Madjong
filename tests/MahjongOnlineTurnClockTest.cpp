#include <Mahjong/Online/OnlineTurnClock.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using std::chrono::milliseconds;
        using std::chrono::seconds;

        constexpr seconds kLimit(30);

        class MahjongOnlineTurnClockTest : public ::testing::Test {
        protected:
            /// A moment @p after the start of the test.
            [[nodiscard]] static RoomTime At(milliseconds after) {
                return RoomTime(std::chrono::hours(1)) + after;
            }

            /// A view at @p now whose clock ends at @p end.
            void View(milliseconds now, milliseconds end) {
                _clock.OnView(At(now), At(end));
            }

            /// A view at @p now that names no deadline: this seat has nothing to do.
            void Idle(milliseconds now) {
                _clock.OnView(At(now), std::nullopt);
            }

            Optional<int> ShownAt(milliseconds now) {
                _clock.Advance(At(now), true);
                return _clock.SecondsLeft();
            }

            OnlineTurnClock _clock;
        };

    }  // namespace

    TEST_F(MahjongOnlineTurnClockTest, TheLastSecondsAreCountedRoundedUpDownToZero) {
        View(seconds(0), kLimit);
        EXPECT_FALSE(ShownAt(milliseconds(19999)));
        EXPECT_EQ(_clock.NextChange(), At(seconds(20)));
        EXPECT_EQ(ShownAt(seconds(20)), 10);
        EXPECT_EQ(_clock.NextChange(), At(seconds(21)));
        EXPECT_EQ(ShownAt(milliseconds(20999)), 10);
        EXPECT_EQ(ShownAt(seconds(21)), 9);
        EXPECT_EQ(ShownAt(milliseconds(29001)), 1);
        EXPECT_EQ(_clock.NextChange(), At(kLimit));
        EXPECT_EQ(ShownAt(kLimit), 0);
        EXPECT_FALSE(_clock.NextChange());
        EXPECT_EQ(ShownAt(kLimit + seconds(5)), 0) << "it waits for the server";
    }

    TEST_F(MahjongOnlineTurnClockTest, TheVersionMovesWithWhatIsShownOnly) {
        View(seconds(0), kLimit);
        ShownAt(seconds(1));
        const uint64_t quiet = _clock.Version();
        ShownAt(seconds(5));
        View(seconds(6), kLimit);
        EXPECT_EQ(_clock.Version(), quiet);
        ShownAt(seconds(25));
        EXPECT_NE(_clock.Version(), quiet);
        const uint64_t five = _clock.Version();
        ShownAt(milliseconds(25500));
        EXPECT_EQ(_clock.Version(), five);
    }

    TEST_F(MahjongOnlineTurnClockTest, ATableThatIsNotLiveHidesTheCountdownAndKeepsTheRun) {
        View(seconds(0), kLimit);
        ASSERT_EQ(ShownAt(seconds(25)), 5);
        _clock.Advance(At(seconds(26)), false);
        EXPECT_FALSE(_clock.SecondsLeft());
        EXPECT_FALSE(_clock.NextChange());
        EXPECT_EQ(ShownAt(seconds(27)), 3);
        _clock.Advance(At(seconds(28)), false);
        Idle(seconds(40));
        EXPECT_TRUE(_clock.ComputerMoved()) << "what happened meanwhile is told";
    }

    TEST_F(MahjongOnlineTurnClockTest, AViewOfTheSameRunKeepsTheEarlierEnd) {
        View(seconds(0), kLimit);
        View(seconds(5), milliseconds(30200));
        EXPECT_EQ(ShownAt(seconds(20)), 10);
        EXPECT_EQ(_clock.NextChange(), At(seconds(21)));
        View(seconds(21), milliseconds(29800));
        EXPECT_EQ(_clock.NextChange(), At(seconds(21)));
        EXPECT_EQ(ShownAt(seconds(21)), 9);
        EXPECT_EQ(_clock.NextChange(), At(milliseconds(21800)));
        EXPECT_FALSE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, ARunThatIsOverAtItsTimeSaysTheComputerMoved) {
        View(seconds(0), kLimit);
        const uint64_t before = _clock.Version();
        Idle(milliseconds(29600));
        EXPECT_TRUE(_clock.ComputerMoved());
        EXPECT_NE(_clock.Version(), before);
        EXPECT_FALSE(ShownAt(milliseconds(29700)));
    }

    TEST_F(MahjongOnlineTurnClockTest, ARunThatEndsBeforeItsTimeSaysNothing) {
        View(seconds(0), kLimit);
        Idle(milliseconds(29400));
        EXPECT_FALSE(_clock.ComputerMoved()) << "others settled what this seat was asked about";
        Idle(seconds(60));
        EXPECT_FALSE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, AnExpiredClockSentAgainWithNothingLeftIsTheSameRun) {
        View(seconds(0), kLimit);
        // lower seats are moved first, and each of their moves sends this seat's clock again
        View(milliseconds(31600), milliseconds(31600));
        EXPECT_FALSE(_clock.ComputerMoved());
        EXPECT_EQ(ShownAt(milliseconds(31600)), 0);
        Idle(milliseconds(32400));
        EXPECT_TRUE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, ANewClockAfterTheTimeSaysTheComputerMovedAndCountsFromItsOwnEnd) {
        View(seconds(0), kLimit);
        View(kLimit, kLimit + kLimit);
        EXPECT_TRUE(_clock.ComputerMoved());
        EXPECT_FALSE(ShownAt(seconds(31)));
        EXPECT_EQ(_clock.NextChange(), At(seconds(50)));
    }

    TEST_F(MahjongOnlineTurnClockTest, ANewClockBeforeTheTimeIsTheOwnMoveAndSaysNothing) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        View(seconds(12), seconds(42));
        EXPECT_FALSE(_clock.ComputerMoved());
        EXPECT_EQ(ShownAt(seconds(32)), 10);
    }

    TEST_F(MahjongOnlineTurnClockTest, TheLineStaysUntilThePlayersNextAction) {
        View(seconds(0), kLimit);
        View(kLimit, kLimit + kLimit);
        View(seconds(35), seconds(60));
        EXPECT_TRUE(_clock.ComputerMoved());
        const uint64_t shown = _clock.Version();
        _clock.OnSent();
        EXPECT_FALSE(_clock.ComputerMoved());
        EXPECT_NE(_clock.Version(), shown);
    }

    TEST_F(MahjongOnlineTurnClockTest, ALateActionThatIsRefusedSaysTheComputerMoved) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        // the view of the computer's move comes before the refusal
        Idle(milliseconds(30100));
        EXPECT_FALSE(_clock.ComputerMoved());
        _clock.OnStale();
        EXPECT_TRUE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, ALateActionThatIsAcceptedSaysNothing) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        Idle(milliseconds(30100));
        View(seconds(31), seconds(61));
        View(seconds(32), seconds(61));
        EXPECT_FALSE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, AnActionThatAnotherClaimerOvertookIsForgotten) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        View(seconds(3), kLimit);
        _clock.OnStale();
        View(seconds(3), kLimit);
        EXPECT_FALSE(_clock.ComputerMoved());
        Idle(milliseconds(30100));
        EXPECT_TRUE(_clock.ComputerMoved()) << "the action was never applied and the player sent no other";
    }

    TEST_F(MahjongOnlineTurnClockTest, ARefusalAtTheVeryEndOfAnActionThatWasOvertakenIsForgotten) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        View(milliseconds(29800), kLimit);
        _clock.OnStale();
        EXPECT_FALSE(_clock.ComputerMoved());
        Idle(milliseconds(30800));
        EXPECT_TRUE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, AnActionThatRestartedTheClockTooSoonToTellDoesNotSilenceTheNextTime) {
        View(seconds(0), kLimit);
        _clock.OnSent();
        // applied at once: the new clock ends within the slack of the old one
        View(milliseconds(200), milliseconds(30200));
        Idle(milliseconds(30200));
        EXPECT_TRUE(_clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnClockTest, ResetForgetsTheRunAndTheLine) {
        View(seconds(0), kLimit);
        View(kLimit, kLimit + kLimit);
        ASSERT_EQ(ShownAt(seconds(55)), 5);
        const uint64_t before = _clock.Version();
        _clock.Reset();
        EXPECT_NE(_clock.Version(), before);
        EXPECT_FALSE(_clock.SecondsLeft());
        EXPECT_FALSE(_clock.NextChange());
        EXPECT_FALSE(_clock.ComputerMoved());
        EXPECT_FALSE(ShownAt(seconds(56)));
        Idle(seconds(90));
        EXPECT_FALSE(_clock.ComputerMoved());
    }

}  // namespace BECore::Mahjong::Tests
