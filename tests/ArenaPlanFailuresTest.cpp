#include <Mahjong/Arena/ArenaPlanFailures.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/FixedWall.h>

/// A few seeds of level 7, so the whole file is quick in Debug.
namespace BECore::Mahjong::Arena {

    namespace {

        using Tests::kSeat0;
        using Tests::kSeat1;
        using Tests::PlayerOfSpec;

        constexpr uint32_t kFirstSeed = Tests::kStrengthFirstSeed;
        constexpr int kSeeds = 12;
        constexpr const char* kLevelSeven = "7";

        PlanFailuresConfig ConfigOf(const char* focus, int count = kSeeds, int jobs = 1) {
            PlanFailuresConfig config;
            config.arena.first = kFirstSeed;
            config.arena.count = count;
            config.arena.focus.push_back(PlayerOfSpec(focus));
            config.arena.others = Tests::NormalArenaPlayer();
            config.arena.jobs = jobs;
            return config;
        }

        PlanFailuresResult Failures(const PlanFailuresConfig& config) {
            std::expected<PlanFailuresResult, String> result = RunPlanFailures(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? eastl::move(*result) : PlanFailuresResult{};
        }

        /// The trace of the focus seat's decisions in a position, read by the observer alone.
        PlanHandTrace TraceOf(const HandModel& hand, Seat seat, const LevelProfile& profile) {
            PlanHandTrace trace;
            PlanTraceObserver observer(seat, profile, trace);
            observer(hand, seat);
            return trace;
        }

        // Five honours: the one-suit plan is active from the first decision. Dots are the longest suit.
        constexpr const char* kFiveHonours = "1p 2p 3p 5s 6s 7s 3m 4m Ew Ew Sw Rd Gd";
        constexpr const char* kFewHonours = "1p 2p 3p 5p 6p 2s 3s 4s 6m 7m Sw 9s 1m";
        // Seat 1: five honours and four dots, a pair of 7s. East's 7s may be pung-claimed, and the one-suit plan passes it.
        constexpr const char* kHonoursWithOffSuitPair = "Ew Ew Sw Sw Rd 1p 2p 3p 4p 7s 7s 3m 9m";

    }  // namespace

    TEST(ArenaPlanFailuresTest, AConfigIsRefusedUnlessItFollowsOneComputerPlayerOfTheOneSuitPlan) {
        EXPECT_TRUE(ValidatePlanFailuresConfig(ConfigOf(kLevelSeven)).empty());
        EXPECT_TRUE(ValidatePlanFailuresConfig(ConfigOf("6")).empty());

        PlanFailuresConfig two = ConfigOf(kLevelSeven);
        two.arena.focus.push_back(PlayerOfSpec("6"));
        EXPECT_FALSE(ValidatePlanFailuresConfig(two).empty());

        for (const char* spec : {"normal", "random", "oracle-acceptance", "7:planMemory=1", "normal:handPlan=2"}) {
            const PlanFailuresConfig config = ConfigOf(spec);
            EXPECT_FALSE(ValidatePlanFailuresConfig(config).empty()) << spec;
            EXPECT_FALSE(RunPlanFailures(config).has_value()) << spec;
        }

        PlanFailuresConfig none = ConfigOf(kLevelSeven);
        none.arena.focus.clear();
        EXPECT_FALSE(ValidatePlanFailuresConfig(none).empty());
        EXPECT_FALSE(ValidatePlanFailuresConfig(ConfigOf(kLevelSeven, 0)).empty()) << "the bounds of the arena hold";
    }

    TEST(ArenaPlanFailuresTest, TheComparatorIsTheFocusPlayerWithoutItsPlanAndWithTheSameWeights) {
        const ArenaPlayer focus = PlayerOfSpec(kLevelSeven);
        const ArenaPlayer comparator = ComparatorOf(focus);

        LevelProfile expected = focus.profile;
        expected.handPlan = kHandPlanSpeed;
        expected.planFromDiscard = 0;
        expected.planByHand = false;
        expected.planMemory = false;
        EXPECT_TRUE(comparator.profile == expected);
        EXPECT_TRUE(comparator.profile.weighted);
        EXPECT_EQ(comparator.profile.wShanten, focus.profile.wShanten);
    }

