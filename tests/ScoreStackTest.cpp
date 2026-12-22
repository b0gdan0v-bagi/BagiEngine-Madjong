#include <Common/Require.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/StringsTestSupport.h>

/// Stacked limit hands, the doubles of the dora lines in the totals and the unit of han.
namespace BECore::Mahjong::Tests {

    namespace {

        /// A winner no row of the classic limits takes.
        ScoreInput QuietWinner(const RuleSet& rules) {
            ScoreInput input = MakeWinnerInput("1p 2p 3p 7m 8m 9m 2s 3s 4s 6p 7p 8p 5m 5m", "4s");
            input.rules = rules;
            return input;
        }

        /// The classic with two more limit rows that always hold, worth `first` and `second`.
        RuleSet TwoLimits(const char* stack, int first, int second) {
            return ClassicWithTable(Format(R"(<limits {}><limit kind="Riichi" score="{}"/><limit kind="Ippatsu" score="{}"/></limits>)", stack, first, second));
        }

        Vector<ScoreKind> KindsOf(const ScoreBreakdown& breakdown) {
            Vector<ScoreKind> kinds;
            for (const ScoreLine& line : breakdown.lines) {
                kinds.push_back(line.kind);
            }
            return kinds;
        }

    }  // namespace

    TEST(ScoreStackTest, AWinnerScoresTheFirstLimitRowUnlessTheTableStacks) {
        const ScoreBreakdown first = ScoreSeat(QuietWinner(TwoLimits("", 105, 205)));
        EXPECT_EQ(KindsOf(first), Vector<ScoreKind>{ScoreKind::Riichi});
        EXPECT_EQ(first.score, 100);

        const ScoreBreakdown stacked = ScoreSeat(QuietWinner(TwoLimits(R"(stack="true")", 105, 205)));
        EXPECT_EQ(KindsOf(stacked), (Vector<ScoreKind>{ScoreKind::Riichi, ScoreKind::Ippatsu}));
        EXPECT_EQ(BECore::Tests::Require(stacked.limitHand), ScoreKind::Riichi);
        EXPECT_EQ(stacked.raw, 310) << "the sum is rounded as one limit is, not each row";
        EXPECT_EQ(stacked.score, stacked.raw);
    }

    TEST(ScoreStackTest, TheSumOfStackedLimitsIsHeldToTheLimit) {
        const ScoreBreakdown stacked = ScoreSeat(QuietWinner(TwoLimits(R"(stack="true")", 400, 400)));
        EXPECT_EQ(stacked.score, kLimit);
        EXPECT_EQ(stacked.lines.size(), 2u);
    }

    TEST(ScoreStackTest, StackIsKeptFromTheBaseAndIsInTheTextOnlyWhenOn) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        EXPECT_EQ(classic->digest, kClassicScoreTableDigest);
        EXPECT_EQ(TableOf(R"(<table><limits stack="false"/></table>)", classic), classic);

        const ScoreRuleTable* on = TableOf(R"(<table><limits stack="true"/></table>)", classic);
        ASSERT_NE(on, nullptr);
        EXPECT_NE(on->digest, classic->digest);
        EXPECT_NE(on->canonicalText.find("stack true"), String::npos);
        EXPECT_EQ(TableOf(R"(<table><limits/></table>)", on), on);
        EXPECT_EQ(TableOf(R"(<table><limits stack="false"/></table>)", on), classic);

        const auto wrong = ReadTable(R"(<table><limits stack="yes"/></table>)", classic);
        ASSERT_FALSE(wrong.has_value());
        EXPECT_NE(wrong.error().find("table.limits.stack"), String::npos) << wrong.error().c_str();
    }

    TEST(ScoreStackTest, TheTotalsSeeHowManyDoublesTheDoraLinesGave) {
        const RuleSet rules = ClassicWithTable(R"(<winner><line kind="Dora" doubles="2"/><line kind="Riichi" doubles="4"/><line kind="UraDora" doubles="1"/></winner>
            <totals raw="total.doubles * 100 + total.dora"/>)");
        const ScoreBreakdown score = ScoreSeat(QuietWinner(rules));
        EXPECT_EQ(score.raw, score.doubles * 100 + 3);
        EXPECT_EQ(TotalsOf(0, 5, kLimit, rules, 2).raw, 502);
        EXPECT_EQ(TotalsOf(0, 5, kLimit, rules).raw, 500);
    }

    TEST(ScoreStackTest, ATableInHanWritesItsDoublesAsHan) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        const ScoreRuleTable* han = TableOf(R"(<table><totals unit="han"/></table>)", classic);
        ASSERT_NE(han, nullptr);
        EXPECT_EQ(han->unit, ScoreUnit::Han);
        EXPECT_NE(han->canonicalText.find("unit han"), String::npos);
        EXPECT_NE(han->digest, classic->digest);

        const ScoreLine riichi{ScoreKind::Riichi, Tile{}, 0, 1};
        EXPECT_STREQ(ScoreLineText(ShippedWords(), riichi, false, ScoreUnit::Han).c_str(), "Riichi: 1 han");
        EXPECT_STREQ(ScoreLineText(ShippedWords("ru"_intern), riichi, false, ScoreUnit::Han).c_str(), "Риичи: 1 хан");
        const ScoreLine fu{ScoreKind::WaitFu, Tile{}, 2, 0};
        EXPECT_STREQ(ScoreLineText(ShippedWords(), fu, false, ScoreUnit::Han).c_str(), "Wait: 2") << "a line of fu is written as points";
    }

}  // namespace BECore::Mahjong::Tests
