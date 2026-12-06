#pragma once

#include <BECore/Rooms/HubTransport.h>
#include <BECore/Rooms/RoomTestTickets.h>
#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineClient.h>
#include <Mahjong/Online/RatingRule.h>
#include <RoomStore/MemoryRoomStore.h>
#include <Rooms/RoomProtocol.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MahjongRoomsJudge.h>

/**
 * The engine's `HubWorld` (a `RoomHub` on a clock the test moves, with in-memory transports for `RoomClient`s) as the game's tests need it.
 * The game's own here: `MahjongSeatedGame` registered as `mahjong` with its rating rule, the judge of `MahjongRoomsJudge.h` over every text
 * the hub sends (a seat sees its own hand and nothing of the others'), accounts and records on request, a stand-in for the page that gives
 * account tickets (`HubPage`), the room settings of the tests, a client's settings on the world, `HubPlayer` and the loops that step a
 * world and the people on it.
 */
namespace BECore::Mahjong::Tests {

    /// The address the transports of a hub world accept: any text with a scheme.
    inline constexpr StringView kUrl = "ws://hub.test";

    /// The wall clock a world with accounts judges its tickets against, in unix seconds
    inline constexpr int64_t kHubUnixNow = 1'800'000'000;

    /// A ticket of @p account such a world takes, a new one at every call
    [[nodiscard]] inline String MakeHubTicket(StringView account) {
        constexpr int64_t kTicketSeconds = 60;
        return BECore::Tests::MakeTestTicket(account, kHubUnixNow + kTicketSeconds);
    }

    /// The page of a browser build as a test plays it: it signs tickets of `account` for a world that takes them.
    struct HubPage {
        /// Empty: the visitor is not signed in and the page gives no ticket
        String account;
        /// On: no request is answered
        bool holds = false;
        /// Handed out instead of a ticket of `account` when not empty
        String forged;
        /// How many requests the page got
        int requests = 0;
    };

    /// A client's tickets from a `HubPage`, which outlives them. As in a browser, a request is not answered before it was polled once.
    class HubPageTickets final : public IOnlineTickets {
    public:
        explicit HubPageTickets(HubPage& page) : _page(page) {}

        bool HasPage() const override {
            return true;
        }

        void Request() override {
            ++_page.requests;
            _ticket.clear();
            _status = RoomPageTicketStatus::Pending;
            _polled = false;
        }

        RoomPageTicketStatus Poll() override {
            if (_status == RoomPageTicketStatus::Pending && _polled && !_page.holds) {
                if (!_page.forged.empty()) {
                    _ticket = _page.forged;
                } else if (!_page.account.empty()) {
                    _ticket = MakeHubTicket(_page.account);
                }
                _status = _ticket.empty() ? RoomPageTicketStatus::None : RoomPageTicketStatus::Ready;
            }
            _polled = true;
            return _status;
        }

        String Take() override {
            String ticket = std::move(_ticket);
            _ticket.clear();
            _status = RoomPageTicketStatus::None;
            return ticket;
        }

    private:
        HubPage& _page;
        String _ticket;
        RoomPageTicketStatus _status = RoomPageTicketStatus::None;
        bool _polled = false;
    };

    /// The room settings of the game's tests: the engine's limits, computers that move at once, and the rate limit out of the way (a game of
    /// many small messages is not what it is for).
    [[nodiscard]] inline RoomHubSettings MakeMahjongRoomSettings() {
        constexpr double kUnlimitedRate = 1.0e9;
        constexpr int kUnlimitedBurst = 1000000000;
        RoomHubSettings settings = BECore::Tests::HubWorld::MakeSettings();
        settings.rateBurst = kUnlimitedBurst;
        settings.ratePerSecond = kUnlimitedRate;
        return settings;
    }

    /// The judge over a hub: each text is judged with the seat its receiver holds, which is what its `joined` said or what the client chose,
    /// never what a later message claims.
    class HubJudge {
    public:
        static constexpr int kNoSeat = -1;

        /// What the judge said of one text: the seat it compared with (below zero: none) and what is wrong.
        struct Verdict {
            int seat = kNoSeat;
            Vector<String> offences;
        };

        /// Judges a text the hub sends the connection @p id.
        Verdict Sent(ConnectionId id, StringView text) {
            const BECore::Tests::JsonDoc parsed(text);
            // a text that is no JSON has no type and no seat
            String type;
            Member(parsed.Root(), "type").ReadText(type);
            if (type == RoomMessageTypes::kJoined) {
                _seats[id] = static_cast<int>(Member(parsed.Root(), "seat").AsInt64().value_or(kNoSeat));
            }
            Verdict verdict{SeatOf(id), {}};
            verdict.offences = _log.Text(text, verdict.seat);
            if (type == RoomMessageTypes::kLeft) {
                _seats.erase(id);
            }
            return verdict;
        }

        /// The seat a client of the connection chose.
        void Choose(ConnectionId id, int seat) {
            _seats[id] = seat;
        }

