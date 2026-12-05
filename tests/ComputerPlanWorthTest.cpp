#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>

/// What the computer player asks the rules about its one-suit plan (`PlanWorthGate`): whether they pay for it
/// (`LevelProfile::planWorthMin`; where they do the play is what it was before the knob, where they do not it is the play without
/// the plan) and whether the line lifts a hand to the minimum (`LevelProfile::planDecideUnlessLifted`).
namespace BECore::Mahjong::Tests {

    namespace {

        /// The turn views of seeded hands played by the seek-win chooser, until `found(view)` holds for one.
        template <typename Found>
        Optional<TableView> FindOwnTurn(Found&& found) {
            constexpr uint32_t kFirstSeed = 900;
            for (uint32_t seed = kFirstSeed; seed < kFirstSeed + 40; ++seed) {
                MahjongRng rng(seed);
                HandModel hand;
                if (!BeginSeededHand(hand, seed, rng)) {
                    return std::nullopt;
                }
                for (int step = 0; hand.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                    const Seat actor = NextActor(hand, rng);
                    const TableView view = MakeTableView(hand, actor);
                    if (view.phase == Phase::Discard && found(view)) {
                        return view;
                    }
                    if (!hand.Apply(actor, Choose(hand.LegalActions(actor), Mode::SeekWin, rng)).has_value()) {
                        return std::nullopt;
                    }
                }
            }
            return std::nullopt;
        }

        constexpr Array<uint32_t, 4> kTieSeeds = {1, 2, 3, 4};

        /// The one action `profile` chooses at `view` whatever its rng draws: none when the seeds disagree.
        Optional<HandAction> SureAction(const TableView& view, const LevelProfile& profile) {
            Optional<HandAction> action;
            for (const uint32_t seed : kTieSeeds) {
                ComputerPlayer player(seed, profile);
                const HandAction chosen = player.Choose(view);
                if (action.has_value() && !(*action == chosen)) {
                    return std::nullopt;
                }
                action = chosen;
            }
            return action;
        }

        /// A turn of the plan: level 6 without the knob chooses an action that Normal never chooses.
        Optional<TableView> PlanTurn() {
            return FindOwnTurn([](const TableView& view) {
                const Optional<HandAction> plan = SureAction(view, WithoutWorth(kLevel6Profile));
                const Optional<HandAction> normal = SureAction(view, kNormalProfile);
                return plan.has_value() && normal.has_value() && !(*plan == *normal);
            });
        }

        LevelProfile WithoutPlan(LevelProfile profile) {
            profile.handPlan = kHandPlanSpeed;
            return profile;
        }

        /// A turn at which level 7's plan is on, far enough behind the whole hand for level 8 to refuse it, and the refusal changes
        /// the action, under the classic and under `hong-kong` alike. It has no meld and its count of own discards is cleared, so a
        /// player reads it as the first decision of a hand.
        Optional<TableView> RefusedFirstTurn() {
            Optional<TableView> found = FindOwnTurn([](const TableView& turn) {
                if (!turn.own.melds.empty()) {
                    return false;
                }
                TableView view = turn;
                view.own.discardCount = 0;
                for (const char* name : {"classic", "hong-kong"}) {
                    view.rules = PresetNamed(name).rules;
                    if (ActiveHandPlan(view, kLevel7Profile) == kHandPlanSpeed || PlanLagOfView(view) < kLevel8PlanDecideGap) {
                        return false;
                    }
                    const Optional<HandAction> plan = SureAction(view, kLevel7Profile);
                    const Optional<HandAction> speed = SureAction(view, WithoutPlan(kLevel7Profile));
                    if (!plan.has_value() || !speed.has_value() || *plan == *speed) {
                        return false;
                    }
                }
                return true;
            });
            if (found.has_value()) {
                found->own.discardCount = 0;
            }
            return found;
        }

    }  // namespace

