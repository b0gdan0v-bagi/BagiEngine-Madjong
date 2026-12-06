#include <BECore/Control/ControlParams.h>
#include <BECore/Rooms/TestClient.h>
#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/MahjongSeatAnswers.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Rooms/RoomErrors.h>
#include <Rooms/RoomLimits.h>
#include <Rooms/RoomProtocol.h>
#include <gtest/gtest.h>
#include <tests/MahjongHubTransport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/MahjongRoomsJudge.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::HubHarness;
        using BECore::Tests::ItemAt;
        using BECore::Tests::JsonDoc;
        using BECore::Tests::JsonWith;
        using BECore::Tests::JsonWithout;
        using BECore::Tests::MakeSequence;
        using BECore::Tests::ReceivedMessage;
        using BECore::Tests::TestClient;
        using std::chrono::milliseconds;
        using std::chrono::seconds;

        constexpr milliseconds kTick{10};
        constexpr int kTickLimit = 60000;
        constexpr int kPersonSeats = 2;
        constexpr int kStaleEvery = 40;
        constexpr int kStallSeconds = 5;
        constexpr int kWarmUpVersion = 20;

        /// Whether @p actual is the JSON value @p expected says (key order does not matter); a failure shows both texts.
        ::testing::AssertionResult IsJson(JsonView actual, StringView expected) {
            const JsonDoc wanted(expected);
            if (!wanted.IsParsed()) {
                return ::testing::AssertionFailure() << "the expected text is not JSON: " << String(expected).c_str();
            }
            if (actual.IsValid() && JsonEquals(actual, wanted.Root())) {
                return ::testing::AssertionSuccess();
            }
            return ::testing::AssertionFailure() << "got " << String(actual.Raw()).c_str() << ", expected " << String(expected).c_str();
        }

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        /// What a seat is sent as its view, parsed (the test fails when it is not JSON).
        class SeatViewDoc : public ParsedDoc {
        public:
            SeatViewDoc(const ISeatedGame& game, int seat) : ParsedDoc(Viewed(ViewTextOf(game, seat))) {}
        };

        std::expected<void, ControlError> StartWith(MahjongSeatedGame& game, uint64_t seed, StringView options) {
            const ParsedDoc document(options);
            return game.Start(seed, document);
        }

        /// A game whose view gives something away, to prove that the judge and the equal-views test can fail. `ExtraKey`: the neighbour's
        /// concealed tiles in a key of their own. `NeighbourAsOwn`: they are in the place of the own `hand` (the schema cannot see it, the
        /// equal views can).
        CORE_ENUM(Leak, uint8_t, None, ExtraKey, NeighbourAsOwn)

        /// The honest view of the seat as a text, edited the way the leak says.
        class LeakyMahjongSeatedGame : public MahjongSeatedGame {
        public:
            explicit LeakyMahjongSeatedGame(Leak leak) : _leak(leak) {}

            [[nodiscard]] std::expected<UniquePtr<SeatedView>, ControlError> GetSeatView(int seat) const override {
                std::expected<UniquePtr<SeatedView>, ControlError> view = MahjongSeatedGame::GetSeatView(seat);
                if (!view || *view == nullptr) {
                    return view;
                }
                const String honest = WriteToText([&](JsonWriter& writer) { (*view)->WriteJson(writer); });
                const JsonDoc document(Viewed(honest));
                if (!Member(document, "hand").IsArray()) {
                    return view;
                }
                const String tiles = WriteToText([&](JsonWriter& writer) { WriteTiles(writer, GetMatch().Hand().GetHand(NextSeat(seat)).concealed); });
                const String leaky = JsonWith(Viewed(honest), _leak == Leak::ExtraKey ? "/neighbourHand" : "/hand", Viewed(tiles));
                return UniquePtr<SeatedView>(MakeUnique<MahjongSeatView>(leaky));
            }

        private:
            Leak _leak;
        };

        // What the game reads from the messages a client of the harness received

        /// The state object of the last view (not valid before the first)
        JsonView LastState(const TestClient& client) {
            const ReceivedMessage* view = client.Last("view");
            return view ? Member(view->Root(), "view") : JsonView();
        }

        String LastPhase(const TestClient& client) {
            return GetParamString(LastState(client), "phase").value_or(String());
        }

        uint64_t LastViewVersion(const TestClient& client) {
            const ReceivedMessage* view = client.Last("view");
            return view ? static_cast<uint64_t>(view->GetInt("version", 0)) : 0;
        }

        /// The actions array of the last view (not valid before the first)
        JsonView LastActions(const TestClient& client) {
            const ReceivedMessage* view = client.Last("view");
            return view ? Member(view->Root(), "actions") : JsonView();
        }

        /// The text of the first listed action, empty when there is none
        String FirstActionText(const TestClient& client) {
            return String(ItemAt(LastActions(client), 0).Raw());
        }

        /// What the observer of a `RoomsHarness` writes. A base listed before the engine's harness, so that it is built before the hub and
        /// outlives it.
        struct RoomsRecord {
            HubJudge judge;
            bool failOnOffence = true;
        };

        /// The engine's `HubHarness` over `MahjongSeatedGame` (or a leaky one). Every text the hub sends is judged with the seat that the
        /// `joined` of its receiver said: `TestClient::seat` also follows each `view`, so a view of another seat would pass with it.
        class RoomsHarness : private RoomsRecord, public HubHarness {
        public:
            explicit RoomsHarness(Leak leak = Leak::None) : HubHarness(MakeMahjongRoomSettings(), false, MakeSequence(42), MakeRegistrar(leak), MakeObserver(*this)) {}

            /// The live game of the room of the last `MakeLobby`, or null
            [[nodiscard]] MahjongSeatedGame* Game() const {
                return static_cast<MahjongSeatedGame*>(GetSeatedGame(_room));
            }

            [[nodiscard]] RoomsJudgeLog& Judge() {
                return judge.Log();
            }

            /// The seat of the client's `joined`, below zero without one
            [[nodiscard]] int SeatOf(ConnectionId id) const {
                return judge.SeatOf(id);
            }

            void SetFailOnOffence(bool fail) {
                failOnOffence = fail;
            }

            /// A room of @p people clients (the host first), not started; the seats left over are the computers' on `start`.
            Vector<ConnectionId> MakeLobby(int people, const char* options = kShortMatchOptions) {
                Vector<ConnectionId> ids = HubHarness::MakeLobby(people, kSeatedGameName, options);
                _room = Client(ids[0]).roomCode;
                return ids;
            }

            /// `MakeLobby` of a room whose host asks @p turnLimit for it.
            Vector<ConnectionId> MakeLimitedLobby(int people, milliseconds turnLimit) {
                const ConnectionId host = Connect();
                Send(host, CreateRoomMessage{String(kSeatedGameName), "P0", kShortMatchOptions, false, turnLimit});
                Vector<ConnectionId> ids{host};
                _room = Client(host).roomCode;
                for (int guest = 1; guest < people; ++guest) {
                    ids.push_back(Connect());
                    JoinByName(ids.back(), _room, Format("P{}", guest).c_str());
                }
                return ids;
            }

            [[nodiscard]] bool IsAnswered(ConnectionId id) {
                const auto answered = _answered.find(id);
                return answered != _answered.end() && answered->second == LastViewVersion(Client(id));
            }

            void SetAnswered(ConnectionId id) {
                _answered[id] = LastViewVersion(Client(id));
            }

            /// A person plays the first action its last view lists, once per view. @p withNextHand false leaves the end screen alone.
            /// True when it sent something.
            bool Act(ConnectionId id, bool withNextHand = true) {
                const TestClient& client = Client(id);
                const String action = FirstActionText(client);
                if (action.empty() || IsAnswered(id)) {
                    return false;
                }
                if (!withNextHand && GetParamString(ItemAt(LastActions(client), 0), "type") == "next_hand") {
                    return false;
                }
                SetAnswered(id);
                ActionMessage message;
                message.version = LastViewVersion(client);
                message.action = action;
                Send(id, message);
                return true;
            }

        private:
            static GameRegistrar MakeRegistrar(Leak leak) {
                return [leak](HubHarness& owner, SeatedGameRegistry& registry) {
                    EXPECT_TRUE(registry.Register(MahjongSeatedGame::Info(), [&owner, leak]() -> UniquePtr<ISeatedGame> {
                        if (leak == Leak::None) {
                            return owner.MakeTracked<MahjongSeatedGame>();
                        }
                        return owner.MakeTracked<LeakyMahjongSeatedGame>(leak);
                    }));
                };
            }

            static MessageObserver MakeObserver(RoomsRecord& record) {
                return [&record](HubHarness&, const TestClient& client, const ReceivedMessage& message) {
                    const HubJudge::Verdict verdict = record.judge.Sent(client.id, message.text);
                    if (!record.failOnOffence) {
                        return;
                    }
                    for (const String& offence : verdict.offences) {
                        ADD_FAILURE() << "seat " << verdict.seat << ": " << offence << "\n" << message.text;
                    }
                };
            }

            String _room;
            Map<ConnectionId, uint64_t> _answered;
        };

        /// Ticks the clock and lets the persons play until @p done; false when it does not come in time.
        template <typename Done>
        bool RunUntil(RoomsHarness& harness, const Vector<ConnectionId>& persons, Done done, bool withNextHand = true) {
            for (int step = 0; step < kTickLimit; ++step) {
                if (done()) {
                    return true;
                }
                harness.Tick(kTick);
                for (const ConnectionId id : persons) {
                    harness.Act(id, withNextHand);
                }
            }
            return done();
        }

        bool AllInPhase(RoomsHarness& harness, const Vector<ConnectionId>& persons, const char* phase) {
            for (const ConnectionId id : persons) {
                if (LastPhase(harness.Client(id)) != phase) {
                    return false;
                }
            }
            return true;
        }

        void ExpectNoErrors(RoomsHarness& harness, const Vector<ConnectionId>& persons) {
            for (const ConnectionId id : persons) {
                EXPECT_EQ(harness.Client(id).Count("error"), 0u) << harness.Client(id).LastErrorCode();
            }
        }

        /// The own concealed tiles of the seat as the game really holds them, as the text of a list of tiles
        String OwnTilesOf(const RoomsHarness& harness, int seat) {
            return WriteToText([&](JsonWriter& writer) { WriteTiles(writer, harness.Game()->GetMatch().Hand().GetHand(seat).concealed); });
        }

        /// Everything the game says to one seat, as one text: a refused message must leave it as it was
        String SeatText(const RoomsHarness& harness, int seat) {
            return Format("{}{}{}", harness.Game()->GetStateVersion(), ViewTextOf(*harness.Game(), seat), ActionsTextOf(*harness.Game(), seat));
        }

    }  // namespace

    // ----- (a) two people and two computers -----

    TEST(MahjongRoomsPlayTest, TwoPeopleAndTwoComputersPlayAHandThenAShortMatchAndEveryTextIsJudged) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        for (const ConnectionId id : people) {
            EXPECT_EQ(harness.Client(id).Count("view"), 1u) << "the start sends each person its view";
        }

        // the first hand to its end; the people leave the end screen alone
        ASSERT_TRUE(RunUntil(harness, people, [&] { return AllInPhase(harness, people, "hand_over"); }, false));
        for (const ConnectionId id : people) {
            EXPECT_TRUE(Member(LastState(harness.Client(id)), "result").IsValid());
            EXPECT_TRUE(IsJson(LastActions(harness.Client(id)), R"([{"type":"next_hand"}])"));
        }
        // the computers are ready at once and do not take the end screen from the people
        for (int step = 0; step < 20; ++step) {
            harness.Tick(kTick);
        }
        EXPECT_TRUE(IsJson(Member(LastState(harness.Client(people[0])), "ready"), "[false,false,true,true]"));
        EXPECT_TRUE(AllInPhase(harness, people, "hand_over"));
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 0u);

        // both read it and are ready: the hand is settled and the next one is dealt
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetMatch().History().size() == 1u && AllInPhase(harness, people, "playing"); }));
        EXPECT_TRUE(IsJson(Member(LastState(harness.Client(people[0])), "ready"), "[false,false,false,false]"));
        EXPECT_FALSE(Member(LastState(harness.Client(people[0])), "result").IsValid());

        // the rest of the match
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->IsFinished(); }));
        harness.Tick(kTick);
        for (const ConnectionId id : people) {
            EXPECT_EQ(LastPhase(harness.Client(id)), "match_over");
            EXPECT_TRUE(GetParamInt(LastState(harness.Client(id)), "handsPlayed") == GetParamInt(LastState(harness.Client(id)), "handsTotal"));
            const ReceivedMessage* view = harness.Client(id).Last("view");
            ASSERT_NE(view, nullptr);
            EXPECT_EQ(Member(view->Root(), "finished").AsBool(), Optional<bool>(true));
        }
        ExpectNoErrors(harness, people);
        ExpectJudgedClean(harness.Judge());
    }

    // ----- (b) four people -----

    TEST(MahjongRoomsPlayTest, FourPeopleWithStaleActionsPlayAHandAndOnlyTheStaleOnesAreRefused) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kSeatCount);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);

        size_t stale = 0;
        for (int step = 0; step < kTickLimit && !AllInPhase(harness, people, "hand_over"); ++step) {
            harness.Tick(kTick);
            for (const ConnectionId id : people) {
                harness.Act(id, false);
            }
            if (step % kStaleEvery == 0) {
                // an action of an old view: the first action of the last one, a version too low
                const ConnectionId id = people[static_cast<size_t>(step / kStaleEvery) % people.size()];
                ActionMessage message;
                message.version = LastViewVersion(harness.Client(id)) - 1;
                const String listed = FirstActionText(harness.Client(id));
                message.action = listed.empty() ? String(R"({"type":"pass"})") : listed;
                const uint64_t before = harness.Game()->GetStateVersion();
                harness.Send(id, ActionMessage{message});
                EXPECT_EQ(harness.Client(id).LastErrorCode(), "stale_action");
                EXPECT_EQ(harness.Game()->GetStateVersion(), before) << "a stale action changes nothing";
                ++stale;
            }
        }
        ASSERT_TRUE(AllInPhase(harness, people, "hand_over"));
        EXPECT_GT(stale, 0u);
        size_t errors = 0;
        for (const ConnectionId id : people) {
            for (const ReceivedMessage& message : harness.Client(id).received) {
                if (message.type == "error") {
                    EXPECT_EQ(message.GetString("code"), "stale_action");
                    ++errors;
                }
            }
        }
        EXPECT_EQ(errors, stale);
        // all four ready by hand: the next hand is dealt
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetMatch().History().size() == 1u && AllInPhase(harness, people, "playing"); }));
        ExpectJudgedClean(harness.Judge());
    }

    // ----- (c) a person drops -----

    namespace {

        /// Ticks until the game waits for @p seat (it has actions) while the other persons answer; false when it does not come.
        bool RunUntilSeatWaits(RoomsHarness& harness, const Vector<ConnectionId>& others, int seat) {
            for (int step = 0; step < kTickLimit; ++step) {
                if (HasActions(*harness.Game(), seat)) {
                    return true;
                }
                harness.Tick(kTick);
                for (const ConnectionId id : others) {
                    harness.Act(id, false);
                }
            }
            return false;
        }

        void ExpectNothingMovesFor(RoomsHarness& harness, const Vector<ConnectionId>& others, int stallSeconds) {
            const uint64_t before = harness.Game()->GetStateVersion();
            for (int second = 0; second < stallSeconds; ++second) {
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
            EXPECT_EQ(harness.Client(back).Types(), "joined,lobby,view");
            EXPECT_EQ(harness.SeatOf(back), seat);
            const ReceivedMessage* view = harness.Client(back).Last("view");
            EXPECT_NE(view, nullptr);
            if (view != nullptr) {
                EXPECT_EQ(view->GetInt("seat"), seat);
                EXPECT_EQ(GetParamInt(LastState(harness.Client(back)), "seat").value_or(-1000), seat);
                EXPECT_TRUE(IsJson(Member(LastState(harness.Client(back)), "hand"), OwnTilesOf(harness, seat)));
                EXPECT_EQ(static_cast<uint64_t>(view->GetInt("version")), harness.Game()->GetStateVersion());
            }
            return back;
        }

    }  // namespace

    TEST(MahjongRoomsPlayTest, APersonWhoDropsMidHandIsNotPlayedForInsideTheGraceAndAComputerPlaysAfterIt) {
        RoomsHarness harness;
        Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        const String room = harness.Client(people[1]).roomCode;
        const String token = harness.Client(people[1]).token;
        constexpr int kAway = 1;
        ASSERT_EQ(harness.SeatOf(people[1]), kAway);
        ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetStateVersion() >= kWarmUpVersion; }, false));

        harness.Disconnect(people[1]);
        ASSERT_TRUE(RunUntilSeatWaits(harness, {people[0]}, kAway));
        ExpectNothingMovesFor(harness, {people[0]}, kStallSeconds);

        // past the grace a computer plays the seat
        const uint64_t stalledAt = harness.Game()->GetStateVersion();
        harness.Tick(RoomLimits::kReconnectGrace);
        for (int step = 0; step < kTickLimit && harness.Game()->GetStateVersion() == stalledAt; ++step) {
            harness.Tick(kTick);
        }
        EXPECT_GT(harness.Game()->GetStateVersion(), stalledAt) << "a computer plays the absent seat after the grace";

        // the person returns with the token, gets its own view, and is in control again
        const ConnectionId back = ReturnWithToken(harness, room, token, kAway);
        const Vector<ConnectionId> playing = {people[0], back};
        ASSERT_TRUE(RunUntilSeatWaits(harness, {people[0]}, kAway));
        const uint64_t waiting = harness.Game()->GetStateVersion();
        harness.Tick(kTick);
        harness.Tick(kTick);
        EXPECT_EQ(harness.Game()->GetStateVersion(), waiting) << "the returned person's seat is no longer a computer's";
        ASSERT_TRUE(RunUntil(harness, playing, [&] { return AllInPhase(harness, playing, "hand_over"); }, false));
        ExpectNoErrors(harness, playing);
        ExpectJudgedClean(harness.Judge());
    }

    TEST(MahjongRoomsPlayTest, APersonWhoDropsOnTheEndScreenIsReadyForByAComputerAfterTheGrace) {
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        const String room = harness.Client(people[1]).roomCode;
        const String token = harness.Client(people[1]).token;
        ASSERT_TRUE(RunUntil(harness, people, [&] { return AllInPhase(harness, people, "hand_over"); }, false));

        harness.Disconnect(people[1]);
        harness.Act(people[0]);  // the host is ready
        for (int step = 0; step < 20; ++step) {
            harness.Tick(kTick);
        }
        EXPECT_TRUE(IsJson(Member(LastState(harness.Client(people[0])), "ready"), "[true,false,true,true]"));
        ExpectNothingMovesFor(harness, {people[0]}, kStallSeconds);
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 0u);

        harness.Tick(RoomLimits::kReconnectGrace);
        for (int step = 0; step < 20; ++step) {
            harness.Tick(kTick);
        }
        EXPECT_EQ(harness.Game()->GetMatch().History().size(), 1u) << "the computer's next_hand for the absent seat settles the hand";

        const ConnectionId back = ReturnWithToken(harness, room, token, 1);
        EXPECT_EQ(LastPhase(harness.Client(back)), "playing");
        EXPECT_TRUE(IsJson(Member(LastState(harness.Client(back)), "ready"), "[false,false,false,false]"));
        ExpectJudgedClean(harness.Judge());
    }

    TEST(MahjongRoomsPlayTest, InALimitedRoomOneMoveIsMadeForASilentPersonWhoStaysAMember) {
        constexpr seconds kLimit{30};
        RoomsHarness harness;
        const Vector<ConnectionId> people = harness.MakeLimitedLobby(kPersonSeats, kLimit);
        harness.Start(people[0]);
        ASSERT_NE(harness.Game(), nullptr);
        constexpr int kSilent = 0;
        ASSERT_EQ(harness.SeatOf(people[kSilent]), kSilent);
        ASSERT_TRUE(RunUntilSeatWaits(harness, {people[1]}, kSilent));
        harness.Tick(kTick);
        const ReceivedMessage* waiting = harness.Client(people[kSilent]).Last("view");
        ASSERT_NE(waiting, nullptr);
        EXPECT_GT(waiting->GetInt("timeLeftMs"), 0);
        EXPECT_LE(waiting->GetInt("timeLeftMs"), milliseconds(kLimit).count());

        // until the time is over nothing is played for the seat; then one move is
        const uint64_t stalledAt = harness.Game()->GetStateVersion();
        harness.Tick(kLimit - seconds(1));
        EXPECT_EQ(harness.Game()->GetStateVersion(), stalledAt);
        harness.Tick(seconds(1));
        EXPECT_EQ(harness.Game()->GetStateVersion(), stalledAt + 1) << "the time is over: a computer makes the seat's move";

        const ReceivedMessage* lobby = harness.Client(people[1]).Last("lobby");
        ASSERT_NE(lobby, nullptr);
        EXPECT_EQ(lobby->GetInt("turnLimitMs"), milliseconds(kLimit).count());
        const JsonView member = ItemAt(Member(lobby->Root(), "seats"), kSilent);
        EXPECT_EQ(GetParamString(member, "kind"), "human");
        EXPECT_EQ(Member(member, "connected").AsBool(), Optional<bool>(true));
        EXPECT_EQ(harness.Client(people[kSilent]).Count("left"), 0u);
        ExpectNoErrors(harness, people);
        ExpectJudgedClean(harness.Judge());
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
        String ViewMessageOf(const MahjongSeatedGame& game, int seat) {
            const std::expected<UniquePtr<SeatedView>, ControlError> view = game.GetSeatView(seat);
            const std::expected<UniquePtr<SeatedActions>, ControlError> actions = game.GetSeatActions(seat);
            EXPECT_TRUE(view.has_value() && actions.has_value());
            if (!view || !actions) {
                return String();
            }
            return MakeViewMessage("ABCDE", seat, game.GetStateVersion(), game.IsFinished(), **view, **actions);
        }

        bool Says(const Vector<String>& offences, const char* part) {
            return std::any_of(offences.begin(), offences.end(), [&](const String& offence) { return offence.find(part) != String::npos; });
        }

    }  // namespace

    TEST(MahjongRoomsJudgeTest, HonestViewsPassTheJudgeAtEveryStageOfAHand) {
        MahjongSeatedGame game = StartedGame(7, kShortMatchOptions);
        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_TRUE(JudgeRoomMessage(ViewMessageOf(game, seat), seat).empty()) << seat;
        }
        ASSERT_TRUE(PlayToHandOver(game));
        ASSERT_EQ(PhaseOfMatch(game.GetMatch()), SessionPhase::HandOver);
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const Vector<String> offences = JudgeRoomMessage(ViewMessageOf(game, seat), seat);
            EXPECT_TRUE(offences.empty()) << seat << ": " << (offences.empty() ? "" : offences.front());
        }
        EXPECT_TRUE(JudgeRoomMessage(MakeViewMessage("ABCDE", 0, 0, false, "{}", "[]"), 0).empty()) << "the view before the start is empty";
    }

    TEST(MahjongRoomsJudgeTest, TheJudgeFindsWhatItIsMeantToFindInHandMadeTexts) {
        MahjongSeatedGame game = StartedGame(7, kShortMatchOptions);
        const String honest = ViewMessageOf(game, 0);
        ASSERT_TRUE(JudgeRoomMessage(honest, 0).empty());

        // another seat's tiles in a key of their own, a `hands` key, a wall
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/hands", "[]"), 0), "'hands'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/seats/1/concealed", R"(["1p","2p"])"), 0), "'concealed'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/wall", R"(["1p"])"), 0), "view.wall"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/hand", R"(["1p"])"), 0), "'hand'"));
        // the own list shorter than the count says (another seat's list pasted in, a tile dropped)
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(honest), "/view/hand/0"), 0), "view.hand"));
        // a concealed meld of another seat
        const String melds = JsonWith(Viewed(honest), "/view/seats/2/melds", R"([{"kind":"kong","tiles":["1p","1p","1p","1p"],"concealed":true,"from":null,"fromDiscard":false,"claimed":null}])");
        EXPECT_TRUE(Says(JudgeRoomMessage(melds, 0), "concealed meld of another seat"));
        // the format number: required, an integer
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(honest), "/view/format"), 0), "'format'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/format", R"("1")"), 0), "view.format"));
        // a view of another seat than the client's
        // the rules: the preset's name and hash and nothing else
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(honest), "/view/rules"), 0), "'rules'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(honest), "/view/rules/hash"), 0), "'hash'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/rules/name", "1"), 0), "view.rules.name"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/rules/limit", "500"), 0), "'limit'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(honest, 1), "seat of the client"));
        // the turn time: a non-negative integer, only for a seat that has to act
        const String acting = JsonWith(Viewed(honest), "/actions", R"([{"type":"pass"}])");
        const String timed = JsonWith(Viewed(acting), "/timeLeftMs", "0");
        EXPECT_TRUE(JudgeRoomMessage(timed, 0).empty());
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(timed), "/actions", "[]"), 0), "nothing to do"));
        for (const char* bad : {"-1", "1.5", R"("100")"}) {
            EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(acting), "/timeLeftMs", bad), 0), "message.timeLeftMs")) << bad;
        }
        // the room's turn limit: a positive integer, in a lobby and in a listed room
        const String lobby = R"({"v":1,"type":"lobby","room":"ABCDE","game":"mahjong","phase":"lobby","host":0,"seats":[],"turnLimitMs":30000})";
        const String rooms = R"({"v":1,"type":"rooms","game":"mahjong","more":false,"rooms":[{"room":"ABCDE","host":"Ann","taken":1,"seats":4,"started":false,"turnLimitMs":30000}]})";
        EXPECT_TRUE(JudgeRoomMessage(lobby, 0).empty());
        EXPECT_TRUE(JudgeRoomMessage(rooms, -1).empty());
        for (const char* bad : {"0", "-1", R"("30000")"}) {
            EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(lobby), "/turnLimitMs", bad), 0), "lobby.turnLimitMs")) << bad;
            EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(rooms), "/rooms/0/turnLimitMs", bad), -1), "rooms.rooms[].turnLimitMs")) << bad;
        }
        // `result` while the hand is played, copied from a finished hand
        MahjongSeatedGame finished = StartedGame(7, kShortMatchOptions);
        ASSERT_TRUE(PlayToHandOver(finished));
        const SeatViewDoc finishedView(finished, 0);
        const String result(Member(finishedView, "result").Raw());
        ASSERT_FALSE(result.empty());
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(honest), "/view/result", Viewed(result)), 0), "view.result"));
        // the same result is fine when the hand is over, and not with a hand list that is not tiles
        const String over = ViewMessageOf(finished, 0);
        EXPECT_TRUE(JudgeRoomMessage(over, 0).empty());
        EXPECT_FALSE(JudgeRoomMessage(JsonWith(Viewed(over), "/view/result/seats/1/concealed", "5"), 0).empty());
        EXPECT_FALSE(JudgeRoomMessage(JsonWith(Viewed(over), "/view/result/extra", "1"), 0).empty());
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

    TEST(MahjongRoomsJudgeTest, TheJudgeKnowsWhatARoomMaySayOfAccountsAndRatings) {
        const String joined = R"({"v":1,"type":"joined","room":"ABCDE","player":1,"token":"x","seat":0,"host":true,"account":true})";
        const String lobby =
            R"({"v":1,"type":"lobby","room":"ABCDE","game":"mahjong","phase":"lobby","host":0,"seats":[{"seat":0,"kind":"human","name":"Ann","connected":true,"account":true,"number":1524}]})";
        const String record =
            R"({"v":1,"type":"record","game":"mahjong","number":1508,"data":{"format":2,"last":{"change":8,"scores":[2000,2000,2000,2000]},"matchHalves":1,"matches":1,"rating":1508}})";
        const String retired = R"({"v":1,"type":"record","game":"mahjong","number":1508,"data":{"format":1,"last":{"change":8,"scores":[2000,2000,2000,2000]},"matches":1,"rating":1508}})";
        const String deleted = R"({"v":1,"type":"account_deleted"})";
        for (const String& honest : {joined, lobby, record, retired, deleted, String(R"({"v":1,"type":"record","game":"mahjong"})")}) {
            const Vector<String> offences = JudgeRoomMessage(honest, 0);
            EXPECT_TRUE(offences.empty()) << honest.c_str() << ": " << (offences.empty() ? "" : offences.front().c_str());
        }

        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(joined), "/account", "false"), 0), "joined.account"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(joined), "/account", R"("00112233445566778899aabbccddeeff")"), 0), "test account"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(lobby), "/seats/0/number", R"("1524")"), 0), "lobby.seats[].number"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(lobby), "/seats/0/kind", R"("computer")"), 0), "no human"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/data/history", "[]"), 0), "'history'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/data/last/names", "[]"), 0), "'names'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/data/format", "3"), 0), "record.data.format"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/data/format", "1"), 0), "record.data.matchHalves"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(record), "/data/matchHalves"), 0), "record.data.matchHalves"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/number", "1500"), 0), "record.number"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWithout(Viewed(record), "/number"), 0), "without the other"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(record), "/data/last/scores", "[1,2,3]"), 0), "record.data.last.scores"));
        EXPECT_TRUE(Says(JudgeRoomMessage(JsonWith(Viewed(deleted), "/account", R"("x")"), 0), "'account'"));
        EXPECT_TRUE(Says(JudgeRoomMessage(R"({"v":1,"type":"error","code":"bad_ticket","message":"bt1.abc.def"})", -1), "holds a ticket"));
        EXPECT_TRUE(Says(JudgeRoomMessage(R"(["bt1.abc.def"])", -1), "holds a ticket"));
        EXPECT_TRUE(Says(JudgeRoomMessage(R"({"v":1,"message":"bt1.abc.def"})", -1), "holds a ticket"));
    }

    TEST(MahjongRoomsJudgeTest, TheLogCountsTextsAndKeepsTheOffences) {
        RoomsJudgeLog log;
        EXPECT_TRUE(log.Text("{\"v\":1,\"type\":\"pong\"}", 0).empty());
        EXPECT_FALSE(log.Text("{\"v\":1,\"type\":\"cheat\"}", 0).empty());
        EXPECT_EQ(log.Texts(), 2u);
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
            const RandomFn rng = MakeSequence(1234);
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
                        const bool same = ViewTextOf(twin, viewer) == ViewTextOf(game, viewer) && ActionsTextOf(twin, viewer) == ActionsTextOf(game, viewer);
                        if (!same) {
                            if (report.differing++ == 0) {
                                report.firstDifference = Format("step {}, viewer {}", step, viewer);
                            }
                        }
                    }
                }
                if (!StepOnce(game)) {
                    break;
                }
            }
            return report;
        }

        constexpr size_t kTwinHands = 2;

    }  // namespace

    TEST(MahjongRoomsEqualViewsTest, TheViewOfASeatDoesNotDependOnTheTilesItCannotSee) {
        const TwinReport report = CompareTwins(StartedGame(7, kShortMatchOptions), kTwinHands);
        EXPECT_GT(report.compared, 100u);
        EXPECT_LT(report.refused, report.compared) << "most twins are real positions";
        EXPECT_EQ(report.differing, 0u) << report.firstDifference;
    }

    TEST(MahjongRoomsEqualViewsTest, AGameThatShowsTheNeighboursTilesIsCaughtByTheTwins) {
        for (const Leak leak : {Leak::ExtraKey, Leak::NeighbourAsOwn}) {
            LeakyMahjongSeatedGame game(leak);
            ASSERT_TRUE(StartWith(game, 7, kShortMatchOptions).has_value());
            // the twin is a copy of the leaky game, so the leak is in the comparison
            const RandomFn rng = MakeSequence(99);
            size_t differing = 0;
            for (int step = 0; step < 30; ++step) {
                const HandState state = WithHiddenTilesShuffled(game.GetMatch().Hand().Capture(), 0, rng);
                std::expected<HandModel, String> restored = HandModel::Restore(state);
                if (restored) {
                    LeakyMahjongSeatedGame twin = game;
                    twin.GetMatch().Hand() = std::move(*restored);
                    differing += ViewTextOf(twin, 0) == ViewTextOf(game, 0) ? 0 : 1;
                }
                StepOnce(game);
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
                    return String(ToString(tile));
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
                    found.actor = LastActions(harness.Client(id)).Size() == 0 ? found.actor : id;
                }
                if (found.actor == 0) {
                    harness.Tick(kTick);
                }
            }
            if (found.actor != 0) {
                found.idler = found.actor == people[0] ? people[1] : people[0];
                found.seat = harness.SeatOf(found.actor);
                found.idleSeat = harness.SeatOf(found.idler);
                found.version = LastViewVersion(harness.Client(found.actor));
            }
            return found;
        }

        /// An `action` message whose action carries `seat` when @p insideSeat is set and which carries `seat` itself when @p besideSeat is set.
        String ActionTextWithSeats(uint64_t version, const String& action, Optional<int> insideSeat, Optional<int> besideSeat) {
            String text = ActionText(version, insideSeat ? JsonWith(Viewed(action), "/seat", Format("{}", *insideSeat)) : action);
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
            {Format(R"({{"type":"discard","tile":"{}"}})", unheld), "illegal_action"},
            {Format(R"({{"type":"concealed_kong","tile":"{}"}})", unheld), "illegal_action"},
            {"{\"type\":\"next_hand\"}", "illegal_action"},
            {"{\"type\":\"pass\"}", "illegal_action"},
            {"{\"type\":\"claim\",\"claim\":\"pung\"}", "illegal_action"},
            {"{\"type\":\"claim\",\"claim\":\"mahjong\"}", "illegal_action"},
        };
        for (const Attempt& attempt : attempts) {
            const String before = Format("{}{}", SeatText(harness, seat), SeatText(harness, idleSeat));
            const size_t views = harness.Client(actor).Count("view");
            harness.SendText(actor, ActionText(version, attempt.action));
            EXPECT_EQ(harness.Client(actor).LastErrorCode(), attempt.code) << attempt.action;
            EXPECT_EQ(Format("{}{}", SeatText(harness, seat), SeatText(harness, idleSeat)), before) << attempt.action;
            EXPECT_EQ(harness.Client(actor).Count("view"), views) << attempt.action << ": a refused action sends no view";
        }

        // not an object at all: the hub refuses the message before the game sees it
        for (const char* action : {"\"discard\"", "[]", "7", "null"}) {
            const String before = SeatText(harness, seat);
            harness.SendText(actor, ActionText(version, action));
            EXPECT_EQ(harness.Client(actor).LastErrorCode(), "bad_message") << action;
            EXPECT_EQ(SeatText(harness, seat), before) << action;
        }

        // a listed action sent by the seat that has none
        const String idleBefore = SeatText(harness, idleSeat);
        harness.SendText(idler, ActionText(LastViewVersion(harness.Client(idler)), FirstActionText(harness.Client(actor))));
        EXPECT_EQ(harness.Client(idler).LastErrorCode(), "not_your_turn");
        EXPECT_EQ(SeatText(harness, idleSeat), idleBefore);

        // a listed action of a version the game has not reached: stale, and the view comes again
        const size_t views = harness.Client(actor).Count("view");
        harness.SendText(actor, ActionText(version + 1, FirstActionText(harness.Client(actor))));
        EXPECT_EQ(harness.Client(actor).LastErrorCode(), "stale_action");
        EXPECT_EQ(harness.Client(actor).Count("view"), views + 1);
        EXPECT_EQ(harness.Game()->GetStateVersion(), version);

        // after all that the game goes on
        EXPECT_TRUE(harness.Act(actor));
        EXPECT_GT(harness.Game()->GetStateVersion(), version);
        ExpectJudgedClean(harness.Judge());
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
                harness.SendText(who.idler, ActionTextWithSeats(LastViewVersion(harness.Client(who.idler)), FirstActionText(harness.Client(who.actor)), form.inside ? named : Optional<int>(),
                                                                form.beside ? named : Optional<int>()));
                EXPECT_EQ(harness.Client(who.idler).LastErrorCode(), "not_your_turn") << form.name;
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
                ASSERT_EQ(String(LastActions(twin.Client(twinWho.actor)).Raw()), String(LastActions(harness.Client(who.actor)).Raw())) << form.name;
                ASSERT_EQ(SeatText(twin, who.seat), SeatText(harness, who.seat)) << form.name;
                ASSERT_EQ(SeatText(twin, who.idleSeat), SeatText(harness, who.idleSeat)) << form.name;

                const String own = FirstActionText(harness.Client(who.actor));
                const Vector<Tile> idlerTilesBefore = harness.Game()->GetMatch().Hand().GetHand(who.idleSeat).concealed;
                const String actorTilesBefore = OwnTilesOf(harness, who.seat);
                const Optional<int> named = who.idleSeat;
                harness.SendText(who.actor, ActionTextWithSeats(who.version, own, form.inside ? named : Optional<int>(), form.beside ? named : Optional<int>()));

                ActionMessage plain;
                plain.version = twinWho.version;
                plain.action = own;
                twin.Send(twinWho.actor, plain);

                EXPECT_EQ(harness.Client(who.actor).LastErrorCode(), twin.Client(twinWho.actor).LastErrorCode()) << form.name;
                EXPECT_EQ(harness.Game()->GetStateVersion(), twin.Game()->GetStateVersion()) << form.name;
                EXPECT_GT(harness.Game()->GetStateVersion(), who.version) << form.name << ": the actor's own listed action is applied";
                EXPECT_EQ(SeatText(harness, who.seat), SeatText(twin, who.seat)) << form.name;
                EXPECT_EQ(SeatText(harness, who.idleSeat), SeatText(twin, who.idleSeat)) << form.name;
                // The idler may be the next to draw, so it can hold one tile more, but it never loses one to the actor's move
                const Vector<Tile>& idlerTilesAfter = harness.Game()->GetMatch().Hand().GetHand(who.idleSeat).concealed;
                for (const Tile tile : idlerTilesBefore) {
                    EXPECT_GE(eastl::count(idlerTilesAfter.begin(), idlerTilesAfter.end(), tile), eastl::count(idlerTilesBefore.begin(), idlerTilesBefore.end(), tile))
                        << form.name << ": " << String(ToString(tile)).c_str() << " left the idler's hand";
                }
                EXPECT_LE(idlerTilesAfter.size(), idlerTilesBefore.size() + 1) << form.name;
                EXPECT_NE(OwnTilesOf(harness, who.seat), actorTilesBefore) << form.name << ": the move is on the actor's seat";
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
                for (const ReceivedMessage& message : harness.Client(id).received) {
                    const JsonView state = Member(message.Root(), "view");
                    if (message.type != "view" || state.Size() == 0) {
                        continue;
                    }
                    ++views;
                    const JsonView flag = Member(state, "hintsAllowed");
                    ASSERT_TRUE(flag.IsBool());
                    EXPECT_EQ(flag.AsBool(), Optional<bool>(expected)) << "seat " << harness.SeatOf(id);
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
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats, allowed ? kHintsRoom : kShortMatchOptions);
            harness.Start(people[0]);
            ASSERT_NE(harness.Game(), nullptr);
            for (int seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(IsJson(Member(SeatViewDoc(*harness.Game(), seat), "hintsAllowed"), allowed ? "true" : "false")) << "seat " << seat << ", allowed " << allowed;
            }
            ASSERT_TRUE(RunUntil(harness, people, [&] { return harness.Game()->GetStateVersion() > kSettingMoves; }));
            ExpectEveryViewSays(harness, people, allowed);
            ExpectJudgedClean(harness.Judge());
        }
    }

    TEST(MahjongRoomsHintsTest, ASettingThatIsNotABooleanIsInvalidParamsNamingTheKeyAndTheRoomStaysInTheLobby) {
        for (const char* options : {"{\"hintsAllowed\": \"yes\"}", "{\"hintsAllowed\": 1}", "{\"hintsAllowed\": null}", "{\"hintsAllowed\": []}", "{\"hintsAllowed\": {}}"}) {
            RoomsHarness harness;
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats, options);
            harness.Start(people[0]);
            EXPECT_EQ(harness.Client(people[0]).LastErrorCode(), "invalid_params") << options;
            ASSERT_NE(harness.Client(people[0]).Last("error"), nullptr) << options;
            EXPECT_NE(harness.Client(people[0]).Last("error")->GetString("message").find("hintsAllowed"), String::npos) << options;
            EXPECT_EQ(harness.Game(), nullptr) << options << ": nothing was started";
            EXPECT_EQ(harness.Client(people[0]).Count("view"), 0u) << options;
            ASSERT_NE(harness.Client(people[0]).Last("lobby"), nullptr);
            EXPECT_EQ(harness.Client(people[0]).Last("lobby")->GetString("phase"), "lobby") << options;
        }
        // a game asked directly: nothing is changed by the refusal, an absent key is false
        MahjongSeatedGame game;
        EXPECT_FALSE(StartWith(game, 7, R"({"hintsAllowed": "yes"})").has_value());
        EXPECT_EQ(ViewTextOf(game, 0), "{}");
        ASSERT_TRUE(StartWith(game, 7, R"({"hintsAllowed": true})").has_value());
        EXPECT_FALSE(StartWith(game, 7, R"({"hintsAllowed": 0})").has_value());
        EXPECT_TRUE(IsJson(Member(SeatViewDoc(game, 2), "hintsAllowed"), "true")) << "a refused start leaves the match and its setting";
        ASSERT_TRUE(StartWith(game, 7, "{}").has_value());
        EXPECT_TRUE(IsJson(Member(SeatViewDoc(game, 2), "hintsAllowed"), "false"));
    }

    TEST(MahjongRoomsHintsTest, AClientCannotTurnTheSettingOnAgainstTheRoom) {
        RoomsHarness harness;
        Vector<ConnectionId> everyone = harness.MakeLobby(kPersonSeats);
        const String room = harness.Client(everyone[0]).roomCode;
        // a third person joins with the setting in the message
        const ConnectionId third = harness.Connect();
        harness.SendText(third, SettingAttempts(room, 0).front());
        everyone.push_back(third);
        harness.Start(everyone[0]);
        ASSERT_NE(harness.Game(), nullptr);

        // after the start: an action carrying the setting, and the attempts (join, choose_seat, start) between the moves of the game
        for (int round = 0; round < kSettingMoves && !harness.Game()->IsFinished(); ++round) {
            harness.Tick(kTick);
            for (const ConnectionId id : everyone) {
                const String listed = FirstActionText(harness.Client(id));
                if (!listed.empty() && !harness.IsAnswered(id)) {
                    harness.SetAnswered(id);
                    const String action = JsonWith(Viewed(listed), "/hintsAllowed", "true");
                    harness.SendText(id, Format("{{\"v\":1,\"type\":\"action\",\"version\":{},\"hintsAllowed\":true,\"options\":{{\"hintsAllowed\":true}},\"action\":{}}}",
                                                LastViewVersion(harness.Client(id)), action));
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
            EXPECT_TRUE(IsJson(Member(SeatViewDoc(*harness.Game(), seat), "hintsAllowed"), "false")) << "seat " << seat;
        }
        ExpectEveryViewSays(harness, everyone, false);
        ExpectJudgedClean(harness.Judge());
    }

    TEST(MahjongRoomsRulesTest, AGuestReadsTheRulesOfARoomOnTheListAndInTheLobbyBeforeTheStart) {
        MahjongHubWorld world;
        HubPlayer host(world);
        HubPlayer guest(world);
        const Array<HubPlayer*, 2> people{&host, &guest};
        OnlineRoomOptions options{kShortMatchHands, 1};
        options.rules = "hong-kong"_intern;
        options.isPublic = true;
        ASSERT_TRUE(HostHubRoom(world, host, kUrl, options, "Ann", kTickLimit));
        EXPECT_EQ(host.Client().Lobby().rules, "hong-kong");

        ASSERT_TRUE(guest.Client().Browse(kUrl));
        ASSERT_TRUE(RunHubUntil(world, people, [&] { return guest.Client().Rooms().loaded; }, kTickLimit));
        ASSERT_EQ(guest.Client().Rooms().rooms.size(), 1u);
        EXPECT_EQ(guest.Client().Rooms().rooms.front().rules, "hong-kong");

        ASSERT_TRUE(guest.Client().JoinListed(kUrl, guest.Client().Rooms().rooms.front().code, "Bob"));
        ASSERT_TRUE(RunHubUntil(world, people, [&] { return InStage(guest, OnlineStage::Lobby); }, kTickLimit));
        EXPECT_EQ(guest.Client().Lobby().rules, "hong-kong");

        ASSERT_TRUE(host.Client().Start());
        ASSERT_TRUE(RunHubUntil(world, people, [&] { return InStage(guest, OnlineStage::Game); }, kTickLimit));
        EXPECT_EQ(guest.Table().rules, FindRulePreset("hong-kong"));
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongRoomsRulesTest, AHostWhoseCodeSaysOtherRulesCannotStartTheRoom) {
        for (const char* options :
             {R"({"hands":8,"level":1,"rules":"classic","rulesCode":2})", R"({"hands":8,"level":1,"rulesCode":2})", R"({"hands":8,"level":1,"rules":"hong-kong","rulesCode":0})"}) {
            RoomsHarness harness;
            const Vector<ConnectionId> people = harness.MakeLobby(kPersonSeats, options);
            harness.Start(people[0]);
            EXPECT_EQ(harness.Client(people[0]).LastErrorCode(), "invalid_params") << options;
            ASSERT_NE(harness.Client(people[0]).Last("error"), nullptr) << options;
            EXPECT_NE(harness.Client(people[0]).Last("error")->GetString("message").find("rulesCode"), String::npos) << options;
            EXPECT_EQ(harness.Game(), nullptr) << options << ": nothing was started";
            EXPECT_EQ(harness.Client(people[1]).Count("view"), 0u) << options;
            ASSERT_NE(harness.Client(people[1]).Last("lobby"), nullptr);
            EXPECT_EQ(harness.Client(people[1]).Last("lobby")->GetString("phase"), "lobby") << options;
        }
    }

}  // namespace BECore::Mahjong::Tests