        /// The seat the next text of the connection is judged with; below zero when it holds none.
        [[nodiscard]] int SeatOf(ConnectionId id) const {
            const auto held = _seats.find(id);
            return held == _seats.end() ? kNoSeat : held->second;
        }

        [[nodiscard]] RoomsJudgeLog& Log() {
            return _log;
        }

    private:
        RoomsJudgeLog _log;
        Map<ConnectionId, int> _seats;
    };

    /// The connections one client of the game made. `Last()` fails the case when the client made none, where the engine's reads an empty list.
    struct HubClientLinks : BECore::Tests::HubClientLinks {
        [[nodiscard]] BECore::Tests::HubLink& Last() {
            return BECore::Tests::Require(links.empty() ? nullptr : links.back().get());
        }
    };

    /// What the registrar and the observer of a `MahjongHubWorld` capture. A base listed before the engine's world, so it is built before the
    /// hub and outlives it: a game that the hub destroys unregisters here.
    class MahjongHubState {
    protected:
        /// The game of the room, which tells the state while it lives
        class TrackedGame final : public MahjongSeatedGame {
        public:
            explicit TrackedGame(MahjongHubState& state) : _state(state) {
                _state._game = this;
            }

            ~TrackedGame() override {
                if (_state._game == this) {
                    _state._game = nullptr;
                }
            }

        private:
            MahjongHubState& _state;
        };

        static BECore::Tests::HubWorld::GameRegistrar MakeRegistrar(MahjongHubState& state) {
            return [&state](SeatedGameRegistry& registry) {
                const bool registered = registry.Register(MahjongSeatedGame::Info(), [&state]() -> UniquePtr<ISeatedGame> { return MakeUnique<TrackedGame>(state); }, MakeMahjongRecordRule());
                EXPECT_TRUE(registered);
            };
        }

        static BECore::Tests::HubWorld::TextObserver MakeObserver(MahjongHubState& state) {
            return [&state](ConnectionId id, const String& text) { state._judge.Sent(id, text); };
        }

        MahjongSeatedGame* _game = nullptr;
        HubJudge _judge;
        MemoryRoomStore _records;
    };

    class MahjongHubWorld : private MahjongHubState, public BECore::Tests::HubWorld {
    public:
        MahjongHubWorld() : BECore::Tests::HubWorld(MakeMahjongRoomSettings(), BECore::Tests::MakeSequence(kRandomSeed), false, MakeRegistrar(*this), MakeObserver(*this)) {}

        /// The live game of the one room of the test, or null.
        [[nodiscard]] MahjongSeatedGame* Game() const {
            return _game;
        }

        [[nodiscard]] RoomsJudgeLog& Judge() {
            return _judge.Log();
        }

        /// Turns accounts and records on: the world takes the tickets of `MakeHubTicket` and keeps records in `Records()`; a record request
        /// is run by the next step of the world. Once, before the first connection
        void KeepRecords() {
            Hub().EnableAccounts(RoomTicketVerifier(String(BECore::Tests::kTestTicketSecret), [] { return kHubUnixNow; }));
            EnableRecords(_records);
        }

        [[nodiscard]] MemoryRoomStore& Records() {
            return _records;
        }

        /// A seat that a client chose is not in its `joined`: from here on the judge compares the views of the client's current connection
        /// with @p seat. Nothing happens without a connection or without a seat (below zero).
        void SetChosenSeat(HubClientLinks& links, int seat) {
            if (!links.links.empty() && seat >= 0) {
                _judge.Choose(links.Last().id, seat);
            }
        }

        /// The settings of one client on this world, for `OnlineClient` and `MahjongGame::SetOnlineSettings`: its transports are made by `Factory(links)`, no heartbeat to answer
        /// (the clock of the test jumps by seconds) and a short backoff. @p links must outlive the client.
        [[nodiscard]] RoomClientSettings MakeClientSettings(HubClientLinks& links) {
            constexpr std::chrono::milliseconds kBackoff{100};
            constexpr std::chrono::milliseconds kBackoffMax{1000};
            RoomClientSettings settings;
            settings.transportFactory = Factory(links);
            settings.pingInterval = std::chrono::milliseconds(0);
            settings.silenceLimit = std::chrono::milliseconds(0);
            settings.backoffStart = kBackoff;
            settings.backoffMax = kBackoffMax;
            return settings;
        }

    private:
        static constexpr uint64_t kRandomSeed = 11;
    };

    /// Puts @p record where the store of @p world keeps what it has of @p account; the world has to keep records.
    inline void StoreHubRecord(MahjongHubWorld& world, StringView account, const SeatedRecord& record) {
        SeatedMatch match;
        match.id = BECore::Tests::MakeTestNonce();  // a store applies a match once by its id
        match.seats.resize(kSeatCount);
        match.seats[0] = SeatedMatchSeat{true, String(account)};
        const SeatedRecordRule rule = [&record](const SeatedMatch&, Span<SeatedRecord> records) {
            records[0] = record;
            return true;
        };
        EXPECT_TRUE(world.Records().ApplyMatch(kSeatedGameName, match, rule).has_value());
    }

