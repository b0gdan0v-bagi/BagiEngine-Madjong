#include <Common/Require.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Match.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// When the calling hand may be declared: the switches `closedCalling` and `callingStake`, each on and off.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kStake = 1000;

        MahjongSettings Settings(bool closed, int stake = 0) {
            MahjongSettings settings;
            settings.rules.closedCalling = closed;
            settings.rules.callingStake = stake;
            return settings;
        }

        HandModel Begin(const MahjongSettings& settings, const FixedWallSpec& spec, const Array<bool, kSeatCount>& shortOfStake = {}) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East, shortOfStake).has_value());
            return model;
        }

        /// East draws the Gd and waits on the 7m once it is gone again.
        FixedWallSpec WaitingSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
            spec.hands[1] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "1m 4m 5p 8p 9p 9s 9s Sw Ww Nw Rd Wd 1s";
            spec.live = "Gd";
            return spec;
        }

        /// South takes East's 5p for a pung and then waits on 6s and 9s once a 9s is gone.
        FixedWallSpec OpenHandSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "5p 1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd";
            spec.hands[1] = "5p 5p 1m 2m 3m 4s 5s 6s 7s 8s 9s Ew Ew";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.live = "9m";
            return spec;
        }

        /// East draws the second Ew, makes a concealed kong of 1p and waits on the 7m once the loose tile is gone.
        FixedWallSpec KongAndWaitSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 1p 1p 1p 2s 3s 4s 5s 6s 7s 8m 9m Ew";
            spec.hands[1] = "1m 4m 7m 3p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[2] = "1m 4m 7m 3p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "1m 4m 5p 8p 9p 9s 9s Sw Ww Nw Rd Wd 1s";
            spec.live = "Ew";
            spec.loose = "Gd";
            return spec;
        }

        /// Whether the declaring discard of `tile` is listed for the current seat, and that `Discard` answers the same.
        bool MayDeclareWith(const HandModel& model, const char* tile) {
            const Seat seat = model.CurrentSeat();
            const bool listed = Has(model.LegalActions(seat), HandAction::MakeDiscard(T(tile), true));
            HandModel copy = model;
            const HandStatus status = copy.Discard(seat, T(tile), true);
            EXPECT_EQ(status.has_value(), listed) << tile;
            if (!listed) {
                EXPECT_EQ(Error(status), HandError::CannotDeclare) << tile;
                EXPECT_EQ(Snapshot(copy), Snapshot(model)) << tile;
            }
            return listed;
        }

        /// The waiting hand of East under a stake, East short of it.
        HandModel ShortEast() {
            return Begin(Settings(false, kStake), WaitingSpec(), {true, false, false, false});
        }

    }  // namespace

    TEST(RiichiDeclareTest, AnOpenHandIsNotDeclaredUnderTheSwitch) {
        for (const bool closed : {false, true}) {
            HandModel model = Begin(Settings(closed), OpenHandSpec());
            ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            EXPECT_EQ(MayDeclareWith(model, "9s"), !closed);
        }
    }

    TEST(RiichiDeclareTest, AConcealedKongLeavesTheHandClosed) {
        for (const bool closed : {false, true}) {
            HandModel model = Begin(Settings(closed), KongAndWaitSpec());
            ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("1p")).has_value());
            ASSERT_EQ(model.GetPhase(), Phase::Discard);
            EXPECT_TRUE(MayDeclareWith(model, "Gd")) << closed;
        }
    }

    TEST(RiichiDeclareTest, AnEmptyLiveWallLeavesNothingToDeclareForUnderTheSwitch) {
        FixedWallSpec spec = WaitingSpec();
        spec.liveAfterDeal = 1;
        for (const bool closed : {false, true}) {
            const HandModel model = Begin(Settings(closed), spec);
            ASSERT_EQ(model.GetWall().LiveCount(), 0u);
            EXPECT_EQ(MayDeclareWith(model, "Gd"), !closed);
        }
        EXPECT_TRUE(MayDeclareWith(Begin(Settings(true), WaitingSpec()), "Gd"));
    }

    TEST(RiichiDeclareTest, ASeatShortOfTheStakeCannotDeclare) {
        EXPECT_FALSE(MayDeclareWith(ShortEast(), "Gd"));
        EXPECT_TRUE(MayDeclareWith(Begin(Settings(false, kStake), WaitingSpec(), {false, true, true, true}), "Gd"));
        // Rules with no stake drop what `Begin` is told.
        const HandModel free = Begin(Settings(false), WaitingSpec(), {true, false, false, false});
        EXPECT_FALSE(free.ShortOfStake()[kSeat0]);
        EXPECT_TRUE(MayDeclareWith(free, "Gd"));
    }

    TEST(RiichiDeclareTest, AHandShortOfTheStakeIsRestoredAndSampled) {
        const HandModel model = ShortEast();
        const HandModel restored = BECore::Tests::Require(HandModel::Restore(model.Capture()));
        EXPECT_EQ(restored.ShortOfStake(), model.ShortOfStake());
        EXPECT_EQ(restored.LegalActions(kSeat0), model.LegalActions(kSeat0));

        const TableView view = MakeTableView(model, kSeat0);
        EXPECT_TRUE(view.shortOfStake[kSeat0]);
        MahjongRng rng(3);
        const Optional<HandModel> world = SampleWorld(view, rng);
        ASSERT_TRUE(world.has_value());
        EXPECT_TRUE(SameTableView(view, MakeTableView(*world, kSeat0), {.moves = true}));
    }

    TEST(RiichiDeclareTest, AStateNoDeclarationCouldReachIsRefused) {
        HandState unasked = Begin(Settings(false), WaitingSpec()).Capture();
        unasked.shortOfStake[kSeat2] = true;
        const std::expected<HandModel, String> first = HandModel::Restore(eastl::move(unasked));
        ASSERT_FALSE(first.has_value());
        EXPECT_NE(first.error().find("a stake the rules do not ask"), String::npos) << first.error().c_str();

        HandModel model = Begin(Settings(false, kStake), WaitingSpec());
        ASSERT_TRUE(model.Discard(kSeat0, T("Gd"), true).has_value());
        HandState declared = model.Capture();
        declared.shortOfStake[kSeat0] = true;
        const std::expected<HandModel, String> second = HandModel::Restore(eastl::move(declared));
        ASSERT_FALSE(second.has_value());
        EXPECT_NE(second.error().find("short of the stake"), String::npos) << second.error().c_str();
    }

    TEST(RiichiDeclareTest, APositionTellsTheHandWhoCannotPay) {
        FixedStart state = MakeSamplePosition(kSeat0, 0, WaitingSpec());
        state.scores = {kStake - 1, kStake, kStake + 1, -kStake};
        Match match;
        ASSERT_TRUE(match.Start(Settings(false, kStake), 7, state).has_value());
        EXPECT_EQ(match.Hand().ShortOfStake(), (Array<bool, kSeatCount>{true, false, false, true}));
        EXPECT_FALSE(MayDeclareWith(match.Hand(), "Gd"));

        ASSERT_TRUE(match.Start(Settings(false), 7, state).has_value());
        EXPECT_EQ(match.Hand().ShortOfStake(), (Array<bool, kSeatCount>{}));
    }

    TEST(RiichiDeclareTest, TheNextDealSeesTheScoresAfterTheSettlement) {
        MahjongSettings settings = Settings(false, kStake);
        settings.startingScore = kStake;
        Match match;
        ASSERT_TRUE(match.Start(settings, 11).has_value());
        EXPECT_EQ(match.Hand().ShortOfStake(), (Array<bool, kSeatCount>{}));

        // The seat that deals next pays one point to another.
        const Seat payer = NextSeat(match.East());
        HandSettlement settlement;
        settlement.kind = ResultKind::Win;
        settlement.winner = NextSeat(payer);
        settlement.deltas[payer] = -1;
        settlement.deltas[settlement.winner] = 1;
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());

        ASSERT_EQ(match.East(), payer);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(match.Hand().ShortOfStake()[seat], seat == payer) << seat;
        }
        // The answer comes before the wait is looked at, so any tile of the dealt hand gets it.
        EXPECT_EQ(Error(match.Hand().Discard(payer, match.Hand().GetHand(payer).concealed.front(), true)), HandError::CannotDeclare);
    }

    TEST(RiichiDeclareTest, TheStakeIsBounded) {
        EXPECT_TRUE(IsPlayable(Settings(true, kMaxRulePoints).rules));
        EXPECT_FALSE(IsPlayable(Settings(true, kMaxRulePoints + 1).rules));
        EXPECT_FALSE(IsPlayable(Settings(true, -1).rules));
    }

}  // namespace BECore::Mahjong::Tests
