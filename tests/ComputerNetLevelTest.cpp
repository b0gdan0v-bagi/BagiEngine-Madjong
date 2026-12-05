#include <Mahjong/Game/ComputerNetShipped.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/HintsTestSupport.h>
#include <tests/MatchTestSupport.h>

/// A computer player with `LevelProfile::classicNet`: the shipped network under the classic rules, its other knobs under every other
/// rules.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 4000;
        /// Rules under which level 8 decides once and the network is not used.
        constexpr StringView kOtherRules = "no-east-factor";

        constexpr LevelProfile NetProfile() {
            LevelProfile profile = kLevel8Profile;
            profile.classicNet = true;
            return profile;
        }

        MahjongSettings SettingsUnder(const RulePreset& preset) {
            MahjongSettings settings = SettingsOf(0);
            ApplyPreset(settings, preset);
            return settings;
        }

        /// The actions of the first hand of `kSeed` under `preset`, four seats of `profile`.
        Vector<HandAction> PlayHandUnder(const LevelProfile& profile, const RulePreset& preset) {
            Vector<HandAction> actions;
            Match match;
            EXPECT_TRUE(match.Start(SettingsUnder(preset), kSeed).has_value());
            ComputerTable table(kSeed, profile);
            for (int step = 0; match.Hand().GetPhase() != Phase::Finished; ++step) {
                const StepResult result = table.Step(match.Hand());
                if (!result.has_value() || step >= kHandStepLimit) {
                    ADD_FAILURE() << "step " << step << ": a refused action, or a hand that does not end";
                    break;
                }
                actions.push_back(*result);
            }
            return actions;
        }

        /// What the actor sees before each action of the first hand of `kSeed` under `preset`, played by Normal.
        Vector<TableView> ViewsOfHand(const RulePreset& preset) {
            Vector<TableView> views;
            Match match;
            EXPECT_TRUE(match.Start(SettingsUnder(preset), kSeed).has_value());
            ComputerTable table(kSeed);
            for (int step = 0; match.Hand().GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                views.push_back(MakeTableView(match.Hand(), ComputerTable::NextActor(match.Hand())));
                if (!table.Step(match.Hand()).has_value()) {
                    ADD_FAILURE() << "step " << step << ": a refused action";
                    break;
                }
            }
            return views;
        }

    }  // namespace

    TEST(ComputerNetLevelTest, UnderTheClassicRulesEveryChoiceOfAWholeHandIsTheNetworks) {
        const ComputerNet* const net = ShippedNet();
        ASSERT_NE(net, nullptr);
        Match match;
        ASSERT_TRUE(match.Start(SettingsOf(0), kSeed).has_value());
        ComputerTable table(kSeed, NetProfile());
        Array<ComputerPlayer, kSeatCount> without{ComputerPlayer(kSeed, kLevel8WithoutNet), ComputerPlayer(kSeed, kLevel8WithoutNet), ComputerPlayer(kSeed, kLevel8WithoutNet),
                                                  ComputerPlayer(kSeed, kLevel8WithoutNet)};
        int others = 0;
        for (int step = 0; match.Hand().GetPhase() != Phase::Finished; ++step) {
            ASSERT_LT(step, kHandStepLimit);
            const Seat actor = ComputerTable::NextActor(match.Hand());
            const TableView view = MakeTableView(match.Hand(), actor);
            const std::expected<ComputerTable::BegunStep, HandError> begun = table.BeginStep(match.Hand());
            ASSERT_TRUE(begun.has_value()) << step;
            ASSERT_TRUE(begun->decision.action.has_value()) << step;
            EXPECT_FALSE(begun->decision.run.has_value() || begun->decision.planRun.has_value()) << step;
            ASSERT_EQ(*begun->decision.action, ChooseByNet(view, *net)) << step;
            others += without[static_cast<size_t>(actor)].Choose(view) == *begun->decision.action ? 0 : 1;
            ASSERT_TRUE(ComputerTable::FinishStep(match.Hand(), actor, *begun->decision.action).has_value()) << step;
        }
        EXPECT_GT(others, 0) << "level 8 without the network chooses the same all hand, so the equality above says nothing";
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(table.PlanDecisionOf(seat), PlanDecision::State::Unread) << "seat " << seat;
        }
    }

    TEST(ComputerNetLevelTest, OnlyTheClassicPresetHasTheClassicRulesAndUnderEveryOtherTheTablePlaysAsWithTheKnobOff) {
        EXPECT_TRUE(PresetNamed("classic").rules == ClassicRules());
        int others = 0;
        for (const RulePreset& preset : ShippedRulePresets()) {
            if (preset.name.ToStringView() == "classic") {
                continue;
            }
            ++others;
            SCOPED_TRACE(String(preset.name.ToStringView()).c_str());
            EXPECT_TRUE(preset.rules != ClassicRules());
            EXPECT_EQ(PlayHandUnder(NetProfile(), preset), PlayHandUnder(kLevel8WithoutNet, preset));
        }
        EXPECT_GT(others, 0);
    }

    TEST(ComputerNetLevelTest, AClassicViewLeavesTheRngAndWhatThePlayerRemembersAsTheyWere) {
        const Vector<TableView> classic = ViewsOfHand(PresetNamed("classic"));
        const Vector<TableView> other = ViewsOfHand(PresetNamed(kOtherRules));
        ASSERT_FALSE(classic.empty());
        ASSERT_FALSE(other.empty());
        LevelProfile remembering = NetProfile();
        remembering.planMemory = true;
        for (const LevelProfile& profile : {NetProfile(), remembering}) {
            ComputerPlayer asked(kSeed, profile);
            for (const TableView& view : classic) {
                (void)asked.Choose(view);
            }
            EXPECT_EQ(asked.PlanDecisionState(), PlanDecision::State::Unread);
            EXPECT_EQ(asked.PlanMemoryState(), HandPlanMemory::State::Unread);

            // A classic view before each view of the other rules: the answers there are those of a player that saw none of them.
            ComputerPlayer between(kSeed, profile);
            ComputerPlayer alone(kSeed, profile);
            ComputerPlayer otherSeed(kSeed + 1, profile);
            int tied = 0;
            for (size_t index = 0; index < other.size(); ++index) {
                (void)between.Choose(classic[index % classic.size()]);
                const HandAction expected = alone.Choose(other[index]);
                EXPECT_EQ(between.Choose(other[index]), expected) << index;
                tied += otherSeed.Choose(other[index]) == expected ? 0 : 1;
            }
            EXPECT_GT(tied, 0) << "no answer hangs on the rng, so the equality above says nothing of it";
        }
    }

    TEST(ComputerNetLevelTest, AClassicViewBeginsNoSearch) {
        LevelProfile searching = NetProfile();
        searching.searchWorlds = 1;
        LevelProfile planSearching = NetProfile();
        planSearching.planSearchWorlds = 1;
        int searches = 0;
        int planSearches = 0;
        for (const TableView& view : ViewsOfHand(PresetNamed("classic"))) {
            for (LevelProfile profile : {searching, planSearching}) {
                ComputerPlayer player(kSeed, profile);
                const PlayerDecision decision = player.Begin(view);
                EXPECT_TRUE(decision.action.has_value() && !decision.run.has_value() && !decision.planRun.has_value());
                player.Absorb(decision);
                EXPECT_FALSE(player.SearchedPlan().has_value());

                profile.classicNet = false;
                const PlayerDecision without = ComputerPlayer(kSeed, profile).Begin(view);
                searches += without.run.has_value() ? 1 : 0;
                planSearches += without.planRun.has_value() ? 1 : 0;
            }
        }
        // Both searches would have thought somewhere in this hand.
        EXPECT_GT(searches, 0);
        EXPECT_GT(planSearches, 0);
    }

    TEST(ComputerNetLevelTest, TilesNobodyShowsTheSeatDoNotMoveTheChoice) {
        const HandModel model = SwappedOthersModel(false);
        const HandModel swapped = SwappedOthersModel(true);
        ASSERT_FALSE(model.GetHand(kSeat1) == swapped.GetHand(kSeat1));
        const Optional<HandAction> chosen = ComputerPlayer(kSeed, NetProfile()).Decide(model, kSeat0);
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(ComputerPlayer(kSeed, NetProfile()).Decide(swapped, kSeat0), chosen);
    }

}  // namespace BECore::Mahjong::Tests
