#include <Common/Printers.h>
#include <Mahjong/Online/OnlineStats.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongOnlineRiichiSupport.h>
#include <tests/StringsTestSupport.h>

/** The statistics with several winners and under a table in han: what a hand counts as and which numbers average together. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;
    using namespace RiichiRooms;

    namespace {

        /// What the screen after the hand of @p game puts into the hand column of @p seat.
        String HandCell(const MahjongSeatedGame& game, Seat seat) {
            const HandModel& hand = game.GetMatch().Hand();
            const HandSettlement settlement = SettleHand(hand);
            const ScoreTable table = FormatScoreTable(ShippedWords(), settlement, *hand.Result(), game.GetMatch().ScoresOnceSettled(settlement), SeatSetup{}, nullptr, game.GetMatch().GetSettings());
            return table.rows[seat].hand;
        }

        MahjongRulesStats Totals(const char* rules) {
            MahjongRulesStats totals;
            totals.rules = rules;
            totals.matches = 1;
            totals.matchScoreSum = 30000;
            totals.hands = 8;
            totals.handsWon = 2;
            totals.wonScoreSum = 9000;
            return totals;
        }

        /// The average score and the average winning hand on the two pages that have them, all rules or those of @p filter.
        Vector<String> Averages(const MahjongStatsSave& stats, StringView filter) {
            StatsScreen screen;
            for (size_t step = 0; step < StatsFilters(stats, StatsSource::Device).size() && screen.Filter() != filter; ++step) {
                screen.StepFilter(stats, 1);
            }
            EXPECT_EQ(screen.Filter(), filter);
            const StatsPage matches = FormatStatsPage(ShippedWords(), stats, screen, StatsRating{});
            screen.StepPage(stats, 1);
            const StatsPage hands = FormatStatsPage(ShippedWords(), stats, screen, StatsRating{});
            EXPECT_EQ(matches.section, StatsSection::Matches);
            EXPECT_EQ(hands.section, StatsSection::Hands);
            return {matches.rows.back().value, hands.rows.back().value};
        }

        String BestWords(int score, int han, PoolString language) {
            MahjongStatsSave stats;
            MahjongRulesStats& riichi = stats.totals.emplace_back(Totals("riichi"));
            riichi.best.score = score;
            riichi.best.doubles = han;
            riichi.best.tiles = "5p 5p";
            StatsScreen screen;
            screen.StepPage(stats, 2);
            const StatsPage page = FormatStatsPage(ShippedWords(language), stats, screen, StatsRating{});
            EXPECT_EQ(page.section, StatsSection::BestHand);
            return page.rows.empty() ? String() : page.rows.front().value;
        }

    }  // namespace

    TEST(MahjongStatsRiichiTest, EitherWinnerOfOneDiscardWonItsHandAtWhatTheScreenSaysItPays) {
        // East and West take the 5p South gives: West, the nearer one, is `winner`
        const MahjongSeatedGame game = TwoWinners();
        const HandModel& hand = game.GetMatch().Hand();
        const HandSettlement settlement = SettleHand(hand);
        ASSERT_EQ(settlement.winner, kSeat2);
        ASSERT_TRUE(settlement.alsoWon[kSeat0]);

        for (const Seat person : {kSeat2, kSeat0}) {
            SCOPED_TRACE(Format("seat {}", static_cast<int>(person)).c_str());
            const StatsHand local = StatsHandOf(hand, person);
            ASSERT_EQ(local.kind, StatsHandKind::Won);
            EXPECT_EQ(Format("{}", local.score), HandCell(game, person));
            EXPECT_NE(local.score, settlement.scores[person]) << "base points are paid by nobody";
            EXPECT_NE(local.score, settlement.deltas[person]) << "no honba and no bets";
            EXPECT_EQ(local.doubles, settlement.breakdowns[person].doubles);
            ASSERT_FALSE(local.tiles.empty());
            EXPECT_EQ(local.tiles.back(), T("5p"));
            EXPECT_EQ(eastl::count(local.tiles.begin(), local.tiles.end(), T("5p")), 1);

            const StatsHand online = OnlineStatsHandOf(TableOf(game, person));
            EXPECT_EQ(online.kind, local.kind);
            EXPECT_EQ(online.score, local.score);
            EXPECT_EQ(online.doubles, local.doubles);
            EXPECT_EQ(online.tiles, local.tiles);
        }
        for (const Seat person : {kSeat1, kSeat3}) {
            const StatsHandKind want = person == kSeat1 ? StatsHandKind::GivenAway : StatsHandKind::Other;
            EXPECT_EQ(StatsHandOf(hand, person).kind, want) << static_cast<int>(person);
            EXPECT_EQ(OnlineStatsHandOf(TableOf(game, person)).kind, want) << static_cast<int>(person);
        }
    }

    TEST(MahjongStatsRiichiTest, TheSameBasePointsPayTheDealerMore) {
        const RuleSet& rules = RiichiPreset().rules;
        const HandResult result{.kind = ResultKind::Win, .winner = kSeat2, .source = WinSource::Discard, .from = kSeat1};
        const SeatScores base{320, 0, 320, 0};
        EXPECT_EQ(HandScoreOf(base, kSeat0, result, kSeat0, rules), 2000);
        EXPECT_EQ(HandScoreOf(base, kSeat0, result, kSeat2, rules), 1300);
        EXPECT_EQ(HandScoreOf(base, kSeat0, result, kSeat2, MahjongSettings{}.rules), 320) << "a table in points counts the hand's own score";
    }

    TEST(MahjongStatsRiichiTest, AllRulesAverageNothingWhileHanStandsBesideAnotherScale) {
        MahjongStatsSave stats;
        stats.totals.push_back(Totals("classic"));
        stats.totals.push_back(Totals("hong-kong"));
        EXPECT_EQ(Averages(stats, ""), (Vector<String>{"30000", "4500"}));
        stats.totals.push_back(Totals("riichi"));
        EXPECT_EQ(Averages(stats, ""), (Vector<String>{"-", "-"}));
        EXPECT_EQ(Averages(stats, "riichi"), (Vector<String>{"30000", "4500"}));
        EXPECT_EQ(Averages(stats, "classic"), (Vector<String>{"30000", "4500"}));

        stats.totals.clear();
        stats.totals.push_back(Totals("riichi"));
        EXPECT_EQ(Averages(stats, ""), (Vector<String>{"30000", "4500"}));
    }

    TEST(MahjongStatsRiichiTest, TheBestHandUnderHanSaysItsHanAndAYakumanItsPointsAlone) {
        EXPECT_EQ(BestWords(8000, 5, "en"_intern), "8000 (5 han)");
        EXPECT_EQ(BestWords(8000, 5, "ru"_intern), "8000 (5 хан)");
        EXPECT_EQ(BestWords(48000, 0, "en"_intern), "48000");
    }

}  // namespace BECore::Mahjong::Tests
