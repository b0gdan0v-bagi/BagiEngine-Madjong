#include <tests/MahjongGameOnlineTestSupport.h>

namespace BECore::Mahjong::Tests {

    using std::chrono::milliseconds;

    namespace {

        constexpr StringView kUrl = "ws://hub.test";

        class MahjongGameOnlineTest : public MahjongGameOnlineFixture {
        protected:
            /// The game's client gives up on a lost room only when the clock of the game says so: @p setClockFirst sets it before the first
            /// `GetOnline()`, else after.
            void ExpectGivesUpOnTheClockOfTheGame(bool setClockFirst) {
                constexpr milliseconds kGiveUp{300};
                RoomClientSettings settings = world.MakeClientSettings(links);
                settings.reconnectGiveUp = kGiveUp;
                IntrusivePtr<MahjongGame> game = New<MahjongGame>();
                ASSERT_TRUE(game->SetOnlineSettings(std::move(settings)));
                const auto clock = [this] { return world.Now(); };
                if (setClockFirst) {
                    game->SetOnlineClock(clock);
                }
                OnlineClient& client = game->GetOnline();
                if (!setClockFirst) {
                    game->SetOnlineClock(clock);
                }
                ASSERT_TRUE(client.Host(kUrl, "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
                ASSERT_TRUE(Pump(*game, [&] { return InStage(*game, OnlineStage::Lobby); }));

                world.SetRefusing(true);
                world.Sever(links.Last());
                client.Update();
                ASSERT_EQ(client.Stage(), OnlineStage::Reconnecting);
                world.Advance(kGiveUp - milliseconds(1));
                client.Update();
                EXPECT_EQ(client.Stage(), OnlineStage::Reconnecting);
                world.Advance(milliseconds(1));
                client.Update();
                EXPECT_EQ(client.Stage(), OnlineStage::Idle);
                world.SetRefusing(false);
            }
        };

    }  // namespace

    TEST_F(MahjongGameOnlineTest, TheOnlinePanelIsAFlagThatPausesTheTableAndSetupDoesNotClose) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        ASSERT_TRUE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsOnlineOpen());
        game->CloseSetup();
        EXPECT_FALSE(game->IsTablePaused());
        game->OpenOnline();
        EXPECT_TRUE(game->IsOnlineOpen());
        EXPECT_TRUE(game->IsTablePaused());
        game->CloseSetup();
        EXPECT_TRUE(game->IsOnlineOpen()) << "a start or a control action does not close the panel";
        game->CloseOnline();
        EXPECT_FALSE(game->IsTablePaused());

        game->OpenSetup();
        game->OpenOnline();
        game->CloseOnline();
        EXPECT_TRUE(game->IsSetupOpen()) << "closing the panel gives Setup back";

        game->OpenOnline();
        game->Stop();
        EXPECT_FALSE(game->IsOnlineOpen());
        game->OpenOnline();
        game->Start();
        EXPECT_FALSE(game->IsOnlineOpen());
    }

    TEST_F(MahjongGameOnlineTest, TheSettingsAreRefusedOnceTheClientExists) {
        IntrusivePtr<MahjongGame> game = New<MahjongGame>();
        EXPECT_TRUE(game->SetOnlineSettings(RoomClientSettings{}));
        EXPECT_EQ(game->FindOnline(), nullptr);
        OnlineClient& client = game->GetOnline();
        EXPECT_EQ(&game->GetOnline(), &client) << "one client for the life of the game";
        EXPECT_FALSE(game->SetOnlineSettings(RoomClientSettings{}));
    }

    TEST_F(MahjongGameOnlineTest, TheClockOfTheGameReachesTheClientSetBeforeItIsMadeAndAfter) {
        ExpectGivesUpOnTheClockOfTheGame(true);
        ExpectGivesUpOnTheClockOfTheGame(false);
    }

}  // namespace BECore::Mahjong::Tests
