#include <Common/Require.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/Game/ComputerNetShipped.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The computer player and the sampled worlds under the draft preset `riichi`, which plays with red fives.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr uint32_t kHands = 6;
        constexpr int kWorlds = 8;

        /// Three chows and two pairs: only the discard of a five of dots leaves it waiting.
        constexpr const char* kLoneRed = "1s 2s 3s 7p 8p 9p 4m 5m 6m 9s 9s 1m 1m";
        /// A chow of dots, the red five over, and two pairs: a five of dots is over, plain or red.
        constexpr const char* kBothFives = "0p 5p 6p 7p 1s 2s 3s 4m 5m 6m 9s 9s 1m";
        /// Nobody else holds a pair of anything East lets go.
        constexpr const char* kQuiet = "1p 4p 7p 2s 5s 8s 3m 7m Ew Sw Ww Nw Rd";
        constexpr const char* kQuietToo = "2p 8p 4s 6s 2m 8m Ew Sw Ww Nw Wd Gd Rd";

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = RiichiSettings()) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        FixedWallSpec Spec(const char* east, const char* live, const char* south = kQuiet) {
            FixedWallSpec spec;
            spec.hands[kSeat0] = east;
            spec.hands[kSeat1] = south;
            spec.hands[kSeat2] = kQuietToo;
            spec.hands[kSeat3] = "1p 4p 7p 2s 5s 8s 3m 7m Sw Ww Nw Wd Gd";
            spec.live = live;
            return spec;
        }

        /// What Normal (first) and every level discard on `view`.
        Vector<Tile> Discards(const TableView& view) {
            Vector<Tile> tiles;
            const auto take = [&tiles, &view](ComputerPlayer player) {
                const HandAction action = player.Choose(view);
                EXPECT_EQ(action.kind, ActionKind::Discard);
                EXPECT_TRUE(Has(view.legal, action));
                tiles.push_back(action.tile);
            };
            take(ComputerPlayer(kSeed));
            for (int level = kMinLevel; level <= kMaxLevel; ++level) {
                take(ComputerPlayer(kSeed, ComputerLevel{static_cast<uint8_t>(level)}));
            }
            return tiles;
        }

        bool WastesAny(const TableView& view, const Vector<HandAction>& actions) {
            return eastl::any_of(actions.begin(), actions.end(), [&view](const HandAction& action) { return WastesRedFive(view, action); });
        }

        /// South's window on East's 5p, holding `south`.
        HandModel FivePinClaim(const char* south) {
            HandModel model = Begin(Spec("5p 1s 2s 3s 4s 5s 6s 7s 8s 9s 1m 1m 9m", "9m", south));
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        /// `ViewAfterClaim` of every chow and pung South may make is the view of the model that made it.
        void ExpectViewsAfterClaimsMatch(const HandModel& model) {
            const TableView view = MakeTableView(model, kSeat1);
            int claims = 0;
            for (const HandAction& action : view.legal) {
                if (action.kind != ActionKind::Claim || (action.claim != ClaimKind::Pung && action.claim != ClaimKind::Chow)) {
                    continue;
                }
                ++claims;
                HandModel claimed = model;
                ASSERT_TRUE(claimed.Apply(kSeat1, action).has_value());
                const TableView real = MakeTableView(claimed, kSeat1);
                const TableView after = ViewAfterClaim(view, action);
                EXPECT_EQ(after.own.concealed, real.own.concealed);
                EXPECT_EQ(after.own.melds, real.own.melds);
                for (const HandAction& discard : after.legal) {
                    EXPECT_TRUE(Has(real.legal, discard)) << ToStd(ToString(discard.tile));
                }
                for (const HandAction& discard : real.legal) {
                    EXPECT_TRUE(discard.kind != ActionKind::Discard || discard.declareCalling || Has(after.legal, discard)) << ToStd(ToString(discard.tile));
                }
            }
            EXPECT_GT(claims, 0);
        }

        /// The world of `view` restores (so every red five is in it once), is what the seat sees and takes what the seat may do.
        void ExpectWorldFits(const TableView& view, MahjongRng& rng, const String& where) {
            const Optional<HandModel> world = SampleWorld(view, rng);
            ASSERT_TRUE(world.has_value()) << where;
            // A sampled world has no moves.
            ASSERT_TRUE(SameTableView(view, MakeTableView(*world, view.seat), {.moves = true})) << where;
            for (const HandAction& action : view.legal) {
                HandModel copy = *world;
                EXPECT_TRUE(copy.Apply(view.seat, action).has_value()) << where << ": " << Name(action.kind);
            }
            for (Seat other = 0; other < kSeatCount; ++other) {
                for (const Tile tile : world->GetHand(other).concealed) {
                    // The owner of a robbed kong holds the tile the window shows.
                    if (other != view.seat && tile.IsRed() && tile != view.pendingTile) {
                        EXPECT_FALSE(view.redVisible[static_cast<size_t>(tile.Suit()) - 1]) << where << " seat " << static_cast<int>(other);
                    }
                }
            }
        }

    }  // namespace

    TEST(ComputerRedFiveTest, AComputerWithOnlyTheRedFiveDiscardsIt) {
        const HandModel model = Begin(Spec(kLoneRed, "0p"));
        for (const Tile tile : Discards(MakeTableView(model, kSeat0))) {
            EXPECT_EQ(tile, T("0p"));
        }
    }

    TEST(ComputerRedFiveTest, AComputerWithAPlainAndARedFiveKeepsTheRed) {
        const HandModel model = Begin(Spec(kBothFives, "1m"));
        const TableView view = MakeTableView(model, kSeat0);
        ASSERT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("0p"))));
        ASSERT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("5p"))));
        for (const Tile tile : Discards(view)) {
            EXPECT_EQ(tile, T("5p"));
        }
        const ComputerNet& net = BECore::Tests::Require(ShippedNet());
        EXPECT_FALSE(WastesRedFive(view, ChooseByNet(view, net)));
        EXPECT_FALSE(WastesAny(view, RankByNet(view, net)));
    }

    TEST(ComputerRedFiveTest, TheOneSuitPlanLetsTheRedFiveOfAnotherSuitGo) {
        const HandModel model = Begin(Spec("1s 2s 3s 4s 6s 7s 8s 9s Rd Rd Gd Gd 3m", "0p"));
        const TableView view = MakeTableView(model, kSeat0);
        MahjongRng rng(kSeed);
        const LevelProfile profile{.handPlan = kHandPlanOneSuit};
        ASSERT_EQ(ActiveHandPlan(view, profile), kHandPlanOneSuit);
        const Tile chosen = ChoosePlanDiscard(view, rng, profile, kHandPlanOneSuit);
        EXPECT_TRUE(Has(view.legal, HandAction::MakeDiscard(chosen))) << ToStd(ToString(chosen));
        EXPECT_TRUE(chosen == T("0p") || chosen == T("3m")) << ToStd(ToString(chosen));
    }

    TEST(ComputerRedFiveTest, AClaimLaysTheRedFiveDown) {
        const HandModel model = FivePinClaim("0p 5p 5p 1s 4s 7s 2m 5m 8m Sw Ww Nw Gd");
        const TableView view = MakeTableView(model, kSeat1);
        ASSERT_TRUE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, false)));
        ASSERT_TRUE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true)));
        EXPECT_TRUE(WastesRedFive(view, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, false)));
        for (const RatedClaim& claim : RateClaims(view, Shanten(CountTiles(view.own.concealed), 0), kNormalProfile)) {
            EXPECT_TRUE(claim.action.takesRed) << Name(claim.action.claim);
        }
        EXPECT_FALSE(WastesAny(view, ClaimCandidates(view, HandAction::MakePass(), static_cast<int>(view.legal.size()))));
    }

    TEST(ComputerRedFiveTest, TheViewAfterAClaimKeepsTheFaces) {
        ExpectViewsAfterClaimsMatch(FivePinClaim("0p 5p 5p 1s 4s 7s 2m 5m 8m Sw Ww Nw Gd"));
        ExpectViewsAfterClaimsMatch(FivePinClaim("3p 4p 0p 5p 6p 7p 2m 5m 8m Sw Ww Nw Gd"));
    }

    TEST(ComputerRedFiveTest, ComputersOfEveryLevelPlayHandsOutWithoutWastingARedFive) {
        int redSeen = 0;
        for (int level = kMinLevel; level <= kMaxLevel; ++level) {
            for (uint32_t seed = 0; seed < kHands; ++seed) {
                MahjongRng rng(seed + 300);
                const MahjongSettings settings = RiichiSettings();
                HandModel model;
                ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
                ComputerTable table(seed, ComputerLevel{static_cast<uint8_t>(level)});
                MahjongRng worldRng(seed);
                for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                    const Seat actor = ComputerTable::NextActor(model);
                    const TableView view = MakeTableView(model, actor);
                    const StepResult taken = table.Step(model);
                    ASSERT_TRUE(taken.has_value()) << "level " << level << " seed " << seed;
                    EXPECT_FALSE(WastesRedFive(view, *taken)) << "level " << level << " seed " << seed << " step " << step;
                    redSeen += view.redVisible[0] || view.redVisible[1] || view.redVisible[2] ? 1 : 0;
                    // One level's hands are enough for the worlds: they read the view, not who played.
                    if (level == kMinLevel) {
                        for (int world = 0; world < kWorlds; ++world) {
                            ASSERT_NO_FATAL_FAILURE(ExpectWorldFits(view, worldRng, Format("seed {} step {} world {}", seed, step, world)));
                        }
                    }
                }
            }
        }
        EXPECT_GT(redSeen, 0);
    }

    TEST(ComputerRedFiveTest, AConcealedKongOfFivesTheRulesShowIsInEveryWorld) {
        HandModel model = Begin(Spec("5p 5p 5p 0p 1s 2s 3s 4m 5m 6m 9s 9s 1m", "1m"));
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(model.Discard(kSeat0, T("1m")).has_value());
        while (model.GetPhase() == Phase::Claim) {
            ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
        }
        const TableView view = MakeTableView(model, kSeat1);
        ASSERT_EQ(view.seats[kSeat0].shownKongs.size(), 1U);
        EXPECT_TRUE(view.seats[kSeat0].shownKongs[0].red);
        EXPECT_TRUE(view.redVisible[0]);
        EXPECT_EQ(UnseenCopies(view, T("5p")), 0);
        MahjongRng rng(kSeed);
        for (int world = 0; world < kWorlds; ++world) {
            const Optional<HandModel> sampled = SampleWorld(view, rng);
            ASSERT_TRUE(sampled.has_value());
            EXPECT_EQ(sampled->GetHand(kSeat0).melds, model.GetHand(kSeat0).melds);
            EXPECT_TRUE(SameTableView(view, MakeTableView(*sampled, kSeat1), {.moves = true}));
        }
    }

    TEST(ComputerRedFiveTest, AHiddenConcealedKongOfFivesHoldsTheRedOne) {
        MahjongSettings faceDown = RiichiSettings();
        faceDown.rules.shownConcealedKong = false;
        HandModel model = Begin(Spec("5p 5p 5p 0p 1s 2s 3s 4m 5m 6m 9s 9s 1m", "1m"), faceDown);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(model.Discard(kSeat0, T("1m")).has_value());
        while (model.GetPhase() == Phase::Claim) {
            ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
        }
        const TableView view = MakeTableView(model, kSeat1);
        ASSERT_EQ(view.seats[kSeat0].concealedKongs, 1);
        EXPECT_FALSE(view.redVisible[0]);
        MahjongRng rng(kSeed);
        int fives = 0;
        for (int world = 0; world < kWorlds * kWorlds; ++world) {
            const Optional<HandModel> sampled = SampleWorld(view, rng);
            ASSERT_TRUE(sampled.has_value());
            ASSERT_EQ(sampled->GetHand(kSeat0).melds.size(), 1U);
            const Meld kong = sampled->GetHand(kSeat0).melds.front();
            EXPECT_EQ(kong.red, kong.first.Rank() == Tile::kRedRank) << ToStd(ToString(kong.first));
            fives += kong.first == T("5p") ? 1 : 0;
        }
        EXPECT_GT(fives, 0);
    }

    TEST(ComputerRedFiveTest, AViewThatContradictsItselfHasNoWorld) {
        const HandModel model = Begin(Spec(kBothFives, "1m"));
        TableView twice = MakeTableView(model, kSeat0);
        twice.doraIndicators = {T("0p")};
        MahjongRng rng(kSeed);
        EXPECT_FALSE(SampleWorld(twice, rng).has_value());

        TableView unseen = MakeTableView(model, kSeat0);
        unseen.redVisible[0] = false;
        EXPECT_FALSE(SampleWorld(unseen, rng).has_value());
    }

}  // namespace BECore::Mahjong::Tests