    TEST(ComputerPlanWorthTest, LevelEightDoesNotDecideOnceWhereTheOneSuitLineLiftsAHandToTheMinimum) {
        const Optional<TableView> found = RefusedFirstTurn();
        ASSERT_TRUE(found.has_value());
        TableView classic = *found;
        classic.rules = PresetNamed("classic").rules;
        TableView hongKong = *found;
        hongKong.rules = PresetNamed("hong-kong").rules;
        const Optional<HandAction> refusedClassic = SureAction(classic, WithoutPlan(kLevel7Profile));
        const Optional<HandAction> plansHongKong = SureAction(hongKong, kLevel7Profile);
        const Optional<HandAction> refusedHongKong = SureAction(hongKong, WithoutPlan(kLevel7Profile));
        ASSERT_TRUE(refusedClassic.has_value());
        ASSERT_TRUE(plansHongKong.has_value());
        ASSERT_TRUE(refusedHongKong.has_value());

        // The question does not wait for the gate of the plan to ask the rules.
        for (const LevelProfile& level : {kLevel8WithoutNet, WithoutWorth(kLevel8WithoutNet)}) {
            ComputerPlayer player(kTieSeeds[0], level);
            EXPECT_EQ(player.Choose(hongKong), *plansHongKong);
            EXPECT_EQ(player.PlanDecisionState(), PlanDecision::State::Unread);
            EXPECT_EQ(player.Choose(classic), *refusedClassic);
            EXPECT_EQ(player.PlanDecisionState(), PlanDecision::State::Refused);
            // What was decided under the classic is not read under rules that hold the knobs back.
            EXPECT_EQ(player.Choose(hongKong), *plansHongKong);
        }

        LevelProfile always = kLevel8WithoutNet;
        always.planDecideUnlessLifted = false;
        ComputerPlayer player(kTieSeeds[0], always);
        EXPECT_EQ(player.Choose(hongKong), *refusedHongKong);
        EXPECT_EQ(player.PlanDecisionState(), PlanDecision::State::Refused);
    }

    TEST(ComputerPlanWorthTest, APlayerAnswersByTheRulesOfEachViewItIsAsked) {
        const Optional<TableView> found = PlanTurn();
        ASSERT_TRUE(found.has_value());
        TableView classic = *found;
        classic.rules = PresetNamed("classic").rules;
        TableView noOneSuit = classic;
        noOneSuit.rules = PresetNamed("no-one-suit").rules;
        ASSERT_NE(classic.rules, noOneSuit.rules);

        const Optional<HandAction> plans = SureAction(classic, kLevel6Profile);
        const Optional<HandAction> normal = SureAction(classic, kNormalProfile);
        ASSERT_TRUE(plans.has_value());
        ASSERT_TRUE(normal.has_value());
        ASSERT_FALSE(*plans == *normal);

        // One player, the three views in turn: the answer kept for the rules is dropped when the rules change, and again on the way back.
        ComputerPlayer player(kTieSeeds[0], kLevel6Profile);
        EXPECT_EQ(player.Choose(classic), *plans);
        EXPECT_EQ(player.Choose(noOneSuit), *normal);
        EXPECT_EQ(player.Choose(classic), *plans);
        EXPECT_EQ(player.Choose(classic), *plans);
        EXPECT_EQ(player.Choose(noOneSuit), *normal);
    }

    TEST(ComputerPlanWorthTest, TheGateComesBeforeTheMemoryOfTheDealAndDecideOnce) {
        const Optional<TableView> found = PlanTurn();
        ASSERT_TRUE(found.has_value());
        TableView classic = *found;
        classic.rules = PresetNamed("classic").rules;
        classic.own.discardCount = 0;
        TableView noOneSuit = classic;
        noOneSuit.rules = PresetNamed("no-one-suit").rules;

        LevelProfile remembers = kLevel6Profile;
        remembers.planMemory = true;
        LevelProfile decides = kLevel6Profile;
        decides.planByHand = false;
        decides.planDecideFrom = 1;
        decides.planDecideGap = 1;
        for (const LevelProfile& profile : {remembers, decides}) {
            ComputerPlayer refused(kTieSeeds[0], profile);
            (void)refused.Choose(noOneSuit);
            EXPECT_EQ(refused.PlanMemoryState(), HandPlanMemory::State::Unread);
            EXPECT_EQ(refused.PlanDecisionState(), PlanDecision::State::Unread);

            ComputerPlayer paid(kTieSeeds[0], profile);
            (void)paid.Choose(classic);
            EXPECT_TRUE(paid.PlanMemoryState() != HandPlanMemory::State::Unread || paid.PlanDecisionState() != PlanDecision::State::Unread);
        }
    }

}  // namespace BECore::Mahjong::Tests