    TEST(ArenaPlanFailuresTest, TheTracesAreTheSameAtOneAndAtThreeThreads) {
        const PlanFailuresResult one = Failures(ConfigOf(kLevelSeven, kSeeds, 1));
        const PlanFailuresResult three = Failures(ConfigOf(kLevelSeven, kSeeds, 3));

        ASSERT_EQ(one.traces.size(), static_cast<size_t>(kSeeds) * kSeatCount);
        EXPECT_TRUE(one.traces == three.traces);
        EXPECT_EQ(one.neverActiveDifferent, three.neverActiveDifferent);
        for (size_t index = 0; index < one.traces.size(); ++index) {
            EXPECT_EQ(one.traces[index].seed, kFirstSeed + static_cast<uint32_t>(index / kSeatCount));
            EXPECT_EQ(one.traces[index].seat, static_cast<Seat>(index % kSeatCount));
        }
    }

    TEST(ArenaPlanFailuresTest, AHandWithThePlanNeverActiveIsTheComparatorsHandAndSomeSeedsHavePlanHands) {
        constexpr int kMany = 60;
        const PlanFailuresResult result = Failures(ConfigOf(kLevelSeven, kMany, 3));

        int64_t planHands = 0;
        for (const PlanHandTrace& trace : result.traces) {
            planHands += trace.active ? 1 : 0;
            if (!trace.active) {
                EXPECT_EQ(trace.points, trace.comparatorPoints) << "seed " << trace.seed << " seat " << trace.seat;
                EXPECT_TRUE(trace.end == trace.comparatorEnd) << "seed " << trace.seed << " seat " << trace.seat;
            }
        }
        EXPECT_EQ(result.neverActiveDifferent, 0);
        EXPECT_GT(planHands, 0);
        EXPECT_LT(planHands, static_cast<int64_t>(result.traces.size())) << "the plan is chosen by the hand: not every hand has one";
    }

    TEST(ArenaPlanFailuresTest, TheObserverLeavesTheHandAsItIsPlayedWithoutOne) {
        const PlanFailuresResult result = Failures(ConfigOf(kLevelSeven, 6));
        const ArenaPlayer focus = PlayerOfSpec(kLevelSeven);

        for (const PlanHandTrace& trace : result.traces) {
            ArenaPlayers players;
            players.fill(Tests::NormalArenaPlayer());
            players[trace.seat] = focus;
            const std::expected<HandRecord, String> record = PlayArenaHand(trace.seed, MahjongSettings{}, players);
            ASSERT_TRUE(record.has_value()) << record.error().c_str();
            EXPECT_EQ(trace.points, record->deltas[trace.seat]) << "seed " << trace.seed << " seat " << trace.seat;
            EXPECT_TRUE(trace.end == EndOfRecord(*record)) << "seed " << trace.seed << " seat " << trace.seat;
        }
    }

