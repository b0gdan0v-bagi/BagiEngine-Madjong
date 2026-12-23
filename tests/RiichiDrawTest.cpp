#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// What a drawn wall moves: tenpai payments and nagashi mangan.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kDrawPool = 3000;
        constexpr int kNagashiScore = 2000;

        MahjongSettings Settings() {
            MahjongSettings settings = RiichiSettings();
            settings.rules.drawPool = kDrawPool;
            settings.rules.nagashiScore = kNagashiScore;
            settings.rules.honbaPayment = 100;
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = Settings(), int honba = 0, int tableStakes = 0) {
            HandModel model;
            const WallShape shape = WallShapeOf(settings.rules);
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, shape), MakeSeatWinds(kSeat0), Wind::East, {}, honba, tableStakes).has_value());
            return model;
        }

        /// The quiet table with `live` as the whole live wall.
        FixedWallSpec LiveSpec(const char* live, int count) {
            FixedWallSpec spec = QuietSpec();
            spec.live = live;
            spec.liveAfterDeal = count;
            return spec;
        }

        /// Each seat discards what `tiles` names, one after another, to the end of the hand.
        void PlayOut(HandModel& model, const char* tiles) {
            for (const Tile tile : BECore::Tests::Require(ParseTiles(tiles))) {
                ASSERT_TRUE(model.Discard(model.CurrentSeat(), tile).has_value()) << tiles;
            }
            ASSERT_EQ(model.GetPhase(), Phase::Finished) << tiles;
        }

        /// The first `waiting` seats hold a waiting hand, the others a quiet one; East draws a 7s, discards it and the hand is drawn.
        HandModel DrawnWith(int waiting) {
            static constexpr Array<const char*, kSeatCount> kWaiting = {"1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew", "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 1s 2s 3s", "2m 3m 4m 5m 6m 7m 9s 9s Ww Ww Rd Rd Rd",
                                                                        "1m 1m 1m 8s 8s 8s 9p 9p 9p 2p 2p 6m 7m"};
            FixedWallSpec spec = LiveSpec("7s", 1);
            for (Seat seat = 0; seat < waiting; ++seat) {
                spec.hands[seat] = kWaiting[seat];
            }
            HandModel model = Begin(spec);
            PlayOut(model, "7s");
            return model;
        }

    }  // namespace

    TEST(RiichiDrawTest, TheSeatsThatDoNotWaitPayThoseThatDo) {
        const Array<SeatScores, kSeatCount + 1> expected = {
            SeatScores{}, SeatScores{3000, -1000, -1000, -1000}, SeatScores{1500, 1500, -1500, -1500}, SeatScores{1000, 1000, 1000, -3000}, SeatScores{},
        };
        for (int waiting = 0; waiting <= kSeatCount; ++waiting) {
            const HandSettlement settlement = SettleHand(DrawnWith(waiting));
            EXPECT_EQ(settlement.kind, ResultKind::Drawn) << waiting;
            EXPECT_EQ(settlement.deltas, expected[waiting]) << waiting;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(settlement.waiting[seat], seat < waiting) << waiting << " seat " << seat;
            }
        }
    }

    TEST(RiichiDrawTest, NagashiOfEast) {
        HandModel model = Begin(LiveSpec("Rd 5s 5p 5m", 4));
        PlayOut(model, "Rd 5s 5p 5m");
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.nagashi, (Array<bool, kSeatCount>{true, false, false, false}));
        EXPECT_EQ(settlement.deltas, (SeatScores{12000, -4000, -4000, -4000}));
        EXPECT_EQ(settlement.kind, ResultKind::Drawn);
        EXPECT_EQ(settlement.winner, kNoSeat);
    }

    TEST(RiichiDrawTest, NagashiOfAnotherSeatReplacesTheTenpaiPaymentsAndTakesNothingFromTheTable) {
        FixedWallSpec spec = LiveSpec("6p Rd 5p 5m", 4);
        spec.hands[kSeat0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
        HandModel model = Begin(spec, Settings(), 2, 1);
        PlayOut(model, "6p Rd 5p 5m");
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.waiting, (Array<bool, kSeatCount>{true, false, false, false}));
        EXPECT_EQ(settlement.deltas, (SeatScores{-4000, 8000, -2000, -2000}));
        EXPECT_EQ(settlement.stakesLeft, 1);
    }

    TEST(RiichiDrawTest, TwoSeatsAreBothPaid) {
        HandModel model = Begin(LiveSpec("Rd Gd 5p 5m", 4));
        PlayOut(model, "Rd Gd 5p 5m");
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.nagashi, (Array<bool, kSeatCount>{true, true, false, false}));
        EXPECT_EQ(settlement.deltas, (SeatScores{8000, 4000, -6000, -6000}));
    }

    TEST(RiichiDrawTest, AClaimedTileSpoilsNagashiAndAClaimOfTheSeatDoesNot) {
        FixedWallSpec spec = LiveSpec("Rd 5p 5m", 3);
        spec.hands[kSeat1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Rd Nw Ew";
        HandModel model = Begin(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        PlayOut(model, "Nw 5p 5m");
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.nagashi, (Array<bool, kSeatCount>{false, true, false, false}));
        EXPECT_EQ(settlement.deltas, (SeatScores{-4000, 8000, -2000, -2000}));
    }

    TEST(RiichiDrawTest, TheClassicSettlesADrawnHandWithZeros) {
        HandModel model = Begin(LiveSpec("Rd", 1), MahjongSettings{});
        PlayOut(model, "Rd");
        const HandSettlement settlement = SettleHand(model);
        EXPECT_EQ(settlement.deltas, (SeatScores{}));
        EXPECT_EQ(settlement.waiting, (Array<bool, kSeatCount>{}));
        EXPECT_EQ(settlement.nagashi, (Array<bool, kSeatCount>{}));
    }

}  // namespace BECore::Mahjong::Tests
