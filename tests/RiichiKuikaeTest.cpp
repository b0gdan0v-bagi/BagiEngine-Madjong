#include <Common/Require.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// The switch `noKuikae`: what a seat may not discard right after its chow or pung.
namespace BECore::Mahjong::Tests {

    namespace {

        /// South can chow East's 4m, 5m and 6m.
        constexpr const char* kChowHand = "3m 4m 4m 5m 5m 6m 6m 7m 1p 1p Ew Ew Sw";
        constexpr uint32_t kPlayoutSeeds = 200;

        MahjongSettings Settings(bool noKuikae) {
            MahjongSettings settings;
            settings.rules.noKuikae = noKuikae;
            return settings;
        }

        FixedWallSpec Spec(const char* south, const char* live, const char* loose = "") {
            FixedWallSpec spec;
            spec.hands[0] = "1p 4p 7p 1s 4s 7s 2p 5p 8p Ww Nw Rd Gd";
            spec.hands[1] = south;
            spec.hands[2] = "3p 6p 9p 3s 6s 9s 2s 5s 8s Ww Nw Rd Wd";
            spec.hands[3] = "3p 6p 9p 3s 6s 9s 2s 5s 8s Ww Nw Gd Wd";
            spec.live = live;
            spec.loose = loose;
            return spec;
        }

        HandModel Begin(const MahjongSettings& settings, const FixedWallSpec& spec) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// South has taken the tile East drew and discarded for a chow from `first`, or for a pung without one.
        HandModel AfterTheClaim(const MahjongSettings& settings, const FixedWallSpec& spec, const char* tile, const char* first = nullptr) {
            HandModel model = Begin(settings, spec);
            EXPECT_TRUE(model.Discard(kSeat0, T(tile)).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, first != nullptr ? ClaimKind::Chow : ClaimKind::Pung, first != nullptr ? T(first) : Tile{}).has_value());
            return model;
        }

        /// The kinds the seat to act holds and cannot discard, in the order of its hand; the model answers as it lists.
        Vector<Tile> Barred(const HandModel& model) {
            const Seat seat = model.CurrentSeat();
            const Vector<HandAction> actions = model.LegalActions(seat);
            Vector<Tile> barred;
            for (const Tile tile : model.GetHand(seat).concealed) {
                const bool listed = Has(actions, HandAction::MakeDiscard(tile));
                HandModel copy = model;
                const HandStatus status = copy.Discard(seat, tile);
                EXPECT_EQ(status.has_value(), listed) << ToStd(ToString(tile));
                if (listed) {
                    continue;
                }
                EXPECT_EQ(Error(status), HandError::BarredDiscard) << ToStd(ToString(tile));
                if (barred.empty() || barred.back() != tile) {
                    barred.push_back(tile);
                }
            }
            return barred;
        }

        Vector<Tile> Tiles(const String& text) {
            return BECore::Tests::Require(ParseTiles(text));
        }

        String Refusal(HandState state) {
            const std::expected<HandModel, String> restored = HandModel::Restore(eastl::move(state));
            return restored.has_value() ? String() : restored.error();
        }