    TEST(ArenaPlanFailuresTest, TheActivityIsWhatActiveHandPlanSaysOfTheViewAndTheStateIsThatOfTheFirstActiveDecision) {
        const LevelProfile profile = PlayerOfSpec(kLevelSeven).profile;

        const HandModel plan = Tests::MakeModel(Tests::SpecOf(kFiveHonours, "9p"));
        const TableView view = MakeTableView(plan, kSeat0);
        ASSERT_NE(ActiveHandPlan(view, profile), kHandPlanSpeed);
        const PlanHandTrace active = TraceOf(plan, kSeat0, profile);
        EXPECT_TRUE(active.active);
        EXPECT_TRUE(active.first.ownTurn);
        EXPECT_EQ(active.first.discard, 0);
        EXPECT_EQ(active.first.planShanten, PlanShantenOfView(view));
        EXPECT_EQ(active.first.honours, 5);
        EXPECT_EQ(active.first.suitAndHonours, 5 + 4) << "the dots and the honours: nine tiles with the drawn 9p";
        EXPECT_TRUE(active.turns[0].seen);
        EXPECT_TRUE(active.turns[0].active);
        EXPECT_EQ(active.turns[0].planShanten, PlanShantenOfView(view));
        EXPECT_FALSE(active.turns[1].seen);
        EXPECT_EQ(active.offSwitches + active.onSwitches, 0) << "one decision has no switch";

        const HandModel quiet = Tests::MakeModel(Tests::SpecOf(kFewHonours, "Nw"));
        const TableView quietView = MakeTableView(quiet, kSeat0);
        ASSERT_EQ(ActiveHandPlan(quietView, profile), kHandPlanSpeed);
        const PlanHandTrace inactive = TraceOf(quiet, kSeat0, profile);
        EXPECT_FALSE(inactive.active);
        EXPECT_TRUE(inactive.turns[0].seen);
        EXPECT_FALSE(inactive.turns[0].active);
        EXPECT_EQ(inactive.turns[0].planShanten, PlanShantenOfView(quietView)) << "the plan shanten is kept where the plan is off";

        PlanHandTrace other;
        PlanTraceObserver observer(kSeat1, profile, other);
        observer(plan, kSeat0);
        EXPECT_FALSE(other.turns[0].seen) << "only the focus seat's own decisions are read";
        EXPECT_FALSE(other.active);
    }

    TEST(ArenaPlanFailuresTest, TheSwitchesAreCountedBetweenConsecutiveOwnDecisionsAndATurnOnAfterAnOffIsAReactivation) {
        const LevelProfile profile = PlayerOfSpec(kLevelSeven).profile;
        const HandModel on = Tests::MakeModel(Tests::SpecOf(kFiveHonours, "9p"));
        const HandModel off = Tests::MakeModel(Tests::SpecOf(kFewHonours, "Nw"));

        PlanHandTrace trace;
        PlanTraceObserver observer(kSeat0, profile, trace);
        observer(off, kSeat0);
        EXPECT_EQ(trace.onSwitches + trace.offSwitches, 0);
        observer(on, kSeat0);
        EXPECT_EQ(trace.onSwitches, 1) << "the first turn-on counts";
        EXPECT_EQ(trace.reactivations, 0);
        observer(on, kSeat0);
        observer(off, kSeat0);
        EXPECT_EQ(trace.offSwitches, 1);
        observer(on, kSeat0);
        EXPECT_EQ(trace.onSwitches, 2);
        EXPECT_EQ(trace.reactivations, 1);
    }

    TEST(ArenaPlanFailuresTest, ALegalClaimThePlanPassesIsCountedOnceInTheWindowAndAClaimItAllowsIsNot) {
        const LevelProfile profile = PlayerOfSpec(kLevelSeven).profile;

        const HandModel offSuitPung = Tests::SouthWindowModel(kHonoursWithOffSuitPair, "7s");
        const PlanHandTrace refused = TraceOf(offSuitPung, kSeat1, profile);
        EXPECT_TRUE(refused.active);
        EXPECT_FALSE(refused.first.ownTurn);
        EXPECT_EQ(refused.refusedClaims, 1);

        const HandModel honourPung = Tests::SouthWindowModel("Ew Ew Sw Sw Rd 1p 2p 3p 4p 7s 8s 3m 9m", "Ew");
        const PlanHandTrace allowed = TraceOf(honourPung, kSeat1, profile);
        EXPECT_TRUE(allowed.active);
        EXPECT_EQ(allowed.refusedClaims, 0) << "a pung of an honour is the plan's own";
    }

}  // namespace BECore::Mahjong::Arena
