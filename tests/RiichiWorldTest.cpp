#include <Common/Require.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/HandModel.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// The sampled worlds of a hand under the wall with dora and the kong switches: every view gives a world that equals it.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeeds = 60;
        constexpr int kWorlds = 40;
        /// A minimum that some winning hands of the classic reach and others do not.
        constexpr int kSomeHandsMinimum = 40;

        MahjongSettings Settings(int minimum = 0) {
            MahjongSettings settings;
            settings.rules.doraWall = true;
            settings.rules.heldTileKongs = true;
            settings.rules.orphansRobConcealedKong = true;
            settings.rules.quietLastTile = true;
            settings.rules.closedCalling = true;
            settings.rules.lockedCalling = true;
            settings.rules.furiten = true;
            settings.rules.noKuikae = true;
            settings.rules.allRonWin = true;
            settings.rules.abortiveDraws = true;
            settings.rules.play.callingRequired = false;
            settings.rules.play.minimumScore = minimum;
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = Settings()) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, kDoraWallShape), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// Every other seat of the world has the discards of the view, and only a declared one has let a tile go by: when a kind that
        /// went by it completes its hand.
        void ExpectFuritenFromTheView(const TableView& view, const HandModel& world, const String& where) {
            const TableView seen = MakeTableView(world, view.seat);
            for (Seat other = 0; other < kSeatCount; ++other) {
                EXPECT_EQ(seen.seats[other].discardedKinds, view.seats[other].discardedKinds) << where << " seat " << other;
                // The owner of a kong that is being robbed holds a tile more than a waiting hand.
                if (other == view.seat || (view.phase == Phase::RobKong && other == view.currentSeat)) {
                    continue;
                }
                PlayerHand passed = world.GetHand(other);
                passed.discardedKinds = view.seats[other].passedKinds;
                if (view.phase == Phase::Claim && other != view.currentSeat && passed.discardedKinds[view.pendingTile.Id()] > 0) {
                    --passed.discardedKinds[view.pendingTile.Id()];
                }
                passed.passedWin = false;
                const bool expected = view.seats[other].callingDeclared && IsFuriten(passed, view.rules.sevenPairsAnySuits);
                EXPECT_EQ(world.GetHand(other).passedWin, expected) << where << " seat " << other;
            }
        }

        /// The world of `seat` equals what the seat sees, holds the indicators of the hand and accepts what the seat may do.
        void ExpectWorldFits(const HandModel& model, Seat seat, MahjongRng& rng, const String& where) {
            const TableView view = MakeTableView(model, seat);
            const Optional<HandModel> world = SampleWorld(view, rng);
            ASSERT_TRUE(world.has_value()) << where;
            // A sampled world has no moves.
            ASSERT_TRUE(SameTableView(view, MakeTableView(*world, seat), {.moves = true})) << where;
            EXPECT_EQ(world->Capture().pendingIndicators, model.Capture().pendingIndicators) << where;
            ExpectFuritenFromTheView(view, *world, where);
            for (const HandAction& action : view.legal) {
                HandModel copy = *world;
                EXPECT_TRUE(copy.Apply(seat, action).has_value()) << where << ": " << Name(action.kind) << " is refused in the world";
            }
        }

        void ExpectWorldsFit(const HandModel& model, Seat seat, const String& where) {
            MahjongRng rng(17);
            for (int i = 0; i < kWorlds; ++i) {
                ASSERT_NO_FATAL_FAILURE(ExpectWorldFits(model, seat, rng, Format("{} world {}", where, i)));
            }
        }

        /// A kong whenever one is listed, else a pung, else what `Choose` takes: random play almost never meets the states of kongs.
        HandAction ChooseKongs(const Vector<HandAction>& actions, Mode mode, MahjongRng& rng) {
            for (const HandAction& action : actions) {
                if (action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Kong)) {
                    return action;
                }
            }
            for (const HandAction& action : actions) {
                if (action.kind == ActionKind::Claim && action.claim == ClaimKind::Pung) {
                    return action;
                }
            }
            return Choose(actions, mode, rng);
        }

        /// South holds three 6p, three 3p and four 1s; East draws a 6p.
        FixedWallSpec TwoPungsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1m 4m 7m 1p 4p 7p 9s Ew Sw Ww Rd Wd Gd";
            spec.hands[1] = "6p 6p 6p 3p 3p 3p 1s 1s 1s 1s 2m 5s 8s";
            spec.hands[2] = "1m 4m 7m 1p 4p 7p 9s Ew Sw Ww Nw 9m 9s";
            spec.hands[3] = "1m 4m 7m 1p 4p 7p 2s Ew Sw Ww Nw 8m 9p";
            spec.live = "6p Rd 3p Wd Gd Nw 9m";
            return spec;
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// South takes East's 6p for a pung.
        HandModel AfterThePung(const MahjongSettings& settings) {
            HandModel model = Begin(TwoPungsSpec(), settings);
            EXPECT_TRUE(model.Discard(kSeat0, T("6p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            return model;
        }

        /// From there South takes West's 3p for a second pung, and a round later draws 9m: two kongs may be added.
        HandModel WithTwoAddedKongs(const MahjongSettings& settings = Settings()) {
            HandModel model = AfterThePung(settings);
            Discard(model, "5s");
            Discard(model, "Rd");
            EXPECT_TRUE(model.Discard(kSeat3, T("3p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            Discard(model, "2m");
            Discard(model, "Wd");
            Discard(model, "Gd");
            Discard(model, "Nw");
            return model;
        }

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

    }  // namespace

    TEST(RiichiWorldTest, EveryDecisionOfPlayoutsHasAWorld) {
        int added = 0;
        int waiting = 0;
        int shown = 0;
        for (uint32_t seed = 0; seed < kSeeds; ++seed) {
            MahjongRng rng(seed + 700);
            MahjongSettings settings = Settings(seed % 3 == 0 ? kSomeHandsMinimum : 0);
            // Half the hands with the concealed kongs of the others named in the view, half with them face down.
            settings.rules.shownConcealedKong = seed % 4 < 2;
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            const Mode mode = seed % 2 == 0 ? Mode::SeekWin : Mode::NeverWin;
            MahjongRng worldRng(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const Vector<HandAction> actions = model.LegalActions(seat);
                    if (actions.empty()) {
                        continue;
                    }
                    for (const HandAction& action : actions) {
                        added += action.kind == ActionKind::UpgradeKong ? 1 : 0;
                    }
                    waiting += model.Capture().pendingIndicators > 0 ? 1 : 0;
                    for (const PublicSeat& info : MakeTableView(model, seat).seats) {
                        shown += static_cast<int>(info.shownKongs.size());
                    }
                    ASSERT_NO_FATAL_FAILURE(ExpectWorldFits(model, seat, worldRng, Format("seed {} step {} seat {}", seed, step, seat)));
                }
                const Seat actor = NextActor(model, rng);
                ASSERT_TRUE(model.Apply(actor, ChooseKongs(model.LegalActions(actor), mode, rng)).has_value()) << "seed " << seed;
            }
        }
        EXPECT_GT(added, 0) << "the playouts reach a turn with an added kong";
        EXPECT_GT(waiting, 0) << "the playouts reach a hand with an indicator that waits";
        EXPECT_GT(shown, 0) << "the playouts reach a concealed kong the view names";
    }

    TEST(RiichiWorldTest, EveryDecisionOfDeclaredHandsHasAWorld) {
        // Random play almost never waits: computers build the hands and every listed declaration is taken.
        int locked = 0;
        for (uint32_t seed = 0; seed < kSeeds; ++seed) {
            MahjongRng rng(seed + 900);
            const MahjongSettings settings = Settings(seed % 3 == 0 ? kSomeHandsMinimum : 0);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            MahjongRng worldRng(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                const Seat actor = ComputerTable::NextActor(model);
                if (model.GetHand(actor).callingDeclared) {
                    ++locked;
                    ASSERT_NO_FATAL_FAILURE(ExpectWorldFits(model, actor, worldRng, Format("seed {} step {}", seed, step)));
                }
                const Vector<HandAction> actions = model.LegalActions(actor);
                const auto declaration = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) { return action.declareCalling; });
                if (declaration != actions.end()) {
                    ASSERT_TRUE(model.Apply(actor, *declaration).has_value()) << "seed " << seed;
                } else {
                    ASSERT_TRUE(table.Step(model).has_value()) << "seed " << seed;
                }
            }
        }
        EXPECT_GT(locked, 0) << "the playouts reach a decision of a declared seat";
    }

    TEST(RiichiWorldTest, TheWorldHoldsTheDrawnTileOfTheView) {
        // The same fourteen tiles of East, once with the 1m drawn and once with the 9s.
        FixedWallSpec first = TwoPungsSpec();
        first.live = "9s";
        FixedWallSpec second = TwoPungsSpec();
        second.hands[0] = "4m 7m 1p 4p 7p 9s 9s Ew Sw Ww Rd Wd Gd";
        second.live = "1m";
        for (const int minimum : {0, kSomeHandsMinimum}) {
            Vector<Tile> drawn;
            for (const FixedWallSpec& spec : {first, second}) {
                const HandModel model = Begin(spec, Settings(minimum));
                const TableView view = MakeTableView(model, kSeat0);
                MahjongRng rng(9);
                const Optional<HandModel> world = SampleWorld(view, rng);
                ASSERT_TRUE(world.has_value());
                EXPECT_EQ(world->DrawnTile(kSeat0), view.drawnTile);
                drawn.push_back(world->DrawnTile(kSeat0));
            }
            EXPECT_EQ(drawn, (Vector<Tile>{T("9s"), T("1m")})) << minimum;
        }
    }

    TEST(RiichiWorldTest, TwoAddedKongsListedNeedNoNamedTile) {
        for (const int minimum : {0, kSomeHandsMinimum}) {
            const HandModel model = WithTwoAddedKongs(Settings(minimum));
            const Vector<HandAction> actions = model.LegalActions(kSeat1);
            ASSERT_TRUE(Has(actions, HandAction::MakeUpgradeKong(T("6p"))));
            ASSERT_TRUE(Has(actions, HandAction::MakeUpgradeKong(T("3p"))));
            ExpectWorldsFit(model, kSeat1, Format("two added kongs, minimum {}", minimum));
        }
    }

    TEST(RiichiWorldTest, NothingIsDrawnInTheWorldRightAfterAClaim) {
        const HandModel model = AfterThePung(Settings());
        ASSERT_EQ(model.GetHand(kSeat1).CountConcealed(T("1s")), kCopiesPerTile);
        ExpectWorldsFit(model, kSeat1, "after a pung");
        MahjongRng rng(3);
        const Optional<HandModel> world = SampleWorld(MakeTableView(model, kSeat1), rng);
        ASSERT_TRUE(world.has_value());
        EXPECT_FALSE(world->DrawnTile(kSeat1).IsValid());
    }

    TEST(RiichiWorldTest, AnIndicatorThatWaitsIsOneInTheWorld) {
        HandModel model = WithTwoAddedKongs();
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("6p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(model.Capture().pendingIndicators, 1);
        ExpectWorldsFit(model, kSeat1, "after an added kong");
    }

    TEST(RiichiWorldTest, ANineTerminalsTurnListsTheAbortInEveryWorld) {
        FixedWallSpec spec = OrphansSpec();
        spec.hands[0] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2s 3s 4s 5p";
        spec.live = "5m";
        const HandModel model = Begin(spec);
        ASSERT_TRUE(Has(model.LegalActions(kSeat0), HandAction::MakeAbortDraw()));
        ExpectWorldsFit(model, kSeat0, "nine terminals");
    }

    TEST(RiichiWorldTest, TheWindowOnAConcealedKongHoldsItsFourTiles) {
        HandModel model = Begin(OrphansSpec());
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("9s")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ExpectWorldsFit(model, kSeat2, "concealed kong window");
        MahjongRng rng(5);
        const Optional<HandModel> world = SampleWorld(MakeTableView(model, kSeat2), rng);
        ASSERT_TRUE(world.has_value());
        EXPECT_EQ(world->GetHand(kSeat0).CountConcealed(T("9s")), kCopiesPerTile);
        EXPECT_TRUE(world->GetHand(kSeat0).melds.empty());
    }

}  // namespace BECore::Mahjong::Tests
