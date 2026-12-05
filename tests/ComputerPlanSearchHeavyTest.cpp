#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Game/ComputerPlanSearch.h>
#include <Mahjong/Game/TableSession.h>
#include <gtest/gtest.h>
#include <tests/ComputerSearchTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The plan search cases of seconds in Debug: choices at a budget of hundreds of worlds, and whole matches.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kChoiceWorlds = 200;
        /// One and a half standard errors.
        constexpr int kChoiceMargin = 15;
        constexpr int kChoiceThreads = 8;
        constexpr uint32_t kMatchSeed = 77;
        constexpr uint32_t kArenaSeeds = 3;

        // 11 tiles of dots and honours and a bamboo side wait; East draws the west wind.
        constexpr const char* kNearlyDots = "1p 2p 4p 4p 5p 7p 8p 9p Ew Rd Rd 4s 5s";
        // Side waits spread over the three suits, no honour.
        constexpr const char* kThreeSuits = "2p 3p 6p 7p 2s 3s 6s 7s 2m 3m 6m 7m 9s";

        /// A budget of a world or two, so whole matches stay short, with every knob of the evidence in play.
        LevelProfile SmallPlanProfile() {
            LevelProfile profile = kNormalProfile;
            profile.planSearchWorlds = 1;
            profile.planSearchDealWorlds = 2;
            profile.planSearchFade = 20;
            profile.planSearchKeepChanged = 50;
            profile.planSearchPungs = true;
            return profile;
        }

        MahjongSettings ShortMatch() {
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            return settings;
        }

        String ActionText(Seat seat, const HandAction& action) {
            return Format("{}:{}/{}/{}/{}/{} ", seat, static_cast<int>(action.kind), static_cast<int>(action.claim), static_cast<int>(action.tile.Id()), static_cast<int>(action.chowFirst.Id()),
                          static_cast<int>(action.declareCalling));
        }

        /// A whole match of the computers of `table`, an entry per action; `searched` counts the decisions after which the seat holds a
        /// plan other than speed.
        String MatchAtATable(ComputerTable table, const MahjongSettings& settings, uint32_t seed, int& searched) {
            Match match;
            EXPECT_TRUE(match.Start(settings, seed).has_value());
            String actions;
            while (match.GetPhase() == MatchPhase::InHand) {
                while (match.Hand().GetPhase() != Phase::Finished) {
                    const Seat actor = ComputerTable::NextActor(match.Hand());
                    const StepResult step = table.Step(match.Hand());
                    if (!step.has_value()) {
                        ADD_FAILURE() << "a refused action of seat " << actor;
                        return actions;
                    }
                    actions += ActionText(actor, *step);
                    searched += table.SearchEvidenceOf(actor).ChosenPlan().value_or(kHandPlanSpeed) != kHandPlanSpeed ? 1 : 0;
                }
                if (!match.EndHand()) {
                    ADD_FAILURE() << "the hand is not settled";
                    return actions;
                }
                table.StartHand();
            }
            return actions;
        }

        /// The same match at a session: each step at once, or with `halves` begun here, run on another thread and finished here.
        String MatchAtASession(const LevelProfile& profile, const MahjongSettings& settings, uint32_t seed, bool halves) {
            Match match;
            TableSession session(match);
            const SeatSetup seats{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
            EXPECT_TRUE(session.StartMatch(settings, seed, seats, profile).has_value());
            String actions;
            while (session.GetPhase() != SessionPhase::MatchOver) {
                if (session.GetPhase() == SessionPhase::HandOver) {
                    EXPECT_TRUE(session.NextHand().has_value());
                    continue;
                }
                const Seat actor = session.Actor();
                Optional<StepResult> step;
                if (!halves) {
                    step = session.StepComputer();
                } else if (Optional<ComputerStepJob> job = session.BeginComputerStep()) {
                    if (!job->Ready()) {
                        Thread runner("Plan search runner", [&job] { job->Run(); });
                        runner.join();
                    }
                    step = session.FinishComputerStep(*job);
                }
                if (!step.has_value() || !step->has_value()) {
                    ADD_FAILURE() << "a step of seat " << actor << " was not applied";
                    return actions;
                }
                actions += ActionText(actor, **step);
            }
            return actions;
        }

        String MovesText(const HandModel& hand) {
            String text;
            for (const HandMove& move : hand.Moves()) {
                text += Format("{}:{}/{}/{} ", move.seat, static_cast<int>(move.kind), static_cast<int>(move.tile.Id()), static_cast<int>(move.declaredCalling));
            }
            return text;
        }

        /// East's first decision over the hand `east`, with the rng of `seed`: the plan the player chose and its action.
        Pair<int, HandAction> FirstChoice(const char* east, uint32_t seed) {
            const TableView view = MakeTableView(MakeModel(SpecOf(east, "Ww 1m 2m")), kSeat0);
            LevelProfile profile = kNormalProfile;
            profile.planSearchWorlds = kChoiceWorlds;
            profile.searchMargin = kChoiceMargin;
            ComputerPlayer player(seed, profile);
            PlayerDecision decision = player.Begin(view);
            if (!decision.planRun) {
                ADD_FAILURE() << "the first discard is thought about";
                return {kHandPlanSpeed, HandAction::MakePass()};
            }
            decision.planRun->RunWorlds(ThreadLoop(kChoiceThreads));
            player.Absorb(decision);
            return {player.SearchedPlan().value_or(kHandPlanSpeed), decision.planRun->Result()};
        }

    }  // namespace

    TEST(ComputerPlanSearchHeavyTest, AHandNearlyOfOneSuitTakesTheSuitPlanAndAHandOfThreeSuitsStaysWithSpeed) {
        for (uint32_t seed = kRngSeed; seed < kRngSeed + 3; ++seed) {
            const Pair<int, HandAction> dots = FirstChoice(kNearlyDots, seed);
            EXPECT_EQ(dots.first, kHandPlanOneSuit) << seed;
            EXPECT_EQ(dots.second.kind, ActionKind::Discard) << seed;
            EXPECT_EQ(dots.second.tile.Suit(), TileSuit::Bamboo) << seed;

            const Pair<int, HandAction> spread = FirstChoice(kThreeSuits, seed);
            EXPECT_EQ(spread.first, kHandPlanSpeed) << seed;
        }
    }

    TEST(ComputerPlanSearchHeavyTest, OneSeedIsOneMatchAtATableAndAtASession) {
        const LevelProfile profile = SmallPlanProfile();
        int searched = 0;
        const String table = MatchAtATable(ComputerTable(kMatchSeed, profile), ShortMatch(), kMatchSeed, searched);
        ASSERT_FALSE(table.empty());
        EXPECT_GT(searched, 0) << "no seat ever took a plan, so the match says little";
        int again = 0;
        EXPECT_EQ(MatchAtATable(ComputerTable(kMatchSeed, profile), ShortMatch(), kMatchSeed, again), table);
        EXPECT_EQ(again, searched);
        EXPECT_EQ(MatchAtASession(profile, ShortMatch(), kMatchSeed, false), table);
        EXPECT_EQ(MatchAtASession(profile, ShortMatch(), kMatchSeed, true), table);
    }

    TEST(ComputerPlanSearchHeavyTest, APlanSearchSeatPlaysWholeMatchesLegallyOverALevelAndUnderOtherRules) {
        LevelProfile overLevel = kLevel8WithoutNet;
        overLevel.planSearchWorlds = 1;
        int searched = 0;
        EXPECT_FALSE(MatchAtATable(ComputerTable(kMatchSeed, kNormalProfile, kSeat0, overLevel), ShortMatch(), kMatchSeed, searched).empty());
        // Flowers and a minimum of fan: the worlds have to list what the seat's view lists.
        MahjongSettings hongKong = HongKongSettings();
        hongKong.handsPerMatch = kShortMatchHands;
        EXPECT_FALSE(MatchAtATable(ComputerTable(kMatchSeed, kNormalProfile, kSeat1, SmallPlanProfile()), hongKong, kMatchSeed, searched).empty());
        EXPECT_GT(searched, 0);
    }

    TEST(ComputerPlanSearchHeavyTest, TheArenaPlaysTheHandOfATable) {
        Arena::ArenaPlayer player;
        player.profile = SmallPlanProfile();
        const Arena::ArenaPlayers players{player, player, player, player};
        const MahjongSettings settings;
        for (uint32_t seed = kMatchSeed; seed < kMatchSeed + kArenaSeeds; ++seed) {
            Arena::ArenaDeal deal = Arena::MakeArenaDeal(seed, settings);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, eastl::move(deal.wall), MakeSeatWinds(deal.east), Arena::kArenaRoundWind).has_value());
            ASSERT_TRUE(ComputerTable(seed, SmallPlanProfile()).PlayHand(hand).has_value()) << seed;

            const WorldLoop worlds = ThreadLoop(3);
            String moves;
            const Arena::HandObserver observer = [&moves](const HandModel& played, Seat actor) {
                if (actor == kNoSeat) {
                    moves = MovesText(played);
                }
            };
            const auto record = Arena::PlayArenaHand(seed, settings, players, false, &worlds, &observer);
            ASSERT_TRUE(record.has_value()) << seed;
            EXPECT_EQ(moves, MovesText(hand)) << seed;
            const auto alone = Arena::PlayArenaHand(seed, settings, players);
            ASSERT_TRUE(alone.has_value()) << seed;
            EXPECT_EQ(alone->deltas, record->deltas) << seed;
        }
    }

}  // namespace BECore::Mahjong::Tests
