#pragma once

#include <Common/TempPath.h>
#include <Mahjong/Save/MatchSave.h>
#include <chrono>
#include <memory>
#include <tests/MahjongHubTransport.h>
#include <tests/MahjongTableTestSupport.h>

// The scene beside a hub world, for the suites that play in a room through the screens or at its table.
namespace BECore::Mahjong::Tests {

    inline constexpr int kPumpLimit = 2000;
    inline constexpr float kFrameSeconds = 1.0f / 60.0f;
    inline constexpr const char* kHostName = "Ann";

    /// A fixture of the scene (@p TFixture: a `MahjongTableTestBase`) beside a hub world: the game's client on the transports of the world,
    /// its save in a temp folder, and frames that move the world, the other people of the room and the scene.
    template <typename TFixture>
    class MahjongHubSceneLayer : public TFixture {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory(::testing::UnitTest::GetInstance()->current_test_suite()->name());
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            TFixture::SetUp();
        }

        void BeforeFirstUpdate() override {
            ASSERT_NO_FATAL_FAILURE(TFixture::BeforeFirstUpdate());
            ASSERT_TRUE(this->_game->SetOnlineSettings(ClientSettings()));
        }

        void TearDown() override {
            TFixture::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        /// The settings of the game's client.
        virtual RoomClientSettings ClientSettings() {
            return _world.MakeClientSettings(_links);
        }

        /// One frame as the application runs it: the clock of the world moves, @p others read what came, the scene updates and draws.
        template <typename TPeople>
        void HubFrame(const TPeople& others) {
            StepHub(_world, others);
            this->AdvanceTime(kFrameSeconds);
            this->Draw();
            // a seat that the client chose is not in its `joined`: the judge is told
            _world.SetChosenSeat(_links, this->_game->GetOnline().Seat());
        }

        /// `HubFrame`s until @p done is true; false when the limit came first.
        template <typename Done, typename TPeople>
        bool PumpFrames(Done done, const TPeople& others) {
            for (int count = 0; count < kPumpLimit; ++count) {
                if (done()) {
                    return true;
                }
                HubFrame(others);
            }
            return done();
        }

        MahjongHubWorld _world;
        HubClientLinks _links;
        Path _folder;
    };

    class MahjongOnlineTableTestBase : public MahjongHubSceneLayer<MahjongTableTestBase> {
    protected:
        void BeforeFirstUpdate() override {
            ASSERT_NO_FATAL_FAILURE(MahjongHubSceneLayer::BeforeFirstUpdate());
            // The game's client runs on the clock of the world, so what it waits for (a backoff, the give-up) passes with the frames
            _game->SetOnlineClock([this] { return _world.Now(); });
        }

        void TearDown() override {
            _others.clear();
            MahjongHubSceneLayer::TearDown();
        }

        void Frame() {
            HubFrame(_others);
        }

        template <typename Done>
        bool PumpUntil(Done done) {
            return PumpFrames(done, _others);
        }

        /// The game's client hosts a room of @p hands hands with @p others more people (the seats left over are computers; @p hintsAllowed is the host's choice for the room, @p rules its preset,
        /// @p turnLimitSeconds its turn limit, 0 none), starts it, and waits for the table.
        void StartRoom(int hands = kShortMatchHands, int others = 3, bool hintsAllowed = false, PoolString rules = {}, int turnLimitSeconds = 0) {
            OnlineClient& client = _game->GetOnline();
            ASSERT_TRUE(client.Host(kUrl, kHostName, OnlineRoomOptions{hands, kMinLevel, hintsAllowed, false, rules, turnLimitSeconds}));
            ASSERT_TRUE(PumpUntil([&] { return client.Stage() == OnlineStage::Lobby; }));
            for (const char* name : {"Bo", "Cy", "Di"}) {
                if (static_cast<int>(_others.size()) == others) {
                    break;
                }
                _others.push_back(MakeUnique<HubPlayer>(_world));
                HubPlayer& player = *_others.back();
                ASSERT_TRUE(player.Client().Join(kUrl, client.Room(), name));
                ASSERT_TRUE(PumpUntil([&] { return player.Client().Stage() == OnlineStage::Lobby; }));
            }
            ASSERT_TRUE(PumpUntil([&] { return client.Lobby().canStart; }));
            ASSERT_TRUE(client.Start());
            ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }));
        }

        const OnlineTable& Table() const {
            return _game->GetOnline().Table();
        }

        Seat Viewer() const {
            return _game->GetSession().Viewer();
        }

        /// Whether the server lists an action of @p kind for the game's client now.
        bool Lists(ActionKind kind) const {
            const auto& actions = Table().actions;
            return _game->GetOnline().Stage() == OnlineStage::Game &&
                   eastl::any_of(actions.begin(), actions.end(), [&](const ControlAction& listed) { return !listed.nextHand && listed.hand.kind == kind; });
        }

        /// Frames until @p done is true after one, the other people acting for themselves (the first action of their list, once per view); the game's client acts the same way
        /// unless @p viewerActs is false (then it waits for the test). False when the limit came first.
        template <typename Done>
        bool PlayUntil(Done done, bool viewerActs = true, int limit = kPumpLimit) {
            constexpr uint64_t kNever = std::numeric_limits<uint64_t>::max();
            uint64_t acted = kNever;
            for (int count = 0; count < limit; ++count) {
                Frame();
                if (done()) {
                    return true;
                }
                for (const UniquePtr<HubPlayer>& other : _others) {
                    other->ActFirst();
                }
                OnlineClient& client = _game->GetOnline();
                if (viewerActs && client.Stage() == OnlineStage::Game && !Table().actions.empty() && Table().version != acted) {
                    acted = Table().version;
                    client.Act(0);
                }
            }
            return false;
        }

        Vector<UniquePtr<HubPlayer>> _others;
    };

}  // namespace BECore::Mahjong::Tests
