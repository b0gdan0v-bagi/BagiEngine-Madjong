#include <Mahjong/Game/ComputerPlanSearch.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/ComputerSearchTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The plan search's run and evidence. Its budgets are a few worlds, so a Debug run stays short.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kPlanWorlds = 3;
        constexpr double kClose = 1e-6;

        LevelProfile PlanProfile(int worlds = kPlanWorlds, int margin = 0) {
            LevelProfile profile = kNormalProfile;
            profile.planSearchWorlds = worlds;
            profile.searchMargin = margin;
            return profile;
        }

        /// Turns and claim windows of Normal matches the plan search thinks at.
        Vector<TableView> ThinkingViews() {
            Vector<TableView> views;
            for (const bool turn : {true, false}) {
                for (const TableView& view : FindDecisions(turn)) {
                    if (IsPlanSearchDecision(view, PlanProfile())) {
                        views.push_back(view);
                    }
                }
            }
            return views;
        }

        TableView TurnView() {
            return BECore::Tests::Require(FindDecision(kFirstStateSeed, true, 0));
        }

        TableView ClaimView() {
            return BECore::Tests::Require(FindDecision(kFirstStateSeed, false, 0));
        }

        Optional<PlanRun> BeginPlans(const TableView& view, MahjongRng& rng, const LevelProfile& profile, const PlanEvidence& evidence = {}) {
            return BeginPlanSearch(view, rng, profile, evidence);
        }

        Vector<int> Plans(std::initializer_list<int> plans) {
            return Vector<int>(plans.begin(), plans.end());
        }

        /// The state of `rng` after the one draw a thinking decision makes.
        MahjongRng AfterTheDraw(MahjongRng rng) {
            [[maybe_unused]] const uint32_t drawn = rng.Below(kSearchBaseSeedRange);
            return rng;
        }

        PlanBatch BatchOf(std::initializer_list<int> oneSuit, std::initializer_list<int> pungs = {}) {
            PlanBatch batch;
            for (const int difference : oneSuit) {
                batch.plans[kHandPlanOneSuit].Add(difference);
            }
            for (const int difference : pungs) {
                batch.plans[kHandPlanPungs].Add(difference);
            }
            return batch;
        }

        Vector<double> WeightsOf(const PlanEvidence& evidence) {
            Vector<double> weights;
            for (const PlanBatch& batch : evidence.Batches()) {
                weights.push_back(batch.weight);
            }
            return weights;
        }

        void ExpectWeights(const PlanEvidence& evidence, std::initializer_list<double> expected) {
            const Vector<double> weights = WeightsOf(evidence);
            ASSERT_EQ(weights.size(), expected.size());
            size_t index = 0;
            for (const double weight : expected) {
                EXPECT_NEAR(weights[index], weight, kClose) << index;
                ++index;
            }
        }

        /// The differences of one suit to speed in the worlds of `run`, played without changing it.
        void AppendDifferences(const PlanRun& run, Vector<int>& differences) {
            for (int index = 0; index < run.WorldCount(); ++index) {
                const SearchWorld world = run.PlayWorld(index);
                if (world.played) {
                    differences.push_back(BECore::Tests::At(world.values, 1) - BECore::Tests::At(world.values, 0));
                }
            }
        }

        /// The paired difference as `SearchRun` computes it.
        PlanDifference PairedOf(const Vector<int>& differences) {
            PlanDifference result;
            const double n = static_cast<double>(differences.size());
            for (const int difference : differences) {
                result.mean += difference / n;
            }
            double squares = 0.0;
            for (const int difference : differences) {
                squares += (difference - result.mean) * (difference - result.mean);
            }
            result.error = std::sqrt(squares / (n - 1.0) / n);
            result.effective = n;
            return result;
        }

        void ExpectSameNumbers(const PlanDifference& actual, const PlanDifference& expected, const String& where) {
            EXPECT_NEAR(actual.mean, expected.mean, kClose) << ToStd(where);
            EXPECT_NEAR(actual.error, expected.error, kClose) << ToStd(where);
            EXPECT_NEAR(actual.effective, expected.effective, kClose) << ToStd(where);
        }

    }  // namespace

    // ----- the knobs -----

    TEST(ComputerPlanSearchTest, NoLevelHasAPlanSearch) {
        for (const ComputerLevel level : kAllLevels) {
            const LevelProfile& profile = ProfileOf(level);
            EXPECT_EQ(profile.planSearchWorlds, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planSearchDealWorlds, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planSearchFade, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planSearchKeepChanged, 0) << ToStd(LevelText(level));
            EXPECT_FALSE(profile.planSearchPungs) << ToStd(LevelText(level));
        }
    }

    TEST(ComputerPlanSearchTest, TheChooserOfAPlanHasEveryOtherPlanAndSearchKnobOff) {
        LevelProfile knobs = PlanProfile(kPlanWorlds, 7);
        knobs.planSearchDealWorlds = kPlanWorlds;
        knobs.planSearchFade = 10;
        knobs.planSearchKeepChanged = 20;
        knobs.planSearchPungs = true;
        knobs.searchWorlds = kWorlds;
        knobs.planFromDiscard = 2;
        knobs.planLeaveFrom = 3;
        knobs.planLeaveAbove = 1;
        knobs.planMemory = true;
        EXPECT_EQ(PlanChooser(knobs, kHandPlanSpeed), kNormalProfile);
        LevelProfile oneSuit = kNormalProfile;
        oneSuit.handPlan = kHandPlanOneSuit;
        EXPECT_EQ(PlanChooser(knobs, kHandPlanOneSuit), oneSuit);

        // Over level 7 the speed plan is its weights alone: the plan, its gate and the choice by the hand are off.
        LevelProfile weighted = kLevel8Profile;
        weighted.planSearchWorlds = kPlanWorlds;
        LevelProfile expected = kLevel7Profile;
        expected.handPlan = kHandPlanSpeed;
        expected.planByHand = false;
        expected.planWorthMin = 0;
        EXPECT_EQ(PlanChooser(weighted, kHandPlanSpeed), expected);
    }

    // ----- when it thinks and what it draws -----

    TEST(ComputerPlanSearchTest, WithTheKnobOffOrNothingToCompareNothingIsDrawn) {
        const TableView turn = TurnView();
        const TableView claim = ClaimView();

        TableView twoSuits = turn;
        twoSuits.own.melds = {OpenChow(T("1p")), OpenChow(T("1s"))};
        TableView declared = turn;
        declared.own.callingDeclared = true;
        TableView winning = turn;
        winning.legal.push_back(HandAction::MakeDeclareWin());
        TableView mahjong = claim;
        mahjong.legal.push_back(HandAction::MakeClaim(ClaimKind::Mahjong));
        TableView onlyPass = claim;
        onlyPass.legal = {HandAction::MakePass()};

        const Vector<Pair<TableView, LevelProfile>> cases = {{turn, kNormalProfile},    {claim, kNormalProfile},  {turn, kLevel7Profile},   {twoSuits, PlanProfile()},
                                                             {declared, PlanProfile()}, {winning, PlanProfile()}, {mahjong, PlanProfile()}, {onlyPass, PlanProfile()}};
        for (size_t index = 0; index < cases.size(); ++index) {
            MahjongRng rng(kRngSeed);
            EXPECT_FALSE(IsPlanSearchDecision(cases[index].first, cases[index].second)) << index;
            EXPECT_FALSE(BeginPlans(cases[index].first, rng, cases[index].second).has_value()) << index;
            EXPECT_TRUE(IsUntouched(rng, kRngSeed)) << index;
        }
        EXPECT_TRUE(IsPlanSearchDecision(turn, PlanProfile()));
        EXPECT_TRUE(IsPlanSearchDecision(claim, PlanProfile()));
    }

    TEST(ComputerPlanSearchTest, AThinkingDecisionDrawsOneNumberAndItsActionsAreTheChoosersOnTheRngBefore) {
        const Vector<TableView> views = ThinkingViews();
        ASSERT_FALSE(views.empty());
        for (size_t index = 0; index < views.size(); ++index) {
            MahjongRng rng(kRngSeed);
            const Optional<PlanRun> run = BeginPlans(views[index], rng, PlanProfile());
            ASSERT_TRUE(run.has_value()) << index;
            EXPECT_EQ(RngState(rng), RngState(AfterTheDraw(MahjongRng(kRngSeed)))) << index;
            EXPECT_EQ(run->Plans(), Plans({kHandPlanSpeed, kHandPlanOneSuit})) << index;
            ASSERT_EQ(run->Actions().size(), run->Plans().size()) << index;
            for (size_t plan = 0; plan < run->Plans().size(); ++plan) {
                MahjongRng before(kRngSeed);
                EXPECT_EQ(run->Actions()[plan], ChooseByPlan(views[index], before, PlanProfile(), run->Plans()[plan])) << index;
            }
            EXPECT_EQ(run->Actions().front(), Normal(views[index], MahjongRng(kRngSeed))) << index;
        }
    }

    TEST(ComputerPlanSearchTest, EveryPlanPlaysTheSameWorldWithTheSameSeeds) {
        const TableView view = TurnView();
        const uint32_t base = MahjongRng(kRngSeed).Below(kSearchBaseSeedRange);
        MahjongRng rng(kRngSeed);
        const Optional<PlanRun> run = BeginPlans(view, rng, PlanProfile());
        ASSERT_TRUE(run.has_value());
        LevelProfile oneSuit = kNormalProfile;
        oneSuit.handPlan = kHandPlanOneSuit;
        for (int index = 0; index < run->WorldCount(); ++index) {
            const uint32_t seedIndex = static_cast<uint32_t>(index) * 2;
            MahjongRng worldRng(DerivedSeed(base, seedIndex));
            const HandModel world = BECore::Tests::Require(SampleWorld(view, worldRng));
            const uint32_t tableSeed = DerivedSeed(base, seedIndex + 1);

            HandModel speed = world;
            ASSERT_TRUE(ComputerTable(tableSeed, kNormalProfile).PlayHand(speed).has_value()) << index;
            HandModel planned = world;
            ASSERT_TRUE(ComputerTable(tableSeed, kNormalProfile, view.seat, oneSuit).PlayHand(planned).has_value()) << index;

            const SearchWorld played = run->PlayWorld(index);
            ASSERT_TRUE(played.played) << index;
            EXPECT_EQ(played.values, Vector<int>({SettleHand(speed).deltas[view.seat], SettleHand(planned).deltas[view.seat]})) << index;
        }
        EXPECT_FALSE(run->PlayWorld(-1).played);
        EXPECT_FALSE(run->PlayWorld(run->WorldCount()).played);
    }

    TEST(ComputerPlanSearchTest, SteppedOnThreadsAndInReverseTheAnswerIsOne) {
        LevelProfile profile = PlanProfile();
        profile.planSearchPungs = true;
        const Vector<TableView> views = ThinkingViews();
        ASSERT_FALSE(views.empty());
        for (size_t index = 0; index < views.size(); index += 3) {
            const auto begin = [&] {
                MahjongRng rng(kRngSeed);
                return BeginPlans(views[index], rng, profile);
            };
            Optional<PlanRun> stepped = begin();
            Optional<PlanRun> threaded = begin();
            Optional<PlanRun> reversed = begin();
            ASSERT_TRUE(stepped.has_value() && threaded.has_value() && reversed.has_value()) << index;
            EXPECT_EQ(stepped->StepsTotal(), kPlanWorlds * static_cast<int>(stepped->Plans().size())) << index;
            EXPECT_EQ(stepped->Evidence(), PlanEvidence{}) << index;

            stepped->Step();
            // A run that was stepped takes no worlds from elsewhere.
            stepped->RunWorlds(ReversedWorldLoop);
            EXPECT_FALSE(stepped->Done()) << index;
            EXPECT_EQ(stepped->StepsDone(), 1) << index;
            while (!stepped->Done()) {
                stepped->Step();
            }
            threaded->RunWorlds(ThreadLoop(3));
            reversed->RunWorlds(ReversedWorldLoop);

            for (const PlanRun* other : {&*threaded, &*reversed}) {
                ASSERT_TRUE(other->Done()) << index;
                EXPECT_EQ(other->StepsDone(), other->StepsTotal()) << index;
                EXPECT_EQ(other->Evidence(), stepped->Evidence()) << index;
                EXPECT_EQ(other->ChosenPlan(), stepped->ChosenPlan()) << index;
                EXPECT_EQ(other->Result(), stepped->Result()) << index;
            }
            EXPECT_EQ(stepped->StepsDone(), stepped->StepsTotal()) << index;
            EXPECT_EQ(stepped->Before(), PlanEvidence{}) << index;
            EXPECT_EQ(stepped->Evidence().ChosenPlan(), stepped->ChosenPlan()) << index;
        }
    }

    // ----- the evidence -----

    TEST(ComputerPlanSearchTest, EqualWeightsGiveThePairedNumbersOfTheSearch) {
        constexpr int kRunWorlds = 4;
        const Vector<TableView> views = ThinkingViews();
        int withSpread = 0;
        for (size_t index = 0; index < views.size(); index += 4) {
            const String where = Format("view {}", index);
            MahjongRng rng(kRngSeed);
            Optional<PlanRun> first = BeginPlans(views[index], rng, PlanProfile(kRunWorlds));
            ASSERT_TRUE(first.has_value()) << ToStd(where);
            Vector<int> differences;
            AppendDifferences(*first, differences);
            ASSERT_EQ(static_cast<int>(differences.size()), kRunWorlds) << ToStd(where);
            first->RunWorlds(ReversedWorldLoop);
            ExpectSameNumbers(first->Evidence().DifferenceOf(kHandPlanOneSuit), PairedOf(differences), where);

            // The same table again with nothing faded: the numbers are those of all the worlds together.
            Optional<PlanRun> second = BeginPlans(views[index], rng, PlanProfile(kRunWorlds), first->Evidence());
            ASSERT_TRUE(second.has_value()) << ToStd(where);
            AppendDifferences(*second, differences);
            second->RunWorlds(ReversedWorldLoop);
            ExpectWeights(second->Evidence(), {1.0, 1.0});
            ExpectSameNumbers(second->Evidence().DifferenceOf(kHandPlanOneSuit), PairedOf(differences), where);
            withSpread += second->Evidence().DifferenceOf(kHandPlanOneSuit).error > 0.0 ? 1 : 0;
        }
        EXPECT_GT(withSpread, 0) << "no view told the plans apart";
    }

    TEST(ComputerPlanSearchTest, OldRolloutsFadeWhileTheTableStaysAndAreCutWhenItChanges) {
        const PlanTableKey table;
        PlanTableKey changed;
        changed.seats[kSeat1].openMelds = 1;
        PlanEvidence evidence;
        evidence.Add(table, BatchOf({1}), 20, 0);
        ExpectWeights(evidence, {1.0});
        evidence.Add(table, BatchOf({2}), 20, 0);
        ExpectWeights(evidence, {0.8, 1.0});
        evidence.Add(changed, BatchOf({3}), 20, 50);
        ExpectWeights(evidence, {0.4, 0.5, 1.0});
        evidence.Add(changed, BatchOf({4}), 0, 50);
        ExpectWeights(evidence, {0.4, 0.5, 1.0, 1.0});
        evidence.Add(table, BatchOf({5}), 20, 0);
        ExpectWeights(evidence, {1.0});
        evidence.Add(table, BatchOf({6}), kPercentBase, 0);
        ExpectWeights(evidence, {1.0});
        EXPECT_EQ(evidence.DifferenceOf(kHandPlanOneSuit).mean, 6.0);
        // One rollout has no spread.
        EXPECT_EQ(evidence.DifferenceOf(kHandPlanOneSuit).error, 0.0);
        EXPECT_EQ(evidence.DifferenceOf(kHandPlanOneSuit).effective, 1.0);
    }

    TEST(ComputerPlanSearchTest, TheNumbersWeighEveryRolloutByItsBatch) {
        const PlanTableKey table;
        PlanEvidence evidence;
        evidence.Add(table, BatchOf({10, 30}), 50, 0);
        evidence.Add(table, BatchOf({-20, -20, -20}), 50, 0);
        // Weights 1/2 on two rollouts and 1 on three: a weight of 4, a mean of -40 / 4, an effective number of 16 / 3.5, and the
        // variance 1300 / 4 corrected by that number.
        ExpectSameNumbers(evidence.DifferenceOf(kHandPlanOneSuit), {-10.0, std::sqrt(91.0), 32.0 / 7.0}, "weighted");
        ExpectSameNumbers(evidence.DifferenceOf(kHandPlanPungs), {}, "a plan with no rollout");
    }

    TEST(ComputerPlanSearchTest, TheTableKeyKnowsMeldsKongsDeclarationsAndTheTargetSuit) {
        TableView view = TurnView();
        view.own.concealed = BECore::Tests::Require(ParseTiles("1p 2p 3p 4p 5p 6p 7p 1s 2s Ew Ew Sw Sw Ww"));
        const PlanTableKey key = PlanTableKeyOf(view);

        TableView wentBy = view;
        wentBy.liveCount -= 4;
        wentBy.seats[kSeat1].discardCount += 1;
        EXPECT_EQ(PlanTableKeyOf(wentBy), key);

        TableView melded = view;
        melded.seats[kSeat1].openMelds.push_back(OpenPung(T("9m")));
        EXPECT_NE(PlanTableKeyOf(melded), key);
        TableView konged = view;
        konged.seats[kSeat2].concealedKongs += 1;
        EXPECT_NE(PlanTableKeyOf(konged), key);
        TableView declared = view;
        declared.seats[kSeat3].callingDeclared = true;
        EXPECT_NE(PlanTableKeyOf(declared), key);
        TableView otherSuit = view;
        otherSuit.own.concealed = BECore::Tests::Require(ParseTiles("1s 2s 3s 4s 5s 6s 7s 1p 2p Ew Ew Sw Sw Ww"));
        EXPECT_NE(PlanTableKeyOf(otherSuit), key);
    }

    TEST(ComputerPlanSearchTest, ARunOnAChangedTableDropsTheEarlierRollouts) {
        const TableView view = TurnView();
        MahjongRng rng(kRngSeed);
        Optional<PlanRun> first = BeginPlans(view, rng, PlanProfile(1));
        ASSERT_TRUE(first.has_value());
        first->RunWorlds(ReversedWorldLoop);
        Optional<PlanRun> same = BeginPlans(view, rng, PlanProfile(1), first->Evidence());
        ASSERT_TRUE(same.has_value());
        same->RunWorlds(ReversedWorldLoop);
        ExpectWeights(same->Evidence(), {1.0, 1.0});
        EXPECT_EQ(same->Before(), first->Evidence());

        TableView changed = view;
        changed.seats[(view.seat + 1) % kSeatCount].callingDeclared = true;
        Optional<PlanRun> after = BeginPlans(changed, rng, PlanProfile(1), same->Evidence());
        ASSERT_TRUE(after.has_value());
        after->RunWorlds(ReversedWorldLoop);
        ExpectWeights(after->Evidence(), {1.0});
    }

    // ----- the plans and the choice -----

    TEST(ComputerPlanSearchTest, AMeldOutsideAPlanTakesItOutOfTheSet) {
        TableView view = TurnView();
        view.own.melds.clear();
        LevelProfile pungs = PlanProfile();
        pungs.planSearchPungs = true;
        EXPECT_EQ(PlanSearchPlans(view, PlanProfile()), Plans({kHandPlanSpeed, kHandPlanOneSuit}));
        EXPECT_EQ(PlanSearchPlans(view, pungs), Plans({kHandPlanSpeed, kHandPlanOneSuit, kHandPlanPungs}));

        PlanEvidence evidence;
        evidence.Add(PlanTableKeyOf(view), BatchOf({10, 20}, {40, 50}), 0, 0);
        EXPECT_EQ(evidence.Choose(PlanSearchPlans(view, pungs), 0), kHandPlanPungs);
        EXPECT_EQ(CurrentSearchPlan(view, pungs, evidence), kHandPlanPungs);
        EXPECT_EQ(CurrentSearchPlan(view, pungs, PlanEvidence{}), kHandPlanSpeed);

        view.own.melds.push_back(OpenChow(T("1p")));
        EXPECT_EQ(PlanSearchPlans(view, pungs), Plans({kHandPlanSpeed, kHandPlanOneSuit}));
        EXPECT_EQ(CurrentSearchPlan(view, pungs, evidence), kHandPlanSpeed);
        EXPECT_EQ(evidence.Choose(PlanSearchPlans(view, pungs), 0), kHandPlanOneSuit);
        EXPECT_EQ(CurrentSearchPlan(view, pungs, evidence), kHandPlanOneSuit);

        view.own.melds.push_back(OpenChow(T("1s")));
        EXPECT_EQ(PlanSearchPlans(view, pungs), Plans({kHandPlanSpeed}));
        EXPECT_EQ(CurrentSearchPlan(view, pungs, evidence), kHandPlanSpeed);
    }

    TEST(ComputerPlanSearchTest, TheChoiceIsTheBestPlanThatBeatsSpeedByTheMargin) {
        const Vector<int> all = Plans({kHandPlanSpeed, kHandPlanOneSuit, kHandPlanPungs});
        const auto chosen = [&all](const PlanBatch& batch, int margin) {
            PlanEvidence evidence;
            evidence.Add(PlanTableKey{}, batch, 0, 0);
            return evidence.Choose(all, margin);
        };
        EXPECT_EQ(chosen(BatchOf({-10, 0}, {-1, -1}), 0), kHandPlanSpeed);
        EXPECT_EQ(chosen(BatchOf({0, 0}), 0), kHandPlanSpeed);
        EXPECT_EQ(chosen(BatchOf({10, 20}, {-5, -5}), 0), kHandPlanOneSuit);
        EXPECT_EQ(chosen(BatchOf({10, 20}, {30, 40}), 0), kHandPlanPungs);
        // A mean of 110 with an error of 10: above ten errors, not above twelve.
        EXPECT_EQ(chosen(BatchOf({100, 120}), 100), kHandPlanOneSuit);
        EXPECT_EQ(chosen(BatchOf({100, 120}), 120), kHandPlanSpeed);
        EXPECT_EQ(chosen(BatchOf({100}), 0), kHandPlanOneSuit);
        EXPECT_EQ(chosen(BatchOf({100}), 1), kHandPlanSpeed);
        EXPECT_EQ(chosen(BatchOf({100, 100}), 1), kHandPlanSpeed);
    }

    TEST(ComputerPlanSearchTest, AHugeMarginAlwaysAnswersSpeed) {
        const Vector<TableView> views = ThinkingViews();
        ASSERT_FALSE(views.empty());
        for (size_t index = 0; index < views.size(); index += 3) {
            MahjongRng rng(kRngSeed);
            Optional<PlanRun> run = BeginPlans(views[index], rng, PlanProfile(kPlanWorlds, kHugeMargin));
            ASSERT_TRUE(run.has_value()) << index;
            run->RunWorlds(ReversedWorldLoop);
            EXPECT_EQ(run->ChosenPlan(), kHandPlanSpeed) << index;
            EXPECT_EQ(run->Result(), Normal(views[index], MahjongRng(kRngSeed))) << index;
        }
    }

    TEST(ComputerPlanSearchTest, TheFirstThinkingOfAHandTakesTheDealWorlds) {
        const TableView view = TurnView();
        LevelProfile profile = PlanProfile(1);
        profile.planSearchDealWorlds = kPlanWorlds;
        MahjongRng rng(kRngSeed);
        Optional<PlanRun> first = BeginPlans(view, rng, profile);
        ASSERT_TRUE(first.has_value());
        EXPECT_EQ(first->WorldCount(), kPlanWorlds);
        first->RunWorlds(ReversedWorldLoop);
        const Optional<PlanRun> later = BeginPlans(view, rng, profile, first->Evidence());
        ASSERT_TRUE(later.has_value());
        EXPECT_EQ(later->WorldCount(), 1);
        const Optional<PlanRun> noDealBudget = BeginPlans(view, rng, PlanProfile(2));
        ASSERT_TRUE(noDealBudget.has_value());
        EXPECT_EQ(noDealBudget->WorldCount(), 2);
    }

}  // namespace BECore::Mahjong::Tests
