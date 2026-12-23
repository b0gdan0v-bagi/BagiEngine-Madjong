#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

namespace BECore::Mahjong::Tests {

    // The hands of the other three seats (`kQuiet2` and `kQuiet3` are in `HandTestSupport.h`). They hold no pair and no two suit tiles
    // near each other, so no discard of a quiet seat (or of a draw listed in a test) opens a claim window; honours are single in each hand.
    inline constexpr const char* kQuiet1 = "2p 5p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";

    /// East holds `east` (13 tiles), the others the quiet hands; `live` is the start of the live wall.
    inline FixedWallSpec SpecOf(const char* east, const String& live) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = east;
        spec.hands[kSeat1] = kQuiet1;
        spec.hands[kSeat2] = kQuiet2;
        spec.hands[kSeat3] = kQuiet3;
        spec.live = live;
        return spec;
    }

    /// East holds three east winds, `live` is the start of the live wall. Seats 2 and 3 hold no south wind, so a test may give East
    /// all four of them.
    inline FixedWallSpec KongTableSpec(const String& live = {}) {
        FixedWallSpec spec = SpecOf("Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd", live);
        spec.hands[kSeat2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Ww Nw Rd Wd";
        spec.hands[kSeat3] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Ww Nw Rd Gd";
        return spec;
    }

    /// East draws the fourth east wind at once and can declare the concealed kong; the loose tiles are `8p 4s`.
    inline FixedWallSpec ConcealedKongSpec() {
        FixedWallSpec spec = KongTableSpec("Ew");
        spec.loose = "8p 4s";
        return spec;
    }

    // 123s 456s 789m 5p 6p and a pair of east winds: waits on 4p and 7p.
    inline constexpr const char* kTwoSidedWait = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p Ew Ew";

    // East waits on the red dragon (123p 456s 789m and three east winds). On that live wall it draws the 9p first and the red dragon
    // as its second draw.
    inline constexpr const char* kRedDragonHand = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
    inline constexpr const char* kRedDragonLive = "9p Wd Gd Nw Rd";

    /// East has declared `kRedDragonHand` with its discard of the 9p and has drawn the red dragon, which wins.
    inline HandModel RedDragonWinModel() {
        HandModel model = MakeModel(SpecOf(kRedDragonHand, kRedDragonLive));
        EXPECT_TRUE(Lap(model, "9p Wd Gd Nw", {kSeat0}));
        return model;
    }

    /// East has declared the waiting `hand` (it draws a green dragon on its first turn and discards it) and has drawn `fourth`.
    inline HandModel DeclaredPungModel(const char* hand, const char* fourth) {
        HandModel model = MakeModel(SpecOf(hand, Format("Gd Wd Gd Nw {}", fourth)));
        EXPECT_TRUE(Lap(model, "Gd Wd Gd Nw", {kSeat0}));
        return model;
    }

    // The window seat 1 (South) is asked in: East throws at it, and seats 2 and 3 hold no wind and claim nothing the cases look at.
    inline constexpr const char* kSouthWindowEast = "1p 4p 7p 1s 4s 7s 1m 4m 7m 2m 5m 8m 9s";
    inline constexpr const char* kSouthWindowOther2 = "2p 5p 8p 2s 5s 8s 3m 6m 9m Gd Wd 9p 8m";
    inline constexpr const char* kSouthWindowOther3 = "3p 6p 9p 3s 6s 9s 4m 7m Gd Wd 2m 7p 8s";
    // A hand of seat 1 short of its pair: four partial sets (3p 4p, 6p 7p, 3s 4s, 6s 7s) and three single tiles. With a pair it is 3 from
    // a win, and a pung of that pair leaves it 3 away (the partial sets beyond the sets still needed count for nothing).
    inline constexpr const char* kPartials = "3p 4p 6p 7p 3s 4s 6s 7s 1m 9m Nw";

    /// The table of that window: seat 1 holds `seat1`, `live` is the start of the live wall.
    inline FixedWallSpec SouthWindowSpec(const String& seat1, const String& live, const char* seat2 = kSouthWindowOther2) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = kSouthWindowEast;
        spec.hands[kSeat1] = seat1;
        spec.hands[kSeat2] = seat2;
        spec.hands[kSeat3] = kSouthWindowOther3;
        spec.live = live;
        return spec;
    }

    /// East has thrown `discard`, the only tile of the live wall, and the claim window is open.
    inline HandModel SouthWindowModel(const String& seat1, const char* discard, Wind roundWind = Wind::East, const char* seat2 = kSouthWindowOther2) {
        HandModel model = MakeModel(SouthWindowSpec(seat1, discard, seat2), kSeat0, roundWind);
        EXPECT_TRUE(model.Discard(kSeat0, T(discard)).has_value());
        EXPECT_EQ(model.GetPhase(), Phase::Claim);
        return model;
    }

    /**
     * Seat 1 (`seat1`, two 5p among its tiles) is to act with an open pung of 5p and the fourth 5p drawn: East discards a 5p, seat 1 claims
     * the pung, a lap of discards goes round and seat 1 draws the fifth tile of the wall. Seats 2 and 3 hold `seat2` and `seat3`.
     */
    inline FixedWallSpec OpenPungSpec(const char* seat1, const char* seat2 = kQuiet2, const char* seat3 = kQuiet3) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd";
        spec.hands[kSeat1] = seat1;
        spec.hands[kSeat2] = seat2;
        spec.hands[kSeat3] = seat3;
        spec.live = "5p Rd Gd Wd 5p";
        spec.loose = "9m 9s";
        return spec;
    }

    /**
     * The claim and the lap of `OpenPungSpec` played on `spec`, which may go on past the fifth live tile. The seats in `declaring`
     * declare the calling hand in that lap (the hand has to be waiting).
     */
    inline HandModel PlayOpenPung(const FixedWallSpec& spec, std::initializer_list<Seat> declaring = {}) {
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        EXPECT_EQ(model.GetPhase(), Phase::Claim);
        EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        EXPECT_TRUE(Lap(model, "Wd Rd Gd Wd", declaring));
        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        return model;
    }

    /// `OpenPungSpec` played to the draw of seat 1. The seats in `declaring` declare the calling hand in the lap (the hand has to be
    /// waiting).
    inline HandModel OpenPungModel(const char* seat1, const char* seat2 = kQuiet2, const char* seat3 = kQuiet3, std::initializer_list<Seat> declaring = {}) {
        return PlayOpenPung(OpenPungSpec(seat1, seat2, seat3), declaring);
    }

    // Seat 1 holds two 5p and pungs the 5p of East, then draws the fourth. Seats 2 and 3 wait on the 5p (so seat 2 can rob the kong once it
    // has declared).
    inline constexpr const char* kSeat1Hand = "5p 5p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
    inline constexpr const char* kSeat2Waits = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Ew Ew";
    inline constexpr const char* kSeat3Waits = "4p 6p 1m 2m 3m 4s 5s 6s 7m 8m 9m Ww Ww";

    /// Seat 1 is to act with the fourth 5p drawn and an open pung of 5p laid; the seats in `declaring` have declared.
    inline HandModel UpgradeModel(std::initializer_list<Seat> declaring = {}) {
        return OpenPungModel(kSeat1Hand, kSeat2Waits, kSeat3Waits, declaring);
    }

    /// What `SameTableView` leaves out of the comparison.
    struct ViewIgnores {
        /// `discardedKinds` and `passedKinds` of every seat: a view of a sampled world has no moves.
        bool moves = false;
        /// `visible`: the oracle view of the arena counts other copies.
        bool visible = false;
    };

    /**
     * Whether two views are equal in every member, the failure naming the first one that differs. The named options are cleared in
     * copies of both views and `TableView::operator==` is the last judge, so a member added to `TableView` is compared whatever the
     * options say; the names below are only the message ("a member the helper does not name" when `==` fails and none matched).
     */
    inline ::testing::AssertionResult SameTableView(const TableView& a, const TableView& b, ViewIgnores ignores = {}) {
        TableView x = a;
        TableView y = b;
        for (TableView* view : {&x, &y}) {
            if (ignores.moves) {
                for (PublicSeat& seat : view->seats) {
                    seat.discardedKinds = TileCounts{};
                    seat.passedKinds = TileCounts{};
                }
            }
            if (ignores.visible) {
                view->visible = TileCounts{};
            }
        }
        if (x == y) {
            return ::testing::AssertionSuccess();
        }
        const auto differs = [](const String& what) { return ::testing::AssertionFailure() << "the views differ in " << what.c_str(); };
        if (x.seat != y.seat) {
            return differs(Format("seat ({} against {})", x.seat, y.seat));
        }
        if (x.phase != y.phase) {
            return differs(Format("phase ({} against {})", Name(x.phase), Name(y.phase)));
        }
        if (x.currentSeat != y.currentSeat) {
            return differs(Format("currentSeat ({} against {})", x.currentSeat, y.currentSeat));
        }
        if (x.pendingTile != y.pendingTile) {
            return differs("pendingTile");
        }
        if (x.seatWind != y.seatWind || x.roundWind != y.roundWind) {
            return differs("the winds");
        }
        if (x.own.concealed != y.own.concealed) {
            return differs("own concealed");
        }
        if (x.own.melds != y.own.melds) {
            return differs("own melds");
        }
        if (x.own.bonus != y.own.bonus) {
            return differs("own bonus");
        }
        if (x.drawnTile != y.drawnTile) {
            return differs("drawnTile");
        }
        if (x.own.callingDeclared != y.own.callingDeclared || x.own.callingAtDiscardCount != y.own.callingAtDiscardCount || x.own.discardCount != y.own.discardCount) {
            return differs("own calling or discard count");
        }
        if (x.own.discardedKinds != y.own.discardedKinds || x.own.passedWin != y.own.passedWin) {
            return differs("own record of furiten");
        }
        if (x.barredDiscards != y.barredDiscards) {
            return differs("barredDiscards");
        }
        if (x.redVisible != y.redVisible) {
            return differs("redVisible");
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PublicSeat& left = x.seats[seat];
            const PublicSeat& right = y.seats[seat];
            if (left.openMelds != right.openMelds) {
                return differs(Format("seat {} open melds", seat));
            }
            if (left.concealedKongs != right.concealedKongs) {
                return differs(Format("seat {} concealedKongs", seat));
            }
            if (left.shownKongs != right.shownKongs) {
                return differs(Format("seat {} shownKongs", seat));
            }
            if (left.bonus != right.bonus || left.bonusCount != right.bonusCount) {
                return differs(Format("seat {} bonus", seat));
            }
            if (left.discardCount != right.discardCount || left.callingDeclared != right.callingDeclared) {
                return differs(Format("seat {} discardCount or callingDeclared", seat));
            }
            if (left.discardedKinds != right.discardedKinds) {
                return differs(Format("seat {} discardedKinds", seat));
            }
            if (left.passedKinds != right.passedKinds) {
                return differs(Format("seat {} passedKinds", seat));
            }
        }
        if (x.visible != y.visible) {
            return differs("visible");
        }
        if (x.liveCount != y.liveCount) {
            return differs(Format("liveCount ({} against {})", x.liveCount, y.liveCount));
        }
        if (x.legal != y.legal) {
            return differs("legal");
        }
        if (x.rules != y.rules) {
            return differs("the rules");
        }
        if (x.shortOfStake != y.shortOfStake) {
            return differs("shortOfStake");
        }
        if (x.honba != y.honba || x.tableStakes != y.tableStakes) {
            return differs("honba or the stakes on the table");
        }
        return differs("a member the helper does not name");
    }

    /// The next numbers of a copy of `rng`, to tell whether two generators stand in the same place.
    inline String RngState(MahjongRng rng) {
        constexpr int kDraws = 3;
        constexpr uint32_t kRange = 1000000000;
        String text;
        for (int i = 0; i < kDraws; ++i) {
            AppendFormat(text, "{} ", rng.Below(kRange));
        }
        return text;
    }

    /// Whether `rng` stands where a fresh generator of `seed` does: nothing was drawn from it.
    inline bool IsUntouched(const MahjongRng& rng, uint32_t seed) {
        return RngState(rng) == RngState(MahjongRng(seed));
    }

    /// A `WorldLoop` on the calling thread from the last index to the first (the forward one is `Tools::SerialWorldLoop`).
    inline void ReversedWorldLoop(int count, WorldBody body) {
        for (int i = count - 1; i >= 0; --i) {
            body(i);
        }
    }

    /// `profile` with the weighted choosers switched on.
    inline LevelProfile Weighted(LevelProfile profile) {
        profile.weighted = true;
        return profile;
    }

    /// A weighted profile with all ten weights at `weight` (`weightedValueDepth` stays at its default).
    inline LevelProfile WeightedAt(int weight) {
        LevelProfile profile = Weighted(kNormalProfile);
        profile.wShanten = profile.wAcceptance = profile.wKeep = profile.wSafe = weight;
        profile.wClaimRank = profile.wClaimValue = profile.wClaimMargin = profile.wClaimWall = weight;
        profile.wValueDiscard = profile.wValueClaim = weight;
        return profile;
    }

    /// A weighted profile with all ten weights drawn from the whole range `0..kWeightMax`.
    inline LevelProfile RandomWeights(MahjongRng& rng) {
        auto weight = [&rng] { return static_cast<int>(rng.Below(kWeightMax + 1)); };
        LevelProfile profile = Weighted(kNormalProfile);
        profile.wShanten = weight();
        profile.wAcceptance = weight();
        profile.wKeep = weight();
        profile.wSafe = weight();
        profile.wClaimRank = weight();
        profile.wClaimValue = weight();
        profile.wClaimMargin = weight();
        profile.wClaimWall = weight();
        profile.wValueDiscard = weight();
        profile.wValueClaim = weight();
        return profile;
    }

    /// The shipped preset of that name; a name that is none fails the test and answers a default preset.
    inline const RulePreset& PresetNamed(StringView name) {
        const RulePreset* preset = FindRulePreset(name);
        EXPECT_NE(preset, nullptr) << String(name).c_str();
        static const RulePreset kFallback;
        return preset != nullptr ? *preset : kFallback;
    }

    /// The profile without the shipped network: under the classic rules too it plays by its other knobs.
    constexpr LevelProfile WithoutNet(LevelProfile profile) {
        profile.classicNet = false;
        return profile;
    }

    /// Level 8 as it plays where the network is not used, under the classic rules too: level 7 that decides once.
    inline constexpr LevelProfile kLevel8WithoutNet = WithoutNet(kLevel8Profile);

    /// The profile without the gate of its plan: `planWorthMin` off, so the rules are never asked.
    inline LevelProfile WithoutWorth(LevelProfile profile) {
        profile.planWorthMin = 0;
        return profile;
    }

}  // namespace BECore::Mahjong::Tests
