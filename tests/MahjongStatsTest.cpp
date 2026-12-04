#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <Mahjong/Save/PlayerStats.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kFolderPrefix = "BagiMahjongStatsTest";
        constexpr StringView kMatchA = "0123456789abcdef0123456789abcdef";
        constexpr StringView kMatchB = "fedcba9876543210fedcba9876543210";
        constexpr StringView kClassic = "classic";
        constexpr StringView kHongKong = "hong-kong";
        constexpr StringView kDate = "2026-11-28";

        StatsHand Won(int score, int doubles, const char* tiles) {
            StatsHand hand;
            hand.kind = StatsHandKind::Won;
            hand.score = score;
            hand.doubles = doubles;
            hand.tiles = BECore::Tests::Require(ParseTiles(tiles));
            return hand;
        }

        StatsHand Of(StatsHandKind kind) {
            StatsHand hand;
            hand.kind = kind;
            return hand;
        }

        StatsMatch FinishedMatch(const SeatScores& scores, StringView rules = kClassic, StringView date = kDate) {
            StatsMatch match;
            match.date = String(date);
            match.rules = String(rules);
            match.hands = 16;
            match.levels = SeatLevels{ComputerLevel{5}, ComputerLevel{2}, ComputerLevel{8}, ComputerLevel{10}};
            match.person = kSeat0;
            match.scores = scores;
            return match;
        }

        /// Every seat of the finished hand of @p model but those named is `Other`.
        void ExpectOthers(const HandModel& model, std::initializer_list<Seat> named) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (eastl::find(named.begin(), named.end(), seat) == named.end()) {
                    EXPECT_EQ(StatsHandOf(model, seat).kind, StatsHandKind::Other) << seat;
                }
            }
        }

        void ExpectWon(const HandModel& model, Seat winner) {
            const StatsHand hand = StatsHandOf(model, winner);
            const HandSettlement settlement = SettleHand(model);
            ASSERT_EQ(hand.kind, StatsHandKind::Won);
            EXPECT_EQ(hand.score, settlement.scores[winner]);
            EXPECT_NE(hand.score, settlement.deltas[winner]) << "the hand's score, not what the others pay";
            EXPECT_EQ(hand.doubles, settlement.breakdowns[winner].doubles);
            ASSERT_FALSE(hand.tiles.empty());
            EXPECT_EQ(hand.tiles.back(), model.Result()->winningTile);
        }

        /// The state of `golden/stats/stats.save`: two presets, a best hand each, four recent matches and an empty cursor.
        MahjongStatsSave GoldenStats() {
            MahjongStatsSave stats;
            MahjongRulesStats& classic = stats.totals.emplace_back();
            classic.rules = String(kClassic);
            classic.matches = 3;
            classic.firsts = 1;
            classic.seconds = 1;
            classic.fourths = 1;
            classic.matchScoreSum = 6100;
            classic.hands = 43;
            classic.handsWon = 13;
            classic.handsGivenAway = 7;
            classic.handsDrawn = 5;
            classic.wonScoreSum = 2480;
            classic.best.score = 640;
            classic.best.doubles = 3;
            classic.best.tiles = "1p 1p 1p 5p 5p 5p Rd Rd Rd 7p 8p Ew Ew 9p";
            classic.best.date = "2026-11-22";

            MahjongRulesStats& hongKong = stats.totals.emplace_back();
            hongKong.rules = String(kHongKong);
            hongKong.matches = 1;
            hongKong.seconds = 1;
            hongKong.matchScoreSum = 2100;
            hongKong.hands = 8;
            hongKong.handsWon = 2;
            hongKong.handsGivenAway = 1;
            hongKong.handsDrawn = 1;
            hongKong.wonScoreSum = 80;
            hongKong.best.score = 64;
            hongKong.best.doubles = 6;
            hongKong.best.tiles = "2m 3m 4m 6m 7m 8m Gd Gd Gd Sw Sw 9m 9m Sw";
            hongKong.best.date = "2026-11-25";

            const auto recent = [&stats](StringView date, StringView rules, int hands, StringView levels, int place, std::initializer_list<int32_t> scores) {
                MahjongRecentMatch& match = stats.recent.emplace_back();
                match.date = String(date);
                match.rules = String(rules);
                match.hands = hands;
                match.levels = String(levels);
                match.seat = kSeat0;
                match.place = place;
                match.scores.assign(scores.begin(), scores.end());
            };
            recent("2026-11-28", kClassic, 16, "5,8,8,8", 1, {2600, 1900, 1800, 1700});
            recent("2026-11-25", kHongKong, 8, "5,5,5,5", 2, {2100, 2300, 1850, 1750});
            recent("2026-11-22", kClassic, 16, "5,5,5,5", 2, {2100, 2400, 1900, 1600});
            recent("2026-11-20", kClassic, 8, "1,1,1,1", 4, {1400, 2200, 2250, 2150});
            return stats;
        }

        /// A key as `OnlineHandKey` makes one: any value but 0.
        constexpr uint64_t kHandOne = 0x1122334455667788;
        constexpr uint64_t kHandTwo = 0xfedcba9876543210;

        /// The state of `golden/stats/stats_online.save`: `GoldenStats()` with online numbers of two presets, two recent online matches and
        /// the cursor of both.
        MahjongStatsSave GoldenOnlineStats() {
            MahjongStatsSave stats = GoldenStats();
            MahjongRulesStats& classic = stats.online.totals.emplace_back();
            classic.rules = String(kClassic);
            classic.matches = 2;
            classic.firsts = 1;
            classic.thirds = 1;
            classic.matchScoreSum = 4500;
            classic.hands = 27;
            classic.handsWon = 6;
            classic.handsGivenAway = 4;
            classic.handsDrawn = 3;
            classic.wonScoreSum = 1040;
            classic.best.score = 480;
            classic.best.doubles = 2;
            classic.best.tiles = "2s 3s 4s Gd Gd Gd 5m 6m 7m Nw Nw 8p 8p Nw";
            classic.best.date = "2026-12-01";

            MahjongRulesStats& hongKong = stats.online.totals.emplace_back();
            hongKong.rules = String(kHongKong);
            hongKong.hands = 3;
            hongKong.handsDrawn = 1;

            const auto recent = [&stats](StringView date, int hands, int seat, int place, std::initializer_list<int32_t> scores) {
                MahjongRecentMatch& match = stats.online.recent.emplace_back();
                match.date = String(date);
                match.rules = String(kClassic);
                match.hands = hands;
                match.seat = seat;
                match.place = place;
                match.scores.assign(scores.begin(), scores.end());
            };
            recent("2026-12-02", 16, kSeat2, 1, {1800, 1900, 2500, 1800});
            recent("2026-12-01", 8, kSeat3, 3, {2200, 2100, 1700, 2000});
            stats.online.lastHand = kHandTwo;
            stats.online.lastMatch = kHandOne;
            return stats;
        }

        Path GoldenFolder() {
            return Path(__FILE__).Parent() / "golden" / "stats";
        }

        class MahjongStatsStoreTest : public ::testing::Test {
        protected:
            void SetUp() override {
                _base = BECore::Tests::TestTempDirectory(kFolderPrefix);
                BECore::Tests::MakeEmptyDirectory(_base);
                folder = _base / "saves";
                store = MakeUnique<MatchSaveStore>(_fileSystem);
                ASSERT_TRUE(store->Open(folder));
            }

            void TearDown() override {
                store.reset();
                BECore::Tests::RemoveDirectory(_base);
            }

            /// The file @p name of the golden folder as the store reads it.
            std::expected<MahjongStatsSave, SaveProblem> LoadGolden(StringView name) {
                const String bytes = BECore::Tests::ReadFile(GoldenFolder() / name);
                EXPECT_FALSE(bytes.empty());
                BECore::Tests::WriteFile(folder / "stats.save", bytes);
                return store->LoadStats();
            }

            /// @p stats written as it is (the store checks only what it reads) is refused with a sentence that holds @p part.
            void ExpectRefused(const MahjongStatsSave& stats, const char* part) {
                ASSERT_TRUE(store->SaveStats(stats));
                const auto loaded = store->LoadStats();
                ASSERT_FALSE(loaded.has_value()) << part;
                EXPECT_EQ(loaded.error().kind, SaveProblemKind::Broken);
                EXPECT_NE(loaded.error().detail.find(part), String::npos) << loaded.error().detail.c_str();
            }

            Path folder;
            UniquePtr<MatchSaveStore> store;

        private:
            Path _base;
            FileSystem _fileSystem;
        };

    }  // namespace

    TEST(MahjongStatsTest, ASelfDrawnWinIsTheWinnersAndGivenAwayByNobody) {
        HandModel model = RedDragonWinModel();
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());

        ExpectWon(model, kSeat0);
        const StatsHand hand = StatsHandOf(model, kSeat0);
        EXPECT_EQ(hand.tiles, BECore::Tests::Require(ParseTiles("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd Rd")));
        ExpectOthers(model, {kSeat0});
    }

    TEST(MahjongStatsTest, AWinOnADiscardIsGivenAwayByTheDiscarderAlone) {
        HandModel model = ContestedWindow();
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);

        ExpectWon(model, kSeat2);
        EXPECT_EQ(StatsHandOf(model, kSeat3).kind, StatsHandKind::GivenAway);
        ExpectOthers(model, {kSeat2, kSeat3});
    }

    TEST(MahjongStatsTest, ARobbedKongIsGivenAwayByItsOwner) {
        HandModel model = UpgradeModel({kSeat2});
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(model.Result()->source, WinSource::RobbedKong);

        ExpectWon(model, kSeat2);
        EXPECT_EQ(StatsHandOf(model, kSeat1).kind, StatsHandKind::GivenAway);
        ExpectOthers(model, {kSeat1, kSeat2});
    }

    TEST(MahjongStatsTest, ADrawnHandIsDrawnForEverySeat) {
        FixedWallSpec spec = QuietSpec();
        spec.live = "9p";
        spec.liveAfterDeal = 1;
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("9p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);

        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(StatsHandOf(model, seat).kind, StatsHandKind::Drawn) << seat;
        }
    }

    TEST(MahjongStatsTest, EqualPointsShareAPlace) {
        const SeatScores tied{100, 200, 100, 50};
        EXPECT_EQ(PlaceOf(tied, kSeat0), 2);
        EXPECT_EQ(PlaceOf(tied, kSeat1), 1);
        EXPECT_EQ(PlaceOf(tied, kSeat2), 2);
        EXPECT_EQ(PlaceOf(tied, kSeat3), 4);
        const SeatScores equal{-5, -5, -5, -5};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(PlaceOf(equal, seat), 1) << seat;
        }
    }

    TEST(MahjongStatsTest, AHandNumberOfAMatchCountsOnce) {
        MahjongStatsSave stats;
        EXPECT_TRUE(CountHand(stats, kMatchA, 1, kClassic, Of(StatsHandKind::Drawn), kDate));
        EXPECT_TRUE(CountHand(stats, kMatchA, 2, kClassic, Of(StatsHandKind::GivenAway), kDate));
        const MahjongStatsSave counted = stats;
        EXPECT_FALSE(CountHand(stats, kMatchA, 2, kClassic, Of(StatsHandKind::GivenAway), kDate));
        EXPECT_FALSE(CountHand(stats, kMatchA, 1, kClassic, Of(StatsHandKind::Drawn), kDate));
        EXPECT_EQ(stats, counted);

        EXPECT_TRUE(CountHand(stats, kMatchB, 1, kClassic, Of(StatsHandKind::Other), kDate)) << "another match counts from its first hand";
        ASSERT_EQ(stats.totals.size(), 1u);
        EXPECT_EQ(stats.totals[0].hands, 3);
        EXPECT_EQ(stats.totals[0].handsDrawn, 1);
        EXPECT_EQ(stats.totals[0].handsGivenAway, 1);
        EXPECT_EQ(stats.totals[0].handsWon, 0);
        EXPECT_TRUE(stats.totals[0].best.tiles.empty());

        EXPECT_FALSE(CountHand(stats, "", 9, kClassic, Of(StatsHandKind::Drawn), kDate)) << "a match that does not count has no id";
        EXPECT_EQ(stats.totals[0].hands, 3);
    }

    TEST(MahjongStatsTest, OnlyAStrictlyHigherScoreTakesTheBestHand) {
        MahjongStatsSave stats;
        CountHand(stats, kMatchA, 1, kClassic, Won(100, 1, "1p 1p"), "2026-11-01");
        CountHand(stats, kMatchA, 2, kClassic, Won(100, 2, "2p 2p"), "2026-11-02");
        CountHand(stats, kMatchA, 3, kClassic, Won(60, 0, "3p 3p"), "2026-11-03");
        ASSERT_EQ(stats.totals.size(), 1u);
        EXPECT_EQ(stats.totals[0].best.tiles, "1p 1p");
        EXPECT_EQ(stats.totals[0].best.date, "2026-11-01");
        CountHand(stats, kMatchA, 4, kClassic, Won(120, 2, "4p Rd"), "2026-11-04");
        EXPECT_EQ(stats.totals[0].best.score, 120);
        EXPECT_EQ(stats.totals[0].best.doubles, 2);
        EXPECT_EQ(stats.totals[0].best.tiles, "4p Rd");
        EXPECT_EQ(stats.totals[0].handsWon, 4);
        EXPECT_EQ(stats.totals[0].wonScoreSum, 380);
    }

    TEST(MahjongStatsTest, AMatchCountsOnceWithItsPlaceScoreAndRecentEntry) {
        MahjongStatsSave stats;
        EXPECT_TRUE(CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800})));
        const MahjongStatsSave counted = stats;
        EXPECT_FALSE(CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800})));
        EXPECT_EQ(stats, counted);
        EXPECT_TRUE(stats.matchCounted);

        ASSERT_EQ(stats.totals.size(), 1u);
        EXPECT_EQ(stats.totals[0].matches, 1);
        EXPECT_EQ(stats.totals[0].seconds, 1);
        EXPECT_EQ(stats.totals[0].matchScoreSum, 1900);
        ASSERT_EQ(stats.recent.size(), 1u);
        const MahjongRecentMatch& entry = stats.recent[0];
        EXPECT_EQ(entry.date, String(kDate));
        EXPECT_EQ(entry.rules, String(kClassic));
        EXPECT_EQ(entry.hands, 16);
        EXPECT_EQ(entry.levels, "5,2,8,10");
        EXPECT_EQ(entry.seat, kSeat0);
        EXPECT_EQ(entry.place, 2);
        EXPECT_EQ(entry.scores, (Vector<int32_t>{1900, 2400, 1900, 1800}));

        EXPECT_TRUE(CountMatch(stats, kMatchB, FinishedMatch({3000, 1800, 1700, 1500})));
        EXPECT_EQ(stats.totals[0].matches, 2);
        EXPECT_EQ(stats.totals[0].firsts, 1);
        EXPECT_EQ(stats.totals[0].matchScoreSum, 4900);
        EXPECT_EQ(stats.recent[0].place, 1) << "newest first";
    }

    TEST(MahjongStatsTest, TheRecentListKeepsTheNewestMatches) {
        MahjongStatsSave stats;
        for (size_t index = 0; index <= kMaxRecentMatches; ++index) {
            StatsMatch match = FinishedMatch({2000, 2000, 2000, 2000});
            match.date = Format("{}", index);
            ASSERT_TRUE(CountMatch(stats, Format("match {}", index), match));
        }
        ASSERT_EQ(stats.recent.size(), kMaxRecentMatches);
        EXPECT_EQ(stats.recent.front().date, Format("{}", kMaxRecentMatches));
        EXPECT_EQ(stats.recent.back().date, "1");
        EXPECT_EQ(stats.totals[0].matches, static_cast<int64_t>(kMaxRecentMatches) + 1);
    }

    TEST(MahjongStatsTest, TheTotalsOverAllAddThePresetsAndNameTheBestHandsRules) {
        MahjongStatsSave stats;
        CountHand(stats, kMatchA, 1, kClassic, Won(100, 1, "1p 1p"), kDate);
        CountHand(stats, kMatchA, 2, kClassic, Of(StatsHandKind::Drawn), kDate);
        CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800}));
        CountHand(stats, kMatchB, 1, kHongKong, Won(160, 5, "2p 2p"), kDate);
        CountHand(stats, kMatchB, 2, kHongKong, Of(StatsHandKind::GivenAway), kDate);
        CountMatch(stats, kMatchB, FinishedMatch({1500, 2400, 2300, 1800}, kHongKong));

        const StatsTotals all = TotalsOverAll(stats, StatsSource::Device);
        EXPECT_TRUE(all.sums.rules.empty());
        EXPECT_EQ(all.sums.matches, 2);
        EXPECT_EQ(all.sums.seconds, 1);
        EXPECT_EQ(all.sums.fourths, 1);
        EXPECT_EQ(all.sums.matchScoreSum, 3400);
        EXPECT_EQ(all.sums.hands, 4);
        EXPECT_EQ(all.sums.handsWon, 2);
        EXPECT_EQ(all.sums.handsDrawn, 1);
        EXPECT_EQ(all.sums.handsGivenAway, 1);
        EXPECT_EQ(all.sums.wonScoreSum, 260);
        EXPECT_EQ(all.sums.best.score, 160);
        EXPECT_EQ(all.bestRules, String(kHongKong));

        const StatsTotals none = TotalsOverAll(MahjongStatsSave{}, StatsSource::Device);
        EXPECT_TRUE(none.bestRules.empty());
        EXPECT_TRUE(none.sums.best.tiles.empty());
    }

    TEST(MahjongStatsTest, AResetErasesTheNumbersAndKeepsTheCursor) {
        MahjongStatsSave stats;
        CountHand(stats, kMatchA, 3, kClassic, Won(100, 1, "1p 1p"), kDate);
        CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800}));
        ResetStats(stats);
        EXPECT_TRUE(stats.totals.empty());
        EXPECT_TRUE(stats.recent.empty());
        EXPECT_EQ(stats.matchId, String(kMatchA));
        EXPECT_EQ(stats.handsCounted, 3);
        EXPECT_TRUE(stats.matchCounted);
        EXPECT_FALSE(CountHand(stats, kMatchA, 3, kClassic, Of(StatsHandKind::Drawn), kDate)) << "nothing erased comes back";
        EXPECT_FALSE(CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800})));
        EXPECT_TRUE(stats.totals.empty());
        EXPECT_TRUE(CountHand(stats, kMatchA, 4, kClassic, Of(StatsHandKind::Drawn), kDate)) << "the running match goes on";
    }

    TEST(MahjongStatsTest, AnOnlineHandAndMatchCountOnceByTheKeyOfTheHand) {
        MahjongStatsSave stats;
        EXPECT_TRUE(CountOnlineHand(stats, kHandOne, kClassic, Won(100, 1, "1p 1p"), kDate));
        EXPECT_TRUE(CountOnlineMatch(stats, kHandOne, FinishedMatch({1900, 2400, 1900, 1800}))) << "the match has a cursor of its own";
        const MahjongStatsSave counted = stats;
        EXPECT_FALSE(CountOnlineHand(stats, kHandOne, kClassic, Won(100, 1, "1p 1p"), kDate));
        EXPECT_FALSE(CountOnlineMatch(stats, kHandOne, FinishedMatch({1900, 2400, 1900, 1800})));
        EXPECT_FALSE(CountOnlineHand(stats, 0, kClassic, Of(StatsHandKind::Drawn), kDate)) << "no hand";
        EXPECT_FALSE(CountOnlineMatch(stats, 0, FinishedMatch({1900, 2400, 1900, 1800})));
        StatsMatch nobody = FinishedMatch({1900, 2400, 1900, 1800});
        nobody.person = kNoSeat;
        EXPECT_FALSE(CountOnlineMatch(stats, kHandTwo, nobody));
        EXPECT_EQ(stats, counted);

        ASSERT_EQ(stats.online.totals.size(), 1u);
        EXPECT_EQ(stats.online.totals[0].hands, 1);
        EXPECT_EQ(stats.online.totals[0].handsWon, 1);
        EXPECT_EQ(stats.online.totals[0].wonScoreSum, 100);
        EXPECT_EQ(stats.online.totals[0].best.tiles, "1p 1p");
        EXPECT_EQ(stats.online.totals[0].matches, 1);
        EXPECT_EQ(stats.online.totals[0].seconds, 1);
        EXPECT_EQ(stats.online.totals[0].matchScoreSum, 1900);
        ASSERT_EQ(stats.online.recent.size(), 1u);
        EXPECT_TRUE(stats.online.recent[0].levels.empty()) << "a client is not told the levels";
        EXPECT_EQ(stats.online.recent[0].place, 2);
        EXPECT_EQ(stats.online.lastHand, kHandOne);
        EXPECT_EQ(stats.online.lastMatch, kHandOne);

        EXPECT_TRUE(CountOnlineHand(stats, kHandTwo, kClassic, Of(StatsHandKind::GivenAway), kDate));
        EXPECT_TRUE(CountOnlineMatch(stats, kHandTwo, FinishedMatch({3000, 1800, 1700, 1500})));
        EXPECT_EQ(stats.online.totals[0].hands, 2);
        EXPECT_EQ(stats.online.totals[0].handsGivenAway, 1);
        EXPECT_EQ(stats.online.totals[0].matches, 2);
        EXPECT_EQ(stats.online.recent[0].place, 1) << "newest first";
    }

    TEST(MahjongStatsTest, TheTwoSourcesNeverTouchEachOther) {
        MahjongStatsSave stats;
        EXPECT_FALSE(HasStats(stats, StatsSource::Device));
        EXPECT_FALSE(HasStats(stats, StatsSource::Online));

        CountOnlineHand(stats, kHandOne, kHongKong, Won(160, 5, "2p 2p"), kDate);
        CountOnlineMatch(stats, kHandOne, FinishedMatch({3000, 1800, 1700, 1500}, kHongKong));
        EXPECT_FALSE(HasStats(stats, StatsSource::Device));
        EXPECT_TRUE(HasStats(stats, StatsSource::Online));
        EXPECT_TRUE(stats.matchId.empty()) << "the local cursor";
        EXPECT_EQ(stats.handsCounted, 0);
        EXPECT_FALSE(stats.matchCounted);
        const MahjongOnlineStats online = stats.online;

        CountHand(stats, kMatchA, 1, kClassic, Won(100, 1, "1p 1p"), kDate);
        CountMatch(stats, kMatchA, FinishedMatch({1900, 2400, 1900, 1800}));
        EXPECT_EQ(stats.online, online);
        EXPECT_EQ(&TotalsOf(stats, StatsSource::Device), &stats.totals);
        EXPECT_EQ(&TotalsOf(stats, StatsSource::Online), &stats.online.totals);
        EXPECT_EQ(&RecentOf(stats, StatsSource::Device), &stats.recent);
        EXPECT_EQ(&RecentOf(stats, StatsSource::Online), &stats.online.recent);

        const StatsTotals device = TotalsOverAll(stats, StatsSource::Device);
        EXPECT_EQ(device.sums.hands, 1);
        EXPECT_EQ(device.sums.matches, 1);
        EXPECT_EQ(device.sums.matchScoreSum, 1900);
        EXPECT_EQ(device.bestRules, String(kClassic));
        const StatsTotals rooms = TotalsOverAll(stats, StatsSource::Online);
        EXPECT_EQ(rooms.sums.hands, 1);
        EXPECT_EQ(rooms.sums.matches, 1);
        EXPECT_EQ(rooms.sums.matchScoreSum, 3000);
        EXPECT_EQ(rooms.bestRules, String(kHongKong));
    }

    TEST(MahjongStatsTest, TheOnlineRecentListHasItsOwnBound) {
        MahjongStatsSave stats;
        CountMatch(stats, kMatchA, FinishedMatch({2000, 2000, 2000, 2000}));
        for (size_t index = 0; index <= kMaxRecentMatches; ++index) {
            StatsMatch match = FinishedMatch({2000, 2000, 2000, 2000});
            match.date = Format("{}", index);
            ASSERT_TRUE(CountOnlineMatch(stats, index + 1, match));
        }
        ASSERT_EQ(stats.online.recent.size(), kMaxRecentMatches);
        EXPECT_EQ(stats.online.recent.back().date, "1");
        EXPECT_EQ(stats.recent.size(), 1u) << "online matches push no local one out";
    }

    TEST(MahjongStatsTest, AResetErasesBothSourcesAndKeepsTheOnlineCursor) {
        MahjongStatsSave stats = GoldenOnlineStats();
        ResetStats(stats);
        EXPECT_FALSE(HasStats(stats, StatsSource::Device));
        EXPECT_FALSE(HasStats(stats, StatsSource::Online));
        EXPECT_EQ(stats.online.lastHand, kHandTwo);
        EXPECT_EQ(stats.online.lastMatch, kHandOne);
        EXPECT_FALSE(CountOnlineHand(stats, kHandTwo, kClassic, Of(StatsHandKind::Drawn), kDate)) << "nothing erased comes back";
        EXPECT_FALSE(CountOnlineMatch(stats, kHandOne, FinishedMatch({1900, 2400, 1900, 1800})));
        EXPECT_FALSE(HasStats(stats, StatsSource::Online));
    }

    TEST(MahjongStatsTest, NoFurtherRulesAreAddedAtTheBound) {
        MahjongStatsSave stats;
        for (size_t index = 0; index <= kMaxStatsRules; ++index) {
            EXPECT_TRUE(CountHand(stats, kMatchA, static_cast<int>(index) + 1, Format("rules-{}", index), Of(StatsHandKind::Drawn), kDate));
        }
        EXPECT_EQ(stats.totals.size(), kMaxStatsRules);
        EXPECT_TRUE(ReadStats(stats).has_value()) << "what was counted reads back";
    }

    TEST_F(MahjongStatsStoreTest, TheSlotRoundTripsAndAMissingOneIsMissing) {
        const auto missing = store->LoadStats();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        MahjongStatsSave stats = GoldenOnlineStats();
        stats.matchId = String(kMatchA);
        stats.handsCounted = 7;
        stats.matchCounted = true;
        ASSERT_TRUE(store->SaveStats(stats));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "stats.save"));
        const auto loaded = store->LoadStats();
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();
        EXPECT_EQ(*loaded, stats);
        EXPECT_FALSE(store->LoadPrefs().has_value()) << "a slot of its own";
    }

    TEST_F(MahjongStatsStoreTest, ABrokenFileAndEveryRefusedValueRefuseTheWholeSlot) {
        BECore::Tests::WriteFile(folder / "stats.save", "this is not a save file at all");
        const auto garbage = store->LoadStats();
        ASSERT_FALSE(garbage.has_value());
        EXPECT_EQ(garbage.error().kind, SaveProblemKind::Broken);
        EXPECT_FALSE(garbage.error().detail.empty());

        const auto refused = [this](const char* part, const auto& spoil) {
            MahjongStatsSave stats = GoldenStats();
            spoil(stats);
            ExpectRefused(stats, part);
        };
        refused("count", [](MahjongStatsSave& stats) { stats.totals[1].handsDrawn = -1; });
        refused("count", [](MahjongStatsSave& stats) { stats.totals[0].matches = kMaxStatsCount + 1; });
        refused("sum of scores", [](MahjongStatsSave& stats) { stats.totals[0].wonScoreSum = -1; });
        refused("sum of scores", [](MahjongStatsSave& stats) { stats.totals[0].matchScoreSum = -kMaxStatsSum - 1; });
        refused("negative", [](MahjongStatsSave& stats) { stats.totals[0].best.score = -1; });
        refused("negative", [](MahjongStatsSave& stats) { stats.totals[0].best.doubles = -1; });
        refused("tiles", [](MahjongStatsSave& stats) { stats.totals[0].best.tiles = "1p 0p"; });
        refused("tiles", [](MahjongStatsSave& stats) { stats.totals[0].best.tiles = "1p 1p 1p 1p 2p 2p 2p 2p 3p 3p 3p 3p 4p 4p 4p 4p 5p 5p 5p"; });
        refused("hands", [](MahjongStatsSave& stats) { stats.recent[0].hands = -1; });
        refused("place", [](MahjongStatsSave& stats) { stats.recent[0].place = 0; });
        refused("place", [](MahjongStatsSave& stats) { stats.recent[1].place = kSeatCount + 1; });
        refused("scores", [](MahjongStatsSave& stats) { stats.recent[0].scores.pop_back(); });
        refused("scores", [](MahjongStatsSave& stats) { stats.recent[0].scores.push_back(0); });
        refused("seat", [](MahjongStatsSave& stats) { stats.recent[0].seat = kNoSeat; });
        refused("seat", [](MahjongStatsSave& stats) { stats.recent[0].seat = kSeatCount; });
        refused("levels", [](MahjongStatsSave& stats) { stats.recent[0].levels = "5,5,5"; });
        refused("counted hands", [](MahjongStatsSave& stats) { stats.handsCounted = -1; });
        refused("rule sets", [](MahjongStatsSave& stats) { stats.totals.resize(kMaxStatsRules + 1); });

        const auto refusedOnline = [this](const char* part, const auto& spoil) {
            MahjongStatsSave stats = GoldenOnlineStats();
            spoil(stats.online);
            ExpectRefused(stats, "online: ");
            ExpectRefused(stats, part);
        };
        refusedOnline("count", [](MahjongOnlineStats& online) { online.totals[0].hands = -1; });
        refusedOnline("sum of scores", [](MahjongOnlineStats& online) { online.totals[1].matchScoreSum = kMaxStatsSum + 1; });
        refusedOnline("negative", [](MahjongOnlineStats& online) { online.totals[0].best.doubles = -1; });
        refusedOnline("tiles", [](MahjongOnlineStats& online) { online.totals[0].best.tiles = "1p 0p"; });
        refusedOnline("hands", [](MahjongOnlineStats& online) { online.recent[0].hands = -1; });
        refusedOnline("seat", [](MahjongOnlineStats& online) { online.recent[0].seat = kNoSeat; });
        refusedOnline("place", [](MahjongOnlineStats& online) { online.recent[1].place = 0; });
        refusedOnline("scores", [](MahjongOnlineStats& online) { online.recent[0].scores.pop_back(); });
        refusedOnline("levels", [](MahjongOnlineStats& online) { online.recent[0].levels = "5,5,5,5"; });
        refusedOnline("rule sets", [](MahjongOnlineStats& online) { online.totals.resize(kMaxStatsRules + 1); });
    }

    TEST_F(MahjongStatsStoreTest, ARecentMatchAgainstARetiredLevelStillReads) {
        MahjongStatsSave stats = GoldenStats();
        stats.recent[0].levels = "5,9,10,2";
        ASSERT_TRUE(store->SaveStats(stats));
        const auto loaded = store->LoadStats();
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();
        EXPECT_EQ(*loaded, stats);
        for (const char* never : {"5,9,11,2", "5,9,0,2"}) {
            stats.recent[0].levels = never;
            ExpectRefused(stats, "levels");
        }
    }

    TEST_F(MahjongStatsStoreTest, ALongerRecentListIsCut) {
        MahjongStatsSave stats = GoldenOnlineStats();
        for (Vector<MahjongRecentMatch>* recent : {&stats.recent, &stats.online.recent}) {
            const MahjongRecentMatch older = recent->back();
            while (recent->size() < kMaxRecentMatches + 3) {
                recent->push_back(older);
            }
        }
        ASSERT_TRUE(store->SaveStats(stats));
        const auto loaded = store->LoadStats();
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();
        ASSERT_EQ(loaded->recent.size(), kMaxRecentMatches);
        EXPECT_EQ(loaded->recent.front(), stats.recent.front());
        ASSERT_EQ(loaded->online.recent.size(), kMaxRecentMatches);
        EXPECT_EQ(loaded->online.recent.front(), stats.online.recent.front());
    }

    // The file of an earlier build, which every later one has to read
    TEST_F(MahjongStatsStoreTest, TheGoldenFileReadsWithItsNumbers) {
        const auto loaded = LoadGolden("stats.save");
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();

        const StatsTotals all = TotalsOverAll(*loaded, StatsSource::Device);
        EXPECT_EQ(all.sums.matches, 4);
        EXPECT_EQ(all.sums.matchScoreSum, 8200);
        EXPECT_EQ(all.sums.hands, 51);
        EXPECT_EQ(all.sums.handsWon, 15);
        EXPECT_EQ(all.sums.wonScoreSum, 2560);
        EXPECT_EQ(all.bestRules, String(kClassic));
        EXPECT_EQ(*loaded, GoldenStats());
        EXPECT_EQ(loaded->online, MahjongOnlineStats{}) << "a file from before the online numbers";
    }

    TEST_F(MahjongStatsStoreTest, TheGoldenFileWithOnlineNumbersReads) {
        const auto loaded = LoadGolden("stats_online.save");
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();
        EXPECT_EQ(*loaded, GoldenOnlineStats());
        EXPECT_EQ(TotalsOverAll(*loaded, StatsSource::Device).sums.hands, 51) << "the local numbers beside them";
        EXPECT_EQ(TotalsOverAll(*loaded, StatsSource::Online).sums.hands, 30);
    }

    // Writes the golden file when there is none: a stored one is never written again
    TEST(MahjongStatsTest, DISABLED_WriteGoldenStats) {
        ASSERT_FALSE(BECore::Tests::PathExists(GoldenFolder() / "stats.save"));
        FileSystem fileSystem;
        MatchSaveStore store(fileSystem);
        ASSERT_TRUE(store.Open(GoldenFolder()));
        ASSERT_TRUE(store.SaveStats(GoldenStats()));
    }

    // The same for the file with online numbers. The slot has one name, so it is written in the temporary folder and copied
    TEST_F(MahjongStatsStoreTest, DISABLED_WriteGoldenOnlineStats) {
        ASSERT_FALSE(BECore::Tests::PathExists(GoldenFolder() / "stats_online.save"));
        ASSERT_TRUE(store->SaveStats(GoldenOnlineStats()));
        BECore::Tests::WriteFile(GoldenFolder() / "stats_online.save", BECore::Tests::ReadFile(folder / "stats.save"));
    }

}  // namespace BECore::Mahjong::Tests