        /// South's 13 tiles as three open pungs and `concealed`, four tiles; East then discards `tile`.
        HandModel WithThreePungs(const MahjongSettings& settings, const char* concealed, const char* tile) {
            const String south = Format("9m 9m 9m 1m 1m 1m 2m 2m 2m {}", concealed);
            HandState state = Begin(settings, Spec(south.c_str(), tile)).Capture();
            PlayerHand& hand = state.hands[kSeat1];
            for (const char* pung : {"9m", "1m", "2m"}) {
                for (int copy = 0; copy < kTilesPerSet; ++copy) {
                    EXPECT_TRUE(hand.RemoveConcealed(T(pung)));
                }
                hand.melds.push_back({MeldKind::Pung, false, T(pung), kSeat0, true, T(pung)});
            }
            HandModel model = BECore::Tests::Require(HandModel::Restore(eastl::move(state)));
            EXPECT_TRUE(model.Discard(kSeat0, T(tile)).has_value());
            return model;
        }

    }  // namespace

    // ----- what a claim bars -----

    TEST(RiichiKuikaeTest, EachPlaceOfAChowBarsTheClaimedTileAndTheOtherEnd) {
        struct Case {
            const char* claimed;
            const char* barred;
        };
        for (const Case& chow : {Case{"4m", "4m 7m"}, Case{"5m", "5m"}, Case{"6m", "3m 6m"}}) {
            const HandModel model = AfterTheClaim(Settings(true), Spec(kChowHand, chow.claimed), chow.claimed, "4m");
            EXPECT_EQ(Barred(model), Tiles(chow.barred)) << chow.claimed;
            EXPECT_EQ(Barred(AfterTheClaim(Settings(false), Spec(kChowHand, chow.claimed), chow.claimed, "4m")), Vector<Tile>{}) << chow.claimed;
        }
    }

    TEST(RiichiKuikaeTest, AChowAtTheEndOfASuitHasNoOtherEnd) {
        const Meld low{MeldKind::Chow, false, T("7m"), kSeat0, true, T("7m")};
        const Meld high{MeldKind::Chow, false, T("1m"), kSeat0, true, T("3m")};
        EXPECT_EQ(BarredAfter(low), BarredTiles{T("7m")});
        EXPECT_EQ(BarredAfter(high), BarredTiles{T("3m")});
    }

    TEST(RiichiKuikaeTest, APungBarsTheFourthTile) {
        const FixedWallSpec spec = Spec("3m 5m 5m 5m 6m 7m 8m 1p 1p Ew Ew Sw Sw", "5m");
        EXPECT_EQ(Barred(AfterTheClaim(Settings(true), spec, "5m")), Tiles("5m"));
        EXPECT_EQ(Barred(AfterTheClaim(Settings(false), spec, "5m")), Vector<Tile>{});
    }

    TEST(RiichiKuikaeTest, AClaimThatLeavesNothingToDiscardIsNotOffered) {
        for (const char* tile : {"4m", "7m"}) {
            const HandModel open = WithThreePungs(Settings(false), "4m 5m 6m 7m", tile);
            EXPECT_TRUE(open.AwaitsClaim(kSeat1)) << tile;
            const HandModel model = WithThreePungs(Settings(true), "4m 5m 6m 7m", tile);
            EXPECT_FALSE(model.AwaitsClaim(kSeat1)) << tile;
        }
        // With an 8m in the place of the 7m, something is left.
        const HandModel model = WithThreePungs(Settings(true), "4m 5m 6m 8m", "4m");
        EXPECT_TRUE(Has(model.LegalActions(kSeat1), HandAction::MakeClaim(ClaimKind::Chow, T("4m"))));
    }

    // ----- how long it lasts -----

    TEST(RiichiKuikaeTest, TheBarIsGoneOnTheNextTurn) {
        HandModel model = AfterTheClaim(Settings(true), Spec(kChowHand, "4m Gd Wd Rd 2m"), "4m", "4m");
        ASSERT_TRUE(model.Discard(kSeat1, T("Sw")).has_value());
        EXPECT_TRUE(model.BarredDiscards().empty());
        ASSERT_TRUE(Lap(model, "Gd Wd Rd"));
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        EXPECT_EQ(Barred(model), Vector<Tile>{});
    }

    TEST(RiichiKuikaeTest, AKongAfterTheClaimEndsTheBar) {
        const FixedWallSpec spec = Spec("4m 5m 6m 7m 1m 1m 1m 1m Ew Ew Sw Sw 9m", "4m", "2m");
        HandModel model = AfterTheClaim(Settings(true), spec, "4m", "4m");
        ASSERT_FALSE(model.BarredDiscards().empty());
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat1, T("1m")).has_value());
        EXPECT_TRUE(model.BarredDiscards().empty());
        EXPECT_EQ(Barred(model), Vector<Tile>{});
    }

    // ----- restore -----

    TEST(RiichiKuikaeTest, TheBarIsRestoredAndRefusedWhereNoClaimMakesIt) {
        const HandModel model = AfterTheClaim(Settings(true), Spec(kChowHand, "4m"), "4m", "4m");
        const HandModel restored = BECore::Tests::Require(HandModel::Restore(model.Capture()));
        EXPECT_EQ(restored.BarredDiscards(), model.BarredDiscards());
        EXPECT_EQ(restored.LegalActions(kSeat1), model.LegalActions(kSeat1));

        HandState state = model.Capture();
        state.settings.rules.noKuikae = false;
        EXPECT_NE(Refusal(state).find("tiles are barred"), String::npos) << Refusal(state).c_str();
        state = model.Capture();
        state.drawnTile = T("3m");
        EXPECT_NE(Refusal(state).find("tiles are barred"), String::npos) << Refusal(state).c_str();
        state = model.Capture();
        state.barredDiscards = BarredTiles{T("4m")};
        EXPECT_NE(Refusal(state).find("last claim"), String::npos) << Refusal(state).c_str();
    }

    // ----- the computer -----

    TEST(RiichiKuikaeTest, PlayoutsOfComputersAreNeverRefused) {
        const MahjongSettings settings = Settings(true);
        // Normal and level 7.
        for (const Optional<ComputerLevel> level : {Optional<ComputerLevel>(), Optional<ComputerLevel>(ComputerLevel{7})}) {
            int barred = 0;
            for (uint32_t seed = 0; seed < kPlayoutSeeds; ++seed) {
                MahjongRng rng(seed);
                const Seat east = static_cast<Seat>(seed % kSeatCount);
                HandModel model;
                ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
                ComputerTable table = level.has_value() ? ComputerTable(seed, *level) : ComputerTable(seed);
                for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                    barred += model.BarredDiscards().empty() ? 0 : 1;
                    const StepResult result = table.Step(model);
                    ASSERT_TRUE(result.has_value()) << "seed " << seed << " step " << step << ": " << Name(result.error());
                }
            }
            EXPECT_GT(barred, 0) << "the playouts reach a turn right after a claim";
        }
    }

}  // namespace BECore::Mahjong::Tests
