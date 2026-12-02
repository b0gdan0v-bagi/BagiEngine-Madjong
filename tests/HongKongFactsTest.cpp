#include <Mahjong/Game/Score.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        // The three facts a table row reads, each written as the doubles of a line of its own, so a test reads the number off the line.
        // `CommonHand` is `hand.openMelds`, `NoBonus` is `hand.flowers`, `FlowerSet` is `hand.seasons`.
        constexpr StringView kFactRows = R"x(<table><circumstances>
            <line kind="CommonHand" doubles="hand.openMelds" />
            <line kind="NoBonus" doubles="hand.flowers" />
            <line kind="FlowerSet" doubles="hand.seasons" />
        </circumstances></table>)x";

        struct Facts {
            int openMelds = 0;
            int flowers = 0;
            int seasons = 0;
        };

        Facts FactsOf(ScoreInput input) {
            input.rules = RuleSet();
            input.rules.table = TableOf(kFactRows, ShippedClassicTable());
            const ScoreBreakdown breakdown = ScoreSeat(input);
            return {LineDoubles(breakdown, ScoreKind::CommonHand), LineDoubles(breakdown, ScoreKind::NoBonus), LineDoubles(breakdown, ScoreKind::FlowerSet)};
        }

        ScoreInput WinWith(std::initializer_list<Meld> melds, const String& bonus = "") {
            ScoreInput input = MakeWinnerInput("1p 2p 3p 7m 8m 9m Ew Ew", "1p", WinSource::SelfDraw, melds);
            input.hand.bonus = ParseTiles(bonus).value();
            return input;
        }

    }  // namespace

    TEST(HongKongFactsTest, OpenMeldsCountTheMeldsMadeByAClaim) {
        EXPECT_EQ(FactsOf(WinWith({})).openMelds, 0);
        EXPECT_EQ(FactsOf(WinWith({OpenPung(T("Rd"))})).openMelds, 1);
        EXPECT_EQ(FactsOf(WinWith({OpenPung(T("Rd")), OpenChow(T("4s")), OpenKong(T("5s"))})).openMelds, 3);
    }

    TEST(HongKongFactsTest, AConcealedKongIsNoOpenMeld) {
        EXPECT_EQ(FactsOf(WinWith({ConcealedKong(T("Rd"))})).openMelds, 0);
        EXPECT_EQ(FactsOf(WinWith({ConcealedKong(T("Rd")), OpenPung(T("5s"))})).openMelds, 1);
    }

    TEST(HongKongFactsTest, ASetOfTheWinningDiscardIsNoMeldOfTheHand) {
        // The reading marks the set open, the hand still holds it as tiles: `openMelds` counts melds only.
        ScoreInput input = MakeWinnerInput("1p 1p 2p 3p 7m 8m 9m 5s 5s 5s Ew Ew Ew", "1p", WinSource::Discard);
        EXPECT_EQ(FactsOf(input).openMelds, 0);
    }

    TEST(HongKongFactsTest, FlowersAndSeasonsAreCountedApart) {
        EXPECT_EQ(FactsOf(WinWith({})).flowers, 0);
        EXPECT_EQ(FactsOf(WinWith({})).seasons, 0);

        const Facts three = FactsOf(WinWith({}, "F1 F2 F3 T1 T2 T3"));
        EXPECT_EQ(three.flowers, 3);
        EXPECT_EQ(three.seasons, 3);

        const Facts four = FactsOf(WinWith({}, "F1 F2 F3 F4 T4"));
        EXPECT_EQ(four.flowers, 4);
        EXPECT_EQ(four.seasons, 1);
    }

    TEST(HongKongFactsTest, MoreThanFourOfAKindInAMadeUpInputCountsAsGiven) {
        const Facts facts = FactsOf(WinWith({}, "F1 F1 F1 F2 F2 T1 T1 T1 T1 T1"));
        EXPECT_EQ(facts.flowers, 5);
        EXPECT_EQ(facts.seasons, 5);
    }

}  // namespace BECore::Mahjong::Tests
