#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <gtest/gtest.h>
#include <tests/ComputerSearchTestSupport.h>

/// The search cases that take seconds in Debug (the rest: `ComputerSearchTest.cpp`).
namespace BECore::Mahjong::Tests {

    // ----- the answer: listed, repeatable, the margin -----

    TEST(ComputerSearchHeavyTest, TheAnswerIsListedRepeatableAndAHugeMarginKeepsNormalsChoice) {
        for (const bool turn : {true, false}) {
            const Vector<TableView> views = FindDecisions(turn);
            ASSERT_GE(views.size(), static_cast<size_t>(kStatesPerPhase / 2)) << (turn ? "turns" : "windows");
            int overridden = 0;
            for (size_t i = 0; i < views.size(); ++i) {
                const TableView& view = views[i];
                const String where = Format("{}{}", String(turn ? "turn " : "window "), i);
                MahjongRng first(kRngSeed + static_cast<uint32_t>(i));
                MahjongRng second(kRngSeed + static_cast<uint32_t>(i));
                const HandAction answer = Searching(view, first, SearchProfile());
                EXPECT_TRUE(Has(view.legal, answer)) << where;
                EXPECT_EQ(answer, Searching(view, second, SearchProfile())) << where;
                EXPECT_EQ(RngState(first), RngState(second)) << where;
                overridden += answer != Normal(view, MahjongRng(kRngSeed + static_cast<uint32_t>(i))) ? 1 : 0;

                // A margin no difference can clear: Normal's choice, whatever the worlds said.
                MahjongRng huge(kRngSeed + static_cast<uint32_t>(i));
                EXPECT_EQ(Searching(view, huge, SearchProfile(kWorlds, kCandidates, kHugeMargin)), Normal(view, MahjongRng(kRngSeed + static_cast<uint32_t>(i)))) << where;
            }
            // The search can leave Normal's choice: with no margin it does somewhere (a fact of these seeds, not a promise of the rule).
            EXPECT_GT(overridden, 0) << (turn ? "turns" : "windows");
        }
    }

    // ----- the resumable run -----

    TEST(ComputerSearchHeavyTest, ASteppedRunGivesTheAtOnceAnswerAndLeavesTheRngWhereTheAtOnceCallDoes) {
        constexpr size_t kViewsPerPhase = 2;
        struct Knobs {
            int worlds;
            int margin;
        };
        for (const bool turn : {true, false}) {
            const Vector<TableView> views = FindDecisions(turn);
            ASSERT_GE(views.size(), kViewsPerPhase);
            for (size_t i = 0; i < kViewsPerPhase; ++i) {
                for (const Knobs knobs : {Knobs{1, 0}, Knobs{2, 30}, Knobs{5, 0}, Knobs{5, 30}}) {
                    const LevelProfile profile = SearchProfile(knobs.worlds, kCandidates, knobs.margin);
                    const String where = Format("{}{} worlds {} margin {}", String(turn ? "turn " : "window "), i, knobs.worlds, knobs.margin);
                    MahjongRng atOnce(kRngSeed + static_cast<uint32_t>(i));
                    MahjongRng begun(kRngSeed + static_cast<uint32_t>(i));
                    const Optional<HandAction> expected = AtOnce(views[i], atOnce, profile);
                    Optional<SearchRun> run = Begin(views[i], begun, profile);
                    ASSERT_EQ(run.has_value(), expected.has_value()) << where;
                    ASSERT_TRUE(run.has_value()) << where;
                    // The one draw is made by the factory, before any step.
                    EXPECT_EQ(RngState(begun), RngState(atOnce)) << where;
                    EXPECT_FALSE(run->Done()) << where;
                    EXPECT_EQ(run->StepsDone(), 0) << where;
                    EXPECT_GE(run->StepsTotal(), knobs.worlds * kSearchMinCandidates) << where;
                    EXPECT_LE(run->StepsTotal(), knobs.worlds * kCandidates) << where;
                    StepToEnd(*run, where);
                    EXPECT_EQ(run->Result(), *expected) << where;
                    EXPECT_EQ(RngState(begun), RngState(atOnce)) << where;
                }
            }
        }
    }

    // ----- the worlds played in any order -----

    TEST(ComputerSearchHeavyTest, AnyLoopOverTheWorldsGivesTheSteppedRunsAnswerAndCounters) {
        constexpr size_t kViewsPerPhase = 2;
        struct Knobs {
            int worlds;
            int margin;
        };
        Vector<Pair<const char*, WorldLoop>> loops;
        loops.emplace_back("serial", Tools::SerialWorldLoop);
        loops.emplace_back("reversed", ReversedWorldLoop);
        loops.emplace_back("1 thread", ThreadLoop(1));
        loops.emplace_back("2 threads", ThreadLoop(2));
        loops.emplace_back("5 threads", ThreadLoop(5));
        for (const bool turn : {true, false}) {
            const Vector<TableView> views = FindDecisions(turn);
            ASSERT_GE(views.size(), kViewsPerPhase);
            for (size_t i = 0; i < kViewsPerPhase; ++i) {
                for (const Knobs knobs : {Knobs{3, 0}, Knobs{5, 30}}) {
                    const LevelProfile profile = SearchProfile(knobs.worlds, kCandidates, knobs.margin);
                    const String where = Format("{}{} worlds {} margin {}", String(turn ? "turn " : "window "), i, knobs.worlds, knobs.margin);
                    MahjongRng atOnce(kRngSeed + static_cast<uint32_t>(i));
                    const Optional<HandAction> expected = AtOnce(views[i], atOnce, profile);
                    ASSERT_TRUE(expected.has_value()) << where;
                    MahjongRng stepping(kRngSeed + static_cast<uint32_t>(i));
                    Optional<SearchRun> stepped = Begin(views[i], stepping, profile);
                    ASSERT_TRUE(stepped.has_value()) << where;
                    StepToEnd(*stepped, where);

                    for (const auto& [name, loop] : loops) {
                        MahjongRng rng(kRngSeed + static_cast<uint32_t>(i));
                        Optional<SearchRun> run = Begin(views[i], rng, profile);
                        ASSERT_TRUE(run.has_value()) << where << " " << name;
                        EXPECT_EQ(run->WorldCount(), knobs.worlds) << where;
                        run->RunWorlds(loop);
                        EXPECT_TRUE(run->Done()) << where << " " << name;
                        EXPECT_EQ(run->Result(), *expected) << where << " " << name;
                        EXPECT_EQ(run->StepsDone(), stepped->StepsDone()) << where << " " << name;
                        EXPECT_EQ(run->StepsTotal(), stepped->StepsTotal()) << where << " " << name;
                        EXPECT_EQ(RngState(rng), RngState(atOnce)) << where << " " << name;
                    }
                }
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
