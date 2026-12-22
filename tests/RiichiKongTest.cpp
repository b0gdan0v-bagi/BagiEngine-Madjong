#include <Common/Require.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// The kong and last tile switches of `RuleSet`, each on and off: `heldTileKongs`, `orphansRobConcealedKong`, `quietLastTile`.
namespace BECore::Mahjong::Tests {

    namespace {

        /// The classic without the calling hand a win asks for, with one switch of `rules` as given.
        MahjongSettings With(bool RuleSet::* rule, bool on) {
            MahjongSettings settings;
            settings.rules.play.callingRequired = false;
            settings.rules.*rule = on;
            return settings;
        }

        HandModel Begin(const MahjongSettings& settings, const FixedWallSpec& spec) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        bool Lists(const HandModel& model, const HandAction& action) {
            const Vector<HandAction> actions = model.LegalActions(model.CurrentSeat());
            return eastl::find(actions.begin(), actions.end(), action) != actions.end();
        }

        // ----- the kept fourth tile -----

        /// South holds three 6p, three 3p and four 1s; East draws a 6p, West nothing that anybody claims but its 3p.
        FixedWallSpec TwoPungsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1m 4m 7m 1p 4p 7p 9s Ew Sw Ww Rd Wd Gd";
            spec.hands[1] = "6p 6p 6p 3p 3p 3p 1s 1s 1s 1s 2m 5s 8s";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 9s Ew Sw Ww Nw 9m 9s";
            spec.hands[3] = "1m 4m 7m 1p 4p 7p 2s Ew Sw Ww Nw 8m 9p";
            spec.live = "6p Rd 3p Wd Gd Nw 9m";
            return spec;
        }

        /// South takes East's 6p for a pung.
        HandModel AfterThePung(const MahjongSettings& settings, const FixedWallSpec& spec) {
            HandModel model = Begin(settings, spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("6p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            EXPECT_EQ(model.CurrentSeat(), kSeat1);
            return model;
        }

        /// From there South takes West's 3p for a second pung, and a round later draws 9m.
        void PlayToTheDraw(HandModel& model) {
            Discard(model, "5s");
            Discard(model, "Rd");
            ASSERT_TRUE(model.Discard(kSeat3, T("3p")).has_value());
            ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            Discard(model, "2m");
            Discard(model, "Wd");
            Discard(model, "Gd");
            Discard(model, "Nw");
            ASSERT_EQ(model.CurrentSeat(), kSeat1);
            ASSERT_EQ(model.DrawnTile(kSeat1), T("9m"));
        }

        // ----- the robbed concealed kong -----

        /// East draws the fourth 9s. West waits on it for thirteen orphans.
        FixedWallSpec OrphansSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "9s 9s 9s 2m 3m 4m 5m 6m 7m 2s 3s 4s 5p";
            spec.hands[1] = "1m 4m 7m 1p 4p 7p 8s Ew Sw Ww Nw 8m 5s";
            spec.hands[2] = "1m 9m 1p 9p 1s Ew Sw Ww Nw Rd Wd Gd Gd";
            spec.hands[3] = "1m 4m 7m 1p 4p 7p 8s Ew Sw Ww Nw 8m 5s";
            spec.live = "9s";
            return spec;
        }

        /// South waits on 6s and 9s with an ordinary hand, West on nothing.
        FixedWallSpec OrdinaryWaitSpec() {
            FixedWallSpec spec = OrphansSpec();
            spec.hands[1] = "7s 8s 1p 2p 3p 4p 5p 6p 2m 3m 4m 8m 8m";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Ew Sw Ww Nw Rd Wd";
            return spec;
        }

        MahjongSettings OrphansSettings(bool on) {
            MahjongSettings settings = With(&RuleSet::orphansRobConcealedKong, on);
            settings.rules.doraWall = true;
            return settings;
        }

        /// The fourth 9s declared as a concealed kong under the switch.
        HandModel InTheWindow() {
            HandModel model = Begin(OrphansSettings(true), OrphansSpec());
            EXPECT_TRUE(model.DeclareConcealedKong(kSeat0, T("9s")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::RobKong);
            return model;
        }

        // ----- the last tile -----

        /// East draws the only live tile, the fourth 1s. South can take a 5s for a pung or a chow, West waits on it.
        FixedWallSpec LastTileSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1s 1s 1s 2s 3s 4s 5m 6m 7m 7s 8s 9s 5s";
            spec.hands[1] = "5s 5s 3s 4s 1m 4m 7m Ew Sw Ww Nw Rd Wd";
            spec.hands[2] = "1p 2p 3p 4p 5p 6p 7p 8p 9p 2m 3m 4m 5s";
            spec.hands[3] = "1m 4m 7m 1p 4p 7p 8s Ew Sw Ww Nw 8m Gd";
            spec.live = "1s";
            spec.liveAfterDeal = 1;
            return spec;
        }

    }  // namespace

