#include <Common/Require.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The abortive draws (`RuleSet::abortiveDraws`): a hand that ends with no winner before the wall runs out.
namespace BECore::Mahjong::Tests {

    namespace {

        MahjongSettings Settings(bool abortiveDraws = true) {
            MahjongSettings settings = RiichiSettings();
            settings.rules.abortiveDraws = abortiveDraws;
            // The walls of these positions name four plain fives.
            settings.rules.redFives = false;
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = Settings(), int tableStakes = 0) {
            HandModel model;
            const WallShape shape = WallShapeOf(settings.rules);
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, shape), MakeSeatWinds(kSeat0), Wind::East, {}, 0, tableStakes).has_value());
            return model;
        }

        void PassAll(HandModel& model) {
            while (model.GetPhase() == Phase::Claim || model.GetPhase() == Phase::RobKong) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
            PassAll(model);
        }

        void Ron(HandModel& model, Seat seat) {
            ASSERT_TRUE(model.Claim(seat, ClaimKind::Mahjong).has_value()) << static_cast<int>(seat);
        }

        bool ListsAbort(const HandModel& model) {
            return Has(model.LegalActions(model.CurrentSeat()), HandAction::MakeAbortDraw());
        }

        void ExpectRestores(const HandModel& model) {
            const auto restored = HandModel::Restore(model.Capture());
            ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
            EXPECT_EQ(restored->GetPhase(), model.GetPhase());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(restored->LegalActions(seat), model.LegalActions(seat)) << static_cast<int>(seat);
            }
            ASSERT_EQ(restored->Result().has_value(), model.Result().has_value());
            if (model.Result().has_value()) {
                EXPECT_EQ(restored->Result()->draw, model.Result()->draw);
                EXPECT_EQ(restored->Result()->from, model.Result()->from);
                EXPECT_EQ(SettleHand(*restored).deltas, SettleHand(model).deltas);
            }
        }

        /// The hand has ended in the abortive draw `draw`, restores, and moves no points but `deltas`.
        void ExpectDraw(const HandModel& model, DrawnKind draw, const SeatScores& deltas = {}) {
            ASSERT_EQ(model.GetPhase(), Phase::Finished);
            EXPECT_EQ(model.Result()->kind, ResultKind::Drawn);
            EXPECT_EQ(model.Result()->draw, draw);
            const HandSettlement settlement = SettleHand(model);
            EXPECT_EQ(settlement.draw, draw);
            EXPECT_EQ(settlement.winner, kNoSeat);
            EXPECT_EQ(settlement.deltas, deltas);
            EXPECT_EQ(settlement.waiting, (Array<bool, kSeatCount>{}));
            EXPECT_EQ(settlement.nagashi, (Array<bool, kSeatCount>{}));
            ExpectRestores(model);
        }

        /// East holds nine kinds of terminals and honours with the tile it draws.
        FixedWallSpec TerminalsSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[0] = "1p 9p 1s 9s 1m 9m Ew Sw 2p 3p 4p 6s 7s";
            spec.live = "Ww";
            return spec;
        }

        /// Each seat holds an east wind; nobody waits.
        FixedWallSpec WindsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "Ew 2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Wd Gd";
            spec.hands[1] = "Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Rd Wd Gd";
            spec.hands[2] = "Ew 3p 6p 9p 3s 6s 9s 3m 6m 9m Rd Wd Gd";
            spec.hands[3] = "Ew 2p 5p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw";
            spec.live = "1p 3s 7m 9p 4s";
            return spec;
        }

        /// The four seats wait after their first draw: East on 1s and 4s, South on 4s and 7s, West on 6p and 9p, North on Gd and 5m.
        /// Each draws an honour or a 1m, but North what `northDraws` names.
        FixedWallSpec FourWaitsSpec(const char* northDraws = "1m") {
            FixedWallSpec spec;
            spec.hands[0] = "1p 2p 3p 4p 5p 6p 7p 8p 9p 2s 3s 1s 1s";
            spec.hands[1] = "1m 2m 3m 4m 5m 6m 7m 8m 9m 5s 6s Ew Ew";
            spec.hands[2] = "2p 3p 4p 6s 7s 8s 2m 3m 4m 6m 6m 7p 8p";
            spec.hands[3] = "Rd Rd Rd Wd Wd Wd 3s 3s 3s Gd Gd 5m 5m";
            spec.live = Format("Sw Ww Nw {} 9s", northDraws);
            spec.dora = "9m";
            return spec;
        }

        /// East, South and West declare with their first discards; North draws.
        HandModel ThreeDeclared(const FixedWallSpec& spec) {
            HandModel model = Begin(spec, Settings(), 1);
            Discard(model, "Sw", true);
            Discard(model, "Ww", true);
            Discard(model, "Nw", true);
            return model;
        }

        /// East holds three fours of a kind, South three 9p and draws the fourth; North waits on the 4p, which South discards, and
        /// West holds two of them.
        FixedWallSpec KongsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 1p 1p 1p 2s 2s 2s 2s 3m 3m 3m 3m Ew";
            spec.hands[1] = "9p 9p 9p 1m 4m 7m 5p 8p Sw Ww Nw Wd Gd";
            spec.hands[2] = "4p 4p 1m 4m 7m 1s 4s 7s Sw Ww Nw Wd Gd";
            spec.hands[3] = "Rd Rd Rd 2p 3p 4s 5s 6s 7s 8s 9s 6m 6m";
            spec.live = "5s 9p 5m 8m";
            spec.dora = "9m";
            return spec;
        }

        /// East makes `eastKongs` concealed kongs and discards; South makes its own and stands before its discard.
        HandModel Kongs(int eastKongs) {
            FixedWallSpec spec = KongsSpec();
            // South draws the 4p as the replacement of its kong.
            spec.loose = eastKongs == 3 ? "7p 8m 1s 4p" : "7p 8m 4p";
            HandModel model = Begin(spec);
            const char* const kinds[] = {"1p", "2s", "3m"};
            for (int i = 0; i < eastKongs; ++i) {
                EXPECT_TRUE(model.DeclareConcealedKong(kSeat0, T(kinds[i])).has_value()) << kinds[i];
            }
            Discard(model, "Ew");
            EXPECT_TRUE(model.DeclareConcealedKong(kSeat1, T("9p")).has_value());
            return model;
        }

        /// East, West and North wait on the 5p; South draws one.
        FixedWallSpec ThreeRonsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2s 3s 4s 5s 6s 7s 2m 3m 4m 8s 8s Ew Ew";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "Gd Gd Gd 4p 6p 4m 5m 6m 7s 8s 9s 2p 2p";
            spec.live = "1p 5p";
            spec.dora = "7p";
            return spec;
        }

        /// South discards its 5p, declaring when `declare`: East, West and North are asked.
        HandModel ThreeRonsWindow(bool declare = false) {
            HandModel model = Begin(ThreeRonsSpec(), Settings(), 1);
            Discard(model, "1p");
            EXPECT_TRUE(model.Discard(kSeat1, T("5p"), declare).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        /// North takes a 5p of South for a pung and later adds the fourth: East, South and West may rob it.
        HandModel ThreeRobbers() {
            MahjongSettings settings = Settings();
            // South discards a tile it waits on before it robs one.
            settings.rules.furiten = false;
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2s 3s 4s 5s 6s 7s 2m 3m 4m 4p 6p 8s 8s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "5p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p 3p 6m 7p 5p";
            spec.dora = "7p";
            HandModel model = Begin(spec, settings);
            Discard(model, "1p");
            EXPECT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat3, ClaimKind::Pung).has_value());
            PassAll(model);
            Discard(model, "1m");
            Discard(model, "3p");
            Discard(model, "6m");
            Discard(model, "7p");
            EXPECT_TRUE(model.UpgradeKong(kSeat3, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::RobKong);
            return model;
        }

    }  // namespace

    TEST(RiichiAbortTest, NineKindsOfTerminalsMayAbortTheFirstTurn) {
        HandModel model = Begin(TerminalsSpec());
        ASSERT_TRUE(ListsAbort(model));
        ExpectRestores(model);
        ASSERT_TRUE(model.Apply(kSeat0, HandAction::MakeAbortDraw()).has_value());
        EXPECT_EQ(model.Result()->from, kSeat0);
        EXPECT_EQ(model.Result()->source, WinSource::SelfDraw);
        ExpectDraw(model, DrawnKind::NineTerminals);
    }

    TEST(RiichiAbortTest, EightKindsOrALaterTurnOrAMeldMayNot) {
        FixedWallSpec eight = TerminalsSpec();
        eight.live = "5m";
        HandModel short1 = Begin(eight);
        EXPECT_FALSE(ListsAbort(short1));
        EXPECT_EQ(Error(short1.DeclareAbortDraw(kSeat0)), HandError::CannotAbort);
        EXPECT_EQ(Error(short1.DeclareAbortDraw(kSeat1)), HandError::NotYourTurn);

        // East kept its nine kinds and discarded: on its next turn it is too late.
        FixedWallSpec later = TerminalsSpec();
        later.live = "Ww 5m 5m 5p 6m";
        HandModel second = Begin(later);
        Discard(second, "6s");
        Discard(second, "5m");
        Discard(second, "5m");
        Discard(second, "5p");
        ASSERT_EQ(second.CurrentSeat(), kSeat0);
        EXPECT_FALSE(ListsAbort(second));

        // South has nine kinds, but West took East's discard first.
        FixedWallSpec claimed = QuietSpec();
        claimed.hands[1] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 6s";
        claimed.hands[2] = "5m 5m 3p 6p 9p 3s 6s 9s 3m 6m Sw Ww Wd";
        claimed.live = "5m 8s 7s 4s";
        HandModel meld = Begin(claimed);
        ASSERT_TRUE(meld.Discard(kSeat0, T("5m")).has_value());
        ASSERT_TRUE(meld.Claim(kSeat2, ClaimKind::Pung).has_value());
        Discard(meld, "3p");
        Discard(meld, "8s");
        Discard(meld, "7s");
        ASSERT_EQ(meld.CurrentSeat(), kSeat1);
        ASSERT_GE(CountOrphanKinds(CountTiles(meld.GetHand(kSeat1).concealed)), 9);
        EXPECT_FALSE(ListsAbort(meld));
    }

    TEST(RiichiAbortTest, FourEqualWindsAsTheFirstDiscardsEndTheHand) {
        HandModel model = Begin(WindsSpec());
        for (int seat = 0; seat < kSeatCount; ++seat) {
            ASSERT_EQ(model.GetPhase(), Phase::Discard);
            Discard(model, "Ew");
        }
        EXPECT_EQ(model.Result()->from, kNoSeat);
        ExpectDraw(model, DrawnKind::FourWinds);
    }

    TEST(RiichiAbortTest, AnotherTileOrAMeldBreaksTheFourWinds) {
        HandModel other = Begin(WindsSpec());
        Discard(other, "Ew");
        Discard(other, "Ew");
        Discard(other, "Ew");
        Discard(other, "Sw");
        EXPECT_EQ(other.GetPhase(), Phase::Discard);

        // A concealed kong is a meld before the first discard.
        FixedWallSpec spec = WindsSpec();
        spec.hands[0] = "Ew Sw Sw Sw Sw 5s 8s 2m 5m 8m Rd Wd Gd";
        spec.hands[3] = "Ew 2p 5p 8p 2s 5s 8s 2m 5m 8m 7s Ww Nw";
        spec.loose = "3m";
        HandModel kong = Begin(spec);
        ASSERT_TRUE(kong.DeclareConcealedKong(kSeat0, T("Sw")).has_value());
        for (int seat = 0; seat < kSeatCount; ++seat) {
            Discard(kong, "Ew");
        }
        EXPECT_EQ(kong.GetPhase(), Phase::Discard);
    }

    TEST(RiichiAbortTest, FourDeclarationsEndTheHandAndLeaveTheirStakes) {
        HandModel model = ThreeDeclared(FourWaitsSpec());
        Discard(model, "1m", true);
        EXPECT_EQ(SettleHand(model).stakesLeft, 5);
        ExpectDraw(model, DrawnKind::FourDeclarations, {-1000, -1000, -1000, -1000});
    }

    TEST(RiichiAbortTest, ThreeDeclarationsGoOn) {
        HandModel model = ThreeDeclared(FourWaitsSpec());
        Discard(model, "1m");
        EXPECT_EQ(model.GetPhase(), Phase::Discard);
    }

    TEST(RiichiAbortTest, AWinOnTheFourthDeclaringDiscardGoesFirst) {
        HandModel model = ThreeDeclared(FourWaitsSpec("4s"));
        ASSERT_TRUE(model.Discard(kSeat3, T("4s"), true).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        ExpectRestores(model);
        Ron(model, kSeat0);
        Ron(model, kSeat1);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->kind, ResultKind::Win);
        EXPECT_EQ(model.Result()->draw, DrawnKind::Exhaustive);
    }

    TEST(RiichiAbortTest, FourKongsOfTwoSeatsEndTheHandAndOfferMahjongOnly) {
        HandModel model = Kongs(3);
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        // West could pung.
        EXPECT_EQ(model.GetClaimStatus(kSeat2), ClaimStatus::NotInWindow);
        EXPECT_EQ(model.LegalActions(kSeat3), (Vector<HandAction>{HandAction::MakeClaim(ClaimKind::Mahjong), HandAction::MakePass()}));
        ExpectRestores(model);

        HandModel won = model;
        Ron(won, kSeat3);
        ASSERT_EQ(won.GetPhase(), Phase::Finished);
        EXPECT_EQ(won.Result()->kind, ResultKind::Win);
        EXPECT_EQ(won.Result()->winner, kSeat3);

        ASSERT_TRUE(model.Pass(kSeat3).has_value());
        ExpectDraw(model, DrawnKind::FourKongs);
    }

    TEST(RiichiAbortTest, ThreeKongsGoOn) {
        HandModel model = Kongs(2);
        ASSERT_TRUE(model.Discard(kSeat1, T("4p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        EXPECT_TRUE(Has(model.LegalActions(kSeat2), HandAction::MakeClaim(ClaimKind::Pung)));
    }

    TEST(RiichiAbortTest, FourKongsOfOneSeatGoOn) {
        FixedWallSpec spec = KongsSpec();
        spec.hands[0] = "1p 1p 1p 1p 2s 2s 2s 2s 3m 3m 3m 3m 9m";
        spec.hands[3] = "Rd Rd Rd 2p 3p 4s 5s 6s 7s 8s Ew 6m 6m";
        spec.live = "9m 6p";
        spec.loose = "9m 9m 1s 5m";
        spec.dora = "7p";
        HandModel model = Begin(spec);
        for (const char* kind : {"1p", "2s", "3m", "9m"}) {
            ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kind)).has_value()) << kind;
        }
        Discard(model, "5m");
        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
    }

    TEST(RiichiAbortTest, ThreeWinsOnOneDiscardAreADrawnHand) {
        HandModel model = ThreeRonsWindow();
        Ron(model, kSeat2);
        Ron(model, kSeat0);
        ExpectRestores(model);
        Ron(model, kSeat3);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->from, kSeat1);
        EXPECT_EQ(model.Result()->source, WinSource::Discard);
        EXPECT_EQ(model.Discards().back().tile, T("5p"));
        EXPECT_EQ(model.LastClaimWindow()->winner, kNoSeat);
        EXPECT_EQ(model.LastClaimWindow()->beaten.size(), 3u);
        EXPECT_EQ(SettleHand(model).stakesLeft, 1);
        ExpectDraw(model, DrawnKind::ThreeWins);
    }

    TEST(RiichiAbortTest, ADeclaringDiscardWonByThreeOwesNoStake) {
        HandModel model = ThreeRonsWindow(true);
        Ron(model, kSeat0);
        Ron(model, kSeat2);
        Ron(model, kSeat3);
        EXPECT_EQ(SettleHand(model).stakesLeft, 1);
        ExpectDraw(model, DrawnKind::ThreeWins);
    }

    TEST(RiichiAbortTest, TwoWinsOfThreeAreAWin) {
        HandModel model = ThreeRonsWindow();
        Ron(model, kSeat0);
        Ron(model, kSeat2);
        ASSERT_TRUE(model.Pass(kSeat3).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->kind, ResultKind::Win);
    }

    TEST(RiichiAbortTest, ThreeRobbersOfAKongDrawTheHand) {
        HandModel model = ThreeRobbers();
        Ron(model, kSeat0);
        Ron(model, kSeat1);
        Ron(model, kSeat2);
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_EQ(model.Result()->from, kSeat3);
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
        EXPECT_EQ(model.GetHand(kSeat3).CountConcealed(T("5p")), 1);
        EXPECT_EQ(model.GetHand(kSeat3).melds.front().kind, MeldKind::Pung);
        ExpectDraw(model, DrawnKind::ThreeWins);
    }

    TEST(RiichiAbortTest, WithoutTheSwitchNoneOfThemEndsAHand) {
        EXPECT_FALSE(ListsAbort(Begin(TerminalsSpec(), Settings(false))));
        HandModel winds = Begin(WindsSpec(), Settings(false));
        for (int seat = 0; seat < kSeatCount; ++seat) {
            Discard(winds, "Ew");
        }
        EXPECT_EQ(winds.GetPhase(), Phase::Discard);
    }

    TEST(RiichiAbortTest, RestoreRefusesAnAbortiveDrawNoHandHas) {
        HandModel model = Begin(TerminalsSpec());
        ASSERT_TRUE(model.DeclareAbortDraw(kSeat0).has_value());
        const auto refused = [&model](auto change) {
            HandState state = model.Capture();
            change(state);
            const auto restored = HandModel::Restore(state);
            return !restored.has_value() && restored.error().find("abortive draw") != String::npos;
        };
        EXPECT_TRUE(refused([](HandState& state) { state.settings.rules.abortiveDraws = false; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->draw = DrawnKind::FourWinds; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->source = WinSource::Discard; }));
        EXPECT_TRUE(refused([](HandState& state) { state.result->from = kNoSeat; }));
    }

}  // namespace BECore::Mahjong::Tests