    inline void StoreHubRecord(MahjongHubWorld& world, StringView account, const RatingRecord& record) {
        StoreHubRecord(world, account, MakeSeatedRecord(record));
    }

    /// What a server of the rating before the rating by points kept of an account, whole, with its number
    inline SeatedRecord RetiredHubRecord() {
        return SeatedRecord{R"({"format":1,"last":{"change":-8,"scores":[3000,2200,1800,-1000]},"matches":30,"rating":1900})", 1900};
    }

    /// One person of a test: an `OnlineClient` on the transports of a world, and the way it plays (the first action it is offered, once
    /// per view).
    class HubPlayer {
    public:
        /// @p tickets as `OnlineClient` takes them; empty is a build without a page
        explicit HubPlayer(MahjongHubWorld& world, UniquePtr<IOnlineTickets> tickets = {}) : _world(world), _client(world.MakeClientSettings(_links), std::move(tickets)) {}

        HubPlayer(const HubPlayer&) = delete;
        HubPlayer& operator=(const HubPlayer&) = delete;

        [[nodiscard]] OnlineClient& Client() {
            return _client;
        }

        [[nodiscard]] const OnlineClient& Client() const {
            return _client;
        }

        [[nodiscard]] const OnlineTable& Table() const {
            return _client.Table();
        }

        [[nodiscard]] HubClientLinks& Links() {
            return _links;
        }

        /// Polls the client against the world's clock and tells the judge which seat it holds.
        void Update() {
            _client.Update(_world.Now());
            Sync();
        }

        /// After a command: the seat a client chose is the seat the judge compares its views with.
        void Sync() {
            _world.SetChosenSeat(_links, _client.Seat());
        }

        /// The network breaks the connection.
        void Sever() {
            _world.Sever(_links.Last());
        }

        /// Sends the first action of the table once per version. @p withNextHand false leaves the end screen alone. True when it sent.
        bool ActFirst(bool withNextHand = true) {
            const OnlineTable& table = _client.Table();
            if (_client.Stage() != OnlineStage::Game || table.actions.empty() || table.version == _actedVersion) {
                return false;
            }
            if (!withNextHand && table.actions.front().nextHand) {
                return false;
            }
            _actedVersion = table.version;
            return _client.Act(0);
        }

    private:
        static constexpr uint64_t kNever = std::numeric_limits<uint64_t>::max();

        MahjongHubWorld& _world;
        // The links come before the client: its factory appends to them
        HubClientLinks _links;
        OnlineClient _client;
        uint64_t _actedVersion = kNever;
    };

    /// The clock's step of a world, where a case needs no other.
    inline constexpr std::chrono::milliseconds kHubTick{10};

    /// What the people of a world do after they have read when a case has nothing for them to do.
    struct HubNoAct {
        void operator()() const {}
    };

    /// One step: the clock of @p world moves by @p tick and the hub ticks, then each of @p people (pointers, raw or owning, to what has
    /// `Update()`) reads what came.
    template <typename TPeople>
    void StepHub(MahjongHubWorld& world, const TPeople& people, std::chrono::milliseconds tick = kHubTick) {
        world.Advance(tick);
        for (const auto& person : people) {
            person->Update();
        }
    }

    /// Steps the world until @p done: each step is `StepHub` and then @p act, what the people do once all of them have read. False when
    /// @p limit steps did not get there.
    template <typename TPeople, typename TDone, typename TAct = HubNoAct>
    bool RunHubUntil(MahjongHubWorld& world, const TPeople& people, TDone done, int limit, std::chrono::milliseconds tick = kHubTick, TAct act = {}) {
        for (int count = 0; count < limit; ++count) {
            if (done()) {
                return true;
            }
            StepHub(world, people, tick);
            act();
        }
        return done();
    }

    /// @p steps steps of the world whatever happens, so that what is on its way arrives.
    template <typename TPeople, typename TAct = HubNoAct>
    void SettleHub(MahjongHubWorld& world, const TPeople& people, int steps, TAct act = {}) {
        RunHubUntil(world, people, [] { return false; }, steps, kHubTick, act);
    }

    /// Whether the client of @p person (a `HubPlayer`, or what has a `Client()` as it does) is in @p stage.
    template <typename TPerson>
    [[nodiscard]] bool InStage(TPerson& person, OnlineStage stage) {
        return person.Client().Stage() == stage;
    }

    /// @p host asks the hub at @p url for a room, and the world runs until it is in the lobby.
    [[nodiscard]] inline ::testing::AssertionResult HostHubRoom(MahjongHubWorld& world, HubPlayer& host, StringView url, const OnlineRoomOptions& options, const char* name, int limit) {
        if (!host.Client().Host(url, name, options)) {
            return ::testing::AssertionFailure() << "the client refused to host";
        }
        const Array<HubPlayer*, 1> alone{&host};
        if (!RunHubUntil(world, alone, [&] { return InStage(host, OnlineStage::Lobby); }, limit)) {
            return ::testing::AssertionFailure() << "the host did not get to the lobby";
        }
        return ::testing::AssertionSuccess();
    }

}  // namespace BECore::Mahjong::Tests
