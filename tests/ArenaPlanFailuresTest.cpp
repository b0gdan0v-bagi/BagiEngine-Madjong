#include <Common/Printers.h>
#include <Mahjong/Arena/ArenaChartsClasses.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaPlanFailures.h>
#include <Mahjong/Arena/ArenaPlanFailuresReport.h>
#include <Mahjong/Arena/ArenaPlanFailuresTables.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Rules/RulePresets.h>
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
        constexpr const char* kLevelSeven = "old7";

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
        EXPECT_TRUE(ValidatePlanFailuresConfig(ConfigOf("old6")).empty());

        PlanFailuresConfig two = ConfigOf(kLevelSeven);
        two.arena.focus.push_back(PlayerOfSpec("old6"));
        EXPECT_FALSE(ValidatePlanFailuresConfig(two).empty());

        for (const char* spec : {"normal", "random", "oracle-acceptance", "old7:planMemory=1", "normal:handPlan=2"}) {
            const PlanFailuresConfig config = ConfigOf(spec);
            EXPECT_FALSE(ValidatePlanFailuresConfig(config).empty()) << spec;
            EXPECT_FALSE(RunPlanFailures(config).has_value()) << spec;
        }

        PlanFailuresConfig none = ConfigOf(kLevelSeven);
        none.arena.focus.clear();
        EXPECT_FALSE(ValidatePlanFailuresConfig(none).empty());
        const String pungs = ValidatePlanFailuresConfig(ConfigOf("normal:handPlan=2"));
        EXPECT_NE(pungs.find("its handPlan is 2, not 1"), String::npos) << pungs.c_str();
        EXPECT_FALSE(ValidatePlanFailuresConfig(ConfigOf(kLevelSeven, 0)).empty()) << "the bounds of the arena hold";
    }

    TEST(ArenaPlanFailuresTest, AFocusWithAPlanSearchIsRefusedNamingTheKnob) {
        const String error = ValidatePlanFailuresConfig(ConfigOf("old7:planSearchWorlds=2"));
        EXPECT_NE(error.find("planSearchWorlds"), String::npos) << error.c_str();
        EXPECT_FALSE(RunPlanFailures(ConfigOf("old7:planSearchWorlds=2")).has_value());
    }

    TEST(ArenaPlanFailuresTest, TheComparatorIsTheFocusPlayerWithoutItsPlanAndWithTheSameWeights) {
        const ArenaPlayer focus = PlayerOfSpec(kLevelSeven);
        const ArenaPlayer comparator = ComparatorOf(focus);

        LevelProfile expected = focus.profile;
        expected.handPlan = kHandPlanSpeed;
        expected.planFromDiscard = 0;
        expected.planByHand = false;
        expected.planMemory = false;
        expected.planWorthMin = 0;
        EXPECT_TRUE(comparator.profile == expected);
        EXPECT_TRUE(comparator.profile.weighted);
        EXPECT_EQ(comparator.profile.wShanten, focus.profile.wShanten);
    }

    TEST(ArenaPlanFailuresTest, TheComparatorOfAGatedPlayerHasNoGate) {
        const ArenaPlayer focus = PlayerOfSpec(kLevelSeven);
        ASSERT_GT(focus.profile.planWorthMin, 0);
        const ArenaPlayer comparator = ComparatorOf(focus);
        EXPECT_EQ(comparator.profile.planWorthMin, 0);
        EXPECT_EQ(comparator.profile.handPlan, kHandPlanSpeed);
    }

    TEST(ArenaPlanFailuresTest, TheComparatorOfAPlayerThatLeavesItsPlanLeavesNothing) {
        const ArenaPlayer focus = PlayerOfSpec("old7:planLeaveFrom=6,planLeaveAbove=2");
        ASSERT_EQ(focus.profile.planLeaveFrom, 6);
        const ArenaPlayer comparator = ComparatorOf(focus);
        EXPECT_EQ(comparator.profile.planLeaveFrom, 0);
        EXPECT_EQ(comparator.profile.planLeaveAbove, 0);
        EXPECT_EQ(comparator.profile.handPlan, kHandPlanSpeed);
        EXPECT_TRUE(comparator.profile.weighted);
        EXPECT_TRUE(ValidatePlanFailuresConfig(ConfigOf("old7:planLeaveFrom=6,planLeaveAbove=2")).empty());
    }

    TEST(ArenaPlanFailuresTest, TheComparatorOfAPlayerThatDecidesOnceDecidesNothing) {
        const ArenaPlayer focus = PlayerOfSpec("old7:planDecideGap=2,planDecideFrom=3,planDecideUnlessLifted=1");
        ASSERT_EQ(focus.profile.planDecideGap, 2);
        ASSERT_EQ(focus.profile.planDecideFrom, 3);
        ASSERT_TRUE(focus.profile.planDecideUnlessLifted);
        const ArenaPlayer comparator = ComparatorOf(focus);
        EXPECT_EQ(comparator.profile.planDecideGap, 0);
        EXPECT_EQ(comparator.profile.planDecideFrom, 0);
        EXPECT_FALSE(comparator.profile.planDecideUnlessLifted);
        EXPECT_EQ(comparator.profile.handPlan, kHandPlanSpeed);
        EXPECT_TRUE(comparator.profile.weighted);
    }

    TEST(ArenaPlanFailuresTest, AFocusThatKeepsTheNetworkIsRefusedNamingTheKnob) {
        const String net = ValidatePlanFailuresConfig(ConfigOf("8:classicNet=1"));
        EXPECT_NE(net.find("classicNet=0"), String::npos) << net.c_str();
    }

    TEST(ArenaPlanFailuresTest, AFocusThatDecidesOnceIsRefusedNamingTheKnob) {
        const String gap = ValidatePlanFailuresConfig(ConfigOf("old7:planDecideGap=2"));
        EXPECT_NE(gap.find("planDecideGap"), String::npos) << gap.c_str();
        const String from = ValidatePlanFailuresConfig(ConfigOf("old7:planDecideFrom=3"));
        EXPECT_NE(from.find("planDecideFrom"), String::npos) << from.c_str();
        EXPECT_FALSE(RunPlanFailures(ConfigOf("old7:planDecideGap=2,planDecideFrom=3")).has_value());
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

    TEST(ArenaPlanFailuresTest, UnderRulesThatDoNotPayForThePlanNoHandIsAPlanHandAndEveryHandPlaysAsItsComparator) {
        constexpr int kMany = 30;
        const RulePreset* noOneSuit = FindRulePreset("no-one-suit");
        ASSERT_NE(noOneSuit, nullptr);

        PlanFailuresConfig config = ConfigOf(kLevelSeven, kMany, 3);
        ApplyPreset(config.arena.settings, *noOneSuit);
        const PlanFailuresResult gated = Failures(config);
        for (const PlanHandTrace& trace : gated.traces) {
            EXPECT_FALSE(trace.active) << "seed " << trace.seed << " seat " << trace.seat;
            EXPECT_EQ(trace.points, trace.comparatorPoints) << "seed " << trace.seed << " seat " << trace.seat;
            EXPECT_TRUE(trace.end == trace.comparatorEnd) << "seed " << trace.seed << " seat " << trace.seat;
        }
        EXPECT_EQ(gated.neverActiveDifferent, 0);

        // The same player with the gate off still follows its plan there: the gate is what the trace reads.
        PlanFailuresConfig ungated = ConfigOf("old7:planWorthMin=0", kMany, 3);
        ApplyPreset(ungated.arena.settings, *noOneSuit);
        int64_t planHands = 0;
        for (const PlanHandTrace& trace : Failures(ungated).traces) {
            planHands += trace.active ? 1 : 0;
        }
        EXPECT_GT(planHands, 0);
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

    namespace {

        /// What a seat's own decisions say of the one decision the decide knobs make, by arithmetic on the view alone: the first view
        /// at which the plan is active, and whether `profile`'s knobs refuse it there.
        struct DecisionObserved {
            bool active = false;
            bool refused = false;
        };

        DecisionObserved ObserveDecision(uint32_t seed, Seat seat, const ArenaPlayer& player, const ArenaPlayers& players) {
            DecisionObserved seen;
            const LevelProfile& profile = player.profile;
            const HandObserver observer = [&](const HandModel& hand, Seat actor) {
                if (actor != seat || seen.active) {
                    return;
                }
                const TableView view = MakeTableView(hand, seat);
                if (ActiveHandPlan(view, profile) == kHandPlanSpeed) {
                    return;
                }
                seen.active = true;
                seen.refused = (profile.planDecideGap > 0 && PlanLagOfView(view) >= profile.planDecideGap) || (profile.planDecideFrom > 0 && view.own.discardCount >= profile.planDecideFrom);
            };
            const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players, false, nullptr, &observer);
            EXPECT_TRUE(record.has_value()) << (record.has_value() ? "" : record.error().c_str());
            return seen;
        }

        bool SameEnd(const HandRecord& left, const HandRecord& right, Seat seat) {
            return left.deltas[seat] == right.deltas[seat] && left.winner == right.winner && left.from == right.from;
        }

    }  // namespace

    TEST(ArenaPlanFailuresTest, ARefusedHandIsTheComparatorsHandAndAKeptHandIsLevelSevensHand) {
        constexpr int kHands = 30;
        for (const char* spec : {"old7:planDecideGap=2", "old7:planDecideFrom=3", "old7:planDecideGap=2,planDecideFrom=3"}) {
            const ArenaPlayer cell = PlayerOfSpec(spec);
            ArenaPlayer levelSeven = cell;
            levelSeven.profile.planDecideGap = 0;
            levelSeven.profile.planDecideFrom = 0;
            const ArenaPlayer comparator = ComparatorOf(cell);

            int refused = 0;
            int kept = 0;
            for (int index = 0; index < kHands; ++index) {
                const uint32_t seed = kFirstSeed + static_cast<uint32_t>(index);
                const Seat seat = static_cast<Seat>(index % kSeatCount);
                ArenaPlayers players;
                players.fill(Tests::NormalArenaPlayer());
                players[seat] = cell;
                const DecisionObserved seen = ObserveDecision(seed, seat, cell, players);
                const std::expected<HandRecord, String> played = PlayArenaHand(seed, MahjongSettings{}, players);
                players[seat] = levelSeven;
                const std::expected<HandRecord, String> plain = PlayArenaHand(seed, MahjongSettings{}, players);
                players[seat] = comparator;
                const std::expected<HandRecord, String> without = PlayArenaHand(seed, MahjongSettings{}, players);
                ASSERT_TRUE(played.has_value() && plain.has_value() && without.has_value()) << spec << " seed " << seed;

                if (seen.refused) {
                    ++refused;
                    EXPECT_TRUE(SameEnd(*played, *without, seat)) << spec << " seed " << seed << " seat " << seat << ": a refused hand is the comparator's";
                } else {
                    ++kept;
                    EXPECT_TRUE(SameEnd(*played, *plain, seat)) << spec << " seed " << seed << " seat " << seat << ": a kept hand is level 7's";
                }
            }
            EXPECT_GT(refused, 0) << spec;
            EXPECT_GT(kept, 0) << spec;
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

    namespace {

        constexpr double kExact = 1e-9;

        PlanHandTrace HandOf(uint32_t seed, Seat seat, int points, int comparatorPoints, PlanHandEnd end, PlanHandEnd comparatorEnd) {
            PlanHandTrace trace;
            trace.seed = seed;
            trace.seat = seat;
            trace.points = points;
            trace.end = end;
            trace.comparatorPoints = comparatorPoints;
            trace.comparatorEnd = comparatorEnd;
            return trace;
        }

        constexpr PlanHandEnd kDrawn{};
        constexpr PlanHandEnd kWonOneSuit0{0, 0, true};
        constexpr PlanHandEnd kWonOneSuit1{1, 1, true};
        constexpr PlanHandEnd kWonOther0{0, 2, false};
        constexpr PlanHandEnd kLostOwnDiscard0{1, 0, false};
        constexpr PlanHandEnd kLostOther0{2, 2, false};

        /// Two seeds of four hands, the numbers worked out in the tests below. Plan hands: seed 10 seat 0 (lost on its own discard,
        /// plan shanten 3 at discard 3), seed 10 seat 1 (won one-suit, refused two claims), seed 11 seat 0 (lost, other; far at 5).
        PlanFailuresResult HandMadeResult() {
            PlanFailuresResult result;
            for (const uint32_t seed : {10U, 11U}) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    result.traces.push_back(HandOf(seed, seat, 5, 5, kDrawn, kDrawn));
                }
            }
            PlanHandTrace& lost = result.traces[0];
            lost = HandOf(10, 0, -20, 4, kLostOwnDiscard0, kDrawn);
            lost.active = true;
            lost.first = {4, 3, 1, 5, 11, true};
            lost.turns[3] = {true, true, 3};
            lost.offSwitches = 1;

            PlanHandTrace& won = result.traces[1];
            won = HandOf(10, 1, 10, 0, kWonOneSuit1, kDrawn);
            won.active = true;
            won.first = {0, 2, 2, 7, 13, true};
            won.turns[3] = {true, true, 3};
            won.refusedClaims = 2;

            PlanHandTrace& far = result.traces[4];
            far = HandOf(11, 0, -10, 6, kLostOther0, kWonOther0);
            far.active = true;
            far.first = {6, 4, 2, 4, 10, false};
            far.turns[5] = {true, true, 4};
            far.offSwitches = 1;
            far.reactivations = 1;
            return result;
        }

        /// `seeds` seeds of four plan hands, each with the plan active and far at discard 3.
        PlanFailuresResult ManySeeds(int seeds, bool refusedInEvenSeedsOnly) {
            PlanFailuresResult result;
            for (int seed = 0; seed < seeds; ++seed) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlanHandTrace trace = HandOf(static_cast<uint32_t>(seed), seat, -4, 0, kDrawn, kDrawn);
                    trace.active = true;
                    trace.turns[3] = {true, true, 4};
                    trace.refusedClaims = (!refusedInEvenSeedsOnly || seed % 2 == 0) && seat == 0 ? 1 : 0;
                    result.traces.push_back(trace);
                }
            }
            return result;
        }

    }  // namespace

    TEST(ArenaPlanFailuresTest, EachEndIsOneOfTheFiveFromTheSeatsPointOfView) {
        constexpr Seat seat = 2;
        EXPECT_EQ(EndOf({kNoSeat, kNoSeat, false}, seat), PlanEnd::Drawn);
        EXPECT_EQ(EndOf({2, 2, true}, seat), PlanEnd::WonOneSuit) << "a self-draw";
        EXPECT_EQ(EndOf({2, 0, true}, seat), PlanEnd::WonOneSuit) << "on another seat's discard";
        EXPECT_EQ(EndOf({2, 2, false}, seat), PlanEnd::WonOther);
        EXPECT_EQ(EndOf({1, 2, false}, seat), PlanEnd::LostOwnDiscard) << "another seat won on the seat's discard, or on the kong the seat owned";
        EXPECT_EQ(EndOf({1, 3, false}, seat), PlanEnd::LostOther) << "another seat's discard";
        EXPECT_EQ(EndOf({1, 1, false}, seat), PlanEnd::LostOther) << "another seat's self-draw";
        EXPECT_EQ(GroupOf(PlanEnd::WonOneSuit), PlanGroup::Won);
        EXPECT_EQ(GroupOf(PlanEnd::WonOther), PlanGroup::Won);
        EXPECT_EQ(GroupOf(PlanEnd::LostOwnDiscard), PlanGroup::Lost);
        EXPECT_EQ(GroupOf(PlanEnd::LostOther), PlanGroup::Lost);
        EXPECT_EQ(GroupOf(PlanEnd::Drawn), PlanGroup::Drawn);
    }

    TEST(ArenaPlanFailuresTest, TheBinsChangeAtTheirNamedEdgesAndNameEveryBin) {
        struct Edge {
            size_t (*binOf)(int) noexcept;
            int value;
            size_t bin;
        };
        const Edge edges[] = {
            {DiscardBinOf, 0, 0},         {DiscardBinOf, 1, 1},         {DiscardBinOf, 2, 1},         {DiscardBinOf, 3, 2},         {DiscardBinOf, 5, 2},         {DiscardBinOf, 6, 3},
            {DiscardBinOf, 8, 3},         {DiscardBinOf, 9, 4},         {DiscardBinOf, 24, 4},        {PlanShantenBinOf, -1, 0},    {PlanShantenBinOf, 1, 0},     {PlanShantenBinOf, 2, 1},
            {PlanShantenBinOf, 3, 2},     {PlanShantenBinOf, 4, 3},     {PlanShantenBinOf, 5, 4},     {PlanShantenBinOf, 9, 4},     {PlanMinusWholeBinOf, -1, 0}, {PlanMinusWholeBinOf, 0, 0},
            {PlanMinusWholeBinOf, 1, 1},  {PlanMinusWholeBinOf, 2, 2},  {PlanMinusWholeBinOf, 3, 3},  {PlanMinusWholeBinOf, 7, 3},  {HonoursBinOf, 0, 0},         {HonoursBinOf, 3, 0},
            {HonoursBinOf, 4, 1},         {HonoursBinOf, 5, 2},         {HonoursBinOf, 6, 3},         {HonoursBinOf, 7, 4},         {HonoursBinOf, 13, 4},        {SuitAndHonoursBinOf, 9, 0},
            {SuitAndHonoursBinOf, 10, 1}, {SuitAndHonoursBinOf, 11, 2}, {SuitAndHonoursBinOf, 12, 3}, {SuitAndHonoursBinOf, 13, 4},
        };
        for (const Edge& edge : edges) {
            EXPECT_EQ(edge.binOf(edge.value), edge.bin) << "value " << edge.value;
        }
        EXPECT_EQ(PlanStateTables().size(), 5U);
        for (const PlanStateTable& table : PlanStateTables()) {
            const PlanFirstActive extreme{99, 99, -9, 99, 99, true};
            EXPECT_LT(table.binOf(extreme), table.bins.size()) << table.name.data();
            EXPECT_LT(table.binOf({}), table.bins.size()) << table.name.data();
        }
        // The plan-minus-whole table reads the difference of the two shantens.
        const PlanStateTable& minus = PlanStateTables()[2];
        EXPECT_EQ(minus.binOf({0, 5, 3, 0, 0, true}), 2U);
        EXPECT_EQ(minus.binOf({0, 2, 4, 0, 0, true}), 0U);
    }

    TEST(ArenaPlanFailuresTest, TheEndsStatesAndCrossTableOfAHandMadeSetAddUpToItsPlanHands) {
        const PlanFailuresTables tables = TablesOf(HandMadeResult());
        EXPECT_EQ(tables.all.hands, 8);
        EXPECT_EQ(tables.plan.hands, 3);
        EXPECT_EQ(tables.neverActive, 5);
        EXPECT_EQ(tables.neverActiveDifferent, 0);
        EXPECT_EQ(tables.plan.planPoints, -20);
        EXPECT_EQ(tables.plan.comparatorPoints, 10);

        int64_t byEnd = 0;
        int64_t byEndAll = 0;
        for (size_t end = 0; end < kPlanEndCount; ++end) {
            byEnd += tables.endsOfPlanHands[end].hands;
            byEndAll += tables.endsOfAllHands[end].hands;
        }
        EXPECT_EQ(byEnd, 3);
        EXPECT_EQ(byEndAll, 8);
        EXPECT_EQ(tables.endsOfPlanHands[static_cast<size_t>(PlanEnd::WonOneSuit)].hands, 1);
        EXPECT_EQ(tables.endsOfPlanHands[static_cast<size_t>(PlanEnd::LostOwnDiscard)].hands, 1);
        EXPECT_EQ(tables.endsOfPlanHands[static_cast<size_t>(PlanEnd::LostOther)].hands, 1);
        EXPECT_EQ(tables.endsOfAllHands[static_cast<size_t>(PlanEnd::Drawn)].hands, 5);
        EXPECT_EQ(tables.endsOfPlanHands[static_cast<size_t>(PlanEnd::LostOwnDiscard)].planPoints, -20);
        EXPECT_EQ(tables.endsOfPlanHands[static_cast<size_t>(PlanEnd::LostOwnDiscard)].comparatorPoints, 4);

        // Seed 10 (-24, +10 over two hands) and seed 11 (-16 over one): the mean is the ratio of the sums.
        EXPECT_NEAR(tables.plan.points.mean, -10.0, kExact);
        EXPECT_EQ(tables.plan.points.n, 2U);
        // The never-active hands add nothing to a paired difference: all hands = plan hands over more hands.
        EXPECT_NEAR(tables.all.points.mean * static_cast<double>(tables.all.hands), tables.plan.points.mean * static_cast<double>(tables.plan.hands), kExact);
        EXPECT_NEAR(tables.plan.wins.mean, 0.0, kExact) << "one win gained, one lost";
        EXPECT_NEAR(tables.plan.gaveWin.mean, 100.0 / 3.0, kExact);

        const auto at = [&](PlanEnd plan, PlanEnd comparator) { return tables.cross[static_cast<size_t>(plan)][static_cast<size_t>(comparator)]; };
        EXPECT_EQ(at(PlanEnd::LostOwnDiscard, PlanEnd::Drawn), 1);
        EXPECT_EQ(at(PlanEnd::WonOneSuit, PlanEnd::Drawn), 1);
        EXPECT_EQ(at(PlanEnd::LostOther, PlanEnd::WonOther), 1);

        ASSERT_EQ(tables.states.size(), PlanStateTables().size());
        for (size_t table = 0; table < tables.states.size(); ++table) {
            ASSERT_EQ(tables.states[table].size(), PlanStateTables()[table].bins.size());
            int64_t hands = 0;
            for (const PlanCell& cell : tables.states[table]) {
                hands += cell.hands;
            }
            EXPECT_EQ(hands, 3) << PlanStateTables()[table].name.data();
        }
        // Discard numbers 4, 0 and 6 of the first active decision.
        const Vector<PlanCell>& discards = tables.states[0];
        EXPECT_EQ(discards[0].hands, 1);
        EXPECT_EQ(discards[1].hands, 0);
        EXPECT_EQ(discards[2].hands, 1);
        EXPECT_EQ(discards[3].hands, 1);
        EXPECT_EQ(discards[4].hands, 0);
        EXPECT_EQ(discards[2].planPoints, -20);
    }

    namespace {

        /// `seeds` seeds of four hands. Seat 0 is a plan hand in the gap set (plan 3 above the whole hand): even seeds with six honours and a win of
        /// 4 or 6 points over the comparator, odd seeds with three honours and the same loss. Seat 1 is a plan hand outside the gap set, 2 points down.
        PlanFailuresResult GapSetSeeds(int seeds) {
            PlanFailuresResult result;
            for (int seed = 0; seed < seeds; ++seed) {
                const bool even = seed % 2 == 0;
                const int gain = 4 + seed % 4;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlanHandTrace trace = HandOf(static_cast<uint32_t>(seed), seat, 0, 0, kDrawn, kDrawn);
                    if (seat == 0) {
                        trace.points = even ? gain : -gain;
                        trace.active = true;
                        trace.first = {2, 4, 1, even ? 6 : 3, even ? 12 : 9, true};
                    } else if (seat == 1) {
                        trace.points = -2;
                        trace.active = true;
                        trace.first = {2, 3, 3, 4, 10, true};
                    }
                    result.traces.push_back(trace);
                }
            }
            return result;
        }

    }  // namespace

    TEST(ArenaPlanFailuresTest, ACrossCellHoldsTheHandsOfItsTwoBinsAndTheCellsOfARowAddUpToTheRowOfPartTwo) {
        const PlanFailuresTables tables = TablesOf(HandMadeResult());
        const Span<const PlanCrossSpec> specs = PlanCrossSpecs();
        const Span<const PlanStateTable> features = PlanStateTables();
        ASSERT_EQ(specs.size(), 4U);
        ASSERT_EQ(tables.crosses.size(), specs.size());
        for (size_t index = 0; index < specs.size(); ++index) {
            const PlanStateTable& rows = features[specs[index].row];
            const PlanStateTable& columns = features[specs[index].column];
            const Vector<Vector<PlanCell>>& grid = tables.crosses[index];
            ASSERT_EQ(grid.size(), rows.bins.size());
            for (size_t row = 0; row < grid.size(); ++row) {
                ASSERT_EQ(grid[row].size(), columns.bins.size());
                int64_t hands = 0;
                int64_t planPoints = 0;
                for (const PlanCell& cell : grid[row]) {
                    hands += cell.hands;
                    planPoints += cell.planPoints;
                }
                EXPECT_EQ(hands, tables.states[specs[index].row][row].hands) << rows.name.data() << " x " << columns.name.data() << " row " << row;
                EXPECT_EQ(planPoints, tables.states[specs[index].row][row].planPoints);
            }
            for (size_t column = 0; column < columns.bins.size(); ++column) {
                int64_t hands = 0;
                for (const Vector<PlanCell>& line : grid) {
                    hands += line[column].hands;
                }
                EXPECT_EQ(hands, tables.states[specs[index].column][column].hands) << rows.name.data() << " x " << columns.name.data() << " column " << column;
            }
        }
        // Plan minus whole (rows) x discards (columns): the lost hand (gap 2, discard 4: "3-5"), the far hand (gap 2, discard 6: "6-8") and the won hand (gap 0, discard 0).
        const Vector<Vector<PlanCell>>& byDiscards = tables.crosses[0];
        EXPECT_EQ(byDiscards[2][2].hands, 1);
        EXPECT_EQ(byDiscards[2][2].planPoints, -20);
        EXPECT_NEAR(byDiscards[2][2].points.mean, -24.0, kExact);
        EXPECT_EQ(byDiscards[2][3].hands, 1);
        EXPECT_NEAR(byDiscards[2][3].points.mean, -16.0, kExact);
        EXPECT_EQ(byDiscards[0][0].hands, 1);
        EXPECT_EQ(byDiscards[2][0].hands, 0);
        EXPECT_EQ(byDiscards[3][4].hands, 0);
        // Discards (rows) x honours (columns): the won hand has seven honours, the lost five, the far one four.
        const Vector<Vector<PlanCell>>& discardsByHonours = tables.crosses[3];
        EXPECT_EQ(discardsByHonours[0][4].hands, 1);
        EXPECT_EQ(discardsByHonours[2][2].hands, 1);
        EXPECT_EQ(discardsByHonours[3][1].hands, 1);
    }

    TEST(ArenaPlanFailuresTest, TheGapSetIsThePlanHandsTwoOrMoreAboveTheWholeHandAndEachCandidateCutsIt) {
        EXPECT_FALSE(IsInGapSet({0, 3, 2, 0, 0, true}));
        EXPECT_TRUE(IsInGapSet({0, 4, 2, 0, 0, true}));
        EXPECT_TRUE(IsInGapSet({0, 6, 2, 0, 0, true}));
        EXPECT_FALSE(IsInGapSet({0, 1, 2, 0, 0, true})) << "a negative difference reads as 0";

        const Span<const PlanExceptionCandidate> candidates = PlanExceptionCandidates();
        ASSERT_EQ(candidates.size(), 4U);
        EXPECT_FALSE(candidates[0].holds({0, 0, 0, 4, 0, true}));
        EXPECT_TRUE(candidates[0].holds({0, 0, 0, 5, 0, true}));
        EXPECT_FALSE(candidates[1].holds({0, 0, 0, 5, 0, true}));
        EXPECT_TRUE(candidates[1].holds({0, 0, 0, 6, 0, true}));
        EXPECT_FALSE(candidates[2].holds({0, 0, 0, 0, 10, true}));
        EXPECT_TRUE(candidates[2].holds({0, 0, 0, 0, 11, true}));
        EXPECT_FALSE(candidates[3].holds({0, 0, 0, 0, 11, true}));
        EXPECT_TRUE(candidates[3].holds({0, 0, 0, 0, 12, true}));

        // The lost hand (honours 5, suit + honours 11) and the far hand (4, 10) are in the gap set; the won hand (gap 0) is not.
        const PlanFailuresTables tables = TablesOf(HandMadeResult());
        EXPECT_EQ(tables.gapSet.hands, 2);
        EXPECT_NEAR(tables.gapSet.points.mean, -20.0, kExact);
        ASSERT_EQ(tables.gapCuts.size(), candidates.size());
        EXPECT_EQ(tables.gapCuts[0].hands, 1);
        EXPECT_EQ(tables.gapCuts[0].planPoints, -20);
        EXPECT_EQ(tables.gapCuts[1].hands, 0);
        EXPECT_EQ(tables.gapCuts[2].hands, 1);
        EXPECT_EQ(tables.gapCuts[3].hands, 0);
    }

    TEST(ArenaPlanFailuresTest, ACutQualifiesAsAnExceptionOnlyWhenItWinsSignificantlyHoldsEnoughOfThePlanHandsAndIsNotFew) {
        const int seeds = 80;
        const PlanFailuresTables tables = TablesOf(GapSetSeeds(seeds));
        EXPECT_EQ(tables.plan.hands, 2 * seeds);
        EXPECT_EQ(tables.gapSet.hands, seeds);
        EXPECT_FALSE(QualifiesAsException(tables.gapSet, tables.plan.hands)) << "the odd seeds lose what the even seeds win";
        // honours >= 6 and suit + honours >= 12 are the even seeds: 40 hands in 40 seeds, 25 % of the plan hands, always ahead.
        for (const size_t cut : {1U, 3U}) {
            EXPECT_EQ(tables.gapCuts[cut].hands, seeds / 2);
            EXPECT_GT(tables.gapCuts[cut].points.mean, 0.0);
            EXPECT_TRUE(QualifiesAsException(tables.gapCuts[cut], tables.plan.hands));
        }
        // The same cut is few when it has fewer seeds than `kFewSeeds`.
        const PlanFailuresTables small = TablesOf(GapSetSeeds(2 * kFewSeeds - 2));
        EXPECT_TRUE(small.gapCuts[1].IsFew());
        EXPECT_FALSE(QualifiesAsException(small.gapCuts[1], small.plan.hands));

        MeanInterval ahead;
        ahead.mean = 1.0;
        ahead.half = 0.5;
        ahead.n = 400;
        ahead.hasInterval = true;
        PlanCell cell;
        cell.hands = 300;
        cell.seeds = 300;
        cell.points = ahead;
        EXPECT_TRUE(QualifiesAsException(cell, 1000));
        EXPECT_FALSE(QualifiesAsException(cell, 20000)) << "1.5 % of the plan hands is under the share";
        EXPECT_TRUE(QualifiesAsException(cell, 10000)) << "exactly 3 % holds";
        cell.points.half = 1.5;
        EXPECT_FALSE(QualifiesAsException(cell, 1000)) << "an interval that holds 0";
        cell.points.half = 0.5;
        cell.points.mean = -1.0;
        EXPECT_FALSE(QualifiesAsException(cell, 1000)) << "below 0";
    }

    TEST(ArenaPlanFailuresTest, TheCourseCountsTheOwnTurnsByGroupAndTheSwitchesAndRefusalsByEnd) {
        const PlanFailuresTables tables = TablesOf(HandMadeResult());
        const auto course = [&](PlanGroup group, size_t number) { return tables.course[static_cast<size_t>(group)][number]; };
        EXPECT_EQ(course(PlanGroup::Lost, 3).reached, 1);
        EXPECT_EQ(course(PlanGroup::Lost, 3).shantenSum, 3);
        EXPECT_EQ(course(PlanGroup::Lost, 5).reached, 1);
        EXPECT_EQ(course(PlanGroup::Lost, 5).shantenSum, 4);
        EXPECT_EQ(course(PlanGroup::Lost, 5).ready, 0);
        EXPECT_EQ(course(PlanGroup::Won, 3).reached, 1);
        EXPECT_EQ(course(PlanGroup::Won, 3).active, 1);
        EXPECT_EQ(course(PlanGroup::Drawn, 3).reached, 0);

        const PlanSwitchRow& all = tables.switches[kPlanEndCount];
        EXPECT_EQ(all.hands, 3);
        EXPECT_EQ(all.withOff, 2);
        EXPECT_EQ(all.withReactivation, 1);
        EXPECT_EQ(all.switches, 3) << "one off, then one off and one on again";
        EXPECT_EQ(all.withRefusal, 1);
        EXPECT_EQ(all.refusals, 2);
        EXPECT_EQ(tables.switches[static_cast<size_t>(PlanEnd::WonOneSuit)].refusals, 2);
        EXPECT_EQ(tables.switches[static_cast<size_t>(PlanEnd::LostOther)].withReactivation, 1);

        PlanFailuresResult ready = HandMadeResult();
        ready.traces[1].turns[3].planShanten = 0;
        ready.traces[0].turns[3].planShanten = -1;
        const PlanFailuresTables readyTables = TablesOf(ready);
        EXPECT_EQ(readyTables.course[static_cast<size_t>(PlanGroup::Won)][3].ready, 1);
        EXPECT_EQ(readyTables.course[static_cast<size_t>(PlanGroup::Lost)][3].ready, 1);
    }

    TEST(ArenaPlanFailuresTest, ACeilingIsWhatTheSetLosesAgainstItsComparatorOverAllHandsAndZeroWhenTheSetWins) {
        const PlanFailuresTables tables = TablesOf(HandMadeResult());
        const auto leave = [&](int discard, int shanten) { return tables.leave[static_cast<size_t>(discard - kLeaveFirstDiscard)][static_cast<size_t>(shanten - kLeaveFirstShanten)]; };

        // Discard 3 or later, plan shanten above 2: the three plan hands, gains 24, -10 and 16 over the 8 hands.
        EXPECT_EQ(leave(3, 2).hands, 3);
        EXPECT_EQ(leave(3, 2).seeds, 2);
        EXPECT_NEAR(leave(3, 2).value, 30.0 / 8.0, kExact);
        EXPECT_NEAR(leave(3, 2).interval.mean, 30.0 / 8.0, kExact);
        EXPECT_EQ(leave(3, 2).interval.n, 2U);
        // Above 3: only the far hand of seed 11 (gain 16).
        EXPECT_EQ(leave(3, 3).hands, 1);
        EXPECT_NEAR(leave(3, 3).value, 2.0, kExact);
        // The far hand was far at discard 5, so it is in the cell of 5 and not in that of 6.
        EXPECT_EQ(leave(5, 3).hands, 1);
        EXPECT_EQ(leave(6, 0).hands, 0);
        EXPECT_NEAR(leave(6, 0).value, 0.0, kExact);
        EXPECT_EQ(leave(2, 4).hands, 0);

        // Late-on: the first active decision at discard 4, 0 and 6.
        const auto late = [&](int discard) { return tables.late[static_cast<size_t>(discard - kLateFirstDiscard)]; };
        EXPECT_EQ(late(1).hands, 2);
        EXPECT_NEAR(late(1).value, 40.0 / 8.0, kExact);
        EXPECT_EQ(late(5).hands, 1);
        EXPECT_NEAR(late(5).value, 2.0, kExact);
        EXPECT_EQ(late(7).hands, 0);

        // Danger: the hand lost on its own discard; by the rule 4 - (-20), raw 0 - (-20).
        EXPECT_EQ(tables.danger.hands, 1);
        EXPECT_NEAR(tables.danger.value, 24.0 / 8.0, kExact);
        EXPECT_NEAR(tables.dangerRaw.value, 20.0 / 8.0, kExact);

        // Claims: the hand that refused two won 10 against 0, so refusing less would have lost: no ceiling.
        EXPECT_EQ(tables.claims.hands, 1);
        EXPECT_NEAR(tables.claims.interval.mean, -10.0 / 8.0, kExact);
        EXPECT_NEAR(tables.claims.value, 0.0, kExact);

        EXPECT_NEAR(tables.LargestCeiling(), 40.0 / 8.0, kExact);
        const PlanCeilingRow largest = tables.LargestCeilingRow();
        EXPECT_EQ(largest.set, PlanCeilingSet::Late) << "no leave cell takes the 40 points of the two late hands";
        EXPECT_EQ(largest.discard, 1) << "the rows of discards 1 to 4 are equal: the first";
    }

    TEST(ArenaPlanFailuresTest, TheLargestCeilingNamesItsRowAndOfEqualOnesTheFirstInTheReportsOrder) {
        PlanFailuresTables tables;
        const auto expectRow = [&tables](PlanCeilingSet set, int discard, int shanten, double value) {
            const PlanCeilingRow row = tables.LargestCeilingRow();
            EXPECT_EQ(row.set, set) << value;
            EXPECT_EQ(row.discard, discard) << value;
            EXPECT_EQ(row.shanten, shanten) << value;
            EXPECT_NEAR(row.value, value, kExact);
            EXPECT_NEAR(tables.LargestCeiling(), value, kExact);
        };
        const auto leave = [&tables](int discard, int shanten) -> PlanCeiling& {
            return tables.leave[static_cast<size_t>(discard - kLeaveFirstDiscard)][static_cast<size_t>(shanten - kLeaveFirstShanten)];
        };

        tables.claims.value = 1.0;
        expectRow(PlanCeilingSet::Claims, 0, 0, 1.0);
        tables.dangerRaw.value = 2.0;
        tables.claims.value = 2.0;
        expectRow(PlanCeilingSet::DangerRaw, 0, 0, 2.0);
        tables.danger.value = 3.0;
        tables.dangerRaw.value = 3.0;
        expectRow(PlanCeilingSet::Danger, 0, 0, 3.0);
        tables.late[static_cast<size_t>(4 - kLateFirstDiscard)].value = 3.0;
        expectRow(PlanCeilingSet::Late, 4, 0, 3.0);
        leave(4, 0).value = 3.0;
        leave(3, 2).value = 3.0;
        expectRow(PlanCeilingSet::Leave, 3, 2, 3.0);
    }

    TEST(ArenaPlanFailuresTest, ACeilingsIntervalIsOverAllSeedsAndASmallSetOrFewSeedsIsMarkedFew) {
        const int seeds = kFewSeeds;
        const PlanFailuresTables dense = TablesOf(ManySeeds(seeds, false));
        const PlanCeiling& all = dense.claims;
        EXPECT_EQ(all.hands, seeds);
        EXPECT_EQ(all.seeds, seeds);
        EXPECT_FALSE(all.IsFew());
        EXPECT_FALSE(dense.plan.IsFew());
        EXPECT_NEAR(all.value, 4.0 / 4.0, kExact) << "one hand of four, each 4 points down against its comparator";

        // Every second seed has the hand: the mean is over all hands, so half of it, and the interval counts every seed.
        const PlanFailuresTables sparse = TablesOf(ManySeeds(2 * seeds, true));
        EXPECT_EQ(sparse.claims.seeds, seeds);
        EXPECT_EQ(sparse.claims.hands, seeds);
        EXPECT_EQ(sparse.claims.interval.n, static_cast<size_t>(2 * seeds));
        EXPECT_NEAR(sparse.claims.value, 0.5, kExact);
        EXPECT_TRUE(sparse.claims.interval.hasInterval);
        EXPECT_GT(sparse.claims.interval.half, 0.0);

        const PlanFailuresTables fewSeeds = TablesOf(ManySeeds(seeds - 1, false));
        EXPECT_TRUE(fewSeeds.claims.IsFew());
        EXPECT_TRUE(fewSeeds.plan.IsFew());
        EXPECT_TRUE(TablesOf(HandMadeResult()).plan.IsFew());
    }

    namespace {

        using Args = Vector<StringView>;

        bool Contains(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        int RunProgram(const Args& args, ArenaCliOutput& output) {
            return RunArenaCli(Span<const StringView>(args.data(), args.size()), output);
        }

        std::expected<ArenaArgs, String> Parse(const Args& args) {
            return ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        }

        /// The program's report of a few seeds of level 7, then `more`.
        Args FailuresArgs(std::initializer_list<StringView> more = {}) {
            Args args{"--plan-failures", "--focus=7", "--others=normal", "--seeds=3"};
            for (const StringView argument : more) {
                args.push_back(argument);
            }
            return args;
        }

        /// The first line of `text` that starts with `start`; empty when there is none.
        String LineOf(const String& text, StringView start) {
            size_t begin = 0;
            while (begin < text.size()) {
                const size_t end = text.find('\n', begin) == String::npos ? text.size() : text.find('\n', begin);
                const String line = text.substr(begin, end - begin);
                if (StringView(line).substr(0, start.size()) == start) {
                    return line;
                }
                begin = end + 1;
            }
            return {};
        }

    }  // namespace

    TEST(ArenaPlanFailuresTest, TheCommandLineIsRead) {
        const std::expected<ArenaArgs, String> parsed = Parse({"--plan-failures", "--focus=7", "--others=normal", "--first=17", "--seeds=2", "--jobs=2", "--rules=classic"});
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_TRUE(parsed->planFailures);
        EXPECT_FALSE(parsed->planStudy);
        EXPECT_EQ(parsed->config.first, 17u);
        ASSERT_EQ(parsed->config.focus.size(), size_t{1});
        EXPECT_EQ(parsed->config.focus.front().profile.handPlan, kHandPlanOneSuit);
        const std::expected<ArenaArgs, String> plain = Parse({"--seeds=3"});
        ASSERT_TRUE(plain.has_value());
        EXPECT_FALSE(plain->planFailures);
    }

    TEST(ArenaPlanFailuresTest, TheProgramRefusesWhatTheReportCannotDoAndNamesTheOption) {
        const auto refused = [](const Args& args, StringView word) {
            ArenaCliOutput output;
            EXPECT_EQ(RunProgram(args, output), kExitBadArguments) << ToStd(word);
            EXPECT_TRUE(output.out.empty()) << ToStd(word);
            EXPECT_TRUE(Contains(output.err.substr(0, output.err.find('\n')), word)) << output.err.c_str();
        };
        for (const StringView other :
             {"--time", "--json", "--logs=some", "--check", "--differences=1", "--table-stats", "--compare-rules=classic", "--matrix=classic", "--plan-study", "--classes-at=3"}) {
            refused(FailuresArgs({other}), other.substr(0, other.find('=')));
        }
        refused({"--plan-failures", "--seeds=3"}, "one-suit");
        refused({"--plan-failures", "--focus=normal", "--seeds=3"}, "one-suit");
        refused({"--plan-failures", "--focus=7,6", "--seeds=3"}, "one focus player");
        refused({"--plan-failures", "--focus=random", "--seeds=3"}, "random");
    }

    TEST(ArenaPlanFailuresTest, TheProgramPrintsTheSameReportAtAnyJobsWithEveryPartAndTheThreshold) {
        ArenaCliOutput one;
        ASSERT_EQ(RunProgram(FailuresArgs({"--jobs=1"}), one), kExitOk) << one.err.c_str();
        ArenaCliOutput three;
        ASSERT_EQ(RunProgram(FailuresArgs({"--jobs=3"}), three), kExitOk) << three.err.c_str();
        EXPECT_EQ(one.out, three.out);
        for (const StringView part : {"Plan failures: seeds", "focus: 7", "comparator: 7 without its plan", "1. how the plan hands end", "2. the state when the plan turns on", "3. the course",
                                      "4. the ceilings", "threshold of the entry", "largest ceiling:", "never active and different from the comparator: 0 (expected 0)"}) {
            EXPECT_TRUE(Contains(one.out, part)) << ToStd(part) << "\n" << one.out.c_str();
        }
        EXPECT_FALSE(Contains(one.out, "nan")) << one.out.c_str();
    }

    TEST(ArenaPlanFailuresTest, PartFiveFollowsPartFourAndHasTheCrossTablesAndTheGapSetCuts) {
        PlanFailuresResult result = GapSetSeeds(80);
        result.config = ConfigOf(kLevelSeven, 80);
        const String report = FormatPlanFailuresReport(result);
        const size_t four = report.find("4. the ceilings");
        const size_t largest = report.find("largest ceiling:");
        const size_t five = report.find("5. the first active decision, two features");
        ASSERT_NE(four, String::npos);
        ASSERT_NE(five, String::npos);
        EXPECT_LT(four, largest);
        EXPECT_LT(largest, five);
        EXPECT_FALSE(Contains(report, "nan")) << report.c_str();
        EXPECT_TRUE(Contains(report, "plan - whole x suit + honours")) << report.c_str();
        EXPECT_TRUE(Contains(report, "discards x honours")) << report.c_str();
        EXPECT_TRUE(Contains(LineOf(report, "honours >= 6"), "yes")) << report.c_str();
        EXPECT_TRUE(Contains(LineOf(report, "suit + honours >= 12"), "yes")) << report.c_str();
        EXPECT_FALSE(Contains(LineOf(report, "gap set, all"), "yes"));
    }

    TEST(ArenaPlanFailuresTest, TheReportMarksFewCellsLeavesAnEmptyOneBlankAndHasNoSignificantMarkOnFewHands) {
        PlanFailuresResult result = HandMadeResult();
        result.config = ConfigOf(kLevelSeven, 2);
        const String report = FormatPlanFailuresReport(result);
        EXPECT_FALSE(Contains(report, "nan")) << report.c_str();
        for (const StringView row : {"all plan hands", "all hands", "discards", "refused a claim", "by the rule"}) {
            EXPECT_FALSE(Contains(LineOf(report, row), "significant")) << ToStd(row) << ": three plan hands are too few for any mark";
        }
        EXPECT_TRUE(Contains(LineOf(report, "all plan hands"), "few")) << report.c_str();
        EXPECT_EQ(LineOf(report, "discard >= 7"), "discard >= 7") << "no hand: the label alone";
        EXPECT_TRUE(Contains(LineOf(report, "N=3"), "f")) << report.c_str();
        EXPECT_TRUE(Contains(report, "largest ceiling: 5.00 points a hand over all hands; threshold of the entry: 1.00: reached; the row: do not turn on late, discard >= 1\n")) << report.c_str();
    }

    TEST(ArenaPlanFailuresTest, TheUsageNamesThePlanFailures) {
        EXPECT_TRUE(Contains(ArenaUsage(), "--plan-failures"));
    }

}  // namespace BECore::Mahjong::Arena
