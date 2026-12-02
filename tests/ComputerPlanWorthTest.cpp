#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>

/// Levels 6 and later play the one-suit plan only where the rules pay for it (`LevelProfile::planWorthMin`, `PlanWorthGate`): where
/// they do the play is what it was before the knob, where they do not it is the play without the plan.
namespace BECore::Mahjong::Tests {

    namespace {

        const RulePreset& PresetNamed(StringView name) {
            const RulePreset* preset = FindRulePreset(name);
            EXPECT_NE(preset, nullptr) << String(name).c_str();
            static const RulePreset kFallback;
            return preset != nullptr ? *preset : kFallback;
        }

        LevelProfile WithoutWorth(LevelProfile profile) {
            profile.planWorthMin = 0;
            return profile;
        }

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

    }  // namespace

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
