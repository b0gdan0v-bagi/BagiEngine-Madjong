#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongHubTransport.h>
#include <tests/ShippedThemes.h>

/**
 * The control API of `MahjongGame` while the game plays in a room: it refuses, leaves the local match alone and answers again after
 * the room. Apart from `MahjongGameControlTest` because it needs the hub of `MahjongHubTransport.h`.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kLocalMatch = "{\"seed\": 7, \"seats\": \"PCCC\"}";

        /// The game with its client on the in-memory hub; the game goes before the world and the links it uses.
        class MahjongGameControlRoomTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                game = New<MahjongGame>();
                control = game->AsControllable();
            }

            void TearDown() override {
                game.Reset();
                CoreManager::GetUIThemes().Clear();
            }

            IntrusivePtr<MahjongGame> game;
            IControllableGame* control = nullptr;
            MahjongHubWorld world;
            HubClientLinks links;
            Vector<UniquePtr<HubPlayer>> others;
        };

    }  // namespace

    TEST_F(MahjongGameControlRoomTest, TheApiRefusesWhileTheGamePlaysInARoomAndPlaysTheLocalGameAgainAfterIt) {
        ASSERT_TRUE(ResetText(*control, kLocalMatch).has_value());
        const String before = String(StateOf(*control).Text());
        const uint64_t version = control->GetStateVersion();

        ASSERT_TRUE(game->SetOnlineSettings(world.MakeClientSettings(links)));
        OnlineClient& client = game->GetOnline();
        ASSERT_TRUE(client.Host("ws://hub.test", "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        const auto step = [&] {
            world.Advance(std::chrono::milliseconds(10));
            for (const UniquePtr<HubPlayer>& other : others) {
                other->Update();
            }
            client.Update(world.Now());
            game->SyncOnlineTable();
        };
        const auto pump = [&](const std::function<bool()>& done) {
            for (int count = 0; count < 2000 && !done(); ++count) {
                step();
            }
            return done();
        };
        ASSERT_TRUE(pump([&] { return client.Stage() == OnlineStage::Lobby; }));
        for (const char* name : {"Bo", "Cy", "Di"}) {
            others.push_back(MakeUnique<HubPlayer>(world));
            ASSERT_TRUE(others.back()->Client().Join("ws://hub.test", client.Room(), name));
            ASSERT_TRUE(pump([&] { return others.back()->Client().Stage() == OnlineStage::Lobby; }));
        }
        ASSERT_TRUE(pump([&] { return client.Lobby().canStart; }));
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(pump([&] { return game->IsOnlineTable(); }));

        EXPECT_EQ(CodeOf(StateText(*control)), "no_active_model");
        EXPECT_EQ(CodeOf(ActionsText(*control)), "no_active_model");
        EXPECT_EQ(CodeOf(PerformActionText(*control, ActionText(HandAction::MakePass()))), "no_active_model");
        EXPECT_EQ(CodeOf(ResetText(*control, "{\"seed\": 3}")), "no_active_model");
        EXPECT_EQ(CodeOf(SetStateText(*control, "{\"deal\": {}}")), "no_active_model");
        EXPECT_EQ(control->GetStateVersion(), version) << "nothing of the local game moved";

        ASSERT_TRUE(client.Leave());
        ASSERT_TRUE(pump([&] { return !game->IsOnlineTable(); }));
        EXPECT_EQ(String(StateOf(*control).Text()), before) << "the local match is as it was";
    }

}  // namespace BECore::Mahjong::Tests