    // ----- heldTileKongs -----

    TEST(RiichiKongTest, AKeptFourthTileIsAddedOnAnyDrawnTurnUnderTheSwitchOnly) {
        for (const bool on : {false, true}) {
            HandModel model = AfterThePung(With(&RuleSet::heldTileKongs, on), TwoPungsSpec());
            EXPECT_FALSE(Lists(model, HandAction::MakeUpgradeKong(T("6p")))) << "right after the claim " << on;
            EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T("6p"))), HandError::IllegalKong) << on;

            ASSERT_NO_FATAL_FAILURE(PlayToTheDraw(model));
            EXPECT_EQ(Lists(model, HandAction::MakeUpgradeKong(T("6p"))), on);
            EXPECT_EQ(Lists(model, HandAction::MakeUpgradeKong(T("3p"))), on);
            EXPECT_EQ(model.UpgradeKong(kSeat1, T("6p")).has_value(), on);
        }
    }

    TEST(RiichiKongTest, AConcealedKongWaitsForADrawnTurnUnderTheSwitchOnly) {
        for (const bool on : {false, true}) {
            HandModel model = AfterThePung(With(&RuleSet::heldTileKongs, on), TwoPungsSpec());
            EXPECT_EQ(Lists(model, HandAction::MakeConcealedKong(T("1s"))), !on);
            EXPECT_EQ(model.DeclareConcealedKong(kSeat1, T("1s")).has_value(), !on);
        }
        HandModel model = AfterThePung(With(&RuleSet::heldTileKongs, true), TwoPungsSpec());
        ASSERT_NO_FATAL_FAILURE(PlayToTheDraw(model));
        EXPECT_TRUE(Lists(model, HandAction::MakeConcealedKong(T("1s"))));
    }

    // ----- orphansRobConcealedKong -----

    TEST(RiichiKongTest, AConcealedKongNobodyCanRobIsMadeAtOnce) {
        for (const auto& [settings, spec] : {Pair<MahjongSettings, FixedWallSpec>{OrphansSettings(false), OrphansSpec()}, {OrphansSettings(true), OrdinaryWaitSpec()}}) {
            HandModel model = Begin(settings, spec);
            ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("9s")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Discard);
            ASSERT_EQ(model.GetHand(kSeat0).melds.size(), 1u);
            EXPECT_EQ(model.OpenDoraIndicators().size(), 2u);
        }
    }

    TEST(RiichiKongTest, ThirteenOrphansMayPassAndTheKongIsMadeWithItsIndicator) {
        HandModel model = InTheWindow();
        EXPECT_EQ(model.PendingTile(), T("9s"));
        EXPECT_EQ(model.PendingClaimSeats(), Vector<Seat>{kSeat2});
        EXPECT_TRUE(model.GetHand(kSeat0).melds.empty());
        EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T("9s")), kCopiesPerTile);
        EXPECT_TRUE(model.Moves().empty());
        EXPECT_EQ(model.OpenDoraIndicators().size(), 1u);

        ASSERT_TRUE(model.Pass(kSeat2).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(model.GetHand(kSeat0).melds.size(), 1u);
        EXPECT_TRUE(model.GetHand(kSeat0).melds[0].concealed);
        EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T("9s")), 0);
        ASSERT_EQ(model.Moves().size(), 1u);
        EXPECT_EQ(model.Moves()[0].kind, MoveKind::ConcealedKong);
        EXPECT_EQ(model.OpenDoraIndicators().size(), 2u);
    }

    TEST(RiichiKongTest, ARobbedConcealedKongWasNeverMade) {
        HandModel model = InTheWindow();
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
        EXPECT_EQ(model.Result()->from, kSeat0);
        EXPECT_TRUE(model.GetHand(kSeat0).melds.empty());
        EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T("9s")), kCopiesPerTile - 1);
        EXPECT_TRUE(model.Moves().empty());
        EXPECT_EQ(model.OpenDoraIndicators().size(), 1u);
        EXPECT_TRUE(HandModel::Restore(model.Capture()).has_value());
    }

    TEST(RiichiKongTest, TheWindowOnAConcealedKongIsRestored) {
        const HandModel model = InTheWindow();
        const HandState state = model.Capture();
        HandModel restored = BECore::Tests::Require(HandModel::Restore(state));
        EXPECT_EQ(restored.PendingClaimSeats(), model.PendingClaimSeats());
        EXPECT_EQ(restored.LegalActions(kSeat2), model.LegalActions(kSeat2));
        ASSERT_TRUE(restored.Pass(kSeat2).has_value());
        EXPECT_EQ(restored.GetHand(kSeat0).melds.size(), 1u);

        HandState off = state;
        off.settings.rules.orphansRobConcealedKong = false;
        const std::expected<HandModel, String> refused = HandModel::Restore(off);
        ASSERT_FALSE(refused.has_value());
        EXPECT_NE(refused.error().find("no open pung of it"), String::npos) << refused.error().c_str();
    }

    TEST(RiichiKongTest, AnEarlierAddedKongStillEndsTheOneShotOfARobbedConcealedOne) {
        for (const bool added : {false, true}) {
            FixedWallSpec spec = OrphansSpec();
            // West declares with its own draw; East then holds the fourth 9s, at once or behind an added kong of 6p.
            if (added) {
                spec.hands[0] = "6p 6p 9s 9s 9s 2m 3m 4m 5m 6m 7m 2s 3s";
                spec.live = "Rd 6p Wd 2p 3p 6p";
                spec.loose = "9s";
            } else {
                spec.live = "Rd Wd 2p 3p 9s";
            }
            HandModel model = Begin(OrphansSettings(true), spec);
            ASSERT_NO_FATAL_FAILURE(Discard(model, "Rd"));
            if (added) {
                ASSERT_TRUE(model.Discard(kSeat1, T("6p")).has_value());
                ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Pung).has_value());
                ASSERT_NO_FATAL_FAILURE(Discard(model, "2s"));
            }
            ASSERT_NO_FATAL_FAILURE(Discard(model, "Wd"));
            ASSERT_EQ(model.CurrentSeat(), kSeat2);
            ASSERT_NO_FATAL_FAILURE(Discard(model, "2p", true));
            ASSERT_NO_FATAL_FAILURE(Discard(model, "3p"));
            if (added) {
                ASSERT_TRUE(model.UpgradeKong(kSeat0, T("6p")).has_value());
            }
            ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("9s")).has_value());
            ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
            EXPECT_EQ(MakeWinInput(model, BECore::Tests::Require(model.Result())).ippatsu, !added);
        }
    }

    // ----- quietLastTile -----

    TEST(RiichiKongTest, TheLastDiscardIsClaimedOnlyForMahjongUnderTheSwitch) {
        for (const bool on : {false, true}) {
            HandModel model = Begin(With(&RuleSet::quietLastTile, on), LastTileSpec());
            ASSERT_EQ(model.GetWall().LiveCount(), 0u);
            EXPECT_EQ(Lists(model, HandAction::MakeConcealedKong(T("1s"))), !on);
            EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T("1s"))), on ? Optional<HandError>(HandError::IllegalKong) : std::nullopt);
            if (!on) {
                continue;
            }
            ASSERT_TRUE(model.Discard(kSeat0, T("5s")).has_value());
            ASSERT_EQ(model.GetPhase(), Phase::Claim);
            EXPECT_EQ(model.PendingClaimSeats(), Vector<Seat>{kSeat2});
            EXPECT_EQ(model.LegalClaims(kSeat2), Vector<ClaimOption>{(ClaimOption{ClaimKind::Mahjong, Tile{}})});
        }
        HandModel open = Begin(With(&RuleSet::quietLastTile, false), LastTileSpec());
        ASSERT_TRUE(open.Discard(kSeat0, T("5s")).has_value());
        EXPECT_EQ(open.PendingClaimSeats(), (Vector<Seat>{kSeat1, kSeat2}));
    }

    TEST(RiichiKongTest, NoAddedKongWithTheLastLiveTileUnderTheSwitch) {
        for (const bool on : {false, true}) {
            MahjongSettings settings = With(&RuleSet::quietLastTile, on);
            settings.rules.heldTileKongs = true;
            FixedWallSpec spec = TwoPungsSpec();
            spec.liveAfterDeal = 7;
            HandModel model = AfterThePung(settings, spec);
            ASSERT_NO_FATAL_FAILURE(PlayToTheDraw(model));
            ASSERT_EQ(model.GetWall().LiveCount(), 0u);
            EXPECT_EQ(Lists(model, HandAction::MakeUpgradeKong(T("6p"))), !on);
            EXPECT_EQ(Lists(model, HandAction::MakeConcealedKong(T("1s"))), !on);
        }
    }

}  // namespace BECore::Mahjong::Tests
