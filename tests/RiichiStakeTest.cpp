#include <Common/Require.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// What a hand moves beside the scores: the stake of a declaration and honba.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kStake = 1000;
        constexpr int kHonbaPayment = 100;

        /// The classic with a stake and honba; a win needs no declaration, so a seat may win without owing a stake.
        MahjongSettings Settings(int stake = kStake, int honbaPayment = kHonbaPayment) {
            MahjongSettings settings;
            settings.rules.callingStake = stake;
            settings.rules.honbaPayment = honbaPayment;
            settings.rules.play.callingRequired = false;
            return settings;
        }

        /// East waits on the 7m and South on the 2m and the 5m; West holds a 7m and North a 5m.
        FixedWallSpec WaitsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
            spec.hands[1] = "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 1s 2s 3s";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "1m 4m 5m 8p 9p 1s 9s Sw Ww Nw Rd Wd Gd";
            return spec;
        }

        /// South's hand is one pung of 9s away from the wait of `WaitsSpec`.
        FixedWallSpec PungSpec() {
            FixedWallSpec spec = WaitsSpec();
            spec.hands[1] = "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 9s 9s Gd";
            return spec;
        }

        HandModel Begin(const FixedWallSpec& spec, int honba, int tableStakes, const MahjongSettings& settings = Settings()) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East, {}, honba, tableStakes).has_value());
            return model;
        }

        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
        }

        void Ron(HandModel& model, Seat seat) {
            ASSERT_TRUE(model.Claim(seat, ClaimKind::Mahjong).has_value());
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
            ASSERT_EQ(model.GetPhase(), Phase::Finished);
        }

        /// What the stakes and the honba moved: the deltas less what the scores alone come to.
        SeatScores TableChange(const HandModel& model, const HandSettlement& settlement) {
            HandEnding end{.winner = settlement.winner, .east = settlement.east};
            end.from = model.Result()->from;
            end.source = model.Result()->source;
            const SeatScores scores = Settle(settlement.scores, end, model.GetSettings().rules);
            SeatScores change{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                change[seat] = settlement.deltas[seat] - scores[seat];
            }
            return change;
        }

        /// East and South declare, West gives South nothing and discards the 7m East waits on.
        HandModel RonAfterTwoDeclarations(int honba, int tableStakes, const MahjongSettings& settings = Settings()) {
            FixedWallSpec spec = WaitsSpec();
            spec.live = "Gd Wd 9m";
            HandModel model = Begin(spec, honba, tableStakes, settings);
            Discard(model, "Gd", true);
            Discard(model, "Wd", true);
            Discard(model, "7m");
            Ron(model, kSeat0);
            return model;
        }

    }  // namespace

    TEST(RiichiStakeTest, AWinTakesTheStakesOfTheTableAndOfTheHand) {
        const HandModel model = RonAfterTwoDeclarations(0, 2);
        const HandSettlement settlement = SettleHand(model);
        ASSERT_EQ(settlement.winner, kSeat0);
        // Four stakes to East, two of them new: its own and South's.
        EXPECT_EQ(TableChange(model, settlement), (SeatScores{3 * kStake, -kStake, 0, 0}));
        EXPECT_EQ(settlement.stakesLeft, 0);
    }

    TEST(RiichiStakeTest, ADeclarationWhoseDiscardIsWonOnOwesNoStake) {
        FixedWallSpec spec = WaitsSpec();
        spec.live = "5m";
        HandModel model = Begin(spec, 0, 1);
        Discard(model, "5m", true);
        Ron(model, kSeat1);
        const HandSettlement settlement = SettleHand(model);
        ASSERT_EQ(settlement.winner, kSeat1);
        EXPECT_EQ(TableChange(model, settlement), (SeatScores{0, kStake, 0, 0}));
        EXPECT_EQ(settlement.stakesLeft, 0);
    }

    TEST(RiichiStakeTest, ADeclarationWhoseDiscardIsClaimedOwesItsStake) {
        FixedWallSpec spec = PungSpec();
        spec.live = "9s Rd 5m";
        HandModel model = Begin(spec, 0, 0);
        Discard(model, "9s", true);
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        Discard(model, "Gd");
        Discard(model, "Rd");
        Discard(model, "5m");
        Ron(model, kSeat1);
        const HandSettlement settlement = SettleHand(model);
        ASSERT_EQ(settlement.winner, kSeat1);
        EXPECT_EQ(TableChange(model, settlement), (SeatScores{-kStake, kStake, 0, 0}));
    }

    TEST(RiichiStakeTest, ADrawnHandKeepsTheStakes) {
        FixedWallSpec spec = WaitsSpec();
        spec.live = "Gd Wd";
        spec.liveAfterDeal = 2;
        HandModel model = Begin(spec, 3, 2);
        Discard(model, "Gd", true);
        Discard(model, "Wd", true);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        const HandSettlement settlement = SettleHand(model);
        ASSERT_EQ(settlement.kind, ResultKind::Drawn);
        EXPECT_EQ(settlement.deltas, (SeatScores{-kStake, -kStake, 0, 0}));
        EXPECT_EQ(settlement.stakesLeft, 4);
    }

    TEST(RiichiStakeTest, HonbaArePaidByTheGiverOrByEverySeat) {
        constexpr int kHonba = 2;
        constexpr int kPerPayer = kHonba * kHonbaPayment;
        const HandModel given = RonAfterTwoDeclarations(kHonba, 0);
        // West gave the tile: it pays for all three, beside the two stakes of the declarations.
        EXPECT_EQ(TableChange(given, SettleHand(given)), (SeatScores{kStake + 3 * kPerPayer, -kStake, -3 * kPerPayer, 0}));

        FixedWallSpec spec = WaitsSpec();
        spec.live = "Gd Wd 9m Rd 7m";
        HandModel drawn = Begin(spec, kHonba, 0);
        Discard(drawn, "Gd", true);
        Discard(drawn, "Wd", true);
        Discard(drawn, "9m");
        Discard(drawn, "Rd");
        ASSERT_TRUE(drawn.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(TableChange(drawn, SettleHand(drawn)), (SeatScores{kStake + 3 * kPerPayer, -kStake - kPerPayer, -kPerPayer, -kPerPayer}));
    }

    TEST(RiichiStakeTest, RulesWithNeitherNumberMoveNothing) {
        const HandModel model = RonAfterTwoDeclarations(2, 3, Settings(0, 0));
        EXPECT_EQ(model.Honba(), 0);
        EXPECT_EQ(model.TableStakes(), 0);
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(TableChange(model, settlement), (SeatScores{}));
        EXPECT_EQ(settlement.stakesLeft, 0);
    }

    TEST(RiichiStakeTest, WhatLiesOnTheTableIsHeldToItsBounds) {
        const HandModel more = Begin(WaitsSpec(), kMaxHonba + 1, kMaxTableStakes + 1);
        EXPECT_EQ(more.Honba(), kMaxHonba);
        EXPECT_EQ(more.TableStakes(), kMaxTableStakes);
        const HandModel less = Begin(WaitsSpec(), -1, -1);
        EXPECT_EQ(less.Honba(), 0);
        EXPECT_EQ(less.TableStakes(), 0);
    }

    TEST(RiichiStakeTest, RestoreKeepsTheTableAndRefusesWhatNoHandHolds) {
        const HandModel model = Begin(WaitsSpec(), 2, 3);
        const auto restored = HandModel::Restore(model.Capture());
        ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
        EXPECT_EQ(restored->Honba(), 2);
        EXPECT_EQ(restored->TableStakes(), 3);

        const auto refused = [](const HandModel& of, auto&& change) {
            HandState state = of.Capture();
            change(state);
            return !HandModel::Restore(eastl::move(state)).has_value();
        };
        EXPECT_TRUE(refused(model, [](HandState& state) { state.honba = -1; }));
        EXPECT_TRUE(refused(model, [](HandState& state) { state.honba = kMaxHonba + 1; }));
        EXPECT_TRUE(refused(model, [](HandState& state) { state.tableStakes = -1; }));
        EXPECT_TRUE(refused(model, [](HandState& state) { state.tableStakes = kMaxTableStakes + 1; }));
        const HandModel without = Begin(WaitsSpec(), 0, 0, Settings(0, 0));
        EXPECT_TRUE(refused(without, [](HandState& state) { state.honba = 1; }));
        EXPECT_TRUE(refused(without, [](HandState& state) { state.tableStakes = 1; }));
    }

    TEST(RiichiStakeTest, ASampledWorldHoldsWhatLiesOnTheTable) {
        const HandModel model = Begin(WaitsSpec(), 2, 3);
        const TableView view = MakeTableView(model, model.CurrentSeat());
        MahjongRng rng(1);
        const Optional<HandModel> world = SampleWorld(view, rng);
        ASSERT_TRUE(world.has_value());
        EXPECT_EQ(world->Honba(), 2);
        EXPECT_EQ(world->TableStakes(), 3);
    }

    TEST(RiichiStakeTest, TheMatchCarriesTheStakesToTheNextHand) {
        FixedWallSpec spec = WaitsSpec();
        spec.live = "Gd Wd";
        spec.liveAfterDeal = 2;
        FixedStart start;
        start.deal = MakeFixedDeal(spec);
        start.scores.fill(kExpectedStartingScore);
        Match match;
        ASSERT_TRUE(match.Start(Settings(), 1, start).has_value());
        Discard(match.Hand(), "Gd", true);
        Discard(match.Hand(), "Wd", true);
        ASSERT_TRUE(match.EndHand().has_value());
        EXPECT_EQ(match.TableStakes(), 2);
        EXPECT_EQ(match.Hand().TableStakes(), 2);
        EXPECT_EQ(Sum(match.Scores()) + 2 * kStake, kTableTotal);
        ASSERT_TRUE(match.Start(Settings(), 1).has_value());
        EXPECT_EQ(match.TableStakes(), 0);
    }

    TEST(RiichiStakeTest, ScoresAndStakesOfAMatchStayTheSumOfItsStart) {
        constexpr uint32_t kSeeds = 20;
        int carried = 0;
        int taken = 0;
        for (uint32_t seed = 0; seed < kSeeds; ++seed) {
            MahjongSettings settings;
            settings.rules.callingStake = kStake;
            settings.rules.honbaPayment = kHonbaPayment;
            Match match;
            ASSERT_TRUE(match.Start(settings, seed).has_value());
            ComputerTable table(seed);
            for (int step = 0; match.GetPhase() == MatchPhase::InHand; ++step) {
                ASSERT_LT(step, 4 * kHandStepLimit) << "seed " << seed;
                HandModel& hand = match.Hand();
                if (hand.GetPhase() != Phase::Finished) {
                    ASSERT_TRUE(table.Step(hand).has_value()) << "seed " << seed;
                    continue;
                }
                const int before = match.TableStakes();
                const auto settled = match.EndHand();
                ASSERT_TRUE(settled.has_value());
                carried += match.TableStakes() > before ? 1 : 0;
                taken += before > 0 && match.TableStakes() == 0 ? 1 : 0;
                ASSERT_EQ(Sum(match.Scores()) + match.TableStakes() * kStake, kTableTotal) << "seed " << seed;
                if (match.GetPhase() == MatchPhase::InHand) {
                    ASSERT_EQ(match.Hand().TableStakes(), match.TableStakes()) << "seed " << seed;
                    table.StartHand();
                }
            }
        }
        EXPECT_GT(carried, 0) << "a drawn hand leaves stakes";
        EXPECT_GT(taken, 0) << "a winner takes stakes left before";
    }

    TEST(RiichiStakeTest, APayingDrawReplayedForEverStopsAtABound) {
        Match match;
        ASSERT_TRUE(match.Start(Settings(), 1).has_value());
        constexpr int kHuge = 2'000'000'000;
        HandSettlement draw;
        draw.deltas = {kHuge, -kHuge, 0, 0};
        ASSERT_TRUE(match.ApplySettlement(draw).has_value());
        const SeatScores first = match.Scores();
        ASSERT_TRUE(match.ApplySettlement(draw).has_value());
        EXPECT_EQ(match.Scores(), first);
        EXPECT_GT(first[kSeat0], 0);
        EXPECT_LT(first[kSeat1], 0);
    }

}  // namespace BECore::Mahjong::Tests
