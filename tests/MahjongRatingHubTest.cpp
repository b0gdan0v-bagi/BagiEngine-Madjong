#include <BECore/Rooms/RoomClientPlayer.h>
#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/Online/RatingRecord.h>
#include <Rooms/RoomErrors.h>
#include <gtest/gtest.h>
#include <tests/MahjongHubTransport.h>
#include <tests/MahjongOnlineTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::kOtherTestAccount;
        using BECore::Tests::kTestAccount;
        using BECore::Tests::RoomClientPlayer;

        constexpr int kStepLimit = 60000;
        /// Enough for what is on its way to arrive
        constexpr int kSettleSteps = 200;
        /// Hands played before somebody leaves a match in the middle
        constexpr int kHandsBeforeLeaving = 2;

        /// A person at a rated table: a `RoomClient` on the transports of the world, which plays the first action it is offered
        struct RatedPlayer : RoomClientPlayer {
            explicit RatedPlayer(MahjongHubWorld& world) {
                client = MakeUnique<RoomClient>(world.MakeClientSettings(links));
            }

            ~RatedPlayer() {
                // The transports of the client use the links
                client.reset();
            }

            [[nodiscard]] size_t Records() const {
                return Count(RoomClientEventKind::RecordChanged);
            }

            HubClientLinks links;
            /// Off: it sends nothing over the score table after the last hand
            bool settlesTheMatch = true;
        };

        /// Rooms of a hub that takes tickets and keeps records in memory; at the end the judge has to have found nothing
        class MahjongRatingHubTest : public ::testing::Test {
        protected:
            MahjongRatingHubTest() {
                _world.KeepRecords();
            }

            void TearDown() override {
                ExpectJudgedClean(_world.Judge());
            }

            RatedPlayer& AddPlayer() {
                _players.push_back(MakeUnique<RatedPlayer>(_world));
                return *_players.back();
            }

            /// A room of a short match against the weakest computers; the host has the account unless that is empty
            RatedPlayer& Host(StringView account) {
                RatedPlayer& host = AddPlayer();
                const String ticket = account.empty() ? String() : MakeHubTicket(account);
                EXPECT_TRUE(host.client->Host(kUrl, kSeatedGameName, "Ann", kShortMatchOptions, false, std::nullopt, ticket).has_value());
                EXPECT_TRUE(StepUntil([&] { return host.client->IsInRoom(); }));
                return host;
            }

            /// A second person in the room of @p host, a guest when @p account is empty
            RatedPlayer& Join(const RatedPlayer& host, StringView account) {
                RatedPlayer& guest = AddPlayer();
                const String ticket = account.empty() ? String() : MakeHubTicket(account);
                EXPECT_TRUE(guest.client->Join(kUrl, host.client->GetRoom(), "Bob", ticket).has_value());
                EXPECT_TRUE(StepUntil([&] { return guest.client->IsInRoom(); }));
                return guest;
            }

            void Start(RatedPlayer& host) {
                ASSERT_TRUE(host.client->Start().has_value());
                ASSERT_TRUE(StepUntil([&] { return host.client->HasView() && _world.Game() != nullptr; }));
            }

            void Step() {
                _world.Advance(kHubTick);
                for (const auto& player : _players) {
                    player->client->Poll(_world.Now());
                    player->TakeEvents();
                    const bool overTheLastTable = _world.Game() != nullptr && IsLastScoreTable(*_world.Game());
                    if (player->settlesTheMatch || !overTheLastTable) {
                        EXPECT_TRUE(player->ActIfItsTurn());
                    }
                }
            }

            template <typename TDone>
            [[nodiscard]] bool StepUntil(TDone done) {
                for (int step = 0; step < kStepLimit && !done(); ++step) {
                    Step();
                }
                return done();
            }

            void Settle() {
                for (int step = 0; step < kSettleSteps; ++step) {
                    Step();
                }
            }

            /// What the store holds of the account, empty for nothing
            [[nodiscard]] SeatedRecord Stored(StringView account) {
                const std::expected<SeatedRecord, ControlError> record = _world.Records().ReadRecord(kSeatedGameName, account);
                EXPECT_TRUE(record.has_value());
                return record ? *record : SeatedRecord{};
            }

            MahjongHubWorld _world;
            Vector<UniquePtr<RatedPlayer>> _players;
        };

        RatingSeat NewAccount(int points, bool deserted = false) {
            return RatingSeat{true, true, kStartRating, 0, {deserted, points}};
        }

        RatingSeat Computer(int points) {
            const Optional<int> rating = ComputerRatingOf(*LevelOf(kMinLevel), *RulesCodeOf(kClassicRulesName), kShortMatchHands);
            EXPECT_TRUE(rating.has_value());
            return RatingSeat{true, false, rating.value_or(kStartRating), 0, {false, points}};
        }

        RatingChanges Rated(const RatingSeats& seats) {
            return RateMatchByPoints(seats, PointRatingMatch{kShortMatchHands, kClassicRatingUnit});
        }

        /// The first record of an account that `RateMatchByPoints` moved so
        RatingRecord FirstRecord(const RatingChange& change, const SeatScores& scores) {
            return RatingRecord{change.rating, 1, change.change, scores, MatchHalvesOf(kShortMatchHands)};
        }

        void ExpectRecord(const SeatedRecord& seated, const RatingRecord& expected) {
            const Optional<RatingRecord> record = ReadRatingRecord(seated.data);
            ASSERT_TRUE(record.has_value()) << "not a record: " << seated.data.c_str();
            EXPECT_TRUE(*record == expected) << seated.data.c_str() << " is not " << WriteRatingRecord(expected).c_str();
            EXPECT_EQ(seated.number, Optional<int64_t>(expected.rating));
        }

    }  // namespace

    TEST_F(MahjongRatingHubTest, AFinishedMatchIsStoredOnceSentToItsPlayersAndShownInTheirNextRoom) {
        RatedPlayer& ann = Host(kTestAccount);
        RatedPlayer& bob = Join(ann, kOtherTestAccount);
        EXPECT_TRUE(ann.client->HasAccount() && bob.client->HasAccount());
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        ASSERT_TRUE(StepUntil([&] { return ann.Records() > 0 && bob.Records() > 0; }));
        Settle();

        const SeatScores scores = _world.Game()->GetMatch().Scores();
        const RatingChanges changes = Rated({NewAccount(scores[0]), NewAccount(scores[1]), Computer(scores[2]), Computer(scores[3])});
        ASSERT_EQ(ann.client->GetSeat(), 0);
        ASSERT_EQ(bob.client->GetSeat(), 1);
        EXPECT_EQ(ann.Records(), 1u);
        EXPECT_EQ(bob.Records(), 1u);
        ExpectRecord(ann.client->GetRecord().record, FirstRecord(changes[0], scores));
        ExpectRecord(bob.client->GetRecord().record, FirstRecord(changes[1], scores));
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));
        ExpectRecord(Stored(kOtherTestAccount), FirstRecord(changes[1], scores));

        // Leaving the finished room settles nothing again
        ASSERT_TRUE(ann.client->Leave().has_value());
        ASSERT_TRUE(bob.client->Leave().has_value());
        Settle();
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));

        RatedPlayer& again = Host(kTestAccount);
        const auto shown = [&] { return !again.client->GetLobby().seats.empty() && again.client->GetLobby().seats[0].number.has_value(); };
        ASSERT_TRUE(StepUntil(shown));
        EXPECT_TRUE(again.client->GetLobby().seats[0].account);
        EXPECT_EQ(again.client->GetLobby().seats[0].number, Optional<int64_t>(changes[0].rating));
    }

    TEST_F(MahjongRatingHubTest, ARetiredRecordShowsItsOldNumberUntilTheFirstMatchWritesTheNewOne) {
        StoreHubRecord(_world, kTestAccount, RetiredHubRecord());
        RatedPlayer& ann = Host(kTestAccount);
        const auto shown = [&] { return !ann.client->GetLobby().seats.empty() && ann.client->GetLobby().seats[0].number.has_value(); };
        ASSERT_TRUE(StepUntil(shown));
        EXPECT_EQ(ann.client->GetLobby().seats[0].number, Optional<int64_t>(1900)) << "the store's number is the engine's, the rule is not asked";
        RatedPlayer& bob = Join(ann, kOtherTestAccount);
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        ASSERT_TRUE(StepUntil([&] { return ann.Records() > 0 && bob.Records() > 0; }));
        Settle();

        const SeatScores scores = _world.Game()->GetMatch().Scores();
        const RatingChanges changes = Rated({NewAccount(scores[0]), NewAccount(scores[1]), Computer(scores[2]), Computer(scores[3])});
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));
        ExpectRecord(ann.client->GetRecord().record, FirstRecord(changes[0], scores));
    }

    TEST_F(MahjongRatingHubTest, WhoLeavesAMatchInTheMiddleTakesTheLossOfADeserter) {
        RatedPlayer& ann = Host(kTestAccount);
        RatedPlayer& bob = Join(ann, kOtherTestAccount);
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        ASSERT_TRUE(StepUntil([&] { return _world.Game()->GetMatch().HandsPlayed() >= kHandsBeforeLeaving; }));
        ASSERT_FALSE(_world.Game()->IsFinished());

        ASSERT_TRUE(bob.client->Leave().has_value());
        ASSERT_TRUE(StepUntil([&] { return ann.Records() > 0; }));

        const SeatScores scores = _world.Game()->GetMatch().Scores();
        const RatingChanges changes = Rated({NewAccount(scores[0]), NewAccount(scores[1], true), Computer(scores[2]), Computer(scores[3])});
        ExpectRecord(Stored(kOtherTestAccount), FirstRecord(changes[1], scores));
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));
        EXPECT_LT(changes[1].change, 0);
        EXPECT_EQ(bob.Records(), 0u) << "a record is sent to a member only";
    }

    TEST_F(MahjongRatingHubTest, WhoLeavesOverTheLastScoreTableIsRatedByPlace) {
        RatedPlayer& ann = Host(kTestAccount);
        RatedPlayer& bob = Join(ann, kOtherTestAccount);
        ann.settlesTheMatch = false;
        bob.settlesTheMatch = false;
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        ASSERT_TRUE(StepUntil([&] { return IsLastScoreTable(*_world.Game()); }));
        Settle();
        ASSERT_FALSE(_world.Game()->IsFinished());
        Match settled = _world.Game()->GetMatch();
        ASSERT_TRUE(settled.EndHand().has_value());
        const SeatScores scores = settled.Scores();
        // The better placed of the two leaves, so that a deserter's loss would differ from the loss or gain of its place
        const size_t leaver = scores[0] >= scores[1] ? 0 : 1;
        RatingSeats seats = {NewAccount(scores[0]), NewAccount(scores[1]), Computer(scores[2]), Computer(scores[3])};
        const RatingChanges byPlace = Rated(seats);
        seats[leaver].standing.deserted = true;
        ASSERT_NE(Rated(seats)[leaver].change, byPlace[leaver].change);

        RatedPlayer& gone = leaver == 0 ? ann : bob;
        RatedPlayer& stays = leaver == 0 ? bob : ann;
        ASSERT_TRUE(gone.client->Leave().has_value());
        stays.settlesTheMatch = true;
        ASSERT_TRUE(StepUntil([&] { return stays.Records() > 0; }));

        ExpectRecord(Stored(leaver == 0 ? kTestAccount : kOtherTestAccount), FirstRecord(byPlace[leaver], scores));
        ExpectRecord(Stored(leaver == 0 ? kOtherTestAccount : kTestAccount), FirstRecord(byPlace[1 - leaver], scores));
    }

    TEST_F(MahjongRatingHubTest, AHostWhoLeavesARoomAloneLosesToTheThreeComputers) {
        RatedPlayer& ann = Host(kTestAccount);
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        Settle();
        const SeatScores scores = _world.Game()->GetMatch().Scores();
        ASSERT_FALSE(_world.Game()->IsFinished());

        ASSERT_TRUE(ann.client->Leave().has_value());
        EXPECT_EQ(_world.Game(), nullptr) << "a room nobody is in is closed";
        ASSERT_TRUE(StepUntil([&] { return !Stored(kTestAccount).data.empty(); }));

        const RatingChanges changes = Rated({NewAccount(scores[0], true), Computer(scores[1]), Computer(scores[2]), Computer(scores[3])});
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));
        EXPECT_LT(changes[0].rating, kStartRating);
    }

    TEST_F(MahjongRatingHubTest, AGuestAtTheTableIsInNoPairAndKeepsNothing) {
        RatedPlayer& ann = Host(kTestAccount);
        RatedPlayer& guest = Join(ann, {});
        EXPECT_FALSE(guest.client->HasAccount());
        ASSERT_NO_FATAL_FAILURE(Start(ann));
        Settle();
        const SeatScores scores = _world.Game()->GetMatch().Scores();

        ASSERT_TRUE(guest.client->Leave().has_value());
        ASSERT_TRUE(ann.client->Leave().has_value());
        ASSERT_TRUE(StepUntil([&] { return !Stored(kTestAccount).data.empty(); }));

        const RatingChanges changes = Rated({NewAccount(scores[0], true), RatingSeat{}, Computer(scores[2]), Computer(scores[3])});
        ExpectRecord(Stored(kTestAccount), FirstRecord(changes[0], scores));
        EXPECT_EQ(guest.Records(), 0u);
    }

    TEST_F(MahjongRatingHubTest, OneAccountGetsNoSecondSeatOfARoom) {
        const RatedPlayer& ann = Host(kTestAccount);
        RatedPlayer& again = AddPlayer();

        ASSERT_TRUE(again.client->Join(kUrl, ann.client->GetRoom(), "Ann too", MakeHubTicket(kTestAccount)).has_value());
        ASSERT_TRUE(StepUntil([&] { return again.Find(RoomClientEventKind::Error) != nullptr; }));

        EXPECT_EQ(again.Find(RoomClientEventKind::Error)->code, String(RoomErrors::kAccountInRoom));
        EXPECT_FALSE(again.client->IsInRoom());
    }

}  // namespace BECore::Mahjong::Tests
