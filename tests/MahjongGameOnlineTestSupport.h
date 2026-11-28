#pragma once

#include <Common/EngineEnvironment.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/MahjongHubTransport.h>

namespace BECore::Mahjong::Tests {

    /// The base of the suites that drive the client of a `MahjongGame` over a hub world, with no scene.
    class MahjongGameOnlineFixture : public ::testing::Test {
    protected:
        static void SetUpTestSuite() {
            BECore::Tests::EngineEnvironment::EnsureCoreServices();
        }

        /// A game that starts as the executable does, its client on the transports of the world.
        IntrusivePtr<MahjongGame> StartedGame() {
            RoomClientSettings settings;
            settings.transportFactory = world.Factory(links);
            settings.pingInterval = std::chrono::milliseconds(0);  // the manual clock jumps: no heartbeat to answer
            settings.silenceLimit = std::chrono::milliseconds(0);
            IntrusivePtr<MahjongGame> game = New<MahjongGame>();
            EXPECT_TRUE(game->SetOnlineSettings(std::move(settings)));
            game->Start();
            return game;
        }

        /// Moves the clock and updates the client until @p done, or the step limit.
        template <typename Done>
        bool Pump(MahjongGame& game, Done done) {
            for (int count = 0; count < kStepLimit && !done(); ++count) {
                world.Advance(kTick);
                game.GetOnline().Update(world.Now());
            }
            return done();
        }

        bool InStage(MahjongGame& game, OnlineStage stage) {
            return game.GetOnline().Stage() == stage;
        }

        // The links come before the games that use them, and the world outlives them
        MahjongHubWorld world;
        HubClientLinks links;

    private:
        static constexpr std::chrono::milliseconds kTick{10};
        static constexpr int kStepLimit = 2000;
    };

}  // namespace BECore::Mahjong::Tests
