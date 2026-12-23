#include <Common/Require.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// Several winners on one tile (`RuleSet::allRonWin`).
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kHonbaPayment = 100;

        MahjongSettings Settings(bool allRonWin = true) {
            MahjongSettings settings = RiichiSettings();
            settings.rules.allRonWin = allRonWin;
            settings.rules.honbaPayment = kHonbaPayment;
            // The walls of these positions name four plain fives.
            settings.rules.redFives = false;
            return settings;
        }

        /// East and West wait on the 5p in the middle of a chow, each with a pung of dragons; North holds two 5p. South draws one.
        FixedWallSpec RonSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "5p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p";
            // The indicator of a kind nobody here holds in a winning hand.
            spec.dora = "7p";
            return spec;
        }

        void Discard(HandModel& model, const char* tile) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
        }

        void PassAll(HandModel& model) {
            while (model.GetPhase() == Phase::Claim || model.GetPhase() == Phase::RobKong) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// South has discarded its 5p: East, West and North are asked.
        HandModel FivePinWindow(const MahjongSettings& settings = Settings(), int honba = 0, int tableStakes = 0) {
            HandModel model;
            const WallShape shape = WallShapeOf(settings.rules);
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(RonSpec(), false, kSeat0, shape), MakeSeatWinds(kSeat0), Wind::East, {}, honba, tableStakes).has_value());
            Discard(model, "1p");
            PassAll(model);
            Discard(model, "5p");
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        void Ron(HandModel& model, Seat seat) {
            ASSERT_TRUE(model.Claim(seat, ClaimKind::Mahjong).has_value()) << static_cast<int>(seat);
        }

        constexpr Array<bool, kSeatCount> kEastToo{true, false, false, false};

        /// North takes a 5p of South for a pung, and a round later draws the fourth and adds it: East and West may rob it.
        HandModel RobbingWindow() {
            const MahjongSettings settings = Settings();
            FixedWallSpec spec = RonSpec();
            spec.live = "1p 5p 3p 6m 7p 5p";
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            Discard(model, "1p");
            PassAll(model);
            Discard(model, "5p");
            EXPECT_TRUE(model.Claim(kSeat3, ClaimKind::Pung).has_value());
            PassAll(model);
            Discard(model, "1m");
            PassAll(model);
            Discard(model, "3p");
            PassAll(model);
            Discard(model, "6m");
            PassAll(model);
            Discard(model, "7p");
            PassAll(model);
            EXPECT_TRUE(model.UpgradeKong(kSeat3, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::RobKong);
            return model;
        }

        void ExpectRestores(const HandModel& model) {
            const auto restored = HandModel::Restore(model.Capture());
            ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
            ASSERT_TRUE(restored->Result().has_value() && model.Result().has_value());
            EXPECT_EQ(restored->Result()->winner, model.Result()->winner);
            EXPECT_EQ(restored->Result()->alsoWon, model.Result()->alsoWon);
            EXPECT_EQ(SettleHand(*restored).deltas, SettleHand(model).deltas);
        }

    }  // namespace

    TEST(RiichiRonTest, BothClaimsWinInEitherOrderAndTheNearerSeatTakesTheTile) {
        for (const Array<Seat, 2>& order : {Array<Seat, 2>{kSeat0, kSeat2}, Array<Seat, 2>{kSeat2, kSeat0}}) {
            HandModel model = FivePinWindow();
            Ron(model, order[0]);
            ASSERT_EQ(model.GetPhase(), Phase::Claim) << "the other winner is waited for";
            Ron(model, order[1]);
            ASSERT_EQ(model.GetPhase(), Phase::Finished) << "a pung cannot beat a win, so North is not waited for";
            EXPECT_EQ(model.Result()->winner, kSeat2);
            EXPECT_EQ(model.Result()->alsoWon, kEastToo);
            EXPECT_EQ(model.GetHand(kSeat2).CountConcealed(T("5p")), 1);
            EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T("5p")), 0);
            EXPECT_TRUE(model.LastClaimWindow()->beaten.empty());
            ExpectRestores(model);
        }
    }

    TEST(RiichiRonTest, APassOfTheSecondLeavesOneWinner) {
        HandModel model = FivePinWindow();
        Ron(model, kSeat2);
        ASSERT_TRUE(model.Pass(kSeat0).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->winner, kSeat2);
        EXPECT_EQ(model.Result()->alsoWon, (Array<bool, kSeatCount>{}));
    }

    TEST(RiichiRonTest, APungClaimedBesideThemIsBeaten) {
        HandModel model = FivePinWindow();
        ASSERT_TRUE(model.Claim(kSeat3, ClaimKind::Pung).has_value());
        Ron(model, kSeat0);
        Ron(model, kSeat2);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        const ClaimWindowResult& window = *model.LastClaimWindow();
        ASSERT_EQ(window.beaten.size(), 1u);
        EXPECT_EQ(window.beaten.front().seat, kSeat3);
        EXPECT_EQ(window.winner, kSeat2);
    }

    TEST(RiichiRonTest, EachWinnerIsPaidByTheGiverAndTheNearerOneTakesTheTable) {
        HandModel model = FivePinWindow(Settings(), 2, 1);
        Ron(model, kSeat0);
        Ron(model, kSeat2);
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.alsoWon, kEastToo);
        // 40 fu and 1 han each: 2000 to East, 1300 to West, which also takes the stick and the two honba.
        EXPECT_EQ(settlement.scores[kSeat0], 320);
        EXPECT_EQ(settlement.scores[kSeat2], 320);
        EXPECT_EQ(settlement.deltas, (SeatScores{2000, -3900, 2900, 0}));
        EXPECT_EQ(settlement.stakesLeft, 0);
    }

    TEST(RiichiRonTest, TwoSeatsRobOneKong) {
        HandModel model = RobbingWindow();
        Ron(model, kSeat2);
        Ron(model, kSeat0);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
        // East is the next seat after North.
        EXPECT_EQ(model.Result()->winner, kSeat0);
        EXPECT_EQ(model.Result()->alsoWon, (Array<bool, kSeatCount>{false, false, true, false}));
        // 40 fu and 2 han each.
        EXPECT_EQ(SettleHand(model).deltas, (SeatScores{3900, 0, 2600, -6500}));
        ExpectRestores(model);
    }

    TEST(RiichiRonTest, WithoutTheSwitchTheFartherSeatWinsAlone) {
        HandModel model = FivePinWindow(Settings(false));
        Ron(model, kSeat2);
        Ron(model, kSeat0);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->winner, kSeat0);
        EXPECT_EQ(model.Result()->alsoWon, (Array<bool, kSeatCount>{}));
        ASSERT_EQ(model.LastClaimWindow()->beaten.size(), 1u);
        EXPECT_EQ(model.LastClaimWindow()->beaten.front().seat, kSeat2);
    }

    TEST(RiichiRonTest, RestoreRefusesWinnersNoHandHas) {
        HandModel model = FivePinWindow();
        Ron(model, kSeat0);
        Ron(model, kSeat2);
        const auto refused = [&model](auto change) {
            HandState state = model.Capture();
            change(state);
            const auto restored = HandModel::Restore(state);
            return !restored.has_value() && restored.error().find("further winners") != String::npos;
        };
        EXPECT_TRUE(refused([](HandState& state) { state.settings.rules.allRonWin = false; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->alsoWon[state.result->winner] = true; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->alsoWon[state.result->from] = true; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->source = WinSource::SelfDraw; }));
        EXPECT_TRUE(refused([](HandState& state) {
            state.result->kind = ResultKind::Drawn;
            state.result->winner = kNoSeat;
        }));
    }

    TEST(RiichiRonTest, EastKeepsTheDealAsTheSecondWinner) {
        for (const bool eastWins : {true, false}) {
            FixedStart start;
            start.deal = MakeFixedDeal(RonSpec());
            start.scores.fill(25000);
            Match match;
            ASSERT_TRUE(match.Start(Settings(), 1, start).has_value());
            Discard(match.Hand(), "1p");
            PassAll(match.Hand());
            Discard(match.Hand(), "5p");
            Ron(match.Hand(), kSeat2);
            if (eastWins) {
                Ron(match.Hand(), kSeat0);
            } else {
                PassAll(match.Hand());
            }
            const auto settled = match.EndHand();
            ASSERT_TRUE(settled.has_value());
            EXPECT_EQ(settled->winner, kSeat2);
            EXPECT_EQ(match.East(), eastWins ? kSeat0 : kSeat1);
        }
    }

}  // namespace BECore::Mahjong::Tests
