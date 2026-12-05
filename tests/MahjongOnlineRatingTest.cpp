#include <Common/Printers.h>
#include <Mahjong/Online/OnlineRatingQuery.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Online/RatingRecord.h>
#include <Rooms/RoomErrors.h>
#include <gtest/gtest.h>
#include <tests/MahjongHubTransport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::kOtherTestAccount;
        using BECore::Tests::kTestAccount;

        constexpr int kStepLimit = 60000;
        /// Enough for what is on its way to arrive
        constexpr int kSettleSteps = 50;

        /// A person whose browser asks a page of its own for tickets
        struct SignedPlayer {
            SignedPlayer(MahjongHubWorld& world, StringView account) : page{String(account)}, player(world, MakeUnique<HubPageTickets>(page)) {}

            OnlineClient& Client() {
                return player.Client();
            }

            void Update() {
                player.Update();
            }

            // The page comes before the player: its tickets read it
            HubPage page;
            HubPlayer player;
        };

        /// A rating query of a person whose page signs in @p account, over the transports of a world
        struct Asker {
            Asker(MahjongHubWorld& hub, StringView account) : world(hub), page{String(account)}, query(hub.MakeClientSettings(links), MakeUnique<HubPageTickets>(page)) {}

            void Update() {
                query.Update(world.Now());
            }

            [[nodiscard]] bool Reaches(OnlineRatingState state) {
                return RunHubUntil(world, Array<Asker*, 1>{this}, [&] { return query.State() == state; }, kStepLimit);
            }

            void Settle() {
                SettleHub(world, Array<Asker*, 1>{this}, kSettleSteps);
            }

            MahjongHubWorld& world;
            // The page and the links come before the query: its tickets and its transports use them
            HubPage page;
            HubClientLinks links;
            OnlineRatingQuery query;
        };

        /// Rooms of a hub that takes tickets and keeps records in memory; at the end the judge has to have found nothing
        class MahjongOnlineRatingTest : public ::testing::Test {
        protected:
            MahjongOnlineRatingTest() {
                _world.KeepRecords();
            }

            void TearDown() override {
                ExpectJudgedClean(_world.Judge());
            }

            /// A person whose page signs in @p account, or is signed in to nothing when that is empty
            SignedPlayer& AddPlayer(StringView account) {
                _players.push_back(MakeUnique<SignedPlayer>(_world, account));
                return *_players.back();
            }

            template <typename TDone>
            [[nodiscard]] bool RunUntil(TDone done) {
                return RunHubUntil(_world, _players, done, kStepLimit, kHubTick, [this] {
                    for (const auto& person : _players) {
                        person->player.ActFirst();
                    }
                });
            }

            void Settle() {
                SettleHub(_world, _players, kSettleSteps);
            }

            [[nodiscard]] bool Reaches(SignedPlayer& person, OnlineStage stage) {
                return RunUntil([&] { return InStage(person, stage); });
            }

            [[nodiscard]] static OnlineRoomOptions ShortMatch(bool isPublic = false) {
                return OnlineRoomOptions{kShortMatchHands, kMinLevel, false, isPublic};
            }

            /// A new room of @p host, who is in its lobby
            void HostRoom(SignedPlayer& host, bool isPublic = false) {
                ASSERT_TRUE(host.Client().Host(kUrl, "Ann", ShortMatch(isPublic)));
                ASSERT_TRUE(Reaches(host, OnlineStage::Lobby));
            }

            [[nodiscard]] Optional<RatingRecord> Stored(StringView account) {
                const std::expected<SeatedRecord, ControlError> record = _world.Records().ReadRecord(kSeatedGameName, account);
                EXPECT_TRUE(record.has_value());
                return record ? ReadRatingRecord(record->data) : std::nullopt;
            }

            MahjongHubWorld _world;
            Vector<UniquePtr<SignedPlayer>> _players;
        };

        [[nodiscard]] StringView NoticeKey(const OnlineClient& client) {
            return client.Notice().key;
        }

    }  // namespace

    TEST_F(MahjongOnlineRatingTest, ABuildWithoutAPageSendsAtOnceAndPlaysAsBefore) {
        HubPlayer host(_world);
        const Array<HubPlayer*, 1> alone{&host};

        ASSERT_TRUE(host.Client().Host(kUrl, "Ann", ShortMatch()));
        EXPECT_EQ(host.Links().links.size(), 1u) << "the command waited for something";
        ASSERT_TRUE(RunHubUntil(_world, alone, [&] { return InStage(host, OnlineStage::Lobby); }, kStepLimit));

        EXPECT_FALSE(host.Client().Client().HasAccount());
        EXPECT_FALSE(host.Client().PlaysUnrated());
        EXPECT_FALSE(host.Client().Lobby().seats[0].rating.has_value());
        EXPECT_EQ(host.Client().Notice().serial, 0u);
    }

    TEST_F(MahjongOnlineRatingTest, ACommandWaitsForItsTicketAndGoesOutOnceWithIt) {
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ann.page.holds = true;

        ASSERT_TRUE(ann.Client().Host(kUrl, "Ann", ShortMatch()));
        Settle();
        EXPECT_TRUE(InStage(ann, OnlineStage::Connecting));
        EXPECT_TRUE(ann.player.Links().links.empty()) << "something was sent before the ticket";
        EXPECT_NE(ann.Client().HostedOptions(), nullptr);

        ann.page.holds = false;
        ASSERT_TRUE(Reaches(ann, OnlineStage::Lobby));
        Settle();

        EXPECT_TRUE(ann.Client().Client().HasAccount());
        EXPECT_FALSE(ann.Client().PlaysUnrated());
        EXPECT_EQ(ann.page.requests, 1);
        EXPECT_EQ(ann.player.Links().links.size(), 1u);
        EXPECT_EQ(_world.Hub().GetRoomCount(), 1u);
        EXPECT_EQ(ann.Client().Notice().serial, 0u) << String(NoticeKey(ann.Client())).c_str();
    }

    TEST_F(MahjongOnlineRatingTest, ACommandGivenUpWhileItWaitsIsNeverSent) {
        SignedPlayer& ann = AddPlayer(kTestAccount);
        for (const bool byLeave : {false, true}) {
            ann.page.holds = true;
            ASSERT_TRUE(ann.Client().Host(kUrl, "Ann", ShortMatch()));
            if (byLeave) {
                EXPECT_TRUE(ann.Client().Leave());
            } else {
                ann.Client().Disconnect();
            }
            EXPECT_TRUE(InStage(ann, OnlineStage::Idle));
            EXPECT_EQ(ann.Client().HostedOptions(), nullptr);
            ann.page.holds = false;
            Settle();
            EXPECT_TRUE(ann.player.Links().links.empty()) << "a late ticket was used, by leave " << byLeave;
            EXPECT_EQ(ann.Client().Notice().serial, 0u);
        }

        SignedPlayer& bob = AddPlayer(kOtherTestAccount);
        ASSERT_NO_FATAL_FAILURE(HostRoom(bob));
        // Another command takes the place of the one that waits
        ann.page.holds = true;
        ASSERT_TRUE(ann.Client().Host(kUrl, "Ann", ShortMatch()));
        ASSERT_TRUE(ann.Client().Join(kUrl, bob.Client().Room(), "Ann"));
        ann.page.holds = false;
        ASSERT_TRUE(Reaches(ann, OnlineStage::Lobby));
        Settle();

        EXPECT_EQ(ann.Client().Room(), bob.Client().Room());
        EXPECT_EQ(ann.Client().HostedOptions(), nullptr);
        EXPECT_EQ(_world.Hub().GetRoomCount(), 1u);
        EXPECT_EQ(ann.Client().Notice().serial, 0u) << String(NoticeKey(ann.Client())).c_str();
    }

    TEST_F(MahjongOnlineRatingTest, AJoinFromTheListWaitsOnTheListingConnectionAndARefusedTicketKeepsIt) {
        SignedPlayer& bob = AddPlayer(kOtherTestAccount);
        ASSERT_NO_FATAL_FAILURE(HostRoom(bob, true));
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ann.page.holds = true;
        ann.page.forged = "bt1.not.signed";
        ASSERT_TRUE(ann.Client().Browse(kUrl));
        ASSERT_TRUE(RunUntil([&] { return ann.Client().Rooms().loaded; }));

        ASSERT_TRUE(ann.Client().JoinListed(kUrl, bob.Client().Room(), "Ann"));
        Settle();
        EXPECT_TRUE(InStage(ann, OnlineStage::Connecting));
        ann.page.holds = false;
        ASSERT_TRUE(Reaches(ann, OnlineStage::Lobby));

        EXPECT_EQ(ann.player.Links().links.size(), 1u);
        EXPECT_TRUE(ann.Client().PlaysUnrated());
        EXPECT_EQ(NoticeKey(ann.Client()), OnlineErrorKey(RoomErrors::kBadTicket));
    }

    TEST_F(MahjongOnlineRatingTest, ARefusedTicketEntersOnceMoreAsAGuestAndSaysSo) {
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ann.page.forged = BECore::Tests::MakeTestTicket(kTestAccount, kHubUnixNow - 1);

        ASSERT_NO_FATAL_FAILURE(HostRoom(ann));
        Settle();

        EXPECT_FALSE(ann.Client().Client().HasAccount());
        EXPECT_TRUE(ann.Client().PlaysUnrated());
        EXPECT_NE(ann.Client().HostedOptions(), nullptr);
        EXPECT_EQ(NoticeKey(ann.Client()), OnlineErrorKey(RoomErrors::kTicketExpired));
        EXPECT_EQ(ann.Client().Notice().serial, 1u);
        EXPECT_EQ(ann.page.requests, 1);
        EXPECT_EQ(_world.Hub().GetRoomCount(), 1u);
    }

    TEST_F(MahjongOnlineRatingTest, APageWithNoTicketEntersAsAGuestWhoIsNotRated) {
        SignedPlayer& guest = AddPlayer({});

        ASSERT_NO_FATAL_FAILURE(HostRoom(guest));
        Settle();

        EXPECT_TRUE(guest.Client().PlaysUnrated());
        EXPECT_EQ(guest.Client().Notice().serial, 0u) << String(NoticeKey(guest.Client())).c_str();
        ASSERT_TRUE(guest.Client().Leave());
        ASSERT_TRUE(Reaches(guest, OnlineStage::Idle));
        EXPECT_FALSE(guest.Client().PlaysUnrated());
    }

    TEST_F(MahjongOnlineRatingTest, ASecondWindowOfAnAccountIsToldThatItIsInTheRoom) {
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ASSERT_NO_FATAL_FAILURE(HostRoom(ann));
        SignedPlayer& again = AddPlayer(kTestAccount);

        ASSERT_TRUE(again.Client().Join(kUrl, ann.Client().Room(), "Ann too"));
        ASSERT_TRUE(RunUntil([&] { return again.Client().Notice().serial != 0 && InStage(again, OnlineStage::Idle); }));
        Settle();

        EXPECT_EQ(NoticeKey(again.Client()), OnlineErrorKey(RoomErrors::kAccountInRoom));
        EXPECT_TRUE(InStage(again, OnlineStage::Idle));
        EXPECT_EQ(again.page.requests, 1);
    }

    TEST_F(MahjongOnlineRatingTest, ARetiredRecordIsNoRatedMatchYetOfTheClientAndTheRoomStillShowsItsNumber) {
        StoreHubRecord(_world, kTestAccount, RetiredHubRecord());
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ASSERT_NO_FATAL_FAILURE(HostRoom(ann));

        ASSERT_TRUE(RunUntil([&] { return ann.Client().Lobby().seats[0].rating.has_value(); }));
        Settle();

        EXPECT_EQ(ann.Client().Lobby().seats[0].rating, Optional<int>(1900));
        EXPECT_FALSE(ann.Client().OwnRecord().has_value());
        EXPECT_FALSE(ann.Client().MatchRating().has_value());
    }

    TEST_F(MahjongOnlineRatingTest, TheRatingOfAMatchReachesItsPlayersAndAReturnAfterIt) {
        SignedPlayer& ann = AddPlayer(kTestAccount);
        ASSERT_NO_FATAL_FAILURE(HostRoom(ann));
        SignedPlayer& bob = AddPlayer(kOtherTestAccount);
        ASSERT_TRUE(bob.Client().Join(kUrl, ann.Client().Room(), "Bob"));
        ASSERT_TRUE(Reaches(bob, OnlineStage::Lobby));
        ASSERT_TRUE(ann.Client().Start());
        ASSERT_TRUE(Reaches(ann, OnlineStage::Game));
        EXPECT_FALSE(ann.Client().MatchRating().has_value());
        ASSERT_TRUE(RunUntil([&] { return ann.Client().MatchRating().has_value() && bob.Client().MatchRating().has_value(); }));

        const Optional<RatingRecord> ofAnn = Stored(kTestAccount);
        const Optional<RatingRecord> ofBob = Stored(kOtherTestAccount);
        ASSERT_TRUE(ofAnn.has_value() && ofBob.has_value());
        EXPECT_TRUE(ann.Client().MatchRating() == ofAnn);
        EXPECT_TRUE(bob.Client().MatchRating() == ofBob);
        EXPECT_TRUE(bob.Client().OwnRecord() == ofBob);

        // A return after the match was rated
        const RoomSession session = bob.Client().SessionToKeep();
        bob.Client().Disconnect();
        EXPECT_FALSE(bob.Client().MatchRating().has_value());
        SignedPlayer& back = AddPlayer({});
        ASSERT_TRUE(back.Client().Resume(session));
        ASSERT_TRUE(RunUntil([&] { return back.Client().MatchRating().has_value(); }));
        EXPECT_TRUE(back.Client().MatchRating() == ofBob);
        EXPECT_FALSE(back.Client().PlaysUnrated());
        EXPECT_EQ(back.page.requests, 0) << "a return takes no ticket";

        // A record of another match says nothing of this one
        RatingRecord other = *ofBob;
        other.lastScores[0] += 1;
        back.Client().Disconnect();
        StoreHubRecord(_world, kOtherTestAccount, other);
        ASSERT_TRUE(back.Client().Resume(session));
        ASSERT_TRUE(RunUntil([&] { return back.Client().OwnRecord().has_value() && back.Client().HasTable(); }));
        Settle();
        EXPECT_TRUE(back.Client().OwnRecord() == Optional<RatingRecord>(other));
        EXPECT_FALSE(back.Client().MatchRating().has_value());

        // The next room shows the rating beside the seat, and knows of no match
        ASSERT_TRUE(ann.Client().Leave());
        ASSERT_TRUE(Reaches(ann, OnlineStage::Idle));
        EXPECT_FALSE(ann.Client().MatchRating().has_value());
        ASSERT_NO_FATAL_FAILURE(HostRoom(ann));
        ASSERT_TRUE(RunUntil([&] { return ann.Client().Lobby().seats[0].rating.has_value() && ann.Client().OwnRecord().has_value(); }));
        EXPECT_EQ(ann.Client().Lobby().seats[0].rating, Optional<int>(ofAnn->rating));
        EXPECT_FALSE(ann.Client().Lobby().seats[1].rating.has_value());
        EXPECT_FALSE(ann.Client().MatchRating().has_value());
    }

    TEST(MahjongOnlineRatingQueryTest, ItAsksOnceWhenStartedAndClosesItsConnectionOnTheAnswer) {
        MahjongHubWorld world;
        world.KeepRecords();
        Asker ann(world, kTestAccount);

        ann.Settle();
        EXPECT_TRUE(ann.query.State() == OnlineRatingState::Idle);
        EXPECT_EQ(ann.page.requests, 0);
        EXPECT_TRUE(ann.links.links.empty());

        ann.query.Start(kUrl);
        EXPECT_TRUE(ann.query.State() == OnlineRatingState::Asking);
        const uint64_t asking = ann.query.Version();
        ASSERT_TRUE(ann.Reaches(OnlineRatingState::NoMatches));
        const uint64_t answered = ann.query.Version();
        EXPECT_GT(answered, asking);
        ann.Settle();

        EXPECT_TRUE(ann.query.State() == OnlineRatingState::NoMatches);
        EXPECT_EQ(ann.query.Version(), answered);
        EXPECT_EQ(ann.page.requests, 1);
        ASSERT_EQ(ann.links.links.size(), 1u);
        EXPECT_FALSE(ann.links.Last().open);
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongOnlineRatingQueryTest, ItReadsTheRecordOfTheAccountAndAsksAgainOnlyWhenStartedAgain) {
        MahjongHubWorld world;
        world.KeepRecords();
        const RatingRecord stored{1612, 7, -12, {1200, 900, 1000, 900}};
        StoreHubRecord(world, kTestAccount, stored);
        Asker ann(world, kTestAccount);

        ann.query.Start(kUrl);
        ASSERT_TRUE(ann.Reaches(OnlineRatingState::Rated));
        EXPECT_TRUE(ann.query.Record() == stored);

        const RatingRecord later{1630, 8, 18, {900, 1200, 1000, 900}};
        StoreHubRecord(world, kOtherTestAccount, later);
        ann.page.account = String(kOtherTestAccount);
        ann.Settle();
        EXPECT_TRUE(ann.query.Record() == stored) << "it asked by itself";

        ann.query.Start(kUrl);
        EXPECT_TRUE(ann.query.Record() == RatingRecord{}) << "the record of the question before is kept";
        ASSERT_TRUE(ann.Reaches(OnlineRatingState::Rated));
        EXPECT_TRUE(ann.query.Record() == later);
        EXPECT_EQ(ann.page.requests, 2);
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongOnlineRatingQueryTest, ARetiredRecordIsNoRatedMatchYet) {
        MahjongHubWorld world;
        world.KeepRecords();
        StoreHubRecord(world, kTestAccount, RetiredHubRecord());
        Asker ann(world, kTestAccount);

        ann.query.Start(kUrl);

        ASSERT_TRUE(ann.Reaches(OnlineRatingState::NoMatches));
        EXPECT_TRUE(ann.query.Record() == RatingRecord{});
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongOnlineRatingQueryTest, WithoutAServerAddressOrAPageThereIsNothingToAsk) {
        MahjongHubWorld world;
        world.KeepRecords();
        Asker ann(world, kTestAccount);
        ann.query.Start({});
        EXPECT_TRUE(ann.query.State() == OnlineRatingState::Unavailable);
        EXPECT_EQ(ann.page.requests, 0);

        HubClientLinks links;
        OnlineRatingQuery withoutPage(world.MakeClientSettings(links));
        withoutPage.Start(kUrl);
        EXPECT_TRUE(withoutPage.State() == OnlineRatingState::Unavailable);
        withoutPage.Update(world.Now());
        EXPECT_TRUE(links.links.empty());
        EXPECT_TRUE(ann.links.links.empty());
    }

    TEST(MahjongOnlineRatingQueryTest, WithoutASignInThatTheServerTakesThePlayerIsToldToSignIn) {
        MahjongHubWorld world;
        world.KeepRecords();
        Asker guest(world, {});
        guest.query.Start(kUrl);
        ASSERT_TRUE(guest.Reaches(OnlineRatingState::SignIn));
        EXPECT_TRUE(guest.links.links.empty()) << "the server was asked without a ticket";

        Asker refused(world, kTestAccount);
        refused.page.forged = "bt1.not.signed";
        refused.query.Start(kUrl);
        ASSERT_TRUE(refused.Reaches(OnlineRatingState::SignIn));
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongOnlineRatingQueryTest, AServerWithoutRatingsSaysThatItKeepsNone) {
        MahjongHubWorld world;
        Asker ann(world, kTestAccount);

        ann.query.Start(kUrl);
        ASSERT_TRUE(ann.Reaches(OnlineRatingState::NoRatings));
        ExpectJudgedClean(world.Judge());
    }

    TEST(MahjongOnlineRatingQueryTest, AServerThatRefusesTheConnectionIsUnreachableAndADroppedQuestionSendsNothing) {
        MahjongHubWorld world;
        world.KeepRecords();
        world.SetRefusing(true);
        Asker ann(world, kTestAccount);
        ann.query.Start(kUrl);
        ASSERT_TRUE(ann.Reaches(OnlineRatingState::Unreachable));
        const size_t connections = ann.links.links.size();

        world.SetRefusing(false);
        ann.page.holds = true;
        ann.query.Start(kUrl);
        ann.Settle();
        EXPECT_TRUE(ann.query.State() == OnlineRatingState::Asking);
        ann.query.Stop();
        ann.page.holds = false;
        ann.Settle();

        EXPECT_TRUE(ann.query.State() == OnlineRatingState::Idle);
        EXPECT_EQ(ann.links.links.size(), connections);
    }

}  // namespace BECore::Mahjong::Tests
