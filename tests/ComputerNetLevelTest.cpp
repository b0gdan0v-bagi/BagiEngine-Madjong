#include <Mahjong/Game/ComputerNetShipped.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MahjongWireJson.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/HintsTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/MatchTestSupport.h>
#include <tests/SessionTestSupport.h>

/// Level 8, the one level with `LevelProfile::classicNet`: the shipped network under the classic rules, its other knobs under every
/// other rules; at a table of one machine and in a room.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 4000;
        constexpr ComputerLevel kEight{8};
        /// The final scores of whole short classic matches of four level 8 computers: the shipped network plays in whole numbers, so
        /// they are those of every platform.
        constexpr Array<uint32_t, 3> kGoldenSeeds = {1, 2, 3};
        constexpr Array<SeatScores, 3> kGoldenScores = {SeatScores{1820, 2130, 1860, 2190}, SeatScores{1720, 2170, 2110, 2000}, SeatScores{2130, 1410, 2190, 2270}};
        /// Rules under which level 8 decides once and the network is not used.
        constexpr StringView kOtherRules = "no-east-factor";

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

        SeatScores FinalScoresOfAShortMatch(uint32_t seed) {
            Match match;
            EXPECT_TRUE(match.Start(ShortMatch(), seed).has_value());
            ComputerTable table(seed, kEight);
            while (match.GetPhase() == MatchPhase::InHand) {
                for (int step = 0; match.Hand().GetPhase() != Phase::Finished; ++step) {
                    if (!table.Step(match.Hand()).has_value() || step >= kHandStepLimit) {
                        ADD_FAILURE() << "seed " << seed << " step " << step << ": a refused action, or a hand that does not end";
                        return match.Scores();
                    }
                }
                EXPECT_TRUE(match.EndHand().has_value());
                table.StartHand();
            }
            EXPECT_EQ(match.GetPhase(), MatchPhase::Finished);
            return match.Scores();
        }

    }  // namespace

    TEST(ComputerNetLevelTest, ASessionAtLevelEightUnderTheClassicRulesAppliesTheNetworksChoices) {
        const ComputerNet* const net = ShippedNet();
        ASSERT_NE(net, nullptr);
        SessionTable table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, kEight).has_value());
        for (int hand = 0; hand < 2; ++hand) {
            for (int step = 0; table.session.GetPhase() == SessionPhase::Playing; ++step) {
                ASSERT_LT(step, kSessionActionLimit);
                const HandAction expected = ChooseByNet(MakeTableView(table.match.Hand(), table.session.Actor()), *net);
                const StepResult applied = table.session.StepComputer();
                ASSERT_TRUE(applied.has_value()) << "hand " << hand << " step " << step;
                ASSERT_EQ(*applied, expected) << "hand " << hand << " step " << step;
            }
            ASSERT_TRUE(table.session.NextHand().has_value());
        }
    }

    TEST(ComputerNetLevelTest, ARoomAtLevelEightUnderTheClassicRulesAnswersWithTheNetworksChoices) {
        const ComputerNet* const net = ShippedNet();
        ASSERT_NE(net, nullptr);
        MahjongSeatedGame game = StartedGame(kSeed, R"({"hands":8,"level":8})");
        int answers = 0;
        ASSERT_TRUE(PlayToHandOver(game, [&](const MahjongSeatedGame& seen) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                if (const Optional<String> answer = ComputerActionText(seen, seat)) {
                    const HandAction expected = ChooseByNet(MakeTableView(seen.GetMatch().Hand(), static_cast<Seat>(seat)), *net);
                    EXPECT_EQ(*answer, WriteToText([&](JsonWriter& writer) { WriteAction(writer, expected); })) << "seat " << seat << " after " << answers;
                    ++answers;
                }
            }
        }));
        EXPECT_GT(answers, 0);
    }

    TEST(ComputerNetLevelTest, WholeClassicMatchesOfFourLevelEightComputersEndWithTheRecordedScores) {
        for (size_t index = 0; index < kGoldenSeeds.size(); ++index) {
            EXPECT_EQ(FinalScoresOfAShortMatch(kGoldenSeeds[index]), kGoldenScores[index]) << "seed " << kGoldenSeeds[index];
        }
    }

    TEST(ComputerNetLevelTest, UnderTheClassicRulesEveryChoiceOfAWholeHandIsTheNetworks) {
        const ComputerNet* const net = ShippedNet();
        ASSERT_NE(net, nullptr);
        Match match;
        ASSERT_TRUE(match.Start(SettingsOf(0), kSeed).has_value());
        ComputerTable table(kSeed, kEight);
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
            EXPECT_EQ(PlayHandUnder(ProfileOf(kEight), preset), PlayHandUnder(kLevel8WithoutNet, preset));
        }
        EXPECT_GT(others, 0);
    }

    TEST(ComputerNetLevelTest, AClassicViewLeavesTheRngAndWhatThePlayerRemembersAsTheyWere) {
        const Vector<TableView> classic = ViewsOfHand(PresetNamed("classic"));
        const Vector<TableView> other = ViewsOfHand(PresetNamed(kOtherRules));
        ASSERT_FALSE(classic.empty());
        ASSERT_FALSE(other.empty());
        LevelProfile remembering = kLevel8Profile;
        remembering.planMemory = true;
        for (const LevelProfile& profile : {ProfileOf(kEight), remembering}) {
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
        LevelProfile searching = kLevel8Profile;
        searching.searchWorlds = 1;
        LevelProfile planSearching = kLevel8Profile;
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
        const Optional<HandAction> chosen = ComputerPlayer(kSeed, ProfileOf(kEight)).Decide(model, kSeat0);
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(ComputerPlayer(kSeed, ProfileOf(kEight)).Decide(swapped, kSeat0), chosen);
    }

}  // namespace BECore::Mahjong::Tests
