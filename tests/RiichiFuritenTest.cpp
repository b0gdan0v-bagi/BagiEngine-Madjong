#include <Common/Require.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The switch `furiten`: when a seat may take no win from another seat's tile.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Waits on the 1m and the 4m.
        constexpr const char* kTwoSided = "2m 3m 4p 5p 6p 7p 8p 9p 2s 3s 4s 9s 9s";
        /// Waits on the 5s and the 6s, and can take either for a pung.
        constexpr const char* kTwoPairs = "2p 3p 4p 5p 6p 7p 7m 8m 9m 5s 5s 6s 6s";
        /// Waits on nothing and claims none of the 1m, the 4m and the dragons.
        constexpr const char* kNoWait1 = "5m 8m 9m 1p 3p 1s 5s 7s Ew Sw Ww Nw Rd";
        constexpr const char* kNoWait2 = "5m 8m 9m 1p 3p 1s 5s 7s Ew Sw Ww Nw Gd";
        constexpr const char* kNoWait3 = "5m 8m 9m 1p 3p 1s 5s 7s Ew Sw Ww Nw Wd";

        /// The classic, where a win needs no declaration.
        MahjongSettings Settings(bool furiten) {
            MahjongSettings settings;
            settings.rules.play.callingRequired = false;
            settings.rules.furiten = furiten;
            return settings;
        }

        FixedWallSpec Spec(const char* east, const char* live, const char* loose = "") {
            FixedWallSpec spec;
            spec.hands[0] = east;
            spec.hands[1] = kNoWait1;
            spec.hands[2] = kNoWait2;
            spec.hands[3] = kNoWait3;
            spec.live = live;
            spec.loose = loose;
            return spec;
        }

        HandModel Begin(const MahjongSettings& settings, const FixedWallSpec& spec) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// The current seat discards `tile`; a window stays open.
        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
        }

        bool ListsMahjong(const HandModel& model, Seat seat) {
            return Has(model.LegalActions(seat), HandAction::MakeClaim(ClaimKind::Mahjong));
        }

        const PlayerHand& East(const HandModel& model) {
            return model.GetHand(kSeat0);
        }

        String Refusal(HandState state) {
            const std::expected<HandModel, String> restored = HandModel::Restore(eastl::move(state));
            return restored.has_value() ? String() : restored.error();
        }

    }  // namespace

    // ----- the own discards -----

    TEST(RiichiFuritenTest, AnOwnDiscardAmongTheWaitsStopsEveryRonAndLeavesTheSelfDraw) {
        for (const bool furiten : {false, true}) {
            HandModel model = Begin(Settings(furiten), Spec(kTwoSided, "1m 4m Gd Wd 4m"));
            Discard(model, "1m");
            Discard(model, "4m");
            ASSERT_EQ(model.AwaitsClaim(kSeat0), !furiten);
            if (!furiten) {
                EXPECT_TRUE(ListsMahjong(model, kSeat0));
                EXPECT_TRUE(East(model).discardedKinds == TileCounts{});
                continue;
            }
            EXPECT_EQ(East(model).discardedKinds[T("1m").Id()], 1);
            ASSERT_TRUE(Lap(model, "Gd Wd"));
            const Vector<HandAction> actions = model.LegalActions(kSeat0);
            EXPECT_TRUE(Has(actions, HandAction::MakeDeclareWin()));
            EXPECT_TRUE(Has(actions, HandAction::MakeDiscard(T("4m"), true))) << "a hand in furiten may still declare";
        }
    }

    TEST(RiichiFuritenTest, ADiscardThatWasClaimedAwayCounts) {
        for (const bool furiten : {false, true}) {
            FixedWallSpec spec = Spec(kTwoSided, "1m");
            spec.hands[1] = "1m 1m 4m 1p 3p 1s 5s 7s Ew Sw Ww Nw Rd";
            HandModel model = Begin(Settings(furiten), spec);
            Discard(model, "1m");
            ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            ASSERT_TRUE(model.Discards().empty());
            Discard(model, "4m");
            EXPECT_EQ(model.AwaitsClaim(kSeat0), !furiten);
        }
    }

    // ----- a tile that goes by -----

    TEST(RiichiFuritenTest, APassedTileStopsARonUntilTheNextOwnDiscard) {
        for (const bool furiten : {false, true}) {
            HandModel model = Begin(Settings(furiten), Spec(kTwoSided, "Rd 4m 1m Gd Wd 1m"));
            Discard(model, "Rd");
            Discard(model, "4m");
            ASSERT_TRUE(ListsMahjong(model, kSeat0));
            EXPECT_FALSE(East(model).passedWin) << "nothing is marked while the window is open";
            ASSERT_TRUE(model.Pass(kSeat0).has_value());
            EXPECT_EQ(East(model).passedWin, furiten);
            Discard(model, "1m");
            ASSERT_EQ(model.AwaitsClaim(kSeat0), !furiten);
            if (!furiten) {
                continue;
            }
            Discard(model, "Gd");
            Discard(model, "Wd");
            EXPECT_FALSE(East(model).passedWin);
            Discard(model, "1m");
            EXPECT_TRUE(ListsMahjong(model, kSeat0));
        }
    }

    TEST(RiichiFuritenTest, APassedTileStopsEveryRonOfADeclaredHandButNoSelfDraw) {
        HandModel model = Begin(Settings(true), Spec(kTwoSided, "Rd 4m 1m Gd Wd 1m Gd Wd 4m"));
        Discard(model, "Rd", true);
        Discard(model, "4m");
        ASSERT_TRUE(model.Pass(kSeat0).has_value());
        ASSERT_TRUE(Lap(model, "1m Gd Wd"));
        EXPECT_TRUE(East(model).passedWin);
        ASSERT_TRUE(Lap(model, "1m Gd Wd"));
        EXPECT_TRUE(Has(model.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
    }

    TEST(RiichiFuritenTest, ATileWithNoYakuCounts) {
        MahjongSettings settings = RiichiSettings();
        settings.rules.furiten = true;
        // A closed hand of chows that waits on the 5s alone, which is no yaku by a discard.
        FixedWallSpec spec = Spec("1p 2p 3p 5p 6p 7p 7m 8m 9m 4s 6s 9s 9s", "Rd 8p");
        spec.hands[1] = "1m 4m 7m 1s 7s 5s Ew Sw Ww Nw Rd Wd Gd";
        spec.hands[2] = "1m 4m 7m 1s 7s 2p Ew Sw Ww Nw Rd Wd Gd";
        spec.hands[3] = "2m 8m 1s 6s 8s 1p 4p 7p Ew Sw Ww Nw Gd";
        HandModel model = Begin(settings, spec);
        Discard(model, "Rd");
        Discard(model, "5s");
        EXPECT_FALSE(model.AwaitsClaim(kSeat0));
        EXPECT_TRUE(East(model).passedWin);
    }

    TEST(RiichiFuritenTest, AClaimThatSkipsTheWinAndAPassedRobbedKongCount) {
        FixedWallSpec spec = Spec(kTwoSided, "Rd Gd 4m Wd Gd 9p 4m", "1m");
        spec.hands[1] = "4m 4m 9m 1p 3p 1s 5s 7s Ew Sw Ww Nw Rd";
        HandModel model = Begin(Settings(true), spec);
        Discard(model, "Rd");
        Discard(model, "Gd");
        Discard(model, "4m");
        // South's pung goes through only once East has passed its win.
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        ASSERT_TRUE(model.Pass(kSeat0).has_value());
        EXPECT_TRUE(East(model).passedWin);
        ASSERT_TRUE(Lap(model, "9m Wd Gd 9p"));
        EXPECT_FALSE(East(model).passedWin);

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("4m")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ASSERT_TRUE(model.Pass(kSeat0).has_value());
        EXPECT_TRUE(East(model).passedWin);
        Discard(model, "1m");
        EXPECT_FALSE(model.AwaitsClaim(kSeat0));
    }

    TEST(RiichiFuritenTest, AConcealedKongPassesThirteenOrphansThatOpenNoWindow) {
        // Under the classic an undeclared hand wins nothing, so no window opens for West.
        MahjongSettings settings;
        settings.rules.orphansRobConcealedKong = true;
        settings.rules.furiten = true;
        FixedWallSpec spec = Spec("9s 9s 9s 2m 3m 4m 5m 6m 7m 2s 3s 4s 5p", "9s", "2p");
        spec.hands[2] = "1m 9m 1p 9p 1s Ew Sw Ww Nw Rd Wd Gd Gd";
        HandModel model = Begin(settings, spec);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("9s")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_TRUE(model.GetHand(kSeat2).passedWin);
        EXPECT_FALSE(model.GetHand(kSeat1).passedWin);
    }

    TEST(RiichiFuritenTest, ASeatInTheWindowForAPungIsRefusedTheWin) {
        for (const bool furiten : {false, true}) {
            FixedWallSpec spec = Spec(kTwoPairs, "6s 5s");
            spec.hands[1] = "5m 8m 9m 1p 3p 1s 3s 7s Ew Sw Ww Nw Rd";
            spec.hands[2] = "5m 8m 9m 1p 3p 1s 3s 7s Ew Sw Ww Nw Gd";
            spec.hands[3] = "5m 8m 9m 1p 3p 1s 3s 7s Ew Sw Ww Nw Wd";
            HandModel model = Begin(Settings(furiten), spec);
            Discard(model, "6s");
            Discard(model, "5s");
            ASSERT_TRUE(model.AwaitsClaim(kSeat0));
            EXPECT_EQ(ListsMahjong(model, kSeat0), !furiten);
            if (!furiten) {
                continue;
            }
            HandModel copy = model;
            EXPECT_EQ(Error(copy.Claim(kSeat0, ClaimKind::Mahjong)), HandError::Furiten);
            EXPECT_EQ(Snapshot(copy), Snapshot(model));
            ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Pung).has_value());
            EXPECT_TRUE(East(model).passedWin) << "the pung was taken instead of the win";
            Discard(model, "6s");
            EXPECT_FALSE(East(model).passedWin);
        }
    }

    // ----- what the others see -----

    TEST(RiichiFuritenTest, AnotherSeatsPassedTileIsInNoView) {
        // An undeclared hand wins nothing here and West cannot chow from East: its wait goes by with no window.
        MahjongSettings settings;
        settings.rules.play.callingRequired = true;
        settings.rules.furiten = true;
        Vector<TableView> east;
        Vector<TableView> north;
        for (const bool waits : {false, true}) {
            FixedWallSpec spec = Spec(kNoWait1, "4m");
            spec.hands[2] = waits ? kTwoSided : kNoWait2;
            HandModel model = Begin(settings, spec);
            Discard(model, "4m");
            EXPECT_EQ(model.GetHand(kSeat2).passedWin, waits);
            east.push_back(MakeTableView(model, kSeat0));
            north.push_back(MakeTableView(model, kSeat3));
        }
        EXPECT_TRUE(SameTableView(east[0], east[1]));
        EXPECT_TRUE(SameTableView(north[0], north[1]));
    }

    // ----- restore -----

    TEST(RiichiFuritenTest, TheRecordIsRestoredAndRefusedWhereNoPlayMakesIt) {
        HandModel model = Begin(Settings(true), Spec(kTwoSided, "Rd 4m"));
        Discard(model, "Rd");
        Discard(model, "4m");
        ASSERT_TRUE(model.Pass(kSeat0).has_value());

        const HandModel restored = BECore::Tests::Require(HandModel::Restore(model.Capture()));
        EXPECT_TRUE(restored.GetHand(kSeat0) == East(model));
        EXPECT_TRUE(East(restored).passedWin);
        EXPECT_EQ(East(restored).discardedKinds[T("Rd").Id()], 1);

        HandState state = model.Capture();
        state.settings.rules.furiten = false;
        EXPECT_NE(Refusal(state).find("record of furiten"), String::npos) << Refusal(state).c_str();
        state = model.Capture();
        state.hands[kSeat0].discardedKinds[T("Rd").Id()] = kCopiesPerTile + 1;
        EXPECT_NE(Refusal(state).find("more copies"), String::npos) << Refusal(state).c_str();
    }

}  // namespace BECore::Mahjong::Tests
