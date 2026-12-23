#include <BECore/Rooms/FakeRoomTransport.h>
#include <BECore/Rooms/ManualClock.h>
#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Common/Require.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineClient.h>
#include <Mahjong/Online/OnlineSession.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Rooms/RoomErrors.h>
#include <gtest/gtest.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::FakeLink;
        using BECore::Tests::FakeTransports;
        using BECore::Tests::ItemAt;
        using BECore::Tests::JsonWith;
        using BECore::Tests::JsonWithout;
        using BECore::Tests::ManualClock;
        using BECore::Tests::Require;
        using std::chrono::milliseconds;

        constexpr StringView kUrl = "ws://127.0.0.1:9000";
        constexpr StringView kRoom = "ABCDE";
        constexpr StringView kToken = "00112233445566778899aabbccddeeff";
        constexpr uint64_t kSeed = 23;
        constexpr milliseconds kBackoff(100);
        constexpr milliseconds kGiveUp(5000);
        constexpr int kOtherFormat = kOnlineViewFormat + 1;

        constexpr StringView kHintsAllowed = R"({"hands":8,"hintsAllowed":true,"level":1})";

        /// The message that brings @p seat the view text @p view and the actions @p game lists for it.
        String ViewMessage(const MahjongSeatedGame& game, int seat, StringView view, uint64_t version) {
            return MakeViewMessage(kRoom, seat, version, false, view, ActionsTextOf(game, seat));
        }

        String ViewText(const MahjongSeatedGame& game, int seat) {
            return ViewMessage(game, seat, ViewTextOf(game, seat), game.GetStateVersion());
        }

        /// The text of the @p index-th action the game lists for @p seat.
        String ListedActionText(const MahjongSeatedGame& game, int seat, size_t index = 0) {
            const BECore::Tests::JsonDoc listed(ActionsTextOf(game, seat));
            return String(ItemAt(listed, index).Raw());
        }

        /// Public options from which a client learns no rules.
        constexpr StringView kOptionsThatSayNoRules[] = {"", R"({"hands":8})", R"({"rulesCode":-1})", R"({"rulesCode":7})", R"({"rulesCode":4294967298})", R"({"rulesCode":true})"};

        String LobbyText(int hostSeat, const Vector<LobbySeat>& seats, RoomPhase phase = RoomPhase::Lobby, StringView options = {}, milliseconds turnLimit = {}) {
            LobbySnapshot lobby;
            lobby.room = kRoom;
            lobby.game = kSeatedGameName;
            lobby.phase = phase;
            lobby.hostSeat = hostSeat;
            lobby.seats = seats;
            lobby.options = options;
            lobby.turnLimit = turnLimit;
            return MakeLobbyMessage(lobby);
        }

        Vector<LobbySeat> HostAlone() {
            return {{0, BECore::SeatKind::Human, "Ann", true}, {1, BECore::SeatKind::Empty, {}, false}, {2, BECore::SeatKind::Empty, {}, false}, {3, BECore::SeatKind::Empty, {}, false}};
        }

        Vector<LobbySeat> AnnAndBob() {
            return {{0, BECore::SeatKind::Human, "Ann", true}, {1, BECore::SeatKind::Human, "Bob", true}, {2, BECore::SeatKind::Computer, {}, false}, {3, BECore::SeatKind::Computer, {}, false}};
        }

        class MahjongOnlineClientTest : public ::testing::Test {
        protected:
            MahjongOnlineClientTest() {
                MakeClient();
            }

            void MakeClient() {
                RoomClientSettings settings;
                settings.transportFactory = _transports.Factory();
                settings.pingInterval = milliseconds(0);
                settings.silenceLimit = milliseconds(0);
                settings.backoffStart = kBackoff;
                settings.backoffMax = kBackoff;
                settings.reconnectGiveUp = kGiveUp;
                _client = MakeUnique<OnlineClient>(eastl::move(settings));
            }

            void Pump() {
                _client->Update(_clock.Now());
            }

            void Advance(milliseconds step) {
                _clock.Advance(step);
                Pump();
            }

            FakeLink& Link() {
                return Require(_transports.Count() > 0 ? &_transports.Last() : nullptr);
            }

            void Receive(StringView text) {
                Link().PushText(text);
                Pump();
            }

            void ReceiveError(StringView code, StringView ref) {
                Receive(MakeErrorMessage(code, "text of the server", ref));
            }

            /// Host a room: connected, told the room, alone in the lobby on seat 0.
            void EnterAsHost() {
                ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
                Link().PushOpened();
                Pump();
                Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
                Link().PushText(LobbyText(0, HostAlone()));
                Pump();
            }

            /// Host, start with Ann and Bob and two computers, and see the first view of seat 0.
            void EnterAGame(const MahjongSeatedGame& game) {
                ASSERT_NO_FATAL_FAILURE(EnterAsHost());
                ASSERT_EQ(_client->Stage(), OnlineStage::Lobby);
                Link().PushText(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
                Link().PushText(ViewText(game, 0));
                Pump();
                ASSERT_EQ(_client->Stage(), OnlineStage::Game);
            }

            /// The message the client sent as number @p index, parsed.
            template <typename T>
            T Sent(size_t index) {
                if (index >= Link().sent.size()) {
                    ADD_FAILURE() << "the client sent no message " << index;
                    return T();
                }
                auto parsed = Link().ParseSent(index);
                EXPECT_TRUE(parsed.has_value());
                const T* message = parsed ? std::get_if<T>(&*parsed) : nullptr;
                EXPECT_NE(message, nullptr);
                return message != nullptr ? *message : T();
            }

            ManualClock _clock;
            FakeTransports _transports;
            UniquePtr<OnlineClient> _client;
        };

        const char* KeyOf(const OnlineClient& client) {
            return client.Notice().key.data();
        }

    }  // namespace

    // ---- Host and Join ------------------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, AFreshClientIsIdleWithNothingToShow) {
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_client->HasTable());
        EXPECT_EQ(_client->Notice().serial, 0u);
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
        EXPECT_EQ(_client->SessionRevision(), 0u);
        EXPECT_TRUE(_client->Lobby().room.empty());
    }

    TEST_F(MahjongOnlineClientTest, HostCreatesTheRoomAndTheHostAloneSeesThreeEmptySeats) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
        EXPECT_EQ(_client->Stage(), OnlineStage::Connecting);
        Link().PushOpened();
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Connecting);

        ASSERT_EQ(Link().sent.size(), 1u);
        const CreateRoomMessage create = Sent<CreateRoomMessage>(0);
        EXPECT_EQ(create.game, kSeatedGameName);
        EXPECT_EQ(create.name, "Ann");
        const ParsedDoc options(create.options);
        EXPECT_EQ(Member(options, "hands").AsInt64(), Optional<int64_t>(8));
        EXPECT_EQ(Member(options, "level").AsInt64(), Optional<int64_t>(1));

        const uint64_t before = _client->Version();
        Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
        Link().PushText(LobbyText(0, HostAlone()));
        Pump();

        EXPECT_GT(_client->Version(), before);
        EXPECT_EQ(_client->Stage(), OnlineStage::Lobby);
        EXPECT_EQ(_client->Room(), kRoom);
        EXPECT_EQ(_client->Seat(), 0);
        EXPECT_TRUE(_client->IsHost());
        const OnlineLobby& lobby = _client->Lobby();
        EXPECT_EQ(lobby.room, kRoom);
        EXPECT_EQ(lobby.phase, RoomPhase::Lobby);
        EXPECT_TRUE(lobby.canStart);
        EXPECT_EQ(lobby.humans, 1);
        EXPECT_EQ(lobby.seats[0].kind, BECore::SeatKind::Human);
        EXPECT_EQ(lobby.seats[0].name, "Ann");
        EXPECT_TRUE(lobby.seats[0].mine);
        EXPECT_TRUE(lobby.seats[0].host);
        EXPECT_FALSE(lobby.seats[0].away);
        for (int seat = 1; seat < kSeatCount; ++seat) {
            EXPECT_EQ(lobby.seats[static_cast<size_t>(seat)].kind, BECore::SeatKind::Empty) << seat;
            EXPECT_TRUE(_client->CanChoose(seat)) << seat;
        }
        EXPECT_FALSE(_client->CanChoose(0));
        EXPECT_EQ(_client->SessionToKeep().room, kRoom);
        EXPECT_EQ(_client->SessionToKeep().token, kToken);
        EXPECT_EQ(_client->SessionToKeep().url, kUrl);
        EXPECT_EQ(_client->SessionRevision(), 1u);
    }

    TEST_F(MahjongOnlineClientTest, HostSendsTheHintsChoiceAsABoolean) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1, true}));
        Link().PushOpened();
        Pump();
        const CreateRoomMessage create = Sent<CreateRoomMessage>(0);
        const ParsedDoc options(create.options);
        const JsonView flag = Member(options, "hintsAllowed");
        ASSERT_TRUE(flag.IsValid());
        EXPECT_TRUE(flag.IsBool());
        EXPECT_EQ(flag.AsBool(), Optional<bool>(true));
        EXPECT_EQ(Member(options, "hands").AsInt64(), Optional<int64_t>(8));
    }

    TEST_F(MahjongOnlineClientTest, HostWithTheDefaultOptionsMakesAPrivateRoomAndTheChoiceOfAnOpenOneIsSent) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
        Link().PushOpened();
        Pump();
        EXPECT_FALSE(Sent<CreateRoomMessage>(0).isPublic);
        ASSERT_TRUE(_client->HostedOptions() != nullptr);
        EXPECT_FALSE(_client->HostedOptions()->isPublic);

        _client->Disconnect();
        MakeClient();
        OnlineRoomOptions open{8, 1};
        open.isPublic = true;
        ASSERT_TRUE(_client->Host(kUrl, "Ann", open));
        Link().PushOpened();
        Pump();
        EXPECT_TRUE(Sent<CreateRoomMessage>(0).isPublic);
        ASSERT_TRUE(_client->HostedOptions() != nullptr);
        EXPECT_TRUE(_client->HostedOptions()->isPublic);
    }

    TEST_F(MahjongOnlineClientTest, HostNamesTheRulesOnlyForAPresetThatIsNotTheClassic) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
        Link().PushOpened();
        Pump();
        EXPECT_EQ(Sent<CreateRoomMessage>(0).options, R"({"hands":8,"hintsAllowed":false,"level":1,"rulesCode":0})");

        _client->Disconnect();
        MakeClient();
        OnlineRoomOptions variant{8, 1};
        variant.rules = "no-calling"_intern;
        ASSERT_TRUE(_client->Host(kUrl, "Ann", variant));
        Link().PushOpened();
        Pump();
        EXPECT_EQ(Sent<CreateRoomMessage>(0).options, R"({"hands":8,"hintsAllowed":false,"level":1,"rules":"no-calling","rulesCode":5})");

        _client->Disconnect();
        MakeClient();
        const size_t links = _transports.Count();
        OnlineRoomOptions unknown{8, 1};
        unknown.rules = "my-house"_intern;
        EXPECT_FALSE(_client->Host(kUrl, "Ann", unknown));
        EXPECT_EQ(_transports.Count(), links);
        EXPECT_STREQ(KeyOf(*_client), "online.error.server");
    }

    TEST_F(MahjongOnlineClientTest, HostAsksForTheHandsTheRulesMakeOfTheLength) {
        const Pair<int, int> lengths[] = {{kShortMatchHands, 4}, {kFullMatchHands, 8}};
        for (const auto& [asked, hands] : lengths) {
            MakeClient();
            OnlineRoomOptions options{asked, 1};
            options.rules = "riichi"_intern;
            ASSERT_TRUE(_client->Host(kUrl, "Ann", options));
            Link().PushOpened();
            Pump();
            EXPECT_EQ(Sent<CreateRoomMessage>(0).options, Format(R"({{"hands":{},"hintsAllowed":false,"level":1,"rules":"riichi","rulesCode":6}})", hands));
        }
    }

    TEST_F(MahjongOnlineClientTest, TheListReadsTheHandsThatAreALengthOfTheRoomsRules) {
        RoomListMessage list;
        list.game = kSeatedGameName;
        const Pair<StringView, Optional<int>> cases[] = {
            {R"({"hands":4,"rulesCode":6})", 4},
            {R"({"hands":8,"rulesCode":6})", 8},
            {R"({"hands":16,"rulesCode":6})", std::nullopt},
            {R"({"hands":16,"rulesCode":0})", 16},
            {R"({"hands":4,"rulesCode":0})", std::nullopt},
            {R"({"hands":8})", 8},
            {R"({"hands":4})", std::nullopt},
        };
        for (const auto& [options, hands] : cases) {
            RoomListing listing;
            listing.room = Format("AAAA{}", list.rooms.size() + 2);
            listing.host = "Ann";
            listing.taken = 1;
            listing.seats = kSeatCount;
            listing.options = options;
            list.rooms.push_back(std::move(listing));
        }

        ASSERT_TRUE(_client->Browse(kUrl));
        Link().PushOpened();
        Pump();
        Receive(MakeRoomListMessage(list));
        const OnlineRoomList& read = _client->Rooms();
        ASSERT_EQ(read.rooms.size(), list.rooms.size());
        for (size_t i = 0; i < read.rooms.size(); ++i) {
            EXPECT_EQ(read.rooms[i].hands, cases[i].second) << String(cases[i].first).c_str();
        }
    }

    TEST_F(MahjongOnlineClientTest, TheLobbyNamesTheRulesOfItsCodeAndSaysNothingOfAnythingElse) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        EXPECT_TRUE(_client->Lobby().rules.empty()) << "a server that sends no options";
        for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
            Receive(LobbyText(0, HostAlone(), RoomPhase::Lobby, Format(R"({{"rulesCode":{}}})", code)));
            EXPECT_EQ(_client->Lobby().rules, kRulesByCode[code]) << code;
        }
        for (const StringView options : kOptionsThatSayNoRules) {
            Receive(LobbyText(0, HostAlone(), RoomPhase::Lobby, R"({"rulesCode":2})"));
            Receive(LobbyText(0, HostAlone(), RoomPhase::Lobby, options));
            EXPECT_TRUE(_client->Lobby().rules.empty()) << String(options).c_str();
        }
    }

    TEST_F(MahjongOnlineClientTest, TheListNamesTheRulesOfEachRoomByItsCodeAndSaysNothingOfAnythingElse) {
        constexpr StringView kRoomLetters = "ABCDEFGHJKLMNP";
        RoomListMessage list;
        list.game = kSeatedGameName;
        Vector<StringView> expected;
        const auto add = [&list, &expected, kRoomLetters](StringView options, StringView rules) {
            RoomListing listing;
            listing.room = Format("AAAA{}", kRoomLetters[list.rooms.size()]);
            listing.host = "Ann";
            listing.taken = 1;
            listing.seats = kSeatCount;
            listing.options = options;
            list.rooms.push_back(std::move(listing));
            expected.push_back(rules);
        };
        for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
            add(Format(R"({{"rulesCode":{}}})", code), kRulesByCode[code]);
        }
        for (const StringView options : kOptionsThatSayNoRules) {
            add(options, {});
        }
        ASSERT_LE(list.rooms.size(), kRoomLetters.size());

        ASSERT_TRUE(_client->Browse(kUrl));
        Link().PushOpened();
        Pump();
        Receive(MakeRoomListMessage(list));
        const OnlineRoomList& read = _client->Rooms();
        ASSERT_EQ(read.rooms.size(), expected.size());
        for (size_t i = 0; i < expected.size(); ++i) {
            EXPECT_EQ(read.rooms[i].rules, expected[i]) << i;
        }

        // a refilled list keeps nothing of the room that stood at a place before
        list.rooms.resize(1);
        list.rooms[0].options.clear();
        ASSERT_TRUE(_client->Browse(kUrl));
        Receive(MakeRoomListMessage(list));
        ASSERT_EQ(_client->Rooms().rooms.size(), 1u);
        EXPECT_TRUE(_client->Rooms().rooms[0].rules.empty());
    }

    TEST_F(MahjongOnlineClientTest, HostAsksTheRoomsTurnLimitAndNoneIsAskedForAsWell) {
        for (const int seconds : kTurnLimitChoices) {
            _client->Disconnect();
            MakeClient();
            OnlineRoomOptions options{8, 1};
            options.turnLimitSeconds = seconds;
            ASSERT_TRUE(_client->Host(kUrl, "Ann", options)) << seconds;
            Link().PushOpened();
            Pump();
            const CreateRoomMessage create = Sent<CreateRoomMessage>(0);
            EXPECT_EQ(create.turnLimit, Optional<milliseconds>(std::chrono::seconds(seconds))) << seconds;
            EXPECT_EQ(create.options, R"({"hands":8,"hintsAllowed":false,"level":1,"rulesCode":0})") << "the limit is no option of the game";
        }
    }

    TEST_F(MahjongOnlineClientTest, ATurnLimitThatIsNoChoiceMakesNoConnection) {
        for (const int seconds : {-30, 1, 45, 90}) {
            OnlineRoomOptions options{8, 1};
            options.turnLimitSeconds = seconds;
            EXPECT_FALSE(_client->Host(kUrl, "Ann", options)) << seconds;
            EXPECT_STREQ(KeyOf(*_client), "online.error.server") << seconds;
        }
        EXPECT_EQ(_transports.Count(), 0u);
    }

    TEST_F(MahjongOnlineClientTest, TheLobbySaysTheTurnLimitInWholeSecondsRoundedUp) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        EXPECT_EQ(_client->Lobby().turnLimitSeconds, 0) << "a lobby that names none";
        Receive(LobbyText(0, HostAlone(), RoomPhase::Lobby, {}, milliseconds(30000)));
        EXPECT_EQ(_client->Lobby().turnLimitSeconds, 30);
        // a server's own limit may be any value
        Receive(LobbyText(0, HostAlone(), RoomPhase::Lobby, {}, milliseconds(12001)));
        EXPECT_EQ(_client->Lobby().turnLimitSeconds, 13);
        Receive(LobbyText(0, HostAlone()));
        EXPECT_EQ(_client->Lobby().turnLimitSeconds, 0);
    }

    TEST_F(MahjongOnlineClientTest, TheTableReadsTheRoomsHintsSettingFromTheView) {
        MahjongSeatedGame allowed = StartedGame(kSeed, kHintsAllowed);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(allowed));
        EXPECT_TRUE(_client->Table().hintsAllowed);

        // the next view of the same room, from a server that does not send the key: not allowed, and the table is still read
        const String view = JsonWithout(ViewTextOf(allowed, 0), "/hintsAllowed");
        Link().PushText(ViewMessage(allowed, 0, view, allowed.GetStateVersion() + 1));
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Game);
        EXPECT_EQ(_client->Table().version, allowed.GetStateVersion());
        EXPECT_FALSE(_client->Table().hintsAllowed);
        EXPECT_EQ(_client->Notice().serial, 0u) << "a missing key is not a bad view";
    }

    TEST_F(MahjongOnlineClientTest, JoinTakesALowerCaseCodeAndAGuestCannotStart) {
        ASSERT_TRUE(_client->Join(kUrl, "abcde", "Bob"));
        Link().PushOpened();
        Pump();
        const JoinRoomMessage join = Sent<JoinRoomMessage>(0);
        EXPECT_EQ(join.code, kRoom);
        EXPECT_EQ(join.name, "Bob");

        Link().PushText(MakeJoinedMessage(kRoom, 2, kToken, 1, false));
        Link().PushText(LobbyText(0, AnnAndBob()));
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Lobby);
        EXPECT_FALSE(_client->IsHost());
        EXPECT_FALSE(_client->Lobby().canStart);
        EXPECT_TRUE(_client->Lobby().seats[1].mine);
        EXPECT_TRUE(_client->Lobby().seats[0].host);
        EXPECT_EQ(_client->Lobby().humans, 2);
    }

    TEST_F(MahjongOnlineClientTest, TheLobbyShowsAPersonWhoseConnectionIsDownAsAway) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        Vector<LobbySeat> seats = AnnAndBob();
        seats[1].connected = false;
        Receive(LobbyText(0, seats));

        EXPECT_TRUE(_client->Lobby().seats[1].away);
        EXPECT_FALSE(_client->Lobby().seats[1].connected);
        EXPECT_FALSE(_client->Lobby().seats[0].away);
        EXPECT_EQ(_client->Lobby().seats[2].kind, BECore::SeatKind::Computer);
        EXPECT_TRUE(_client->Lobby().seats[2].name.empty());
    }

    TEST_F(MahjongOnlineClientTest, TheHostLeavingInTheLobbyMovesTheHostToTheOtherPlayer) {
        ASSERT_TRUE(_client->Join(kUrl, "ABCDE", "Bob"));
        Link().PushOpened();
        Pump();
        Link().PushText(MakeJoinedMessage(kRoom, 2, kToken, 1, false));
        Link().PushText(LobbyText(0, AnnAndBob()));
        Pump();
        ASSERT_FALSE(_client->IsHost());

        Vector<LobbySeat> alone = AnnAndBob();
        alone[0] = {0, BECore::SeatKind::Empty, {}, false};
        Receive(LobbyText(1, alone));
        EXPECT_TRUE(_client->IsHost());
        EXPECT_TRUE(_client->Lobby().canStart);
        EXPECT_TRUE(_client->Lobby().seats[1].host);
    }

    // ---- Commands that cannot be sent ---------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, ACodeThatCannotBeARoomCodeAndANameTheServerWouldRefuseMakeNoConnection) {
        EXPECT_FALSE(_client->Join(kUrl, "no!", "Bob"));
        EXPECT_STREQ(KeyOf(*_client), "online.error.unknownRoom");
        EXPECT_EQ(_client->Notice().serial, 1u);

        EXPECT_FALSE(_client->Join(kUrl, "ABCDE", ""));
        EXPECT_STREQ(KeyOf(*_client), "online.error.badName");
        EXPECT_FALSE(_client->Host(kUrl, "\t", {}));
        EXPECT_STREQ(KeyOf(*_client), "online.error.badName");

        EXPECT_EQ(_transports.Count(), 0u);
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
    }

    TEST_F(MahjongOnlineClientTest, OptionsOutsideWhatTheGameTakesMakeNoConnection) {
        EXPECT_FALSE(_client->Host(kUrl, "Ann", {9, 5}));
        EXPECT_FALSE(_client->Host(kUrl, "Ann", {8, 0}));
        EXPECT_FALSE(_client->Host(kUrl, "Ann", {16, 9}));
        EXPECT_EQ(_transports.Count(), 0u);
        EXPECT_EQ(_client->Notice().serial, 3u);
        EXPECT_STREQ(KeyOf(*_client), "online.error.server");
        EXPECT_TRUE(_client->Host(kUrl, "Ann", {16, 8}));
    }

    TEST_F(MahjongOnlineClientTest, ACommandThatDoesNotFitTheStateIsANoticeAndOneOutsideItsStageIsNot) {
        EXPECT_FALSE(_client->Start());
        EXPECT_FALSE(_client->ChooseSeat(1));
        EXPECT_FALSE(_client->Act(0));
        EXPECT_EQ(_client->Notice().serial, 0u);

        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        const uint32_t serial = _client->Notice().serial;
        EXPECT_FALSE(_client->Host(kUrl, "Ann"));
        EXPECT_EQ(_client->Notice().serial, serial + 1);
        EXPECT_STREQ(KeyOf(*_client), "online.error.notNow");
        EXPECT_FALSE(_client->Act(0));
        EXPECT_FALSE(_client->ChooseSeat(kSeatCount));
        EXPECT_FALSE(_client->ChooseSeat(-1));
        EXPECT_EQ(_client->Notice().serial, serial + 1);
    }

    // ---- Seats and start ----------------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, ChooseSeatTakesTheSeatAtOnceAndARefusalGivesTheOldOneBackWithANotice) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        ASSERT_TRUE(_client->ChooseSeat(1));
        const ChooseSeatMessage choose = Sent<ChooseSeatMessage>(Link().sent.size() - 1);
        EXPECT_EQ(choose.seat, 1);
        EXPECT_EQ(_client->Seat(), 1);
        EXPECT_TRUE(_client->Lobby().seats[1].mine);
        EXPECT_FALSE(_client->Lobby().seats[0].mine);

        ReceiveError(RoomErrors::kSeatTaken, "choose_seat");
        EXPECT_EQ(_client->Seat(), 0);
        EXPECT_TRUE(_client->Lobby().seats[0].mine);
        EXPECT_FALSE(_client->Lobby().seats[1].mine);
        EXPECT_STREQ(KeyOf(*_client), "online.error.seatTaken");
        EXPECT_EQ(_client->Stage(), OnlineStage::Lobby);
    }

    TEST_F(MahjongOnlineClientTest, AViewOfAnEmptyObjectBeforeTheStartIsNotATable) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        const uint32_t serial = _client->Notice().serial;
        Receive(MakeViewMessage(kRoom, 0, 0, false, "{}", "[]"));

        EXPECT_EQ(_client->Stage(), OnlineStage::Lobby);
        EXPECT_FALSE(_client->HasTable());
        EXPECT_EQ(_client->Notice().serial, serial);
    }

    TEST_F(MahjongOnlineClientTest, StartIsSentAndTheFirstViewMakesTheTableAndTheStageGame) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        ASSERT_TRUE(_client->Start());
        ASSERT_EQ(Link().sent.size(), 2u);
        const auto start = Link().ParseSent(1);
        ASSERT_TRUE(start.has_value());
        EXPECT_TRUE(std::holds_alternative<StartMessage>(*start));

        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        Link().PushText(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
        Link().PushText(ViewText(game, 0));
        Pump();

        EXPECT_EQ(_client->Stage(), OnlineStage::Game);
        ASSERT_TRUE(_client->HasTable());
        const OnlineTable& table = _client->Table();
        EXPECT_EQ(table.seat, 0);
        EXPECT_EQ(table.format, kOnlineViewFormat);
        EXPECT_EQ(table.version, game.GetStateVersion());
        EXPECT_EQ(table.actions.size(), ParsedDoc(ActionsTextOf(game, 0)).Root().Size());
        EXPECT_FALSE(table.hand.empty());
        EXPECT_FALSE(_client->Lobby().canStart);
        EXPECT_EQ(_client->Lobby().phase, RoomPhase::Playing);
    }

    // ---- Acting -------------------------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, ActSendsTheListedActionStampedWithTheVersionOfTheView) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        const size_t sentBefore = Link().sent.size();

        ASSERT_FALSE(_client->Table().actions.empty());
        EXPECT_FALSE(_client->Act(_client->Table().actions.size()));
        ASSERT_TRUE(_client->Act(0));
        ASSERT_EQ(Link().sent.size(), sentBefore + 1);
        const ActionMessage sent = Sent<ActionMessage>(sentBefore);
        EXPECT_EQ(sent.version, game.GetStateVersion());
        EXPECT_EQ(sent.action, ListedActionText(game, 0));
    }

    TEST_F(MahjongOnlineClientTest, AStaleActionIsSilentAndTheNextViewIsShown) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        const uint32_t serial = _client->Notice().serial;
        const uint64_t firstVersion = _client->Table().version;

        ReceiveError(RoomErrors::kStaleAction, "action");
        EXPECT_EQ(_client->Notice().serial, serial);
        EXPECT_EQ(_client->Stage(), OnlineStage::Game);

        ASSERT_TRUE(PerformSeatText(game, 0, ListedActionText(game, 0)).has_value());
        Receive(ViewText(game, 0));
        EXPECT_GT(_client->Table().version, firstVersion);
        EXPECT_EQ(_client->Table().version, game.GetStateVersion());
    }

    TEST_F(MahjongOnlineClientTest, AnErrorOfTheGameIsShownAsItsWord) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        ReceiveError(RoomErrors::kIllegalAction, "action");
        EXPECT_STREQ(KeyOf(*_client), "online.error.notNow");
        ReceiveError("from_a_newer_server", "action");
        EXPECT_EQ(_client->Notice().key, kOnlineUnknownKey);
        EXPECT_EQ(_client->Notice().arg, "from_a_newer_server");
        ReceiveError("a hostile text <b>", "action");
        EXPECT_EQ(_client->Notice().arg, "ahostiletextb");
    }

    TEST_F(MahjongOnlineClientTest, NextHandIsListedInAFinishedHandAndTheReadyFlagsComeWithTheView) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(PlayToHandOver(game));
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));

        const OnlineTable& table = _client->Table();
        EXPECT_EQ(table.phase, SessionPhase::HandOver);
        ASSERT_EQ(table.actions.size(), 1u);
        EXPECT_TRUE(table.actions[0].nextHand);
        ASSERT_TRUE(table.result.has_value());
        EXPECT_FALSE(table.ready[1]);

        ASSERT_TRUE(PerformSeatText(game, 1, NextHandText()).has_value());
        Receive(ViewText(game, 0));
        EXPECT_TRUE(_client->Table().ready[1]);
        EXPECT_FALSE(_client->Table().ready[0]);

        const size_t sentBefore = Link().sent.size();
        ASSERT_TRUE(_client->Act(0));
        EXPECT_EQ(Sent<ActionMessage>(sentBefore).action, NextHandText());
    }

    // ---- Errors of a request ------------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, ARefusedJoinIsItsWordAndTheStageGoesBackToIdleWithTheConnectionClosed) {
        const StringView codes[] = {RoomErrors::kUnknownRoom, RoomErrors::kRoomFull, RoomErrors::kGameStarted, RoomErrors::kBadName};
        for (const StringView code : codes) {
            const size_t links = _transports.Count();
            ASSERT_TRUE(_client->Join(kUrl, "ABCDE", "Bob")) << code.data();
            EXPECT_EQ(_client->Stage(), OnlineStage::Connecting);
            Link().PushOpened();
            Pump();
            EXPECT_EQ(_client->Stage(), OnlineStage::Connecting);
            ReceiveError(code, "join_room");

            EXPECT_EQ(_client->Stage(), OnlineStage::Idle) << code.data();
            EXPECT_EQ(_client->Notice().key, OnlineErrorKey(code)) << code.data();
            EXPECT_NE(_client->Notice().key, kOnlineUnknownKey) << code.data();
            EXPECT_TRUE(Link().closeCalled) << code.data();
            EXPECT_EQ(_transports.Count(), links + 1);
            EXPECT_FALSE(_client->SessionToKeep().IsValid());
        }
        EXPECT_EQ(_client->Notice().serial, 4u);
    }

    TEST_F(MahjongOnlineClientTest, AConnectionThatDoesNotOpenIsAClosedWithTheConnectFailedWord) {
        _transports.FailNextOpen("tls_unsupported");
        EXPECT_FALSE(_client->Host(kUrl, "Ann"));
        EXPECT_STREQ(KeyOf(*_client), "online.error.connectFailed");
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);

        ASSERT_TRUE(_client->Host(kUrl, "Ann"));
        Link().PushClosed(kRoomTransportAbnormalClosure, "connection failed");
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_STREQ(KeyOf(*_client), "online.error.connectFailed");
    }

    // ---- Losing the connection ----------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, ALostConnectionFreezesTheTableAndTheReturnFindsTheGameAgain) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        const uint32_t revision = _client->SessionRevision();
        const uint32_t serial = _client->Notice().serial;
        const size_t links = _transports.Count();

        Link().PushClosed();
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Reconnecting);
        EXPECT_TRUE(_client->HasTable());
        EXPECT_EQ(_client->Table().version, game.GetStateVersion());
        EXPECT_EQ(_client->Lobby().room, kRoom);
        EXPECT_TRUE(_client->SessionToKeep().IsValid());
        EXPECT_FALSE(_client->Act(0));
        EXPECT_EQ(_client->Notice().serial, serial);

        Advance(kBackoff);
        ASSERT_EQ(_transports.Count(), links + 1);
        Link().PushOpened();
        Pump();
        const JoinRoomMessage join = Sent<JoinRoomMessage>(0);
        EXPECT_EQ(join.token, kToken);
        EXPECT_EQ(join.code, kRoom);

        // The game moved on while the player was away
        ASSERT_TRUE(PerformSeatText(game, 0, ListedActionText(game, 0)).has_value());
        Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
        Link().PushText(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Game);
        EXPECT_NE(_client->Table().version, game.GetStateVersion());
        Receive(ViewText(game, 0));
        EXPECT_EQ(_client->Table().version, game.GetStateVersion());
        EXPECT_EQ(_client->SessionRevision(), revision);
        EXPECT_EQ(_client->Notice().serial, serial);
        EXPECT_EQ(_client->Stage(), OnlineStage::Game);
    }

    TEST_F(MahjongOnlineClientTest, TheSessionIsForgottenWhenTheRoomIsGoneAndKeptWhenTheServerCannotBeReached) {
        // room_gone: the server does not know the token
        {
            MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
            ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
            const uint32_t revision = _client->SessionRevision();
            Link().PushClosed();
            Pump();
            Advance(kBackoff);
            Link().PushOpened();
            Pump();
            ReceiveError(RoomErrors::kBadToken, "join_room");

            EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
            EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
            EXPECT_FALSE(_client->SessionToKeep().IsValid());
            EXPECT_GT(_client->SessionRevision(), revision);
            EXPECT_FALSE(_client->HasTable());
            EXPECT_TRUE(_client->Lobby().room.empty());
        }
        // replaced: another device took the seat
        {
            MakeClient();
            ASSERT_NO_FATAL_FAILURE(EnterAsHost());
            const uint32_t revision = _client->SessionRevision();
            const uint32_t serial = _client->Notice().serial;
            Receive(MakeLeftMessage(RoomClientCloseReasons::kReplaced));
            EXPECT_FALSE(_client->SessionToKeep().IsValid());
            EXPECT_GT(_client->SessionRevision(), revision);
            Link().PushClosed(1000, "replaced");
            Pump();
            EXPECT_STREQ(KeyOf(*_client), "online.error.replaced");
            EXPECT_EQ(_client->Notice().serial, serial + 1);
            EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        }
        // gave_up: the connection did not come back in time
        {
            MakeClient();
            ASSERT_NO_FATAL_FAILURE(EnterAsHost());
            const uint32_t revision = _client->SessionRevision();
            Link().PushClosed();
            Pump();
            Advance(kGiveUp);
            EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
            EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
            EXPECT_FALSE(_client->SessionToKeep().IsValid());
            EXPECT_GT(_client->SessionRevision(), revision);
        }
        // connect_failed: the address cannot be reached at all, and the session stays for another try
        {
            MakeClient();
            ASSERT_NO_FATAL_FAILURE(EnterAsHost());
            const uint32_t revision = _client->SessionRevision();
            Link().PushClosed();
            Pump();
            _transports.FailNextOpen("tls_unsupported");
            Advance(kBackoff);
            EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
            EXPECT_STREQ(KeyOf(*_client), "online.error.connectFailed");
            EXPECT_TRUE(_client->SessionToKeep().IsValid());
            EXPECT_EQ(_client->SessionRevision(), revision);
        }
    }

    TEST_F(MahjongOnlineClientTest, UpdateReadsTheTimeFromTheClockOfTheTestAndGivesUpOnIt) {
        _client->SetClock([this] { return _clock.Now(); });
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        Link().PushClosed();
        _client->Update();
        ASSERT_EQ(_client->Stage(), OnlineStage::Reconnecting);

        _clock.Advance(kGiveUp - milliseconds(1));
        _client->Update();
        EXPECT_EQ(_client->Stage(), OnlineStage::Reconnecting);
        _clock.Advance(milliseconds(1));
        _client->Update();
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
    }

    TEST_F(MahjongOnlineClientTest, UpdateWithoutAClockRunsOnTheSteadyClockAndMovesNothing) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
        const uint64_t version = _client->Version();
        _client->Update();
        EXPECT_EQ(_client->Stage(), OnlineStage::Connecting);
        EXPECT_EQ(_client->Version(), version);
    }

    // ---- Leave, Disconnect, Resume ------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, TheHostKnowsTheOptionsOfItsRoomUntilTheRoomIsLeftOrGone) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        ASSERT_NE(_client->HostedOptions(), nullptr);
        EXPECT_EQ(_client->HostedOptions()->hands, 8);
        EXPECT_FALSE(_client->HostedOptions()->hintsAllowed);
        ASSERT_TRUE(_client->Leave());
        EXPECT_EQ(_client->HostedOptions(), nullptr);
    }

    TEST_F(MahjongOnlineClientTest, TheOptionsAreForgottenWithTheRoomThatClosesUnderTheHostAndAreNotThoseOfARoomJoined) {
        ASSERT_TRUE(_client->Host(kUrl, "Ann", {16, 3, true}));
        ASSERT_NE(_client->HostedOptions(), nullptr);
        EXPECT_TRUE(_client->HostedOptions()->hintsAllowed);
        Link().PushOpened();
        Pump();
        Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
        Link().PushText(LobbyText(0, HostAlone()));
        Pump();
        ASSERT_NE(_client->HostedOptions(), nullptr) << "the joined and the lobby of the room do not forget them";
        Receive(MakeLeftMessage("room_closed"));
        EXPECT_EQ(_client->HostedOptions(), nullptr);

        ASSERT_TRUE(_client->Join(kUrl, kRoom, "Bob"));
        EXPECT_EQ(_client->HostedOptions(), nullptr) << "a guest does not know what the host chose";
    }

    TEST_F(MahjongOnlineClientTest, LeaveForgetsTheSessionAtOnceAndTheConnectionIsClosedWhenTheServerAnswered) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        const uint32_t revision = _client->SessionRevision();
        const uint32_t serial = _client->Notice().serial;
        ASSERT_TRUE(_client->Leave());
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
        EXPECT_GT(_client->SessionRevision(), revision);
        ASSERT_FALSE(Link().sent.empty());
        const auto leave = Link().ParseSent(Link().sent.size() - 1);
        ASSERT_TRUE(leave.has_value());
        EXPECT_TRUE(std::holds_alternative<LeaveMessage>(*leave));

        Receive(MakeLeftMessage("left"));
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_TRUE(Link().closeCalled);
        EXPECT_TRUE(_client->Lobby().room.empty());
        EXPECT_EQ(_client->Notice().serial, serial);
    }

    TEST_F(MahjongOnlineClientTest, TheRoomClosingUnderThePlayerIsTheRoomGoneWord) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        Receive(MakeLeftMessage("room_closed"));
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
    }

    TEST_F(MahjongOnlineClientTest, DisconnectKeepsTheSessionAndSaysNothing) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        const uint32_t revision = _client->SessionRevision();
        const uint32_t serial = _client->Notice().serial;

        _client->Disconnect();
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_client->HasTable());
        EXPECT_TRUE(_client->SessionToKeep().IsValid());
        EXPECT_EQ(_client->SessionRevision(), revision);
        EXPECT_EQ(_client->Notice().serial, serial);
    }

    TEST_F(MahjongOnlineClientTest, LeavingWhileReconnectingEndsItWithNoNoticeAndNoSession) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        Link().PushClosed();
        Pump();
        ASSERT_EQ(_client->Stage(), OnlineStage::Reconnecting);
        const uint32_t serial = _client->Notice().serial;

        ASSERT_TRUE(_client->Leave());
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
        EXPECT_EQ(_client->Notice().serial, serial);
    }

    TEST_F(MahjongOnlineClientTest, ASessionGoesThroughTextAndResumesInANewClient) {
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        const String text = SessionToText(_client->SessionToKeep());
        EXPECT_NE(text.find(kRoom.data()), String::npos);

        MakeClient();
        const BECore::Tests::JsonDoc doc(StringView(text.c_str(), text.size()));
        const Optional<RoomSession> session = SessionFromView(doc);
        ASSERT_TRUE(session.has_value());
        EXPECT_EQ(session->room, kRoom);
        EXPECT_EQ(session->token, kToken);
        EXPECT_EQ(session->url, kUrl);

        ASSERT_TRUE(_client->Resume(*session));
        EXPECT_EQ(_client->Stage(), OnlineStage::Reconnecting);
        EXPECT_TRUE(_client->SessionToKeep().IsValid());
        Link().PushOpened();
        Pump();
        EXPECT_EQ(Sent<JoinRoomMessage>(0).token, kToken);

        Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
        Link().PushText(LobbyText(0, HostAlone()));
        Pump();
        EXPECT_EQ(_client->Stage(), OnlineStage::Lobby);
        EXPECT_EQ(_client->Seat(), 0);
        EXPECT_EQ(_client->SessionRevision(), 0u);
    }

    TEST_F(MahjongOnlineClientTest, AResumeOfARoomThatNoLongerExistsIsTheRoomGoneWord) {
        RoomSession session;
        session.url = kUrl;
        session.room = kRoom;
        session.token = kToken;
        ASSERT_TRUE(_client->Resume(session));
        Link().PushOpened();
        Pump();
        ReceiveError(RoomErrors::kUnknownRoom, "join_room");

        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
        EXPECT_GT(_client->SessionRevision(), 0u);
    }

    TEST_F(MahjongOnlineClientTest, ASessionThatCannotBeOneIsRefusedWithoutAConnection) {
        RoomSession session;
        session.url = kUrl;
        session.room = kRoom;
        session.token = "short";
        EXPECT_FALSE(_client->Resume(session));
        EXPECT_STREQ(KeyOf(*_client), "online.error.roomGone");
        EXPECT_EQ(_transports.Count(), 0u);
        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
    }

    TEST(MahjongOnlineSessionTextTest, TheTextIsTheThreeMembersInByteOrderAndRoundTrips) {
        RoomSession session;
        session.url = kUrl;
        session.room = "abcde";
        session.token = kToken;
        const String text = SessionToText(session);
        EXPECT_EQ(text, Format("{{\"room\":\"abcde\",\"token\":\"{}\",\"url\":\"{}\"}}", kToken, kUrl));

        const BECore::Tests::JsonDoc doc(StringView(text.c_str(), text.size()));
        const Optional<RoomSession> back = SessionFromView(doc);
        ASSERT_TRUE(back.has_value());
        EXPECT_EQ(back->room, kRoom) << "the room comes back in upper case";
        EXPECT_EQ(back->token, kToken);
        EXPECT_EQ(back->url, kUrl);
    }

    TEST(MahjongOnlineSessionTextTest, AnythingThatIsNoSessionIsRefused) {

        const char* const refused[] = {
            "{}",
            "[]",
            "\"text\"",
            "{\"url\":\"ws://x\",\"token\":\"00112233445566778899aabbccddeeff\"}",
            "{\"url\":\"ws://x\",\"room\":\"ABCDE\"}",
            "{\"url\":\"ws://x\",\"room\":\"ABCDE\",\"token\":\"0011\"}",
            "{\"url\":\"ws://x\",\"room\":\"ABCDE\",\"token\":\"00112233445566778899AABBCCDDEEFF\"}",
            "{\"url\":\"ws://x\",\"room\":\"AB\",\"token\":\"00112233445566778899aabbccddeeff\"}",
            "{\"url\":\"\",\"room\":\"ABCDE\",\"token\":\"00112233445566778899aabbccddeeff\"}",
            "{\"url\":5,\"room\":\"ABCDE\",\"token\":\"00112233445566778899aabbccddeeff\"}",
            "{\"url\":\"ws://x\",\"room\":\"ABCDE\",\"token\":7}",
        };
        for (const char* text : refused) {
            const BECore::Tests::JsonDoc doc{StringView(text)};
            ASSERT_TRUE(doc.IsParsed()) << text;
            EXPECT_FALSE(SessionFromView(doc).has_value()) << text;
        }
    }

    // ---- Views the model will not read --------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, AViewOfRulesThisGameDoesNotHaveIsRefusedInWordsTheClientClosesAndTheSessionIsForgotten) {
        const MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const Pair<const char*, const char*> changes[] = {{"/rules/name", R"("my-house")"}, {"/rules/hash", R"("0000000000000000")"}};
        for (const auto& [pointer, value] : changes) {
            SCOPED_TRACE(pointer);
            MakeClient();
            ASSERT_NO_FATAL_FAILURE(EnterAsHost());
            const uint32_t revision = _client->SessionRevision();
            const String view = JsonWith(ViewTextOf(game, 0), pointer, value);
            Link().PushText(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
            Link().PushText(ViewMessage(game, 0, view, game.GetStateVersion()));
            Pump();

            EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
            EXPECT_FALSE(_client->HasTable());
            EXPECT_STREQ(KeyOf(*_client), "online.error.rules");
            EXPECT_TRUE(Link().closeCalled);
            EXPECT_FALSE(_client->SessionToKeep().IsValid());
            EXPECT_GT(_client->SessionRevision(), revision);
        }
    }

    TEST_F(MahjongOnlineClientTest, AViewOfAnotherFormatIsRefusedInWordsTheClientClosesAndTheSessionIsForgotten) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAsHost());
        const uint32_t revision = _client->SessionRevision();
        const String view = JsonWith(ViewTextOf(game, 0), "/format", Format("{}", kOtherFormat));
        Link().PushText(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
        Link().PushText(ViewMessage(game, 0, view, game.GetStateVersion()));
        Pump();

        EXPECT_EQ(_client->Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_client->HasTable());
        EXPECT_STREQ(KeyOf(*_client), "online.error.viewFormat");
        EXPECT_TRUE(Link().closeCalled);
        EXPECT_FALSE(_client->SessionToKeep().IsValid());
        EXPECT_GT(_client->SessionRevision(), revision);
        const uint32_t serial = _client->Notice().serial;
        Pump();
        EXPECT_EQ(_client->Notice().serial, serial);
    }

    TEST_F(MahjongOnlineClientTest, AViewThatDoesNotParseKeepsTheLastGoodTableWithANotice) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        const OnlineTable good = _client->Table();

        const String view = JsonWithout(ViewTextOf(game, 0), "/hand");
        Receive(ViewMessage(game, 0, view, game.GetStateVersion() + 1));

        EXPECT_STREQ(KeyOf(*_client), "online.error.badView");
        EXPECT_EQ(_client->Stage(), OnlineStage::Game);
        ASSERT_TRUE(_client->HasTable());
        EXPECT_EQ(_client->Table().hand, good.hand);
        EXPECT_EQ(_client->Table().version, good.version);
        EXPECT_TRUE(_client->SessionToKeep().IsValid());
        EXPECT_FALSE(Link().closeCalled);

        // The screen shows the old table, the client holds the new list: nothing is sent from it
        const size_t sentBefore = Link().sent.size();
        EXPECT_FALSE(_client->Act(0));
        EXPECT_EQ(Link().sent.size(), sentBefore);

        // A good view brings the action back
        Receive(ViewText(game, 0));
        EXPECT_TRUE(_client->Act(0));
        EXPECT_EQ(Link().sent.size(), sentBefore + 1);
    }

    // ---- Redraw by version --------------------------------------------------------------------------------------------------------

    TEST_F(MahjongOnlineClientTest, AFrameWithNothingToDoChangesNothingAndKeepsTheCapacities) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_NO_FATAL_FAILURE(EnterAGame(game));
        Receive(ViewText(game, 0));

        const uint64_t version = _client->Version();
        const size_t handCapacity = _client->Table().hand.capacity();
        const size_t actionCapacity = _client->Table().actions.capacity();
        const size_t discardCapacity = _client->Table().discards.capacity();
        const size_t nameCapacity = _client->Lobby().seats[0].name.capacity();
        for (int i = 0; i < 3; ++i) {
            Advance(milliseconds(16));
        }

        EXPECT_EQ(_client->Version(), version);
        EXPECT_EQ(_client->Table().hand.capacity(), handCapacity);
        EXPECT_EQ(_client->Table().actions.capacity(), actionCapacity);
        EXPECT_EQ(_client->Table().discards.capacity(), discardCapacity);
        EXPECT_EQ(_client->Lobby().seats[0].name.capacity(), nameCapacity);

        // The same view again is a read of the same size: the lists do not grow
        Receive(ViewText(game, 0));
        EXPECT_EQ(_client->Table().hand.capacity(), handCapacity);
        EXPECT_EQ(_client->Table().actions.capacity(), actionCapacity);
    }

    TEST_F(MahjongOnlineClientTest, EveryChangeMovesTheVersion) {
        uint64_t version = _client->Version();
        const auto moved = [&] {
            const bool grew = _client->Version() > version;
            version = _client->Version();
            return grew;
        };

        ASSERT_TRUE(_client->Host(kUrl, "Ann", {8, 1}));
        EXPECT_TRUE(moved());
        Link().PushOpened();
        Pump();
        Link().PushText(MakeJoinedMessage(kRoom, 1, kToken, 0, true));
        Pump();
        EXPECT_TRUE(moved());
        Receive(LobbyText(0, HostAlone()));
        EXPECT_TRUE(moved());
        Receive(LobbyText(0, AnnAndBob()));
        EXPECT_TRUE(moved());
        ReceiveError(RoomErrors::kNotHost, "start");
        EXPECT_TRUE(moved());
        Receive(LobbyText(0, AnnAndBob(), RoomPhase::Playing));
        EXPECT_TRUE(moved());
        Receive(ViewText(StartedGame(kSeed, kShortMatchOptions), 0));
        EXPECT_TRUE(moved());
        Link().PushClosed();
        Pump();
        EXPECT_TRUE(moved());
    }

}  // namespace BECore::Mahjong::Tests
