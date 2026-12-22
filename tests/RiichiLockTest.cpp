#include <Common/Require.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// What a declared hand may still do under the switch `lockedCalling`.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Waits on the 5m alone and holds three 1s.
        constexpr const char* kTripletHand = "1s 1s 1s 2p 3p 4p 5p 6p 7p 7m 8m 9m 5m";
        constexpr uint32_t kPlayoutSeeds = 200;

        MahjongSettings Settings(bool locked) {
            MahjongSettings settings;
            settings.rules.lockedCalling = locked;
            return settings;
        }

        /// East holds `hand`; nothing of the others waits, and they claim none of what the live wall of the cases brings.
        FixedWallSpec Spec(const char* hand, const char* live, const char* loose = "") {
            FixedWallSpec spec;
            spec.hands[0] = hand;
            spec.hands[1] = "4m 6m 1p 3p 2s 8s 9s Ew Sw Ww Nw Rd Gd";
            spec.hands[2] = "4m 6m 1p 3p 2s 8s 9s Ew Sw Ww Nw Rd Wd";
            spec.hands[3] = "4m 6m 1p 3p 4s 8s 9s Ew Sw Ww Nw Gd Wd";
            spec.live = live;
            spec.loose = loose;
            return spec;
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

        /// East declares with the Rd it draws first and has drawn the fifth tile of `spec.live` after a lap: the live wall starts
        /// with `Rd Wd Gd 9p`.
        HandModel AfterALap(const MahjongSettings& settings, const FixedWallSpec& spec) {
            HandModel model = Begin(settings, spec);
            Discard(model, "Rd", true);
            Discard(model, "Wd");
            Discard(model, "Gd");
            Discard(model, "9p");
            EXPECT_EQ(model.CurrentSeat(), kSeat0);
            return model;
        }

        Vector<HandAction> Discards(const HandModel& model) {
            Vector<HandAction> discards;
            for (const HandAction& action : model.LegalActions(model.CurrentSeat())) {
                if (action.kind == ActionKind::Discard) {
                    discards.push_back(action);
                }
            }
            return discards;
        }

        void ExpectRefusedDiscard(const HandModel& model, const char* tile, bool declare, HandError error) {
            HandModel copy = model;
            EXPECT_EQ(Error(copy.Discard(kSeat0, T(tile), declare)), error) << tile;
            EXPECT_EQ(Snapshot(copy), Snapshot(model)) << tile;
        }

        /// Whether the concealed kong of `tile` is listed for the current seat, and that the model answers the same.
        bool MayKong(const HandModel& model, const char* tile) {
            const Seat seat = model.CurrentSeat();
            const bool listed = Has(model.LegalActions(seat), HandAction::MakeConcealedKong(T(tile)));
            HandModel copy = model;
            const HandStatus status = copy.DeclareConcealedKong(seat, T(tile));
            EXPECT_EQ(status.has_value(), listed) << tile;
            if (!listed) {
                EXPECT_EQ(Error(status), HandError::IllegalKong) << tile;
            }
            return listed;
        }

        String Refusal(HandState state) {
            const std::expected<HandModel, String> restored = HandModel::Restore(eastl::move(state));
            return restored.has_value() ? String() : restored.error();
        }

        /// The one-shot lines of the finished hand, which East won.
        int OneShotLines(const HandModel& model) {
            const HandResult result = BECore::Tests::Require(model.Result());
            EXPECT_EQ(result.winner, kSeat0);
            return CountLines(ScoreSeat(MakeWinInput(model, result)), ScoreKind::Ippatsu);
        }

        MahjongSettings LockedRiichi() {
            MahjongSettings settings = RiichiSettings();
            settings.rules.lockedCalling = true;
            return settings;
        }

    }  // namespace

    // ----- the discard and the claims -----

    TEST(RiichiLockTest, ADeclaredSeatDiscardsOnlyWhatItDrew) {
        const FixedWallSpec spec = Spec(kTripletHand, "Rd Wd Gd 9p 6s");
        const HandModel open = AfterALap(Settings(false), spec);
        EXPECT_GT(Discards(open).size(), 1u);

        const HandModel model = AfterALap(Settings(true), spec);
        EXPECT_EQ(Discards(model), Vector<HandAction>{HandAction::MakeDiscard(T("6s"))});
        ExpectRefusedDiscard(model, "2p", false, HandError::HandLocked);
        ExpectRefusedDiscard(model, "2p", true, HandError::HandLocked);
        ExpectRefusedDiscard(model, "6s", true, HandError::AlreadyCalling);
        HandModel played = model;
        EXPECT_TRUE(played.Discard(kSeat0, T("6s")).has_value());
    }

    TEST(RiichiLockTest, AClaimWindowOffersADeclaredSeatMahjongAlone) {
        // South discards a 5s: East can take it for a pung and wins on it.
        const FixedWallSpec pung = Spec("2p 3p 4p 5p 6p 7p 7m 8m 9m 5s 5s 6s 6s", "Rd 5s");
        for (const bool locked : {false, true}) {
            HandModel model = Begin(Settings(locked), pung);
            Discard(model, "Rd", true);
            ASSERT_TRUE(model.Discard(kSeat1, T("5s")).has_value());
            const Vector<HandAction> actions = model.LegalActions(kSeat0);
            EXPECT_TRUE(Has(actions, HandAction::MakeClaim(ClaimKind::Mahjong)));
            EXPECT_EQ(Has(actions, HandAction::MakeClaim(ClaimKind::Pung)), !locked);
            if (locked) {
                EXPECT_EQ(actions.size(), 2u);
                EXPECT_EQ(Error(model.Claim(kSeat0, ClaimKind::Pung)), HandError::IllegalClaim);
            }
        }

        // North discards an 8p that East could only chow: a locked seat is not asked.
        const FixedWallSpec chow = Spec("2p 3p 4p 5p 6p 7p 7m 8m 9m 5s 5s 6s 6s", "Rd Wd Gd 8p Ww");
        for (const bool locked : {false, true}) {
            HandModel model = Begin(Settings(locked), chow);
            Discard(model, "Rd", true);
            Discard(model, "Wd");
            Discard(model, "Gd");
            ASSERT_TRUE(model.Discard(kSeat3, T("8p")).has_value());
            EXPECT_EQ(model.AwaitsClaim(kSeat0), !locked);
        }
    }

    // ----- the concealed kong -----

    TEST(RiichiLockTest, AKongThatKeepsTheWaitIsMade) {
        const HandModel model = AfterALap(Settings(true), Spec(kTripletHand, "Rd Wd Gd 9p 1s"));
        EXPECT_TRUE(MayKong(model, "1s"));
    }

    TEST(RiichiLockTest, AKongThatChangesTheWaitIsNot) {
        // 2333s waits on 1s, 2s and 4s; with the four 3s a kong it would wait on the 2s alone.
        const FixedWallSpec spec = Spec("2s 3s 3s 3s 2p 3p 4p 5p 6p 7p 7m 8m 9m", "Rd Wd Gd 9p 3s");
        EXPECT_TRUE(MayKong(AfterALap(Settings(false), spec), "3s"));
        EXPECT_FALSE(MayKong(AfterALap(Settings(true), spec), "3s"));
    }

    TEST(RiichiLockTest, AKongOfAWaitedTileIsNot) {
        // 11123m waits on 1m and 4m.
        FixedWallSpec spec = Spec("1m 1m 1m 2m 3m 4p 5p 6p 7p 8p 9p 7s 7s", "Rd Wd Gd 9p 1m");
        spec.hands[1] = "4m 6m 2p 3p 2s 8s 9s Ew Sw Ww Nw Rd Gd";
        spec.hands[2] = "4m 6m 2p 3p 2s 8s 9s Ew Sw Ww Nw Rd Wd";
        spec.hands[3] = "4m 6m 2p 3p 4s 8s 9s Ew Sw Ww Nw Gd Wd";
        EXPECT_TRUE(MayKong(AfterALap(Settings(false), spec), "1m"));
        EXPECT_FALSE(MayKong(AfterALap(Settings(true), spec), "1m"));
    }

    TEST(RiichiLockTest, AKongOfFourTilesThatWereNotDrawnIsNot) {
        const FixedWallSpec spec = Spec("1s 1s 1s 1s 2s 3s 7m 8m 9m 4p 5p 6p 5m", "Rd Wd Gd 9p 6s");
        EXPECT_TRUE(MayKong(AfterALap(Settings(false), spec), "1s"));
        EXPECT_FALSE(MayKong(AfterALap(Settings(true), spec), "1s"));
    }

    // ----- the computer -----

    TEST(RiichiLockTest, ALockedComputerTakesTheKongOrItsOneDiscardWithoutTheRng) {
        struct Case {
            const char* drawn;
            HandAction action;
            TurnStep step;
        };
        const Case cases[] = {{"1s", HandAction::MakeConcealedKong(T("1s")), TurnStep::Kong}, {"6s", HandAction::MakeDiscard(T("6s")), TurnStep::KeepWaiting}};
        for (const Case& expected : cases) {
            FixedWallSpec spec = Spec(kTripletHand, "Rd Wd Gd 9p");
            spec.live += " ";
            spec.live += expected.drawn;
            const TableView view = MakeTableView(AfterALap(Settings(true), spec), kSeat0);
            MahjongRng rng(5);
            const TurnDecision decision = DecideTurn(view, rng);
            EXPECT_EQ(decision.action, expected.action) << expected.drawn;
            EXPECT_EQ(decision.step, expected.step) << expected.drawn;
            EXPECT_EQ(RngState(rng), RngState(MahjongRng(5))) << expected.drawn;
        }
    }

    TEST(RiichiLockTest, PlayoutsOfComputersAreNeverRefused) {
        MahjongSettings settings = Settings(true);
        settings.rules.closedCalling = true;
        int locked = 0;
        for (uint32_t seed = 0; seed < kPlayoutSeeds; ++seed) {
            MahjongRng rng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                locked += model.GetPhase() == Phase::Discard && model.GetHand(model.CurrentSeat()).callingDeclared ? 1 : 0;
                const StepResult result = table.Step(model);
                ASSERT_TRUE(result.has_value()) << "seed " << seed << " step " << step << ": " << Name(result.error());
            }
            ASSERT_TRUE(HandModel::Restore(model.Capture()).has_value()) << "seed " << seed;
        }
        EXPECT_GT(locked, 0) << "the playouts reach a turn of a declared seat";
    }

    // ----- the one-shot -----

    TEST(RiichiLockTest, ASelfDrawAfterAQuietLapIsOneShot) {
        HandModel model = AfterALap(LockedRiichi(), Spec(kTripletHand, "Rd Wd Gd 9p 5m"));
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(OneShotLines(model), 1);
    }

    TEST(RiichiLockTest, AClaimEndsTheOneShot) {
        FixedWallSpec spec = Spec(kTripletHand, "Rd Wd 9p 5m");
        spec.hands[2] = "4m 6m 1p 3p 2s 8s 9s Ew Sw Ww Nw Wd Wd";
        spec.hands[3] = "4m 6m 1p 3p 4s 8s 9s Ew Sw Ww Nw Gd Rd";
        HandModel model = Begin(LockedRiichi(), spec);
        Discard(model, "Rd", true);
        ASSERT_TRUE(model.Discard(kSeat1, T("Wd")).has_value());
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Pung).has_value());
        Discard(model, "9s");
        Discard(model, "9p");
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(OneShotLines(model), 0);
    }

    TEST(RiichiLockTest, AnOwnKongEndsTheOneShot) {
        HandModel model = AfterALap(LockedRiichi(), Spec(kTripletHand, "Rd Wd Gd 9p 1s", "5m"));
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("1s")).has_value());
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(OneShotLines(model), 0);
    }

    // ----- restore -----

    TEST(RiichiLockTest, ALockedHandIsRestoredAndADeclaredTurnWithNothingDrawnIsRefused) {
        const HandModel model = AfterALap(Settings(true), Spec(kTripletHand, "Rd Wd Gd 9p 6s"));
        const HandModel restored = BECore::Tests::Require(HandModel::Restore(model.Capture()));
        EXPECT_EQ(restored.LegalActions(kSeat0), model.LegalActions(kSeat0));

        HandState state = model.Capture();
        state.drawnTile = Tile{};
        EXPECT_NE(Refusal(state).find("no drawn tile"), String::npos);
        state.settings.rules.lockedCalling = false;
        EXPECT_TRUE(Refusal(state).empty()) << Refusal(state).c_str();
    }

    TEST(RiichiLockTest, AnOpenMeldOfADeclaredSeatIsRefusedOnlyWhereNoPlayMakesOne) {
        HandState state = AfterALap(Settings(true), Spec(kTripletHand, "Rd Wd Gd 9p 6s")).Capture();
        // East's three 1s laid open, as a claimed pung.
        PlayerHand& hand = state.hands[kSeat0];
        for (int copy = 0; copy < kTilesPerSet; ++copy) {
            ASSERT_TRUE(hand.RemoveConcealed(T("1s")));
        }
        hand.melds.push_back({MeldKind::Pung, false, T("1s"), kSeat1, true, T("1s")});
        EXPECT_TRUE(Refusal(state).empty()) << Refusal(state).c_str();
        state.settings.rules.closedCalling = true;
        EXPECT_NE(Refusal(state).find("an open meld"), String::npos);
        state.settings.rules.lockedCalling = false;
        EXPECT_TRUE(Refusal(state).empty()) << Refusal(state).c_str();
    }

}  // namespace BECore::Mahjong::Tests
