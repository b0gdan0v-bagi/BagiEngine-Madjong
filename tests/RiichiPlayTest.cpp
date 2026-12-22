#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The hand under the draft preset `riichi`: the model lists and accepts a win exactly when it has a yaku or a yakuman.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeeds = 200;

        /// How often each answer came up, so that the check is not one of a single side.
        struct Seen {
            int withYaku = 0;
            int withoutYaku = 0;
        };

        /// `listed` of a win of `seat` on `tile` is as its shape and its yaku say. `model` is the hand as it stood with the tile still
        /// to be taken: before the discard or the upgrade for a claim.
        void CheckWin(const HandModel& model, Seat seat, Tile tile, WinSource source, Seat from, bool listed, Seen& seen) {
            const PlayerHand& hand = model.GetHand(seat);
            TileCounts counts = CountTiles(hand.concealed);
            if (source != WinSource::SelfDraw) {
                ++counts[tile.Id()];
            }
            if (!IsWinningShape(counts, static_cast<int>(hand.melds.size()), true)) {
                EXPECT_FALSE(listed) << "seat " << seat << " has no shape on " << ToStd(ToString(tile));
                return;
            }
            const bool loose = source == WinSource::SelfDraw && model.Capture().drawnLoose;
            const HandResult win{.kind = ResultKind::Win,
                                 .winner = seat,
                                 .winningTile = tile,
                                 .source = source,
                                 .from = from,
                                 .loose = loose,
                                 .lastLiveTile = source == WinSource::SelfDraw && !loose && model.GetWall().LiveCount() == 0};
            const ScoreBreakdown score = ScoreSeat(MakeWinInput(model, win));
            const bool yaku = score.limitHand.has_value() || score.doubles > 0;
            EXPECT_EQ(listed, yaku) << "seat " << seat << " on " << ToStd(ToString(tile)) << " by " << Name(source);
            (yaku ? seen.withYaku : seen.withoutYaku) += 1;
        }

        bool ListsMahjong(const HandModel& model, Seat seat) {
            return Has(model.LegalActions(seat), HandAction::MakeClaim(ClaimKind::Mahjong));
        }

        /// The hand of `seed` played by four computers of Normal, every chance to win checked on the way.
        void PlayChecked(uint32_t seed, Seen& seen) {
            const MahjongSettings settings = RiichiSettings();
            MahjongRng rng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                if (model.GetPhase() == Phase::Discard) {
                    const Seat seat = model.CurrentSeat();
                    if (const Tile drawn = model.DrawnTile(seat); drawn.IsValid()) {
                        CheckWin(model, seat, drawn, WinSource::SelfDraw, seat, Has(model.LegalActions(seat), HandAction::MakeDeclareWin()), seen);
                    }
                }
                const HandModel before = model;
                const Seat actor = ComputerTable::NextActor(model);
                const StepResult taken = table.Step(model);
                ASSERT_TRUE(taken.has_value()) << "seed " << seed;
                const bool robbable = taken->kind == ActionKind::UpgradeKong;
                if (taken->kind != ActionKind::Discard && !robbable) {
                    continue;
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (seat != actor) {
                        CheckWin(before, seat, taken->tile, robbable ? WinSource::RobbedKong : WinSource::Discard, actor, ListsMahjong(model, seat), seen);
                    }
                }
            }
        }

        /// East discards the 3m that South takes for a chow; South then waits on 5m and 9s with no yaku.
        FixedWallSpec OpenYakulessSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 4p 7p 1s 4s 7s 2m 8m Ew Sw Ww Rd Rd";
            spec.hands[1] = "1m 2m 7p 8p 9p 1s 2s 3s 5m 5m 9s 9s Nw";
            spec.hands[2] = "2p 5p 8p 2s 5s 8s 2m 8m Ew Sw Ww Rd Gd";
            spec.hands[3] = "3p 6p 9p 3s 6s 8s 1m 9m Ew Sw Ww Wd Gd";
            spec.live = "3m 5m Gd Wd 9s";
            return spec;
        }

        /// East waits on the 5s with a closed hand of chows, which has no yaku by a discard; South holds that tile.
        FixedWallSpec ClosedKanchanSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 2p 3p 5p 6p 7p 7m 8m 9m 4s 6s 9s 9s";
            spec.hands[1] = "1m 4m 7m 1s 7s 5s Ew Sw Ww Nw Rd Wd Gd";
            spec.hands[2] = "1m 4m 7m 1s 7s 2p Ew Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "2m 8m 1s 6s 8s 1p 4p 7p Ew Sw Ww Nw Gd";
            spec.live = "Rd 8p";
            return spec;
        }

        HandModel Begin(const FixedWallSpec& spec, Seat east = kSeat0) {
            HandModel model;
            EXPECT_TRUE(model.Begin(RiichiSettings(), MakeFixedWall(spec, false, east), MakeSeatWinds(east), Wind::East).has_value());
            return model;
        }

    }  // namespace

    TEST(RiichiPlayTest, AWinIsListedExactlyWhenItHasAYaku) {
        Seen seen;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            PlayChecked(seed, seen);
        }
        EXPECT_GT(seen.withYaku, 0);
        EXPECT_GT(seen.withoutYaku, 0);
    }

    TEST(RiichiPlayTest, AnOpenHandWithNoYakuCannotWinEitherWay) {
        HandModel model = Begin(OpenYakulessSpec());
        ASSERT_TRUE(model.Discard(kSeat0, T("3m")).has_value());
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Chow, T("1m")).has_value());
        ASSERT_TRUE(model.Discard(kSeat1, T("Nw")).has_value());
        // South may take the 5m for a pung, so it is in the window.
        ASSERT_TRUE(model.Discard(kSeat2, T("5m")).has_value());
        EXPECT_FALSE(ListsMahjong(model, kSeat1));
        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Mahjong)), HandError::CannotWin);
        ASSERT_TRUE(model.Pass(kSeat1).has_value());
        ASSERT_TRUE(Lap(model, "Gd Wd"));
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(model.DrawnTile(kSeat1), T("9s"));
        EXPECT_FALSE(Has(model.LegalActions(kSeat1), HandAction::MakeDeclareWin()));
        EXPECT_EQ(Error(model.DeclareWin(kSeat1)), HandError::CannotWin);
    }

    TEST(RiichiPlayTest, SevenPairsOfMixedSuitsWin) {
        FixedWallSpec spec = ClosedKanchanSpec();
        spec.hands[0] = "2p 2p 5s 6p 6p 7m 7m 9p 9p 3s 3s 2m 2m";
        HandModel model = Begin(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(model.Discard(kSeat1, T("5s")).has_value());
        ASSERT_TRUE(ListsMahjong(model, kSeat0));
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
    }

    TEST(RiichiPlayTest, TheLastDiscardAloneMakesAWinLegal) {
        FixedWallSpec spec = ClosedKanchanSpec();
        HandModel early = Begin(spec);
        ASSERT_TRUE(early.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(early.Discard(kSeat1, T("5s")).has_value());
        EXPECT_FALSE(ListsMahjong(early, kSeat0));

        spec.liveAfterDeal = 2;
        HandModel last = Begin(spec);
        ASSERT_TRUE(last.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(last.Discard(kSeat1, T("5s")).has_value());
        ASSERT_TRUE(ListsMahjong(last, kSeat0));
        ASSERT_TRUE(last.Claim(kSeat0, ClaimKind::Mahjong).has_value());
    }

    TEST(RiichiPlayTest, AWinOfTheFirstTurnIsAYakuman) {
        FixedWallSpec spec = ClosedKanchanSpec();
        spec.live = "5s";
        HandModel dealt = Begin(spec);
        ASSERT_TRUE(dealt.DeclareWin(kSeat0).has_value());
        EXPECT_TRUE(SettleHand(dealt).breakdowns[kSeat0].limitHand == ScoreKind::HeavenlyHand);

        // The same seat as North wins with its first draw.
        spec.hands[1] = "1m 4m 7m 1s 7s 9m Ew Sw Ww Nw Rd Wd Gd";
        spec.live = "Rd Wd Gd 5s";
        HandModel drawn = Begin(spec, kSeat1);
        ASSERT_TRUE(drawn.Discard(kSeat1, T("Rd")).has_value());
        while (drawn.CurrentSeat() != kSeat0) {
            ASSERT_TRUE(drawn.Discard(drawn.CurrentSeat(), drawn.DrawnTile(drawn.CurrentSeat())).has_value());
        }
        ASSERT_TRUE(drawn.DeclareWin(kSeat0).has_value());
        EXPECT_TRUE(SettleHand(drawn).breakdowns[kSeat0].limitHand == ScoreKind::EarthlyHand);
    }

}  // namespace BECore::Mahjong::Tests
