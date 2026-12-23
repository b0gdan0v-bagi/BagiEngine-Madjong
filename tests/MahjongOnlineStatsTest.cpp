#include <BECore/GameManager/CoreManager.h>
#include <Common/JsonDoc.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Online/OnlineStats.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongGameOnlineTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kFolderPrefix = "BagiMahjongOnlineStatsTest";
        constexpr const char* kStatsFile = "stats.save";
        constexpr StringView kDate = "2026-12-03";
        constexpr const char* kName = "Ann";
        /// Steps of `kHubTick`: more than any one wait of a case needs, a whole hand included.
        constexpr int kRunSteps = 20000;
        /// Steps of a world whose absent player lets the others finish the match: past the grace, short of the abandoned room.
        constexpr int kAwaySteps = 40000;
        /// Not the host's seat at the start, and one that both wins and gives away a hand in the world's match.
        constexpr Seat kOtherSeat = kSeat2;
        /// Discards on the table that are well inside a hand.
        constexpr size_t kMidHandDiscards = 6;

        /// The numbers of one seat that the finished hands of the server's match come to, each noted while it is on show.
        class ServerHands {
        public:
            void Note(const Match& match, Seat person) {
                const HandModel& hand = match.Hand();
                ASSERT_EQ(hand.GetPhase(), Phase::Finished);
                const HandResult& result = *hand.Result();
                const HandSettlement settlement = SettleHand(hand);
                ++_sums.hands;
                if (result.kind == ResultKind::Drawn) {
                    ++_sums.handsDrawn;
                } else if (result.winner == person) {
                    const int score = settlement.scores[person];
                    ++_sums.handsWon;
                    _sums.wonScoreSum += score;
                    if (_bestTiles.empty() || score > _sums.best.score) {
                        _sums.best.score = score;
                        _sums.best.doubles = settlement.breakdowns[static_cast<size_t>(person)].doubles;
                        _bestTiles = WinningTilesOf(result, &hand.GetHand(person));
                    }
                } else if (result.from == person) {
                    ++_sums.handsGivenAway;
                }
            }

            void ExpectHands(const MahjongRulesStats& counted) const {
                EXPECT_EQ(counted.hands, _sums.hands);
                EXPECT_EQ(counted.handsWon, _sums.handsWon);
                EXPECT_EQ(counted.handsGivenAway, _sums.handsGivenAway);
                EXPECT_EQ(counted.handsDrawn, _sums.handsDrawn);
                EXPECT_EQ(counted.wonScoreSum, _sums.wonScoreSum);
                EXPECT_EQ(counted.best.score, _sums.best.score);
                EXPECT_EQ(counted.best.doubles, _sums.best.doubles);
                EXPECT_EQ(ParseTiles(StringView(counted.best.tiles.c_str(), counted.best.tiles.size())), Optional<Vector<Tile>>(_bestTiles));
                if (!_bestTiles.empty()) {
                    EXPECT_EQ(counted.best.date, kDate);
                }
            }

            [[nodiscard]] int64_t Won() const {
                return _sums.handsWon;
            }

            [[nodiscard]] int64_t GivenAway() const {
                return _sums.handsGivenAway;
            }

        private:
            MahjongRulesStats _sums;
            Vector<Tile> _bestTiles;
        };

        /// A `MahjongGame` with a save folder that plays rooms of the hub world, frame by frame as the scene does, with no scene.
        class MahjongOnlineStatsTest : public MahjongGameOnlineFixture {
        protected:
            void SetUp() override {
                EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
                folder = TestTempDirectory(kFolderPrefix);
                RemoveDirectory(folder);
                SetMatchSaveDirectory(folder);
                StartGame();
            }

            void TearDown() override {
                game.Reset();
                SetMatchSaveDirectory(Path());
                RemoveDirectory(folder);
                CoreManager::GetUIStrings().Clear();
            }

            void StartGame() {
                game = StartedGame();
                game->SetStatsDate([] { return String(kDate); });
            }

            /// The world moves, the client reads, the table is shown (which counts) and the slots are written; the guests read.
            void Frame() {
                world.Advance(kHubTick);
                game->GetOnline().Update(world.Now());
                game->SyncOnlineTable();
                game->FlushSave();
                for (HubPlayer* guest : guests) {
                    guest->Update();
                }
            }

            /// Sends what a computer of the room would do in the place of the game's seat (a seat that only takes the first listed action
            /// wins no hand); once per version, and the ready check only with @p withNextHand.
            void Act(bool withNextHand) {
                OnlineClient& client = game->GetOnline();
                const OnlineTable& table = Table();
                if (client.Stage() != OnlineStage::Game || table.actions.empty() || table.version == _actedVersion || (!withNextHand && table.actions.front().nextHand)) {
                    return;
                }
                _actedVersion = table.version;
                EXPECT_TRUE(client.Act(ComputersChoice(table)));
            }

            /// The index among the actions of @p table of what the server's computer chooses for its seat; 0 when it is not listed.
            [[nodiscard]] size_t ComputersChoice(const OnlineTable& table) const {
                String text;
                JsonWriter writer(text);
                if (!world.Game()->ChooseComputerAction(table.seat, writer)) {
                    return 0;
                }
                const JsonDoc parsed(text);
                const std::expected<ControlAction, ControlError> chosen = ActionFromJson(parsed.Root());
                for (size_t at = 0; chosen && at < table.actions.size(); ++at) {
                    if (table.actions[at].nextHand == chosen->nextHand && table.actions[at].hand == chosen->hand) {
                        return at;
                    }
                }
                return 0;
            }

            /// Frames until @p done: the game's seat plays, and the guests play and send their ready check at once.
            template <typename TDone>
            ::testing::AssertionResult Run(TDone done, bool withNextHand = false) {
                for (int step = 0; step < kRunSteps; ++step) {
                    if (done()) {
                        return ::testing::AssertionSuccess();
                    }
                    Frame();
                    if (!done()) {
                        Act(withNextHand);
                    }
                    for (HubPlayer* guest : guests) {
                        guest->ActFirst();
                    }
                }
                return ::testing::AssertionFailure() << "the room did not get there";
            }

            [[nodiscard]] const OnlineTable& Table() {
                return game->GetOnline().Table();
            }

            [[nodiscard]] bool InRoomStage(OnlineStage stage) {
                return game->GetOnline().Stage() == stage;
            }

            [[nodiscard]] bool Reads(SessionPhase phase) {
                return InRoomStage(OnlineStage::Game) && game->IsOnlineTable() && Table().phase == phase;
            }

            void Host(const char* name = kName) {
                ASSERT_TRUE(game->GetOnline().Host(kUrl, name, OnlineRoomOptions{kShortMatchHands, kMinLevel}));
                ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Lobby); }));
            }

            void Sit(Seat seat) {
                ASSERT_TRUE(game->GetOnline().ChooseSeat(seat));
                world.SetChosenSeat(links, seat);
                ASSERT_TRUE(Run([&] { return game->GetOnline().Lobby().seats[static_cast<size_t>(seat)].mine; }));
            }

            void StartRoom() {
                ASSERT_TRUE(game->GetOnline().Start());
                ASSERT_TRUE(Run([&] { return Reads(SessionPhase::Playing); }));
            }

            void HostAndStart() {
                ASSERT_NO_FATAL_FAILURE(Host());
                ASSERT_NO_FATAL_FAILURE(StartRoom());
            }

            /// Until the game reads a finished hand; its ready check is not sent.
            void PlayHand() {
                ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Game) && Table().phase != SessionPhase::Playing; }));
            }

            /// The ready check of the game's seat, until the next hand or the end of the match is read.
            void NextHand() {
                ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Game) && Table().phase != SessionPhase::HandOver; }, true));
            }

            /// The whole rest of the match, until its end is read; @p hands notes each hand when it is given.
            void PlayToTheEnd(ServerHands* hands = nullptr) {
                while (!Reads(SessionPhase::MatchOver)) {
                    ASSERT_NO_FATAL_FAILURE(PlayHand());
                    if (Reads(SessionPhase::MatchOver)) {
                        break;
                    }
                    if (hands != nullptr) {
                        ASSERT_NO_FATAL_FAILURE(hands->Note(world.Game()->GetMatch(), Table().seat));
                    }
                    ASSERT_NO_FATAL_FAILURE(NextHand());
                }
            }

            /// The server sends the same table once more.
            void SendTheViewAgain() {
                const uint64_t version = Table().version;
                world.Game()->AnnounceChange();
                ASSERT_TRUE(Run([&] { return Table().version > version; }));
            }

            /// The connection breaks and the client comes back by itself.
            void Reconnect() {
                const size_t connections = links.links.size();
                world.Sever(links.Last());
                Frame();
                ASSERT_TRUE(InRoomStage(OnlineStage::Reconnecting));
                ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Game); }));
                ASSERT_GT(links.links.size(), connections);
            }

            /// The program is closed and opened again, and the player returns to the room by the stored session.
            void Reload() {
                game->Stop();
                game.Reset();
                links.links.clear();
                StartGame();
                ASSERT_TRUE(game->StoredOnline().session.IsValid());
                ASSERT_TRUE(game->GetOnline().Resume(game->StoredOnline().session));
                ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Game) && game->IsOnlineTable(); }));
            }

            [[nodiscard]] const MahjongOnlineStats& Online() const {
                return game->GetStats().online;
            }

            [[nodiscard]] int64_t CountedHands() const {
                return TotalsOverAll(game->GetStats(), StatsSource::Online).sums.hands;
            }

            [[nodiscard]] MahjongStatsSave StoredStats() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                const std::expected<MahjongStatsSave, SaveProblem> loaded = store.LoadStats();
                EXPECT_TRUE(loaded.has_value()) << (loaded ? "" : loaded.error().detail.c_str());
                return loaded.value_or(MahjongStatsSave{});
            }

            Path folder;
            IntrusivePtr<MahjongGame> game;
            Vector<HubPlayer*> guests;

        private:
            uint64_t _actedVersion = std::numeric_limits<uint64_t>::max();
        };

        /// A finished hand as a view of seat 0 would hold it: seat 0 won on a discard of seat 1, with a pung taken from seat 2.
        OnlineTable FinishedTable() {
            OnlineTable table;
            table.seat = kSeat0;
            table.phase = SessionPhase::HandOver;
            table.handsPlayed = 3;
            table.version = 90;
            table.discards = {DiscardEntry{T("9m"), kSeat3}, DiscardEntry{T("2s"), kSeat2}};
            OnlineResult& result = table.result.emplace();
            result.kind = ResultKind::Win;
            result.winner = kSeat0;
            result.winningTile = T("4s");
            result.source = WinSource::Discard;
            result.from = kSeat1;
            result.seats[kSeat0].concealed = Require(ParseTiles("2p 3p 4p 4s 4s 6s 7m 8m 9m Ew Ew"));
            result.seats[kSeat0].melds = {Meld{MeldKind::Pung, false, T("Rd"), kSeat2, true, T("Rd")}};
            result.seats[kSeat1].concealed = Require(ParseTiles("1p 1p 2p"));
            result.seats[kSeat2].concealed = Require(ParseTiles("5p 5p"));
            result.seats[kSeat3].concealed = Require(ParseTiles("7s 8s"));
            result.scores = {320, 8, 16, 0};
            result.breakdowns[kSeat0].doubles = 2;
            return table;
        }

    }  // namespace

    TEST(MahjongOnlineStatsKeyTest, TheKeyOfAFinishedHandIsTheSameInEveryViewOfItAndAnothersIsNot) {
        EXPECT_EQ(OnlineHandKey(OnlineTable{}), 0u) << "no result";
        const OnlineTable table = FinishedTable();
        const uint64_t key = OnlineHandKey(table);
        EXPECT_NE(key, 0u);

        OnlineTable later = table;
        later.phase = SessionPhase::MatchOver;
        later.version += 5;
        later.handsPlayed += 1;
        later.ready = {true, true, true, true};
        later.east = kSeat2;
        later.seats[kSeat0].score = 2320;
        later.seats[kSeat0].wind = Wind::North;
        EXPECT_EQ(OnlineHandKey(later), key) << "the settled hand is the same hand";

        const auto changed = [&table](const auto& change) {
            OnlineTable other = table;
            change(other);
            return OnlineHandKey(other);
        };
        EXPECT_NE(changed([](OnlineTable& other) { other.seat = kSeat1; }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.discards.pop_back(); }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.discards[0].seat = kSeat1; }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->kind = ResultKind::Drawn; }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->winner = kSeat2; }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->winningTile = T("5s"); }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->seats[kSeat3].concealed.back() = T("9s"); }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->seats[kSeat0].melds[0].from = kSeat3; }), key);
        EXPECT_NE(changed([](OnlineTable& other) { other.result->seats[kSeat1].bonus.push_back(Tile::FromFlower(0)); }), key);
        EXPECT_NE(changed([](OnlineTable& other) {
                      other.result->seats[kSeat2].concealed.pop_back();
                      other.result->seats[kSeat2].bonus.push_back(T("5p"));
                  }),
                  key)
            << "where a tile lies counts";
    }

    TEST(MahjongOnlineStatsKeyTest, TheHandOfTheSeatIsOneOfFourKinds) {
        OnlineTable table = FinishedTable();
        const StatsHand won = OnlineStatsHandOf(table);
        ASSERT_EQ(won.kind, StatsHandKind::Won);
        EXPECT_EQ(won.score, 320);
        EXPECT_EQ(won.doubles, 2);
        EXPECT_EQ(won.tiles, Require(ParseTiles("Rd Rd Rd 2p 3p 4p 4s 6s 7m 8m 9m Ew Ew 4s")));

        table.seat = kSeat1;
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::GivenAway);
        table.result->source = WinSource::RobbedKong;
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::GivenAway);
        table.seat = kSeat2;
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::Other);
        table.result->source = WinSource::SelfDraw;
        table.result->from = kSeat0;
        table.seat = kSeat1;
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::Other);

        table.result->kind = ResultKind::Drawn;
        table.result->winner = kNoSeat;
        table.result->from = kNoSeat;
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::Drawn);
        table.result.reset();
        EXPECT_EQ(OnlineStatsHandOf(table).kind, StatsHandKind::Other);
    }

    TEST(MahjongOnlineStatsKeyTest, TheMatchIsTheTableOfTheEndAsItsSeatSeesIt) {
        OnlineTable table = FinishedTable();
        table.phase = SessionPhase::MatchOver;
        table.handsPlayed = kShortMatchHands;
        table.seat = kSeat2;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            table.seats[static_cast<size_t>(seat)].score = 1000 + seat;
        }
        const StatsMatch match = OnlineStatsMatchOf(table);
        EXPECT_EQ(match.rules, String(kClassicRulesName)) << "a table made by hand stands for the classic";
        EXPECT_EQ(match.hands, kShortMatchHands);
        EXPECT_EQ(match.person, kSeat2);
        EXPECT_EQ(match.scores, (SeatScores{1000, 1001, 1002, 1003}));
    }

    TEST_F(MahjongOnlineStatsTest, AWholeMatchOfARoomIsCountedHandByHandAndAtItsEnd) {
        // The numbers have to follow the seat of the view
        ASSERT_NO_FATAL_FAILURE(Host());
        ASSERT_NO_FATAL_FAILURE(Sit(kOtherSeat));
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        const Seat seat = Table().seat;
        ASSERT_EQ(seat, kOtherSeat);
        ServerHands hands;
        uint64_t key = 0;
        while (!Reads(SessionPhase::MatchOver)) {
            ASSERT_NO_FATAL_FAILURE(PlayHand());
            ASSERT_EQ(Table().phase, SessionPhase::HandOver);
            ASSERT_NO_FATAL_FAILURE(hands.Note(world.Game()->GetMatch(), seat));
            key = OnlineHandKey(Table());
            ASSERT_EQ(Online().totals.size(), 1u);
            ASSERT_NO_FATAL_FAILURE(hands.ExpectHands(Online().totals[0]));
            EXPECT_EQ(Online().lastHand, key);
            EXPECT_EQ(Online().totals[0].matches, 0);
            EXPECT_TRUE(Online().recent.empty());
            EXPECT_EQ(StoredStats(), game->GetStats()) << "the slot is written in a room too";
            ASSERT_NO_FATAL_FAILURE(NextHand());
        }
        ASSERT_GT(hands.Won(), 0) << "the seed has to give the seat a win";
        ASSERT_GT(hands.GivenAway(), 0) << "and a hand given away";

        const Match& match = world.Game()->GetMatch();
        EXPECT_EQ(OnlineHandKey(Table()), key) << "the last hand, seen again at the end";
        EXPECT_EQ(Online().lastMatch, key);
        const MahjongRulesStats& counted = Online().totals[0];
        EXPECT_EQ(counted.rules, "classic");
        ASSERT_NO_FATAL_FAILURE(hands.ExpectHands(counted));
        EXPECT_EQ(counted.hands, static_cast<int64_t>(match.History().size()));
        const int place = PlaceOf(match.Scores(), seat);
        EXPECT_EQ(counted.matches, 1);
        EXPECT_EQ(counted.matchScoreSum, match.Scores()[seat]);
        EXPECT_EQ((Array<int64_t, kSeatCount>{counted.firsts, counted.seconds, counted.thirds, counted.fourths}),
                  (Array<int64_t, kSeatCount>{place == 1 ? 1 : 0, place == 2 ? 1 : 0, place == 3 ? 1 : 0, place == 4 ? 1 : 0}));
        ASSERT_EQ(Online().recent.size(), 1u);
        const MahjongRecentMatch& recent = Online().recent[0];
        EXPECT_EQ(recent.date, kDate);
        EXPECT_EQ(recent.rules, "classic");
        EXPECT_EQ(recent.hands, match.HandsPlayed()) << "a replayed drawn hand is not among them: a view counts none";
        EXPECT_TRUE(recent.levels.empty());
        EXPECT_EQ(recent.seat, seat);
        EXPECT_EQ(recent.place, place);
        EXPECT_EQ(recent.scores, Vector<int32_t>(match.Scores().begin(), match.Scores().end()));

        EXPECT_FALSE(HasStats(game->GetStats(), StatsSource::Device)) << "a room is no match against computers on this machine";
        EXPECT_TRUE(game->GetStats().matchId.empty());
        EXPECT_EQ(StoredStats(), game->GetStats());
        ExpectJudgedClean(world.Judge());
    }

    TEST_F(MahjongOnlineStatsTest, TheScreenOfStatisticsOpensOnTheSourceOfTheTable) {
        game->CloseSetup();
        ASSERT_TRUE(game->OpenStats());
        EXPECT_EQ(game->GetStatsScreen().Source(), StatsSource::Device);

        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_TRUE(game->OpenStats());
        EXPECT_EQ(game->GetStatsScreen().Source(), StatsSource::Online);

        ASSERT_TRUE(game->GetOnline().Leave());
        ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Idle) && !game->IsOnlineTable(); }));
        game->CloseOnline();
        game->CloseSetup();
        ASSERT_TRUE(game->OpenStats());
        EXPECT_EQ(game->GetStatsScreen().Source(), StatsSource::Device);
    }

    TEST_F(MahjongOnlineStatsTest, AViewThatComesAgainCountsNothing) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        MahjongStatsSave counted = game->GetStats();
        uint64_t version = game->StatsVersion();
        ASSERT_NO_FATAL_FAILURE(SendTheViewAgain());
        EXPECT_EQ(game->GetStats(), counted);
        EXPECT_EQ(game->StatsVersion(), version);

        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        counted = game->GetStats();
        version = game->StatsVersion();
        EXPECT_EQ(Online().recent.size(), 1u);
        ASSERT_NO_FATAL_FAILURE(SendTheViewAgain());
        EXPECT_EQ(game->GetStats(), counted);
        EXPECT_EQ(game->StatsVersion(), version);
    }

    TEST_F(MahjongOnlineStatsTest, AReconnectCountsNothingTwice) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_TRUE(Run([&] { return Table().discards.size() >= kMidHandDiscards; }));
        ASSERT_EQ(Table().phase, SessionPhase::Playing);
        ASSERT_NO_FATAL_FAILURE(Reconnect());  // mid-hand
        EXPECT_EQ(CountedHands(), 0);

        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
        MahjongStatsSave counted = game->GetStats();
        ASSERT_NO_FATAL_FAILURE(Reconnect());  // on a score table
        EXPECT_EQ(game->GetStats(), counted);

        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        counted = game->GetStats();
        EXPECT_EQ(CountedHands(), static_cast<int64_t>(world.Game()->GetMatch().History().size()));
        EXPECT_EQ(Online().recent.size(), 1u);
        ASSERT_NO_FATAL_FAILURE(Reconnect());  // at the end
        EXPECT_EQ(game->GetStats(), counted);
    }

    TEST_F(MahjongOnlineStatsTest, AReloadCountsNothingTwice) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        MahjongStatsSave counted = game->GetStats();
        ASSERT_EQ(CountedHands(), 1);
        ASSERT_NO_FATAL_FAILURE(Reload());  // on a score table
        ASSERT_EQ(Table().phase, SessionPhase::HandOver);
        EXPECT_EQ(game->GetStats(), counted);

        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        counted = game->GetStats();
        EXPECT_EQ(CountedHands(), static_cast<int64_t>(world.Game()->GetMatch().History().size()));
        ASSERT_EQ(Online().recent.size(), 1u);
        ASSERT_NO_FATAL_FAILURE(Reload());  // at the end
        ASSERT_EQ(Table().phase, SessionPhase::MatchOver);
        EXPECT_EQ(game->GetStats(), counted);
        EXPECT_FALSE(HasStats(game->GetStats(), StatsSource::Device));
    }

    TEST_F(MahjongOnlineStatsTest, ARoomLeftEarlyKeepsItsHandsAndAddsNoMatch) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_TRUE(game->GetOnline().Leave());
        ASSERT_TRUE(Run([&] { return InRoomStage(OnlineStage::Idle) && !game->IsOnlineTable(); }));
        EXPECT_EQ(CountedHands(), 2);
        EXPECT_EQ(TotalsOverAll(game->GetStats(), StatsSource::Online).sums.matches, 0);
        EXPECT_TRUE(Online().recent.empty());

        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 3) << "the next room counts on";
        EXPECT_TRUE(Online().recent.empty());
    }

    TEST_F(MahjongOnlineStatsTest, HandsPlayedWhileAwayAreNotMadeUpAndTheMatchCountsWhenItsEndIsRead) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        const Seat seat = Table().seat;
        ServerHands hands;
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_NO_FATAL_FAILURE(hands.Note(world.Game()->GetMatch(), seat));

        // The client reads nothing while the world goes on: past the grace a computer plays its seat
        world.Sever(links.Last());
        for (int step = 0; step < kAwaySteps && !world.Game()->IsFinished(); ++step) {
            world.Advance(kHubTick);
        }
        ASSERT_TRUE(world.Game()->IsFinished());
        ASSERT_TRUE(Run([&] { return Reads(SessionPhase::MatchOver); }));
        const Match& match = world.Game()->GetMatch();
        ASSERT_GT(match.History().size(), 2u);
        ASSERT_NO_FATAL_FAILURE(hands.Note(match, seat));  // the last hand is read at the end

        ASSERT_EQ(Online().totals.size(), 1u);
        ASSERT_NO_FATAL_FAILURE(hands.ExpectHands(Online().totals[0]));
        EXPECT_EQ(CountedHands(), 2);
        EXPECT_EQ(Online().totals[0].matches, 1);
        EXPECT_EQ(Online().totals[0].matchScoreSum, match.Scores()[seat]);
        ASSERT_EQ(Online().recent.size(), 1u);
        EXPECT_EQ(Online().recent[0].hands, match.HandsPlayed());
    }

    TEST_F(MahjongOnlineStatsTest, AResetInARoomDoesNotBringTheCountedHandBack) {
        ASSERT_NO_FATAL_FAILURE(HostAndStart());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_EQ(CountedHands(), 1);
        game->ResetStats();
        ASSERT_NO_FATAL_FAILURE(SendTheViewAgain());
        EXPECT_FALSE(HasStats(game->GetStats(), StatsSource::Online));
        ASSERT_NO_FATAL_FAILURE(Reload());
        EXPECT_FALSE(HasStats(game->GetStats(), StatsSource::Online));

        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1) << "the room goes on being counted";
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        game->ResetStats();
        ASSERT_NO_FATAL_FAILURE(SendTheViewAgain());
        ASSERT_NO_FATAL_FAILURE(Reload());
        EXPECT_FALSE(HasStats(game->GetStats(), StatsSource::Online)) << "neither the last hand nor the match";
    }

    TEST_F(MahjongOnlineStatsTest, TheStatisticsOfARoomHoldNoNameCodeOrToken) {
        constexpr const char* kOwnName = "Quillfeather-Own";
        constexpr const char* kGuestName = "Wolframina-Guest";
        HubPlayer guest(world);
        ASSERT_NO_FATAL_FAILURE(Host(kOwnName));
        game->SetOnlineName(kOwnName);
        ASSERT_TRUE(guest.Client().Join(kUrl, game->GetOnline().Room(), kGuestName));
        guests = {&guest};
        ASSERT_TRUE(Run([&] { return guest.Client().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        ASSERT_EQ(Online().recent.size(), 1u);
        game->FlushSave();

        const String bytes = ReadFile(folder / kStatsFile);
        const auto holds = [&bytes](StringView text) { return bytes.find(String(text)) != String::npos; };
        ASSERT_TRUE(holds(kDate)) << "a string of the state is found in the file";
        EXPECT_FALSE(holds(kOwnName));
        EXPECT_FALSE(holds(kGuestName));
        const String room(game->GetOnline().Room());
        ASSERT_FALSE(room.empty());
        EXPECT_FALSE(holds(room));
        // Compared, never printed
        const bool ownToken = holds(game->GetOnline().SessionToKeep().token);
        const bool guestToken = holds(guest.Client().SessionToKeep().token);
        EXPECT_FALSE(ownToken);
        EXPECT_FALSE(guestToken);
        guests.clear();
    }

}  // namespace BECore::Mahjong::Tests
