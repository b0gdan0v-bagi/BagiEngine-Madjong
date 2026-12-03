#include <Mahjong/Game/ComputerExplain.h>
#include <Mahjong/Table/CallingMarks.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HintCard.h>
#include <Mahjong/Table/Hints.h>
#include <gtest/gtest.h>
#include <tests/HintsTestSupport.h>
#include <tests/HongKongWaitSupport.h>
#include <tests/StringsTestSupport.h>

/// Under `hong-kong` a hint calls a tile winning only when its win scores the minimum: the wait panel and the marks always, the card and
/// the coach's numbers by the advice player's profile, and the card says in a line that a win needs 3 fan. The classic is not touched.
namespace BECore::Mahjong::Tests {

    namespace {

        bool Mentions(const Vector<String>& lines, const char* text) {
            for (const String& line : lines) {
                if (line.find(text) != String::npos) {
                    return true;
                }
            }
            return false;
        }

        HintCard CardOf(const UIStrings& strings, const TableView& view, StringView tally = {}) {
            const Optional<Explanation> explained = ExplainAdvice(view);
            EXPECT_TRUE(explained.has_value());
            return explained.has_value() ? MakeAdviceCard(strings, view, *explained, tally) : HintCard{};
        }

        String MinimumText(const UIStrings& strings) {
            return Tr(strings, "hints.why.minimum", {{"minimumFan", "3"}});
        }

        const UIStrings& Words(const char* language) {
            if (String(language) == "ru") {
                return ShippedWords("ru"_intern);
            }
            return ShippedWords("en"_intern);
        }

    }  // namespace

    TEST(HongKongHintsTest, TheWaitPanelListsTheTilesThatWinAndNoDeadOne) {
        const TableView dead = ClaimView(kPairWindow, {"5p"}, "Rd", HongKongRules());
        const TableView live = ClaimView(kPairWindow, {"Wd"}, "Rd", HongKongRules());
        EXPECT_TRUE(WaitingTiles(dead).empty()) << "a win of 2 fan is no win";
        const Vector<WaitEntry> waits = WaitingTiles(live);
        ASSERT_EQ(waits.size(), 2u);
        EXPECT_EQ(waits[0].tile, T("6s"));
        EXPECT_EQ(waits[1].tile, T("9s"));

        // The same hands under the classic wait on the same tiles.
        EXPECT_EQ(WaitingTiles(ClaimView(kPairWindow, {"5p"}, "Rd", RuleSet())).size(), 2u);
    }

    TEST(HongKongHintsTest, TheMarksOfADeclaredHandKeepOnlyTheDiscardsThatLeaveAWinningTile) {
        for (const char* pung : {"5p", "Wd"}) {
            TableView view = TurnView(kTankiTurn, {pung}, HongKongRules());
            view.own.callingDeclared = true;
            const Set<int> marked = MarkedIds(KeepsWaitingDiscards(view));
            if (T(pung) == T("5p")) {
                EXPECT_TRUE(marked.empty());
            } else {
                EXPECT_EQ(marked, Ids({"2p", "Nw"}));
            }
        }
    }

    TEST(HongKongHintsTest, TheCardOfALiveWaitSaysWhatAWinNeedsInBothLanguages) {
        const TableView live = TurnView(kTankiTurn, {"Wd"}, HongKongRules());
        for (const char* language : {"en", "ru"}) {
            const UIStrings& strings = Words(language);
            const HintCard card = CardOf(strings, live);
            ASSERT_EQ(card.footer.size(), 2u) << language;
            EXPECT_EQ(card.footer[0], MinimumText(strings)) << "before the tie line";
            EXPECT_TRUE(Mentions({card.footer[0]}, language == String("en") ? "3 fan" : "3 фан")) << card.footer[0].c_str();
            EXPECT_LE(card.footer.size(), kMaxCardFooter);
        }
        const Optional<Explanation> explained = ExplainAdvice(live);
        ASSERT_TRUE(explained.has_value() && explained->turn.has_value());
        EXPECT_TRUE(explained->turn->step == TurnStep::Declare || explained->turn->step == TurnStep::KeepWaiting);
        EXPECT_GT(explained->turn->chosen.waitCopies, 0);
    }

    TEST(HongKongHintsTest, TheLineIsTheFirstToGoWhenTheFooterIsFull) {
        const TableView live = TurnView(kTankiTurn, {"Wd"}, HongKongRules());
        const HintCard card = CardOf(Words("en"), live, "tally");
        ASSERT_EQ(card.footer.size(), kMaxCardFooter);
        EXPECT_FALSE(Mentions(card.footer, "fan;")) << "the tie line stays, the minimum goes";
        EXPECT_EQ(card.footer.back(), "tally");
    }

    TEST(HongKongHintsTest, TheCardOfADeadWaitCountsNoWaitAndHasNoLine) {
        const TableView dead = TurnView(kTankiTurn, {"5p"}, HongKongRules());
        const Optional<Explanation> explained = ExplainAdvice(dead);
        ASSERT_TRUE(explained.has_value() && explained->turn.has_value());
        const TurnExplanation& turn = *explained->turn;
        EXPECT_EQ(turn.step, TurnStep::Discard);
        EXPECT_TRUE(turn.waits.empty());
        EXPECT_EQ(turn.chosen.waitKinds, 0);
        for (const TurnOption& option : turn.alternatives) {
            EXPECT_EQ(option.waitKinds, 0) << Format("{}", ToString(option.tile)).c_str();
        }
        EXPECT_FALSE(Mentions(CardOf(Words("en"), dead).footer, "fan;"));
    }

    TEST(HongKongHintsTest, TheClassicCardsHaveNoSuchLine) {
        for (const char* pung : {"5p", "Wd"}) {
            const TableView classic = TurnView(kTankiTurn, {pung}, RuleSet());
            for (const char* language : {"en", "ru"}) {
                EXPECT_FALSE(Mentions(CardOf(Words(language), classic).footer, language == String("en") ? "at least" : "не меньше"));
            }
        }
        // A table in points that asks a minimum says nothing of fan.
        RuleSet points;
        points.play.minimumScore = 1;
        EXPECT_FALSE(Mentions(CardOf(Words("en"), TurnView(kTankiTurn, {"5p"}, points)).footer, "at least"));
    }

    TEST(HongKongHintsTest, ACoachNoteCountsTheWaitAsTheAdviceDoes) {
        const TableView before = TurnView(kShanponTurn, {"5p", "6p"}, HongKongRules());
        const Optional<Explanation> explained = ExplainAdvice(before);
        ASSERT_TRUE(explained.has_value() && explained->turn.has_value());
        ASSERT_EQ(explained->Action(), HandAction::MakeDiscard(T("Nw")));
        // 5m is 2 fan, only the white dragon wins: two unseen copies, not the four of the shape.
        EXPECT_EQ(explained->turn->chosen.waitCopies, UnseenCopies(before, T("Wd")));
        EXPECT_FALSE(JudgeMove(before, HandAction::MakeDiscard(T("Nw"))).has_value());

        const Optional<CoachNote> note = JudgeMove(before, HandAction::MakeDiscard(T("1s")));
        ASSERT_TRUE(note.has_value());
        EXPECT_EQ(note->advisedSide.numbers, CoachNumbers::Waiting);
        EXPECT_EQ(note->advisedSide.copies, explained->turn->chosen.waitCopies);
    }

}  // namespace BECore::Mahjong::Tests
