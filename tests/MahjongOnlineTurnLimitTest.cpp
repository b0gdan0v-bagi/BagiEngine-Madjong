#include <Common/Printers.h>
#include <gtest/gtest.h>
#include <tests/MahjongHubTransport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using std::chrono::milliseconds;
        using std::chrono::seconds;

        constexpr int kStepLimit = 2000;
        /// Enough steps of `kHubTick` for a whole hand of computers and prompt people.
        constexpr int kHandLimit = 20000;
        constexpr milliseconds kSecondStep(100);
        constexpr int kTurnSeconds = 30;
        /// Steps of `kSecondStep` past a whole turn.
        constexpr int kTurnSteps = 400;

        OnlineRoomOptions LimitedRoom() {
            OnlineRoomOptions options;
            options.hands = kShortMatchHands;
            options.level = kMinLevel;
            options.turnLimitSeconds = kTurnSeconds;
            return options;
        }

        bool HasMove(HubPlayer& player) {
            return player.Client().Stage() == OnlineStage::Game && !player.Table().actions.empty();
        }

        class MahjongOnlineTurnLimitTest : public ::testing::Test {
        protected:
            /// A room of @p people (the first is the host) with the limit, started.
            ::testing::AssertionResult StartRoom(std::initializer_list<HubPlayer*> people) {
                const Vector<HubPlayer*> all(people.begin(), people.end());
                HubPlayer& host = *all.front();
                if (auto hosted = HostHubRoom(_world, host, kUrl, LimitedRoom(), "Ann", kStepLimit); !hosted) {
                    return hosted;
                }
                for (size_t at = 1; at < all.size(); ++at) {
                    HubPlayer& guest = *all[at];
                    if (!guest.Client().Join(kUrl, host.Client().Room(), "Bob") || !RunHubUntil(_world, all, [&] { return InStage(guest, OnlineStage::Lobby); }, kStepLimit)) {
                        return ::testing::AssertionFailure() << "a guest did not get in";
                    }
                }
                SettleHub(_world, all, 2);
                if (!host.Client().Start() ||
                    !RunHubUntil(_world, all, [&] { return std::all_of(all.begin(), all.end(), [](HubPlayer* player) { return InStage(*player, OnlineStage::Game); }); }, kStepLimit)) {
                    return ::testing::AssertionFailure() << "the room did not start";
                }
                return ::testing::AssertionSuccess();
            }

            /// Waits for a move of @p player while nobody of @p people lets the time run out.
            bool RunToMove(HubPlayer& player, std::initializer_list<HubPlayer*> people) {
                return RunHubUntil(_world, people, [&] { return HasMove(player); }, kStepLimit);
            }

            MahjongHubWorld _world;
        };

    }  // namespace

    TEST_F(MahjongOnlineTurnLimitTest, ASilentPlayerIsCountedDownToldOfTheComputersMoveAndFreeOfTheLineAfterItsNextAction) {
        HubPlayer host(_world);
        ASSERT_TRUE(StartRoom({&host}));
        ASSERT_TRUE(RunToMove(host, {&host}));
        const OnlineTurnClock& clock = host.Client().TurnClock();
        EXPECT_FALSE(clock.SecondsLeft());
        EXPECT_TRUE(clock.NextChange());
        const uint64_t version = host.Client().Version();
        const uint64_t moveAt = host.Table().version;

        Vector<int> counted;
        for (int step = 0; step < kTurnSteps && !(clock.SecondsLeft() == 1); ++step) {
            StepHub(_world, Array<HubPlayer*, 1>{&host}, kSecondStep);
            if (const Optional<int> left = clock.SecondsLeft(); left && (counted.empty() || counted.back() != *left)) {
                counted.push_back(*left);
            }
        }
        EXPECT_EQ(counted, (Vector<int>{10, 9, 8, 7, 6, 5, 4, 3, 2, 1}));
        EXPECT_EQ(host.Client().Version(), version) << "a second that passes changes no table";
        EXPECT_FALSE(clock.ComputerMoved());
        EXPECT_EQ(host.Table().version, moveAt);

        // the client's time alone reaches the end: the server has the last word
        host.Client().Update(_world.Now() + seconds(1));
        EXPECT_EQ(clock.SecondsLeft(), 0);
        EXPECT_FALSE(clock.NextChange());
        EXPECT_FALSE(clock.ComputerMoved());

        ASSERT_TRUE(RunHubUntil(_world, Array<HubPlayer*, 1>{&host}, [&] { return clock.ComputerMoved(); }, kTurnSteps, kSecondStep));
        EXPECT_GT(host.Table().version, moveAt);
        ASSERT_TRUE(RunToMove(host, {&host}));
        EXPECT_TRUE(clock.ComputerMoved()) << "the line stays until the player acts";
        EXPECT_FALSE(clock.SecondsLeft());
        ASSERT_TRUE(host.ActFirst());
        EXPECT_FALSE(clock.ComputerMoved());
    }

    TEST_F(MahjongOnlineTurnLimitTest, APromptPlayerHearsNothingAndASilentReadyCheckIsAnsweredForIt) {
        HubPlayer host(_world);
        HubPlayer guest(_world);
        ASSERT_TRUE(StartRoom({&host, &guest}));
        const Array<HubPlayer*, 2> people{&host, &guest};
        bool told = false;
        ASSERT_TRUE(RunHubUntil(
            _world, people, [&] { return host.Table().phase != SessionPhase::Playing && guest.Table().phase != SessionPhase::Playing; }, kHandLimit, kHubTick,
            [&] {
                for (HubPlayer* player : people) {
                    told = told || player->Client().TurnClock().ComputerMoved();
                    player->ActFirst(false);
                }
            }));
        EXPECT_FALSE(told);
        ASSERT_EQ(host.Table().phase, SessionPhase::HandOver);

        const OnlineTurnClock& clock = host.Client().TurnClock();
        const size_t own = static_cast<size_t>(host.Table().seat);
        EXPECT_FALSE(host.Table().ready[own]);
        ASSERT_TRUE(RunHubUntil(_world, people, [&] { return clock.ComputerMoved(); }, kTurnSteps, kSecondStep));
        EXPECT_TRUE(host.Table().ready[own]);
        EXPECT_EQ(host.Table().phase, SessionPhase::HandOver) << "the other person's seat is moved after this one";
        EXPECT_FALSE(clock.SecondsLeft());
    }

    TEST_F(MahjongOnlineTurnLimitTest, WhileAnotherSeatHasToActNothingIsCountedAndNothingSaid) {
        HubPlayer host(_world);
        HubPlayer guest(_world);
        ASSERT_TRUE(StartRoom({&host, &guest}));
        const Array<HubPlayer*, 2> people{&host, &guest};
        ASSERT_TRUE(RunHubUntil(_world, people, [&] { return HasMove(host) != HasMove(guest); }, kStepLimit));
        HubPlayer& silent = HasMove(host) ? host : guest;
        HubPlayer& waiting = HasMove(host) ? guest : host;
        const OnlineTurnClock& clock = waiting.Client().TurnClock();
        bool counted = false;
        ASSERT_TRUE(RunHubUntil(
            _world, people, [&] { return silent.Client().TurnClock().ComputerMoved(); }, kTurnSteps, kSecondStep,
            [&] {
                counted = counted || silent.Client().TurnClock().SecondsLeft().has_value();
                if (waiting.Table().actions.empty()) {
                    EXPECT_FALSE(clock.SecondsLeft());
                    EXPECT_FALSE(clock.NextChange());
                }
                EXPECT_FALSE(clock.ComputerMoved());
            }));
        EXPECT_TRUE(counted);
    }

    TEST_F(MahjongOnlineTurnLimitTest, AMoveMadeWhileTheConnectionWasDownIsToldAfterTheReturn) {
        HubPlayer host(_world);
        ASSERT_TRUE(StartRoom({&host}));
        ASSERT_TRUE(RunToMove(host, {&host}));
        const Array<HubPlayer*, 1> alone{&host};
        const OnlineTurnClock& clock = host.Client().TurnClock();
        ASSERT_TRUE(RunHubUntil(_world, alone, [&] { return clock.SecondsLeft() == 5; }, kTurnSteps, kSecondStep));

        _world.SetRefusing(true);
        host.Sever();
        ASSERT_TRUE(RunHubUntil(_world, alone, [&] { return InStage(host, OnlineStage::Reconnecting); }, kStepLimit));
        EXPECT_FALSE(clock.SecondsLeft());
        EXPECT_FALSE(clock.NextChange());
        SettleHub(_world, alone, 1000);
        EXPECT_FALSE(clock.ComputerMoved()) << "nothing has been heard of it yet";

        _world.SetRefusing(false);
        ASSERT_TRUE(RunHubUntil(_world, alone, [&] { return InStage(host, OnlineStage::Game) && clock.ComputerMoved(); }, kStepLimit));
        EXPECT_TRUE(host.Client().Leave());
        host.Update();
        EXPECT_FALSE(clock.ComputerMoved()) << "the table is gone, and what was said of it";
    }

}  // namespace BECore::Mahjong::Tests
