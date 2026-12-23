#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/StringsTestSupport.h>

/// Pao: the seat that fed the third dragon set or the fourth wind set pays for the yakuman.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kHonbaPayment = 100;

        MahjongSettings Settings(bool liability = true) {
            MahjongSettings settings = RiichiSettings();
            settings.rules.liability = liability;
            settings.rules.honbaPayment = kHonbaPayment;
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec, int honba = 0, const MahjongSettings& settings = Settings()) {
            HandModel model;
            const WallShape shape = WallShapeOf(settings.rules);
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, shape), MakeSeatWinds(kSeat0), Wind::East, {}, honba).has_value());
            return model;
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// The current seat discards `tile` and `claimer` takes it for a pung.
        void Feed(HandModel& model, Seat claimer, const char* tile) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
            ASSERT_TRUE(model.Claim(claimer, ClaimKind::Pung).has_value()) << tile;
        }

        /// East holds two of each dragon; West, South and North hold none of them, no pair and no two neighbours of a suit.
        FixedWallSpec DragonsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Wd Wd Gd Gd 2p 3p 5s 5s 8m 9m Nw";
            spec.hands[1] = kQuiet1East;
            spec.hands[2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Ew";
            spec.hands[3] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Ew";
            return spec;
        }

        /// East takes a dragon from South, from West and then from North, and waits on the 1p and the 4p; South is to draw next.
        /// `later` is the live wall after that.
        HandModel ThreeDragons(int honba, const String& later, const MahjongSettings& settings = Settings()) {
            FixedWallSpec spec = DragonsSpec();
            spec.live = Format("1s Rd 1m Wd 6s 7s Gd {}", later);
            HandModel model = Begin(spec, honba, settings);
            Discard(model, "1s");
            Feed(model, kSeat0, "Rd");
            Discard(model, "8m");
            Discard(model, "1m");
            Feed(model, kSeat0, "Wd");
            Discard(model, "9m");
            Discard(model, "6s");
            Discard(model, "7s");
            Feed(model, kSeat0, "Gd");
            Discard(model, "Nw");
            return model;
        }

        SeatScores Deltas(const HandModel& model) {
            EXPECT_EQ(model.GetPhase(), Phase::Finished);
            return SettleHand(model).deltas;
        }

    }  // namespace

    TEST(RiichiPaoTest, ASelfDrawOfBigThreeDragonsIsPaidByTheFeederAlone) {
        for (const int honba : {0, 2}) {
            HandModel model = ThreeDragons(honba, "1m 6s 7s 4p");
            Discard(model, "1m");
            Discard(model, "6s");
            Discard(model, "7s");
            ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
            const int paid = 48000 + 3 * honba * kHonbaPayment;
            EXPECT_EQ(Deltas(model), (SeatScores{paid, 0, 0, -paid})) << honba;
        }
    }

    TEST(RiichiPaoTest, ADiscardOfAThirdSeatIsSharedWithTheFeederWhoPaysTheHonba) {
        for (const int honba : {0, 2}) {
            HandModel model = ThreeDragons(honba, "4p");
            ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
            ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
            const int sticks = 3 * honba * kHonbaPayment;
            EXPECT_EQ(Deltas(model), (SeatScores{48000 + sticks, -24000, 0, -24000 - sticks})) << honba;
        }
    }

    TEST(RiichiPaoTest, TheScreenShowsAllTheWinnerTakesWhoeverPaysIt) {
        HandModel model = ThreeDragons(2, "4p");
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        const HandSettlement settlement = SettleHand(model);
        const ScoreTable table = FormatScoreTable(ShippedWords(), settlement, *model.Result(), SeatScores{}, kAllComputers, &model.GetHand(kSeat0), Settings());
        EXPECT_STREQ(table.summary.c_str(), "Winning tile 4 Dots: Yakuman, 48000 points");
        EXPECT_STREQ(table.rows[kSeat0].hand.c_str(), "48000") << "no honba in the points of the hand";
        EXPECT_STREQ(table.rows[kSeat0].change.c_str(), "+48600");
    }

    TEST(RiichiPaoTest, ADiscardOfTheFeederIsPaidByItAlone) {
        HandModel model = ThreeDragons(2, "1m 6s 4p");
        Discard(model, "1m");
        Discard(model, "6s");
        ASSERT_TRUE(model.Discard(kSeat3, T("4p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Deltas(model), (SeatScores{48600, 0, 0, -48600}));
    }

    TEST(RiichiPaoTest, WithoutTheSwitchTheHandIsPaidAsAnyOther) {
        HandModel model = ThreeDragons(0, "4p", Settings(false));
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Deltas(model), (SeatScores{48000, -48000, 0, 0}));
    }

    TEST(RiichiPaoTest, APungUpgradedLaterStillNamesItsFeeder) {
        FixedWallSpec spec = DragonsSpec();
        spec.live = "1s Rd 1m Wd 6s 7s Gd 1m 6s 7s Gd 4p";
        spec.loose = "8s";
        HandModel model = Begin(spec);
        Discard(model, "1s");
        Feed(model, kSeat0, "Rd");
        Discard(model, "8m");
        Discard(model, "1m");
        Feed(model, kSeat0, "Wd");
        Discard(model, "9m");
        Discard(model, "6s");
        Discard(model, "7s");
        Feed(model, kSeat0, "Gd");
        Discard(model, "Nw");
        Discard(model, "1m");
        Discard(model, "6s");
        Discard(model, "7s");
        ASSERT_TRUE(model.UpgradeKong(kSeat0, T("Gd")).has_value());
        Discard(model, "8s");
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Deltas(model), (SeatScores{48000, -24000, 0, -24000}));
    }

    TEST(RiichiPaoTest, AThirdSetOfAConcealedKongMakesNobodyLiable) {
        FixedWallSpec spec = DragonsSpec();
        spec.hands[0] = "Rd Rd Wd Wd Gd Gd Gd 2p 3p 5s 5s 8m 9m";
        spec.live = "1s Rd 1m Wd 6s 7s 1p Gd 4p";
        spec.loose = "8s";
        HandModel model = Begin(spec);
        Discard(model, "1s");
        Feed(model, kSeat0, "Rd");
        Discard(model, "8m");
        Discard(model, "1m");
        Feed(model, kSeat0, "Wd");
        Discard(model, "9m");
        Discard(model, "6s");
        Discard(model, "7s");
        Discard(model, "1p");
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("Gd")).has_value());
        Discard(model, "8s");
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Deltas(model), (SeatScores{48000, -48000, 0, 0}));
    }

    TEST(RiichiPaoTest, TheFourthWindSetNamesItsFeeder) {
        FixedWallSpec spec;
        spec.hands[0] = "Ew Ew Sw Sw Ww Ww Nw Nw 5p 1s 9s 1m 9m";
        spec.hands[1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Rd Wd Wd";
        spec.hands[2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Rd Rd Gd Gd";
        spec.hands[3] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Wd Wd Gd Gd";
        spec.live = "7s Sw 1p Ww 4p 7p Nw 7m Ew 4s 4m 8s 5p";
        HandModel model = Begin(spec);
        Discard(model, "7s");
        Feed(model, kSeat0, "Sw");
        Discard(model, "1s");
        Discard(model, "1p");
        Feed(model, kSeat0, "Ww");
        Discard(model, "9s");
        Discard(model, "4p");
        Discard(model, "7p");
        Feed(model, kSeat0, "Nw");
        Discard(model, "1m");
        Discard(model, "7m");
        // West gives the fourth wind.
        Feed(model, kSeat0, "Ew");
        Discard(model, "9m");
        Discard(model, "4s");
        Discard(model, "4m");
        Discard(model, "8s");
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(Deltas(model), (SeatScores{48000, 0, -48000, 0}));
    }

    TEST(RiichiPaoTest, AnotherSeatThanEastWinsAndEastFedIt) {
        // South holds the dragons, and East discards each of them.
        FixedWallSpec spec = DragonsSpec();
        spec.hands[0] = kQuiet1East;
        spec.hands[1] = "Rd Rd Wd Wd Gd Gd 2p 3p 5s 5s 8m 9m Nw";
        const auto threeDragons = [&spec](const char* live) {
            spec.live = live;
            HandModel model = Begin(spec);
            Feed(model, kSeat1, "Rd");
            Discard(model, "8m");
            Discard(model, "1m");
            Discard(model, "1s");
            Feed(model, kSeat1, "Wd");
            Discard(model, "9m");
            Discard(model, "6s");
            Discard(model, "7s");
            Feed(model, kSeat1, "Gd");
            Discard(model, "Nw");
            return model;
        };

        HandModel drawn = threeDragons("Rd 1m 1s Wd 6s 7s Gd 7p 8s 4s 4p");
        Discard(drawn, "7p");
        Discard(drawn, "8s");
        Discard(drawn, "4s");
        ASSERT_TRUE(drawn.DeclareWin(kSeat1).has_value());
        EXPECT_EQ(Deltas(drawn), (SeatScores{-32000, 32000, 0, 0}));

        HandModel given = threeDragons("Rd 1m 1s Wd 6s 7s Gd 4p");
        ASSERT_TRUE(given.Discard(kSeat2, T("4p")).has_value());
        ASSERT_TRUE(given.Claim(kSeat1, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Deltas(given), (SeatScores{-16000, 32000, -16000, 0}));
    }

}  // namespace BECore::Mahjong::Tests
