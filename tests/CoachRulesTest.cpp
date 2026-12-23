#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HintCard.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The advice and the coach where a win needs no declaration.
namespace BECore::Mahjong::Tests {

    namespace {

        /// East waits once it throws the green dragon it has drawn; a win needs no declaration, and after the first discard one adds no
        /// double.
        TableView UndeclaredWaitingTurn() {
            MahjongSettings settings;
            settings.rules.play.callingRequired = false;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(SpecOf(kTwoSidedWait, "Gd 9s"), false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            TableView view = MakeTableView(model, kSeat0);
            view.own.discardCount = 1;
            return view;
        }

    }  // namespace

    TEST(CoachRulesTest, TheAdviceOfAnUndeclaredWaitKeepsItAndItsCardCountsTheWait) {
        const TableView view = UndeclaredWaitingTurn();

        const Optional<Explanation> explained = ExplainAdvice(view);

        ASSERT_TRUE(explained.has_value() && explained->turn.has_value());
        EXPECT_EQ(explained->turn->step, TurnStep::KeepWaiting);
        EXPECT_EQ(explained->Action(), HandAction::MakeDiscard(T("Gd")));
        const HintCard card = MakeAdviceCard(ShippedWords(), view, *explained, {});
        EXPECT_EQ(card.title, AdviceText(ShippedWords(), view.pendingTile, HandAction::MakeDiscard(T("Gd")), CallingName::ReadyHand));
        ASSERT_FALSE(card.rows.empty());
        EXPECT_TRUE(card.rows[0].move.empty()) << "not a declaration: " << card.rows[0].move.c_str();
        EXPECT_EQ(card.rows[0].steps, "ready");
        EXPECT_EQ(card.rows[0].useful, BECore::ToString(explained->turn->chosen.waitCopies));
    }

    TEST(CoachRulesTest, ADeclarationThatGainsNothingIsToldSoInBothLanguages) {
        const TableView view = UndeclaredWaitingTurn();
        EXPECT_FALSE(JudgeMove(view, HandAction::MakeDiscard(T("Gd"))).has_value());

        const Optional<CoachNote> note = JudgeMove(view, HandAction::MakeDiscard(T("Gd"), true));

        ASSERT_TRUE(note.has_value());
        EXPECT_TRUE(note->declaredForNothing);
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            const HintCard card = MakeNoteCard(strings, *note, {});
            ASSERT_EQ(card.footer.size(), 1u) << language.ToStringView().data();
            EXPECT_EQ(card.footer[0], Tr(strings, "coach.declaredForNothing"));
            EXPECT_NE(card.footer[0], "coach.declaredForNothing");
        });
    }

}  // namespace BECore::Mahjong::Tests
