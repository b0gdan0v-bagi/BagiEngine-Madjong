#include <BECore/Control/Json.h>
#include <Common/Printers.h>
#include <Common/SharedPtr.h>
#include <EASTL/sort.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Rooms/RoomErrors.h>
#include <Rooms/RoomHub.h>
#include <Rooms/RoomProtocol.h>
#include <gtest/gtest.h>
#include <tests/MahjongRoomsJudge.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using std::chrono::milliseconds;
        using std::chrono::seconds;

        constexpr milliseconds kTick{10};
        constexpr int kTickLimit = 60000;
        constexpr uint64_t kNever = std::numeric_limits<uint64_t>::max();
        constexpr int kPersonSeats = 2;
        constexpr int kStaleEvery = 40;
        constexpr int kStallSeconds = 5;
        constexpr int kGraceSeconds = 30;
        constexpr int kWarmUpVersion = 20;
        constexpr double kUnlimitedRate = 1.0e9;
        constexpr int kUnlimitedBurst = 1000000000;
        constexpr const char* kShortMatch = "{\"hands\": 8, \"level\": 1}";

        String Dump(const Json& json) {
            return DumpJson(json);
        }

        Json Parse(const char* text) {
            return ParseJson(text).value();
        }

        String StringAt(const Json& object, const char* key) {
            const auto found = object.is_object() ? object.find(key) : object.end();
            return found != object.end() && found->is_string() ? FromStdString(found->get<std::string>()) : String();  //-NoStd: nlohmann reads a string as std::string
        }

        int64_t IntAt(const Json& object, const char* key, int64_t fallback = -1000) {
            const auto found = object.is_object() ? object.find(key) : object.end();
            return found != object.end() && found->is_number_integer() ? found->get<int64_t>() : fallback;
        }

        constexpr uint64_t kMixIncrement = 0x9E3779B97F4A7C15ULL;
        constexpr uint64_t kMixFirstMultiplier = 0xBF58476D1CE4E5B9ULL;
        constexpr uint64_t kMixSecondMultiplier = 0x94D049BB133111EBULL;
        constexpr int kMixFirstShift = 30;
        constexpr int kMixSecondShift = 27;
        constexpr int kMixLastShift = 31;

        /// A deterministic stream of well-mixed words (splitmix64)
        RandomFn MakeRandom(uint64_t seed) {
            auto state = MakeShared<uint64_t>(seed);
            return [state]() -> uint64_t {
                uint64_t z = (*state += kMixIncrement);
                z = (z ^ (z >> kMixFirstShift)) * kMixFirstMultiplier;
                z = (z ^ (z >> kMixSecondShift)) * kMixSecondMultiplier;
                return z ^ (z >> kMixLastShift);
            };
        }

        /// A game whose view gives something away, to prove that the judge and the equal-views test can fail.
        enum class Leak : uint8_t {
            None,
            /// The neighbour's concealed tiles in a key of their own
            ExtraKey,
            /// The neighbour's concealed tiles in the place of the own `hand` (the schema cannot see it, the equal views can)
            NeighbourAsOwn
        };

        class LeakyMahjongSeatedGame : public MahjongSeatedGame {
        public:
            explicit LeakyMahjongSeatedGame(Leak leak) : _leak(leak) {}

            [[nodiscard]] std::expected<Json, ControlError> GetSeatView(int seat) const override {
                std::expected<Json, ControlError> view = MahjongSeatedGame::GetSeatView(seat);
                if (!view || !view->contains("hand")) {
                    return view;
                }
                const Json tiles = TilesToJson(GetMatch().Hand().GetHand(NextSeat(seat)).concealed);
                if (_leak == Leak::ExtraKey) {
                    (*view)["neighbourHand"] = tiles;
                } else {
                    (*view)["hand"] = tiles;
                }
                return view;
            }

        private:
            Leak _leak;
        };

        struct Received {
            String text;
            Json json;
            String type;
        };

        /// One fake connection: what the hub sent it and what it learned from `joined`.
        struct Client {
            ConnectionId id = 0;
            Vector<Received> received;
            bool closed = false;
            String room;
            int seat = -1;
            String token;
            /// The version of the view this client last answered, so that it answers each view once
            uint64_t actedVersion = kNever;

            [[nodiscard]] size_t Count(StringView type) const {
                size_t count = 0;
                for (const Received& message : received) {
                    count += message.type == type ? 1 : 0;
                }
                return count;
            }

            [[nodiscard]] const Received* Last(StringView type) const {
                for (size_t index = received.size(); index > 0; --index) {
                    if (received[index - 1].type == type) {
                        return &received[index - 1];
                    }
                }
                return nullptr;
            }

            [[nodiscard]] String LastErrorCode() const {
                const Received* error = Last("error");
                return error ? StringAt(error->json, "code") : String();
            }

            [[nodiscard]] String Types() const {
                String types;
                for (const Received& message : received) {
                    types += (types.empty() ? "" : ",") + message.type;
                }
                return types;
            }

            /// The state object of the last view ({} before the first)
            [[nodiscard]] Json State() const {
                const Received* view = Last("view");
                const Json* state = view ? FindJsonMember(view->json, "view") : nullptr;
                return state ? *state : Json::object();
            }

            [[nodiscard]] String Phase() const {
                return StringAt(State(), "phase");
            }

            [[nodiscard]] uint64_t ViewVersion() const {
                const Received* view = Last("view");
                return view ? static_cast<uint64_t>(IntAt(view->json, "version", 0)) : 0;
            }

            [[nodiscard]] Json Actions() const {
                const Received* view = Last("view");
                const Json* actions = view ? FindJsonMember(view->json, "actions") : nullptr;
                return actions && actions->is_array() ? *actions : Json::array();
            }
        };

        /// A `RoomHub` over `MahjongSeatedGame` with fake clients. Every text the hub sends is judged against the seat the client holds.
        class RoomsHarness {
        public:
            explicit RoomsHarness(Leak leak = Leak::None, uint64_t randomSeed = 42) : _hub(_registry, MakeSettings(), MakeRandom(randomSeed), MakeSink()) {
                const auto factory = [this, leak]() -> UniquePtr<ISeatedGame> {
                    if (leak == Leak::None) {
                        return MakeUnique<Tracked<MahjongSeatedGame>>(this);
                    }
                    return MakeUnique<Tracked<LeakyMahjongSeatedGame>>(this, leak);
                };
                EXPECT_TRUE(_registry.Register(MahjongSeatedGame::Info(), factory));
            }

            /// No computer delay, the usual grace; the rate limit out of the way (a game of many small messages is not what it is for)
            static RoomHubSettings MakeSettings() {
                RoomHubSettings settings;
                settings.timings = RoomTimings{seconds(kGraceSeconds), std::chrono::minutes(10), milliseconds(0)};
                settings.rateBurst = kUnlimitedBurst;
                settings.ratePerSecond = kUnlimitedRate;
                return settings;
            }

            RoomHub& Hub() {
                return _hub;
            }

            /// The live game of the one room of the test, or null
            [[nodiscard]] MahjongSeatedGame* Game() const {
                return _game;
            }

            [[nodiscard]] RoomsJudgeLog& Judge() {
                return _judge;
            }

            void SetFailOnOffence(bool fail) {
                _failOnOffence = fail;
            }

            void Tick(milliseconds step = kTick) {
                _now += step;
                _hub.Tick(_now);
            }

            ConnectionId Connect() {
                const ConnectionId id = _nextConnection++;
                Client client;
                client.id = id;
                _clients.emplace(id, std::move(client));
                _hub.OnConnected(id, _now);
                return id;
            }

            void Disconnect(ConnectionId id) {
                _hub.OnDisconnected(id, _now);
            }

            Client& At(ConnectionId id) {
                return _clients[id];
            }

            void SendText(ConnectionId id, const String& text) {
                _hub.OnMessage(id, text, _now);
            }

            void Send(ConnectionId id, const ClientMessage& message) {
                const String text = SerializeClientMessage(message);
                _hub.OnMessage(id, text, _now);
            }

            void Create(ConnectionId id, const char* name, const char* options = kShortMatch) {
                Send(id, CreateRoomMessage{String(kSeatedGameName.data(), kSeatedGameName.size()), String(name), Parse(options)});
            }

            void JoinByName(ConnectionId id, const String& code, const char* name) {
                JoinRoomMessage message;
                message.code = String(code.c_str());
                message.name = String(name);
                Send(id, message);
            }

            void JoinByToken(ConnectionId id, const String& code, const String& token) {
                JoinRoomMessage message;
                message.code = String(code.c_str());
                message.token = String(token.c_str());
                Send(id, message);
            }

            void Start(ConnectionId id) {
                Send(id, StartMessage{});
            }

            /// A room of @p people clients (the host first), not started; the seats left over are the computers' on `start`.
            Vector<ConnectionId> MakeLobby(int people, const char* options = kShortMatch) {
                Vector<ConnectionId> ids;
                const ConnectionId host = Connect();
                Create(host, "P0", options);
                ids.push_back(host);
                for (int index = 1; index < people; ++index) {
                    const ConnectionId guest = Connect();
                    JoinByName(guest, At(host).room, Format("P{}", index).c_str());
                    ids.push_back(guest);
                }
                return ids;
            }

            /// A person plays the first action its last view lists, once per view. @p withNextHand false leaves the end screen alone.
            /// True when it sent something.
            bool Act(ConnectionId id, bool withNextHand = true) {
                Client& client = At(id);
                const Json actions = client.Actions();
                if (actions.empty() || client.ViewVersion() == client.actedVersion) {
                    return false;
                }
                if (!withNextHand && StringAt(actions[0], "type") == "next_hand") {
                    return false;
                }
                client.actedVersion = client.ViewVersion();
                ActionMessage message;
                message.version = client.ViewVersion();
                message.action = actions[0];
                Send(id, message);
                return true;
            }

        private:
            template <typename GameType>
            class Tracked : public GameType {
            public:
                template <typename... Args>
                explicit Tracked(RoomsHarness* harness, Args&&... args) : GameType(std::forward<Args>(args)...), _harness(harness) {
                    _harness->_game = this;
                }

                ~Tracked() override {
                    if (_harness->_game == this) {
                        _harness->_game = nullptr;
                    }
                }

            private:
                RoomsHarness* _harness;
            };

            HubSink MakeSink() {
                HubSink sink;
                sink.send = [this](ConnectionId id, String text) { OnSent(id, text); };
                sink.close = [this](ConnectionId id, String) { At(id).closed = true; };
                return sink;
            }

            void OnSent(ConnectionId id, String text) {
                Client& client = At(id);
                Received message;
                message.text = text;
                const auto parsed = ParseJson(text);
                if (parsed) {
                    message.json = *parsed;
                    message.type = StringAt(message.json, "type");
                }
                // The seat of a client is what its `joined` said, never what a later message claims
                if (message.type == "joined") {
                    client.room = StringAt(message.json, "room");
                    client.seat = static_cast<int>(IntAt(message.json, "seat"));
                    client.token = StringAt(message.json, "token");
                }
                for (const String& offence : _judge.Text(text, client.seat)) {
                    if (_failOnOffence) {
                        ADD_FAILURE() << "seat " << client.seat << ": " << offence << "\n" << text;
                    }
                }
                if (message.type == "left") {
                    client.room.clear();
                    client.seat = -1;
                }
                client.received.push_back(std::move(message));
            }

            // The hub (and with it the game) is destroyed before the members its game unregisters from
            MahjongSeatedGame* _game = nullptr;
            Map<ConnectionId, Client> _clients;
            RoomsJudgeLog _judge;
            SeatedGameRegistry _registry;
            RoomHub _hub;
            RoomTime _now{seconds(1000)};
            ConnectionId _nextConnection = 1;
            bool _failOnOffence = true;
        };

        /// Ticks the clock and lets the persons play until @p done; false when it does not come in time.
        template <typename Done>
        bool RunUntil(RoomsHarness& harness, const Vector<ConnectionId>& persons, Done done, bool withNextHand = true) {
            for (int step = 0; step < kTickLimit; ++step) {
                if (done()) {
                    return true;
                }
                harness.Tick();
                for (const ConnectionId id : persons) {
                    harness.Act(id, withNextHand);
                }
            }
            return done();
        }

        bool AllInPhase(RoomsHarness& harness, const Vector<ConnectionId>& persons, const char* phase) {
            for (const ConnectionId id : persons) {
                if (harness.At(id).Phase() != phase) {
                    return false;
                }
            }
            return true;
        }

        void ExpectNoErrors(RoomsHarness& harness, const Vector<ConnectionId>& persons) {
            for (const ConnectionId id : persons) {
                EXPECT_EQ(harness.At(id).Count("error"), 0u) << harness.At(id).LastErrorCode();
            }
        }

        void ExpectJudgedClean(RoomsHarness& harness) {
            EXPECT_GT(harness.Judge().Texts(), 0u);
            EXPECT_EQ(harness.Judge().NonText(), 0u);
            EXPECT_TRUE(harness.Judge().Offences().empty()) << harness.Judge().Offences().front();
        }

        /// The own concealed tiles of the seat as the game really holds them
        Json OwnTilesOf(const RoomsHarness& harness, int seat) {
            return TilesToJson(harness.Game()->GetMatch().Hand().GetHand(seat).concealed);
        }

        /// Everything the game says to one seat, as one text: a refused message must leave it as it was
        String SeatText(const RoomsHarness& harness, int seat) {
            return Format("{}{}{}", harness.Game()->GetStateVersion(), Dump(harness.Game()->GetSeatView(seat).value()), Dump(harness.Game()->GetSeatActions(seat).value()));
        }

    }  // namespace

    // ----- (a) two people and two computers -----

    TEST(MahjongRoomsPlayTest, TwoPeopleAndTwoComputersPlayAHandThenAShortMatchAndEveryTextIsJudged) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        for (const ConnectionId id : people) {
            EXPECT_EQ(harness.At(id).Count("view"), 1u) << "the start sends each person its view";
        }

        // the first hand to its end; the people leave the end screen alone
        ASSERT_TRUE(RunUntil(harness, people, [&] { return AllInPhase(harness, people, "hand_over"); }, false));
        for (const ConnectionId id : people) {
            EXPECT_TRUE(harness.At(id).State().contains("result"));
            EXPECT_EQ(harness.At(id).Actions(), Json::array({Parse("{\"type\":\"next_hand\"}")}));
        }
        // the computers are ready at once and do not take the end screen from the people
        for (int step = 0; step < 20; ++step) {
            harness.Tick();
        }
        EXPECT_EQ(harness.At(people[0]).State()["ready"], Json::array({false, false, true, true}));
        EXPECT_TRUE(AllInPhase(harness, people, "hand_over"));
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 0u);

        // both read it and are ready: the hand is settled and the next one is dealt
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetMatch().History().size() == 1u && AllInPhase(harness, people, "playing"); }));
        EXPECT_EQ(harness.At(people[0]).State()["ready"], Json::array({false, false, false, false}));
        EXPECT_FALSE(harness.At(people[0]).State().contains("result"));

        // the rest of the match
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->IsFinished(); }));
        harness.Tick();
        for (const ConnectionId id : people) {
            EXPECT_EQ(harness.At(id).Phase(), "match_over");
            EXPECT_TRUE(IntAt(harness.At(id).State(), "handsPlayed") == IntAt(harness.At(id).State(), "handsTotal"));
            const Received* view = harness.At(id).Last("view");
            ASSERT_NE(view, nullptr);
            EXPECT_TRUE(view->json["finished"].get<bool>());
        }
        ExpectNoErrors(harness, people);
        ExpectJudgedClean(harness);
    }

    // ----- (b) four people -----

    TEST(MahjongRoomsPlayTest, FourPeopleWithStaleActionsPlayAHandAndOnlyTheStaleOnesAreRefused) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kSeatCount);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);

        size_t stale = 0;
        for (int step = 0; step < kTickLimit && !AllInPhase(harness, people, "hand_over"); ++step) {
            harness.Tick();
            for (const ConnectionId id : people) {
                harness.Act(id, false);
            }
            if (step % kStaleEvery == 0) {
                // an action of an old view: the first action of the last one, a version too low
                const ConnectionId id = people[static_cast<size_t>(step / kStaleEvery) % people.size()];
                ActionMessage message;
                message.version = harness.At(id).ViewVersion() - 1;
                message.action = harness.At(id).Actions().empty() ? Parse("{\"type\":\"pass\"}") : harness.At(id).Actions()[0];
                const uint64_t before = harness.Game()->GetStateVersion();
                harness.Send(id, ActionMessage{message});
                EXPECT_EQ(harness.At(id).LastErrorCode(), "stale_action");
                EXPECT_EQ(harness.Game()->GetStateVersion(), before) << "a stale action changes nothing";
                ++stale;
            }
        }
        ASSERT_TRUE(AllInPhase(harness, people, "hand_over"));
        EXPECT_GT(stale, 0u);
        size_t errors = 0;
        for (const ConnectionId id : people) {
            for (const Received& message : harness.At(id).received) {
                if (message.type == "error") {
                    EXPECT_EQ(StringAt(message.json, "code"), "stale_action");
                    ++errors;
                }
            }
        }
        EXPECT_EQ(errors, stale);
        // all four ready by hand: the next hand is dealt
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetMatch().History().size() == 1u && AllInPhase(harness, people, "playing"); }));
        ExpectJudgedClean(harness);
    }

    // ----- (c) a person drops -----

    namespace {

        /// Ticks until the game waits for @p seat (it has actions) while the other persons answer; false when it does not come.
        bool RunUntilSeatWaits(RoomsHarness& harness, const Vector<ConnectionId>& others, int seat) {
            for (int step = 0; step < kTickLimit; ++step) {
                if (!harness.Game()->GetSeatActions(seat).value().empty()) {
                    return true;
                }
                harness.Tick();
                for (const ConnectionId id : others) {
                    harness.Act(id, false);
                }
            }
            return false;
        }

        void ExpectNothingMovesFor(RoomsHarness& harness, const Vector<ConnectionId>& others, int seconds_) {
            const uint64_t before = harness.Game()->GetStateVersion();
            for (int second = 0; second < seconds_; ++second) {
                harness.Tick(seconds(1));
                for (const ConnectionId id : others) {
                    harness.Act(id, false);
                }
            }
            EXPECT_EQ(harness.Game()->GetStateVersion(), before) << "nothing is played for a seat inside the grace";
        }

        /// The person comes back on a new connection with its token: `joined`, `lobby`, `view`, and the view is the seat's own.
        ConnectionId ReturnWithToken(RoomsHarness& harness, const String& room, const String& token, int seat) {
            const ConnectionId back = harness.Connect();
            harness.JoinByToken(back, room, token);
            EXPECT_EQ(harness.At(back).Types(), "joined,lobby,view");
            EXPECT_EQ(harness.At(back).seat, seat);
            const Received* view = harness.At(back).Last("view");
            EXPECT_NE(view, nullptr);
            if (view != nullptr) {
                EXPECT_EQ(IntAt(view->json, "seat"), seat);
                EXPECT_EQ(IntAt(harness.At(back).State(), "seat"), seat);
                EXPECT_EQ(harness.At(back).State()["hand"], OwnTilesOf(harness, seat));
                EXPECT_EQ(static_cast<uint64_t>(IntAt(view->json, "version")), harness.Game()->GetStateVersion());
            }
            return back;
        }

    }  // namespace

    TEST(MahjongRoomsPlayTest, APersonWhoDropsMidHandIsNotPlayedForInsideTheGraceAndAComputerPlaysAfterIt) {
        RoomsHarness harness;
        Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        const String room = harness.At(people[1]).room;
        const String token = harness.At(people[1]).token;
        constexpr int kAway = 1;
        ASSERT_EQ(harness.At(people[1]).seat, kAway);
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetStateVersion() >= kWarmUpVersion; }, false));

        harness.Disconnect(people[1]);
        ASSERT_TRUE(RunUntilSeatWaits(harness, {people[0]}, kAway));
        ExpectNothingMovesFor(harness, {people[0]}, kStallSeconds);

        // past the grace a computer plays the seat
        const uint64_t stalledAt = harness.Game()->GetStateVersion();
        harness.Tick(seconds(kGraceSeconds));
        for (int step = 0; step < kTickLimit && harness.Game()->GetStateVersion() == stalledAt; ++step) {
            harness.Tick();
        }
        EXPECT_GT(harness.Game()->GetStateVersion(), stalledAt) << "a computer plays the absent seat after the grace";

        // the person returns with the token, gets its own view, and is in control again
        const ConnectionId back = ReturnWithToken(harness, room, token, kAway);
        const Vector<ConnectionId> playing = {people[0], back};
        ASSERT_TRUE(RunUntilSeatWaits(harness, {people[0]}, kAway));
        const uint64_t waiting = harness.Game()->GetStateVersion();
        harness.Tick();
        harness.Tick();
        EXPECT_EQ(harness.Game()->GetStateVersion(), waiting) << "the returned person's seat is no longer a computer's";
        ASSERT_TRUE(RunUntil(harness, playing, [&] { return AllInPhase(harness, playing, "hand_over"); }, false));
        ExpectNoErrors(harness, playing);
        ExpectJudgedClean(harness);
    }

    TEST(MahjongRoomsPlayTest, APersonWhoDropsOnTheEndScreenIsReadyForByAComputerAfterTheGrace) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        const String room = harness.At(people[1]).room;
        const String token = harness.At(people[1]).token;
        ASSERT_TRUE(RunUntil(harness, people, [&] { return AllInPhase(harness, people, "hand_over"); }, false));

        harness.Disconnect(people[1]);
        harness.Act(people[0]);  // the host is ready
        for (int step = 0; step < 20; ++step) {
            harness.Tick();
        }
        EXPECT_EQ(harness.At(people[0]).State()["ready"], Json::array({true, false, true, true}));
        ExpectNothingMovesFor(harness, {people[0]}, kStallSeconds);
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 0u);

        harness.Tick(seconds(kGraceSeconds));
        for (int step = 0; step < 20; ++step) {
            harness.Tick();
        }
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 1u) << "the computer's next_hand for the absent seat settles the hand";

        const ConnectionId back = ReturnWithToken(harness, room, token, 1);
        EXPECT_EQ(harness.At(back).Phase(), "playing");
        EXPECT_EQ(harness.At(back).State()["ready"], Json::array({false, false, false, false}));
        ExpectJudgedClean(harness);
    }

    // ----- (d) the judge can fail -----

    TEST(MahjongRoomsJudgeTest, AGameThatSendsTheNeighboursHandIsCaughtOnTheWire) {
        RoomsHarness harness(Leak::ExtraKey);
        harness.SetFailOnOffence(false);
        const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_TRUE(RunUntil(harness, people, [&] { return AllInPhase(harness, people, "hand_over"); }, false));
        ASSERT_FALSE(harness.Judge().Offences().empty()) << "the judge must be able to fail";
        for (const String& offence : harness.Judge().Offences()) {
            EXPECT_NE(offence.find("neighbourHand"), String::npos) << offence;
        }
    }

    namespace {

        /// A `view` message of an honest game for @p seat, as the hub would send it
        String ViewTextOf(const MahjongSeatedGame& game, int seat) {
            return MakeViewMessage("ABCDE", seat, game.GetStateVersion(), game.IsFinished(), game.GetSeatView(seat).value(), game.GetSeatActions(seat).value());
        }

        String Mutated(const String& text, const std::function<void(Json&)>& change) {
            Json json = Parse(text.c_str());
            change(json);
            return Dump(json);
        }

        bool Says(const Vector<String>& offences, const char* part) {
            return std::any_of(offences.begin(), offences.end(), [&](const String& offence) { return offence.find(part) != String::npos; });
        }

        MahjongSeatedGame StartedGame() {
            MahjongSeatedGame game;
            EXPECT_TRUE(game.Start(7, Parse(kShortMatch)).has_value());
            return game;
        }

        void PlayToHandOver(MahjongSeatedGame& game) {
            for (int step = 0; step < kTickLimit && PhaseOfMatch(game.GetMatch()) == SessionPhase::Playing; ++step) {
                for (int seat = 0; seat < kSeatCount; ++seat) {
                    if (const Optional<Json> action = game.ChooseComputerAction(seat)) {
                        ASSERT_TRUE(game.PerformSeatAction(seat, *action).has_value());
                        break;
                    }
                }
            }
        }

    }  // namespace

    TEST(MahjongRoomsJudgeTest, HonestViewsPassTheJudgeAtEveryStageOfAHand) {
        MahjongSeatedGame game = StartedGame();
        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_TRUE(JudgeRoomMessage(ViewTextOf(game, seat), seat).empty()) << seat;
        }
        PlayToHandOver(game);
        ASSERT_EQ(PhaseOfMatch(game.GetMatch()), SessionPhase::HandOver);
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const Vector<String> offences = JudgeRoomMessage(ViewTextOf(game, seat), seat);
            EXPECT_TRUE(offences.empty()) << seat << ": " << (offences.empty() ? "" : offences.front());
        }
        EXPECT_TRUE(JudgeRoomMessage(MakeViewMessage("ABCDE", 0, 0, false, Json::object(), Json::array()), 0).empty()) << "the view before the start is empty";
    }

    TEST(MahjongRoomsJudgeTest, TheJudgeFindsWhatItIsMeantToFindInHandMadeTexts) {
        MahjongSeatedGame game = StartedGame();
        const String honest = ViewTextOf(game, 0);
        ASSERT_TRUE(JudgeRoomMessage(honest, 0).empty());

        // another seat's tiles in a key of their own, a `hands` key, a wall
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"]["hands"] = Json::array(); }), 0), "'hands'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"]["seats"][1]["concealed"] = Json::array({"1p", "2p"}); }), 0), "'concealed'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"]["wall"] = Json::array({"1p"}); }), 0), "view.wall"));
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["hand"] = Json::array({"1p"}); }), 0), "'hand'"));
        // the own list shorter than the count says (another seat's list pasted in, a tile dropped)
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"]["hand"].erase(json["view"]["hand"].begin()); }), 0), "view.hand"));
        // a concealed meld of another seat
        const String melds = Mutated(honest, [](Json& json) {
            json["view"]["seats"][2]["melds"] =
                Json::array({Parse("{\"kind\":\"kong\",\"tiles\":[\"1p\",\"1p\",\"1p\",\"1p\"],\"concealed\":true,\"from\":null,\"fromDiscard\":false,\"claimed\":null}")});
        });
        EXPECT_TRUE(Says(JudgeRoomMessage(melds, 0), "concealed meld of another seat"));
        // the format number: required, an integer
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"].erase("format"); }), 0), "'format'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [](Json& json) { json["view"]["format"] = "1"; }), 0), "view.format"));
        // a view of another seat than the client's
        EXPECT_TRUE(Says(JudgeRoomMessage(honest, 1), "seat of the client"));
        // `result` while the hand is played, copied from a finished hand
        MahjongSeatedGame finished = StartedGame();
        PlayToHandOver(finished);
        const Json result = finished.GetSeatView(0).value()["result"];
        EXPECT_TRUE(Says(JudgeRoomMessage(Mutated(honest, [&](Json& json) { json["view"]["result"] = result; }), 0), "view.result"));
        // the same result is fine when the hand is over, and not with a hand list that is not tiles
        const String over = ViewTextOf(finished, 0);
        EXPECT_TRUE(JudgeRoomMessage(over, 0).empty());
        EXPECT_FALSE(JudgeRoomMessage(Mutated(over, [](Json& json) { json["view"]["result"]["seats"][1]["concealed"] = 5; }), 0).empty());
        EXPECT_FALSE(JudgeRoomMessage(Mutated(over, [](Json& json) { json["view"]["result"]["extra"] = 1; }), 0).empty());
        // the other messages carry no list of tiles
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1,\"type\":\"joined\",\"room\":\"ABCDE\",\"player\":1,\"token\":\"x\",\"seat\":0,\"host\":true,\"hand\":[\"1p\"]}", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1,\"type\":\"lobby\",\"room\":\"ABCDE\",\"game\":\"mahjong\",\"phase\":\"playing\",\"host\":0,\"seats\":[],\"hands\":[]}", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1,\"type\":\"error\",\"code\":\"x\",\"message\":\"y\",\"hand\":[\"1p\"]}", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1,\"type\":\"pong\",\"hand\":[\"1p\"]}", 0).empty());
        EXPECT_TRUE(JudgeRoomMessage("{\"v\":1,\"type\":\"pong\"}", 0).empty());
        // not JSON, not an object, no type, a type the protocol does not send
        EXPECT_FALSE(JudgeRoomMessage("not json", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("[1]", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1}", 0).empty());
        EXPECT_FALSE(JudgeRoomMessage("{\"v\":1,\"type\":\"cheat\"}", 0).empty());
    }

    TEST(MahjongRoomsJudgeTest, TheLogCountsTextsAndNonTextFrames) {
        RoomsJudgeLog log;
        EXPECT_TRUE(log.Text("{\"v\":1,\"type\":\"pong\"}", 0).empty());
        EXPECT_FALSE(log.Text("{\"v\":1,\"type\":\"cheat\"}", 0).empty());
        log.NonTextFrame();
        EXPECT_EQ(log.Texts(), 2u);
        EXPECT_EQ(log.NonText(), 1u);
        EXPECT_EQ(log.Offences().size(), 1u);
    }

    // ----- (e) equal views -----

    namespace {

        /// The state of a hand with everything @p viewer cannot see shuffled: the concealed tiles of the other three seats and the
        /// three parts of the wall, the sizes as they were.
        HandState WithHiddenTilesShuffled(HandState state, Seat viewer, const RandomFn& rng) {
            Vector<Tile> pool;
            const auto take = [&](const Vector<Tile>& tiles) { pool.insert(pool.end(), tiles.begin(), tiles.end()); };
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != viewer) {
                    take(state.hands[static_cast<size_t>(seat)].concealed);
                }
            }
            take(state.live);
            take(state.loose);
            take(state.dead);
            for (size_t index = pool.size(); index > 1; --index) {
                std::swap(pool[index - 1], pool[rng() % index]);
            }
            size_t next = 0;
            const auto fill = [&](Vector<Tile>& tiles) {
                for (Tile& tile : tiles) {
                    tile = pool[next++];
                }
            };
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != viewer) {
                    Vector<Tile>& concealed = state.hands[static_cast<size_t>(seat)].concealed;
                    fill(concealed);
                    eastl::sort(concealed.begin(), concealed.end(), [](Tile a, Tile b) { return a.Id() < b.Id(); });
                }
            }
            fill(state.live);
            fill(state.loose);
            fill(state.dead);
            // the tile just drawn lies in the hand of the seat to act; it stays a tile of that hand
            const Vector<Tile>& current = state.hands[static_cast<size_t>(state.current)].concealed;
            if (state.current != viewer && state.drawnTile.IsValid() && !current.empty()) {
                state.drawnTile = current.back();
            }
            return state;
        }

        struct TwinReport {
            size_t compared = 0;
            size_t refused = 0;
            size_t differing = 0;
            String firstDifference;
        };

        /// Plays @p handsToPlay hands with computers; at every step of a hand in progress, for every viewer, a twin of the game whose
        /// hidden tiles are shuffled must give the viewer the same view and the same actions.
        TwinReport CompareTwins(MahjongSeatedGame game, size_t handsToPlay) {
            TwinReport report;
            const RandomFn rng = MakeRandom(1234);
            for (int step = 0; step < kTickLimit && game.GetMatch().History().size() < handsToPlay; ++step) {
                if (PhaseOfMatch(game.GetMatch()) == SessionPhase::Playing) {
                    for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                        const HandState state = WithHiddenTilesShuffled(game.GetMatch().Hand().Capture(), viewer, rng);
                        std::expected<HandModel, String> restored = HandModel::Restore(state);
                        if (!restored) {
                            ++report.refused;
                            continue;
                        }
                        MahjongSeatedGame twin = game;
                        twin.GetMatch().Hand() = std::move(*restored);
                        ++report.compared;
                        const bool same = twin.GetSeatView(viewer).value() == game.GetSeatView(viewer).value() && twin.GetSeatActions(viewer).value() == game.GetSeatActions(viewer).value();
                        if (!same) {
                            if (report.differing++ == 0) {
                                report.firstDifference = Format("step {}, viewer {}", step, viewer);
                            }
                        }
                    }
                }
                bool moved = false;
                for (int seat = 0; seat < kSeatCount && !moved; ++seat) {
                    if (const Optional<Json> action = game.ChooseComputerAction(seat)) {
                        EXPECT_TRUE(game.PerformSeatAction(seat, *action).has_value());
                        moved = true;
                    }
                }
                if (!moved) {
                    break;
                }
            }
            return report;
        }

        constexpr size_t kTwinHands = 2;

    }  // namespace

    TEST(MahjongRoomsEqualViewsTest, TheViewOfASeatDoesNotDependOnTheTilesItCannotSee) {
        const TwinReport report = CompareTwins(StartedGame(), kTwinHands);
        EXPECT_GT(report.compared, 100u);
        EXPECT_LT(report.refused, report.compared) << "most twins are real positions";
        EXPECT_EQ(report.differing, 0u) << report.firstDifference;
    }

    TEST(MahjongRoomsEqualViewsTest, AGameThatShowsTheNeighboursTilesIsCaughtByTheTwins) {
        for (const Leak leak : {Leak::ExtraKey, Leak::NeighbourAsOwn}) {
            LeakyMahjongSeatedGame game(leak);
            ASSERT_TRUE(game.Start(7, Parse(kShortMatch)).has_value());
            // the twin is a copy of the leaky game, so the leak is in the comparison
            const RandomFn rng = MakeRandom(99);
            size_t differing = 0;
            for (int step = 0; step < 30; ++step) {
                const HandState state = WithHiddenTilesShuffled(game.GetMatch().Hand().Capture(), 0, rng);
                std::expected<HandModel, String> restored = HandModel::Restore(state);
                if (restored) {
                    LeakyMahjongSeatedGame twin = game;
                    twin.GetMatch().Hand() = std::move(*restored);
                    differing += twin.GetSeatView(0).value() == game.GetSeatView(0).value() ? 0 : 1;
                }
                for (int seat = 0; seat < kSeatCount; ++seat) {
                    if (const Optional<Json> action = game.ChooseComputerAction(seat)) {
                        ASSERT_TRUE(game.PerformSeatAction(seat, *action).has_value());
                        break;
                    }
                }
            }
            EXPECT_GT(differing, 0u) << "leak " << static_cast<int>(leak);
        }
    }

    // ----- (f) hostile actions through the hub -----

    namespace {

        String ActionText(uint64_t version, const String& action) {
            return Format("{{\"v\":1,\"type\":\"action\",\"version\":{},\"action\":{}}}", version, action);
        }

        /// A tile kind the seat does not hold, in notation
        String UnheldTile(const RoomsHarness& harness, int seat) {
            const PlayerHand& own = harness.Game()->GetMatch().Hand().GetHand(seat);
            for (uint8_t id = 0; id < kKindCount; ++id) {
                const Tile tile{id};
                if (eastl::find(own.concealed.begin(), own.concealed.end(), tile) == own.concealed.end()) {
                    return FromStdString(TileToJson(tile).get<std::string>());  //-NoStd: nlohmann reads a string as std::string
                }
            }
            return "zz";
        }

        /// The two people of a started room: @c actor has actions in its last view, @c idler has none.
        struct ActorAndIdler {
            ConnectionId actor = 0;
            ConnectionId idler = 0;
            int seat = -1;
            int idleSeat = -1;
            uint64_t version = 0;
        };

        /// Makes a lobby of two people, starts it and ticks until one of them has an action; actor 0 when none got one.
        ActorAndIdler StartUntilAPersonActs(RoomsHarness& harness) {
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
            harness.Start(people[0]);
            ActorAndIdler found;
            for (int step = 0; step < kTickLimit && found.actor == 0; ++step) {
                for (const ConnectionId id : people) {
                    found.actor = harness.At(id).Actions().empty() ? found.actor : id;
                }
                if (found.actor == 0) {
                    harness.Tick();
                }
            }
            if (found.actor != 0) {
                found.idler = found.actor == people[0] ? people[1] : people[0];
                found.seat = harness.At(found.actor).seat;
                found.idleSeat = harness.At(found.idler).seat;
                found.version = harness.At(found.actor).ViewVersion();
            }
            return found;
        }

        /// An `action` message whose action carries `seat` when @p insideSeat is set and which carries `seat` itself when @p besideSeat is set.
        String ActionTextWithSeats(uint64_t version, Json action, Optional<int> insideSeat, Optional<int> besideSeat) {
            if (insideSeat) {
                action["seat"] = *insideSeat;
            }
            String text = ActionText(version, Dump(action));
            if (besideSeat) {
                text.pop_back();
                text += Format(",\"seat\":{}}}", *besideSeat);
            }
            return text;
        }

    }  // namespace

    TEST(MahjongRoomsHostileTest, HostileActionObjectsGetAStableErrorAndChangeNothing) {
        RoomsHarness harness;
        const ActorAndIdler who = StartUntilAPersonActs(harness);
        ASSERT_NE(harness.Game(), nullptr);
        ASSERT_NE(who.actor, 0u);
        const ConnectionId actor = who.actor;
        const ConnectionId idler = who.idler;
        const int seat = who.seat;
        const int idleSeat = who.idleSeat;
        const uint64_t version = who.version;
        const String unheld = UnheldTile(harness, seat);

        struct Attempt {
            String action;
            const char* code;
        };
        const Vector<Attempt> attempts = {
            {"{}", "invalid_params"},
            {"{\"type\":7}", "invalid_params"},
            {"{\"type\":null}", "invalid_params"},
            {"{\"type\":{\"a\":{\"a\":[[[]]]}}}", "invalid_params"},
            {"{\"type\":\"dance\"}", "invalid_params"},
            {"{\"type\":\"discard\"}", "invalid_params"},
            {"{\"type\":\"discard\",\"tile\":42}", "invalid_params"},
            {"{\"type\":\"discard\",\"tile\":[\"1p\"]}", "invalid_params"},
            {"{\"type\":\"discard\",\"tile\":\"zz\"}", "invalid_params"},
            {"{\"type\":\"claim\",\"claim\":\"chow\"}", "invalid_params"},
            {"{\"type\":\"discard\",\"tile\":\"" + unheld + "\"}", "illegal_action"},
            {"{\"type\":\"concealed_kong\",\"tile\":\"" + unheld + "\"}", "illegal_action"},
            {"{\"type\":\"next_hand\"}", "illegal_action"},
            {"{\"type\":\"pass\"}", "illegal_action"},
            {"{\"type\":\"claim\",\"claim\":\"pung\"}", "illegal_action"},
            {"{\"type\":\"claim\",\"claim\":\"mahjong\"}", "illegal_action"},
        };
        for (const Attempt& attempt : attempts) {
            const String before = Format("{}{}", SeatText(harness, seat), SeatText(harness, idleSeat));
            const size_t views = harness.At(actor).Count("view");
            harness.SendText(actor, ActionText(version, attempt.action));
            EXPECT_EQ(harness.At(actor).LastErrorCode(), attempt.code) << attempt.action;
            EXPECT_EQ(Format("{}{}", SeatText(harness, seat), SeatText(harness, idleSeat)), before) << attempt.action;
            EXPECT_EQ(harness.At(actor).Count("view"), views) << attempt.action << ": a refused action sends no view";
        }

        // not an object at all: the hub refuses the message before the game sees it
        for (const char* action : {"\"discard\"", "[]", "7", "null"}) {
            const String before = SeatText(harness, seat);
            harness.SendText(actor, ActionText(version, action));
            EXPECT_EQ(harness.At(actor).LastErrorCode(), "bad_message") << action;
            EXPECT_EQ(SeatText(harness, seat), before) << action;
        }

        // a listed action sent by the seat that has none
        const String idleBefore = SeatText(harness, idleSeat);
        harness.SendText(idler, ActionText(harness.At(idler).ViewVersion(), Dump(harness.At(actor).Actions()[0])));
        EXPECT_EQ(harness.At(idler).LastErrorCode(), "not_your_turn");
        EXPECT_EQ(SeatText(harness, idleSeat), idleBefore);

        // a listed action of a version the game has not reached: stale, and the view comes again
        const size_t views = harness.At(actor).Count("view");
        harness.SendText(actor, ActionText(version + 1, Dump(harness.At(actor).Actions()[0])));
        EXPECT_EQ(harness.At(actor).LastErrorCode(), "stale_action");
        EXPECT_EQ(harness.At(actor).Count("view"), views + 1);
        EXPECT_EQ(harness.Game()->GetStateVersion(), version);

        // after all that the game goes on
        EXPECT_TRUE(harness.Act(actor));
        EXPECT_GT(harness.Game()->GetStateVersion(), version);
        ExpectJudgedClean(harness);
    }

    namespace {

        /// How the extra `seat` is written: in the action object, beside it in the message, or both.
        struct SeatForm {
            const char* name;
            bool inside;
            bool beside;
        };

        constexpr SeatForm kSeatForms[] = {{"inside the action", true, false}, {"beside the action", false, true}, {"inside and beside", true, true}};

    }  // namespace

    TEST(MahjongRoomsHostileTest, AnExtraSeatNextToAnActionNeverPlaysForAnotherSeat) {
        for (const SeatForm& form : kSeatForms) {
            // The idler sends the actor's listed action and names the actor's seat: it has no actions, so the hub answers for its own seat.
            // The extra key is not refused as a message today (`not_your_turn`, not `bad_message`)
            {
                RoomsHarness harness;
                const ActorAndIdler who = StartUntilAPersonActs(harness);
                ASSERT_NE(who.actor, 0u) << form.name;
                const String before = Format("{}{}", SeatText(harness, who.seat), SeatText(harness, who.idleSeat));
                const Optional<int> named = who.seat;
                harness.SendText(who.idler, ActionTextWithSeats(harness.At(who.idler).ViewVersion(), harness.At(who.actor).Actions()[0], form.inside ? named : Optional<int>(),
                                                                form.beside ? named : Optional<int>()));
                EXPECT_EQ(harness.At(who.idler).LastErrorCode(), "not_your_turn") << form.name;
                EXPECT_EQ(Format("{}{}", SeatText(harness, who.seat), SeatText(harness, who.idleSeat)), before) << form.name;
            }

            // The actor sends its own listed action and names the idler's seat. The contract is that the extra key is ignored: the move is the
            // actor's, the same as in a room that got the action without the key (same seed, so the same deal and the same first person to act)
            {
                RoomsHarness harness;
                RoomsHarness twin;
                const ActorAndIdler who = StartUntilAPersonActs(harness);
                const ActorAndIdler twinWho = StartUntilAPersonActs(twin);
                ASSERT_NE(who.actor, 0u) << form.name;
                ASSERT_EQ(twinWho.seat, who.seat) << form.name << ": the twin must be the same room";
                ASSERT_EQ(twinWho.version, who.version) << form.name;
                ASSERT_EQ(Dump(twin.At(twinWho.actor).Actions()), Dump(harness.At(who.actor).Actions())) << form.name;
                ASSERT_EQ(SeatText(twin, who.seat), SeatText(harness, who.seat)) << form.name;
                ASSERT_EQ(SeatText(twin, who.idleSeat), SeatText(harness, who.idleSeat)) << form.name;

                const Json own = harness.At(who.actor).Actions()[0];
                const Json idlerTilesBefore = OwnTilesOf(harness, who.idleSeat);
                const Json actorTilesBefore = OwnTilesOf(harness, who.seat);
                const Optional<int> named = who.idleSeat;
                harness.SendText(who.actor, ActionTextWithSeats(who.version, own, form.inside ? named : Optional<int>(), form.beside ? named : Optional<int>()));

                ActionMessage plain;
                plain.version = twinWho.version;
                plain.action = own;
                twin.Send(twinWho.actor, plain);

                EXPECT_EQ(harness.At(who.actor).LastErrorCode(), twin.At(twinWho.actor).LastErrorCode()) << form.name;
                EXPECT_EQ(harness.Game()->GetStateVersion(), twin.Game()->GetStateVersion()) << form.name;
                EXPECT_GT(harness.Game()->GetStateVersion(), who.version) << form.name << ": the actor's own listed action is applied";
                EXPECT_EQ(SeatText(harness, who.seat), SeatText(twin, who.seat)) << form.name;
                EXPECT_EQ(SeatText(harness, who.idleSeat), SeatText(twin, who.idleSeat)) << form.name;
                // The idler may be the next to draw, so it can hold one tile more, but it never loses one to the actor's move
                const Json idlerTilesAfter = OwnTilesOf(harness, who.idleSeat);
                for (const Json& tile : idlerTilesBefore) {
                    EXPECT_GE(std::count(idlerTilesAfter.begin(), idlerTilesAfter.end(), tile), std::count(idlerTilesBefore.begin(), idlerTilesBefore.end(), tile))
                        << form.name << ": " << Dump(tile) << " left the idler's hand";
                }
                EXPECT_LE(idlerTilesAfter.size(), idlerTilesBefore.size() + 1) << form.name;
                EXPECT_NE(Dump(OwnTilesOf(harness, who.seat)), Dump(actorTilesBefore)) << form.name << ": the move is on the actor's seat";
            }
        }
    }

    // ----- (g) the room setting "hints allowed" -----

    namespace {

        constexpr const char* kHintsRoom = "{\"hands\": 8, \"level\": 1, \"hintsAllowed\": true}";
        constexpr int kSettingMoves = 200;

        /// The `hintsAllowed` of every view a client received: each one has the key, a boolean, and says @p expected.
        void ExpectEveryViewSays(RoomsHarness& harness, const Vector<ConnectionId>& people, bool expected) {
            for (const ConnectionId id : people) {
                size_t views = 0;
                for (const Received& message : harness.At(id).received) {
                    if (message.type != "view" || message.json["view"].empty()) {
                        continue;
                    }
                    ++views;
                    const Json* flag = FindJsonMember(message.json["view"], "hintsAllowed");
                    ASSERT_NE(flag, nullptr);
                    ASSERT_TRUE(flag->is_boolean());
                    EXPECT_EQ(flag->get<bool>(), expected) << "seat " << harness.At(id).seat;
                }
                EXPECT_GT(views, 0u);
            }
        }

        /// Raw texts of a client that tries to change the room's setting after the room was made
        Vector<String> SettingAttempts(const String& room, int seat) {
            const String extra = ",\"hintsAllowed\":true,\"options\":{\"hintsAllowed\":true}";
            return {Format("{{\"v\":1,\"type\":\"join_room\",\"code\":\"{}\",\"name\":\"Cheat\"{}}}", room, extra), Format("{{\"v\":1,\"type\":\"choose_seat\",\"seat\":{}{}}}", seat, extra),
                    Format("{{\"v\":1,\"type\":\"start\"{}}}", extra)};
        }

    }  // namespace

    TEST(MahjongRoomsHintsTest, EverySeatOfARoomMadeWithHintsAllowedSaysSoAndOneMadeWithoutSaysNot) {
        for (const bool allowed : {true, false}) {
            RoomsHarness harness;
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats, allowed ? kHintsRoom : kShortMatch);
            harness.Start(people[0]);
            ASSERT_NE(harness.Game(), nullptr);
            for (int seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(harness.Game()->GetSeatView(seat).value()["hintsAllowed"], Json(allowed)) << "seat " << seat << ", allowed " << allowed;
            }
            ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetStateVersion() > kSettingMoves; }));
            ExpectEveryViewSays(harness, people, allowed);
            ExpectJudgedClean(harness);
        }
    }

    TEST(MahjongRoomsHintsTest, ASettingThatIsNotABooleanIsInvalidParamsNamingTheKeyAndTheRoomStaysInTheLobby) {
        for (const char* options : {"{\"hintsAllowed\": \"yes\"}", "{\"hintsAllowed\": 1}", "{\"hintsAllowed\": null}", "{\"hintsAllowed\": []}", "{\"hintsAllowed\": {}}"}) {
            RoomsHarness harness;
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats, options);
            harness.Start(people[0]);
            EXPECT_EQ(harness.At(people[0]).LastErrorCode(), "invalid_params") << options;
            EXPECT_NE(StringAt(harness.At(people[0]).Last("error")->json, "message").find("hintsAllowed"), String::npos) << options;
            EXPECT_EQ(harness.Game(), nullptr) << options << ": nothing was started";
            EXPECT_EQ(harness.At(people[0]).Count("view"), 0u) << options;
            ASSERT_NE(harness.At(people[0]).Last("lobby"), nullptr);
            EXPECT_EQ(StringAt(harness.At(people[0]).Last("lobby")->json, "phase"), "lobby") << options;
        }
        // a game asked directly: nothing is changed by the refusal, an absent key is false
        MahjongSeatedGame game;
        EXPECT_FALSE(game.Start(7, Parse("{\"hintsAllowed\": \"yes\"}")).has_value());
        EXPECT_EQ(game.GetSeatView(0).value(), Json::object());
        ASSERT_TRUE(game.Start(7, Parse("{\"hintsAllowed\": true}")).has_value());
        EXPECT_FALSE(game.Start(7, Parse("{\"hintsAllowed\": 0}")).has_value());
        EXPECT_EQ(game.GetSeatView(2).value()["hintsAllowed"], Json(true)) << "a refused start leaves the match and its setting";
        ASSERT_TRUE(game.Start(7, Json::object()).has_value());
        EXPECT_EQ(game.GetSeatView(2).value()["hintsAllowed"], Json(false));
    }

    TEST(MahjongRoomsHintsTest, AClientCannotTurnTheSettingOnAgainstTheRoom) {
        RoomsHarness harness;
        Vector<ConnectionId> everyone = harness.MakeLobby(kPersonSeats);
        const String room = harness.At(everyone[0]).room;
        // a third person joins with the setting in the message
        const ConnectionId third = harness.Connect();
        harness.SendText(third, SettingAttempts(room, 0).front());
        everyone.push_back(third);
        harness.Start(everyone[0]);
        ASSERT_NE(harness.Game(), nullptr);

        // after the start: an action carrying the setting, and the attempts (join, choose_seat, start) between the moves of the game
        for (int round = 0; round < kSettingMoves && !harness.Game()->IsFinished(); ++round) {
            harness.Tick();
            for (const ConnectionId id : everyone) {
                const Json actions = harness.At(id).Actions();
                if (!actions.empty() && harness.At(id).ViewVersion() != harness.At(id).actedVersion) {
                    harness.At(id).actedVersion = harness.At(id).ViewVersion();
                    Json action = actions[0];
                    action["hintsAllowed"] = true;
                    harness.SendText(id, Format("{{\"v\":1,\"type\":\"action\",\"version\":{},\"hintsAllowed\":true,\"options\":{{\"hintsAllowed\":true}},\"action\":{}}}",
                                                harness.At(id).ViewVersion(), Dump(action)));
                }
            }
            if (round % 50 == 0) {
                for (const String& text : SettingAttempts(room, 3)) {
                    harness.SendText(everyone[static_cast<size_t>(round / 50) % everyone.size()], text);
                }
            }
        }
        EXPECT_GT(harness.Game()->GetStateVersion(), 20u) << "the game went on";
        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(harness.Game()->GetSeatView(seat).value()["hintsAllowed"], Json(false)) << "seat " << seat;
        }
        ExpectEveryViewSays(harness, everyone, false);
        ExpectJudgedClean(harness);
    }

}  // namespace BECore::Mahjong::Tests
