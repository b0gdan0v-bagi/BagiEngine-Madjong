#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/MatchTestSupport.h>

/// Whole tables of levels 6 to 8 where the rules pay for the one-suit plan and where they do not (`LevelProfile::planWorthMin`),
/// of level 8 where the line lifts a hand to the minimum and where it does not (`LevelProfile::planDecideUnlessLifted`), and the
/// golden of level 8. Level 8 is held without the network of the classic rules (`LevelProfile::classicNet`) throughout.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kSeeds = 5;
        constexpr int kHandsPerSeed = 4;
        constexpr Array<const char*, 5> kPayingPresets = {"classic", "no-east-factor", "no-calling", "classic-flowers", "hong-kong"};
        constexpr ComputerLevel kEight{8};
        /// The final scores of the `kHandsPerSeed` classic hands a table of level 8 plays from each seed, and each differs from level 7's.
        constexpr Array<uint32_t, 2> kGoldenSeeds = {1, 3};
        constexpr Array<SeatScores, 2> kLevelEightScores = {SeatScores{1840, 2120, 2020, 2020}, SeatScores{1860, 1510, 1620, 3010}};

        LevelProfile WithoutPlan(LevelProfile profile) {
            profile.handPlan = kHandPlanSpeed;
            return profile;
        }

        LevelProfile AlwaysDeciding(LevelProfile profile) {
            profile.planDecideUnlessLifted = false;
            return profile;
        }

        struct Played {
            Vector<HandAction> actions;
            Vector<SeatScores> scores;
            bool anyPlanState = false;

            bool operator==(const Played& other) const {
                return actions == other.actions && scores == other.scores;
            }
        };

        /// A few hands of a table whose four seats play `profile` under `preset`, as `PlayMatch` plays them but step by step.
        Played PlayTable(const LevelProfile& profile, const RulePreset& preset, uint32_t seed) {
            Played played;
            ComputerTable table(seed, profile);
            MahjongSettings settings = SettingsOf(0);
            ApplyPreset(settings, preset);
            Match match;
            EXPECT_TRUE(match.Start(settings, seed).has_value());
            for (int hand = 0; hand < kHandsPerSeed && match.GetPhase() == MatchPhase::InHand; ++hand) {
                for (int step = 0; match.Hand().GetPhase() != Phase::Finished; ++step) {
                    const StepResult result = table.Step(match.Hand());
                    if (!result.has_value() || step >= kHandStepLimit) {
                        ADD_FAILURE() << "seed " << seed << " hand " << hand << " step " << step << ": a refused action, or a hand that does not end";
                        return played;
                    }
                    played.actions.push_back(*result);
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    played.anyPlanState = played.anyPlanState || table.PlanMemoryOf(seat) != HandPlanMemory::State::Unread || table.PlanDecisionOf(seat) != PlanDecision::State::Unread;
                }
                EXPECT_TRUE(match.EndHand().has_value());
                played.scores.push_back(match.Scores());
                table.StartHand();
            }
            return played;
        }

        /// Whether `profile` plays every table of the seeds as `reference` does.
        ::testing::AssertionResult PlaysAsReference(const LevelProfile& profile, const LevelProfile& reference, const RulePreset& preset) {
            for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
                const Played played = PlayTable(profile, preset, seed);
                if (!(played == PlayTable(reference, preset, seed))) {
                    return ::testing::AssertionFailure() << "seed " << seed << " plays otherwise";
                }
            }
            return ::testing::AssertionSuccess();
        }

        /// Whether some table of the seeds is played otherwise by `profile` and `other`: what a comparison of two profiles that agree
        /// is worth, since the plan is then in what they agree about.
        bool PlaysOtherwise(const LevelProfile& profile, const LevelProfile& other, const RulePreset& preset) {
            for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
                if (!(PlayTable(profile, preset, seed) == PlayTable(other, preset, seed))) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    TEST(ComputerPlanWorthHeavyTest, WhereTheRulesPayTheLevelsPlayAsTheyDidWithoutTheKnob) {
        for (const char* name : kPayingPresets) {
            SCOPED_TRACE(name);
            const RulePreset& preset = PresetNamed(name);
            for (const LevelProfile& level : {kLevel6Profile, kLevel7Profile, kLevel8WithoutNet}) {
                EXPECT_TRUE(PlaysAsReference(level, WithoutWorth(level), preset));
            }
            // The plan is in what is compared: it changes the play.
            EXPECT_TRUE(PlaysOtherwise(WithoutWorth(kLevel6Profile), WithoutPlan(kLevel6Profile), preset));
        }
    }

    TEST(ComputerPlanWorthHeavyTest, WhereTheOneSuitLineIsWorthNothingLevelSixPlaysAsNormalAndLevelsSevenAndEightWithoutThePlan) {
        const RulePreset& preset = PresetNamed("no-one-suit");
        EXPECT_TRUE(PlaysAsReference(kLevel6Profile, kNormalProfile, preset));
        EXPECT_TRUE(PlaysAsReference(kLevel7Profile, WithoutPlan(kLevel7Profile), preset));
        EXPECT_TRUE(PlaysAsReference(kLevel8WithoutNet, WithoutPlan(kLevel7Profile), preset));
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            EXPECT_FALSE(PlayTable(kLevel7Profile, preset, seed).anyPlanState);
            EXPECT_FALSE(PlayTable(kLevel8WithoutNet, preset, seed).anyPlanState);
        }
        // What the knob turns off is a plan that would have been played.
        EXPECT_TRUE(PlaysOtherwise(WithoutWorth(kLevel6Profile), kNormalProfile, preset));
        EXPECT_TRUE(PlaysOtherwise(WithoutWorth(kLevel7Profile), WithoutPlan(kLevel7Profile), preset));
        EXPECT_TRUE(PlaysOtherwise(WithoutWorth(kLevel8WithoutNet), WithoutPlan(kLevel7Profile), preset));
    }

    TEST(ComputerPlanWorthHeavyTest, WhereTheOneSuitLineLiftsAHandToTheMinimumLevelEightPlaysAsLevelSeven) {
        const RulePreset& preset = PresetNamed("hong-kong");
        EXPECT_TRUE(PlaysAsReference(kLevel8WithoutNet, kLevel7Profile, preset));
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            EXPECT_FALSE(PlayTable(kLevel8WithoutNet, preset, seed).anyPlanState) << "seed " << seed;
        }
        // What the question holds back is a refusal that would have been made.
        EXPECT_TRUE(PlaysOtherwise(AlwaysDeciding(kLevel8WithoutNet), kLevel7Profile, preset));
    }

    TEST(ComputerPlanWorthHeavyTest, UnderEveryOtherShippedPresetLevelEightDecidesOnceAsIfItDidNotAsk) {
        for (const RulePreset& preset : ShippedRulePresets()) {
            if (preset.name.ToStringView() == "hong-kong") {
                continue;
            }
            SCOPED_TRACE(String(preset.name.ToStringView()).c_str());
            EXPECT_TRUE(PlaysAsReference(kLevel8WithoutNet, AlwaysDeciding(kLevel8WithoutNet), preset));
        }
    }

    TEST(ComputerPlanWorthHeavyTest, LevelEightKeepsItsGoldenScoresAndIsLevelSevenWithTheTwoDecideKnobs) {
        const RulePreset& preset = PresetNamed("classic");
        LevelProfile byHand = kLevel7Profile;
        byHand.planDecideGap = 2;
        byHand.planDecideFrom = 3;
        for (size_t index = 0; index < kGoldenSeeds.size(); ++index) {
            const uint32_t seed = kGoldenSeeds[index];
            const Played eight = PlayTable(WithoutNet(ProfileOf(kEight)), preset, seed);
            ASSERT_FALSE(eight.scores.empty()) << "seed " << seed;
            EXPECT_EQ(eight.scores.back(), kLevelEightScores[index]) << "seed " << seed;
            EXPECT_TRUE(eight == PlayTable(byHand, preset, seed)) << "seed " << seed;
            EXPECT_NE(eight.scores.back(), PlayTable(kLevel7Profile, preset, seed).scores.back()) << "seed " << seed;
        }
    }

}  // namespace BECore::Mahjong::Tests
