#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The hand under the draft preset `riichi`: the model lists and accepts a win exactly when it has a yaku or a yakuman and, on another
/// seat's tile, the seat is not in furiten; its wall, kongs, indicators and declared hands stay sound.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeeds = 200;
        /// The most kongs on the table, one per replacement tile.
        constexpr int kMostKongs = 4;

        /// How often each answer came up, so that the check is not one of a single side.
        struct Seen {
            int withYaku = 0;
            int withoutYaku = 0;
            /// Of those without a yaku, the hands that hold dora: dora alone is none.
            int doraOnly = 0;
            /// The discards that declared the calling hand.
            int declarations = 0;
            /// Of the tiles of others with a yaku, the ones furiten took away.
            int furiten = 0;
        };

        bool Completes(const PlayerHand& hand, Tile tile) {
            TileCounts counts = CountTiles(hand.concealed);
            ++counts[tile.Id()];
            return IsWinningShape(counts, static_cast<int>(hand.melds.size()), true);
        }

        /// Furiten as the test sees it for itself: what each seat has discarded and whether a tile that completes its hand went by.
        struct Watched {
            Array<Vector<Tile>, kSeatCount> discards;
            Array<bool, kSeatCount> passed{};

            bool IsFuriten(const HandModel& model, Seat seat) const {
                const PlayerHand& hand = model.GetHand(seat);
                return passed[seat] || eastl::any_of(discards[seat].begin(), discards[seat].end(), [&hand](Tile tile) { return Completes(hand, tile); });
            }
        };

        /// The first declaring discard of `actions`, null when none is listed or a win is: a win comes first.
        const HandAction* FindDeclaration(const Vector<HandAction>& actions) {
            if (Has(actions, HandAction::MakeDeclareWin())) {
                return nullptr;
            }
            const auto found = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) { return action.declareCalling; });
            return found != actions.end() ? &*found : nullptr;
        }

        /// `listed` of a win of `seat` on `tile` is as its shape, its yaku and, on a tile of another seat, `furiten` say. `model` is the
        /// hand as it stood with the tile still to be taken: before the discard or the upgrade for a claim.
        void CheckWin(const HandModel& model, Seat seat, Tile tile, WinSource source, Seat from, bool furiten, bool listed, Seen& seen) {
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
            int dora = 0;
            for (const ScoreLine& line : score.lines) {
                dora += IsDoraLine(line.kind) ? line.doubles : 0;
            }
            const bool yaku = score.limitHand.has_value() || score.doubles > dora;
            const bool barred = source != WinSource::SelfDraw && furiten;
            EXPECT_EQ(listed, yaku && !barred) << "seat " << seat << " on " << ToStd(ToString(tile)) << " by " << Name(source);
            (yaku ? seen.withYaku : seen.withoutYaku) += 1;
            seen.doraOnly += !yaku && dora > 0 ? 1 : 0;
            seen.furiten += yaku && barred ? 1 : 0;
        }

        bool ListsMahjong(const HandModel& model, Seat seat) {
            return Has(model.LegalActions(seat), HandAction::MakeClaim(ClaimKind::Mahjong));
        }

        bool CompletesOrphans(const PlayerHand& hand, Tile tile) {
            TileCounts counts = CountTiles(hand.concealed);
            ++counts[tile.Id()];
            return IsThirteenOrphans(counts);
        }

        /// The hand of `seed` played by four computers of Normal, which declare whenever they may (of their own they never do here),
        /// every chance to win checked on the way.
        void PlayChecked(uint32_t seed, Seen& seen) {
            const MahjongSettings settings = RiichiSettings();
            MahjongRng rng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            Watched watched;
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                if (model.GetPhase() == Phase::Discard) {
                    const Seat seat = model.CurrentSeat();
                    if (const Tile drawn = model.DrawnTile(seat); drawn.IsValid()) {
                        CheckWin(model, seat, drawn, WinSource::SelfDraw, seat, watched.IsFuriten(model, seat), Has(model.LegalActions(seat), HandAction::MakeDeclareWin()), seen);
                    }
                }
                const HandModel before = model;
                const Seat actor = ComputerTable::NextActor(model);
                const Vector<HandAction> actions = model.LegalActions(actor);
                HandAction taken;
                if (const HandAction* declaration = FindDeclaration(actions)) {
                    taken = *declaration;
                    ASSERT_TRUE(model.Apply(actor, taken).has_value()) << "seed " << seed;
                    ++seen.declarations;
                } else {
                    const StepResult result = table.Step(model);
                    ASSERT_TRUE(result.has_value()) << "seed " << seed;
                    taken = *result;
                }
                const bool robbable = taken.kind == ActionKind::UpgradeKong;
                const bool concealed = taken.kind == ActionKind::ConcealedKong;
                if (taken.kind == ActionKind::Discard) {
                    // The seat's own discard forgets what went by it, unless it declared with an earlier one.
                    if (taken.declareCalling || !before.GetHand(actor).callingDeclared) {
                        watched.passed[actor] = false;
                    }
                    watched.discards[actor].push_back(taken.tile);
                } else if (!robbable && !concealed) {
                    continue;
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (seat == actor) {
                        continue;
                    }
                    const PlayerHand& hand = before.GetHand(seat);
                    const bool furiten = watched.IsFuriten(before, seat);
                    if (concealed) {
                        // Only thirteen orphans, a yakuman, rob a concealed kong.
                        const bool orphans = CompletesOrphans(hand, taken.tile);
                        EXPECT_EQ(ListsMahjong(model, seat), orphans && !furiten) << "seed " << seed << " seat " << seat << " on the concealed kong of " << ToStd(ToString(taken.tile));
                        watched.passed[seat] = watched.passed[seat] || orphans;
                    } else {
                        CheckWin(before, seat, taken.tile, robbable ? WinSource::RobbedKong : WinSource::Discard, actor, furiten, ListsMahjong(model, seat), seen);
                        watched.passed[seat] = watched.passed[seat] || Completes(hand, taken.tile);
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
            const MahjongSettings settings = RiichiSettings();
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, east, WallShapeOf(settings.rules)), MakeSeatWinds(east), Wind::East).has_value());
            return model;
        }

        /// The kongs on the table, the wall and the indicators are as the rules have them, and the restored hand is the same hand.
        /// Returns the number of kongs.
        int CheckSound(const HandModel& model, const String& where) {
            int kongs = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Vector<Meld>& melds = model.GetHand(seat).melds;
                kongs += static_cast<int>(eastl::count_if(melds.begin(), melds.end(), [](const Meld& meld) { return meld.kind == MeldKind::Kong; }));
            }
            EXPECT_LE(kongs, kMostKongs) << where;
            const HandState state = model.Capture();
            EXPECT_EQ(state.openIndicators + state.pendingIndicators, 1 + kongs) << where;
            EXPECT_EQ(model.OpenDoraIndicators().size(), static_cast<size_t>(state.openIndicators)) << where;
            EXPECT_EQ(state.loose.size(), kDoraWallShape.reserve) << where;

            const std::expected<HandModel, String> restored = HandModel::Restore(state);
            EXPECT_TRUE(restored.has_value()) << where << ": " << restored.error().c_str();
            if (!restored.has_value()) {
                return kongs;
            }
            EXPECT_EQ(Snapshot(*restored), Snapshot(model)) << where;
            EXPECT_EQ(restored->OpenDoraIndicators(), model.OpenDoraIndicators()) << where;
            EXPECT_EQ(restored->Capture().pendingIndicators, state.pendingIndicators) << where;
            EXPECT_EQ(restored->BarredDiscards(), model.BarredDiscards()) << where;
            EXPECT_EQ(WallTileIds(restored->GetWall()), WallTileIds(model.GetWall())) << where;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(restored->GetHand(seat) == model.GetHand(seat)) << where << " seat " << seat;
                EXPECT_EQ(restored->LegalActions(seat), model.LegalActions(seat)) << where;
            }
            return kongs;
        }

    }  // namespace

    TEST(RiichiPlayTest, AWinIsListedExactlyWhenItHasAYakuAndNoFuritenBarsIt) {
        Seen seen;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            PlayChecked(seed, seen);
        }
        EXPECT_GT(seen.withYaku, 0);
        EXPECT_GT(seen.withoutYaku, 0);
        EXPECT_GT(seen.doraOnly, 0);
        EXPECT_GT(seen.declarations, 0);
        EXPECT_GT(seen.furiten, 0);
    }

    TEST(RiichiPlayTest, PlayoutsKeepTheStateRestorableAndTheIndicatorsOnePerKong) {
        const MahjongSettings settings = RiichiSettings();
        int mostKongs = 0;
        int declaredSteps = 0;
        // Each seed is played twice: by random hands, which get to kongs, and by computers, which get to wait and so to declare.
        for (uint32_t game = 0; game < 2 * kSeeds; ++game) {
            const uint32_t seed = 1 + game / 2;
            const bool byComputers = game % 2 != 0;
            MahjongRng rng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                mostKongs = eastl::max(mostKongs, CheckSound(model, Format("seed {} step {} computers {}", seed, step, byComputers)));
                ASSERT_FALSE(HasFailure());
                declaredSteps += model.GetPhase() == Phase::Discard && model.GetHand(model.CurrentSeat()).callingDeclared ? 1 : 0;
                const Seat actor = byComputers ? ComputerTable::NextActor(model) : NextActor(model, rng);
                const Vector<HandAction> actions = model.LegalActions(actor);
                if (const HandAction* declaration = FindDeclaration(actions)) {
                    ASSERT_TRUE(model.Apply(actor, *declaration).has_value()) << "seed " << seed;
                    continue;
                }
                if (byComputers) {
                    ASSERT_TRUE(table.Step(model).has_value()) << "seed " << seed;
                    continue;
                }
                // Kongs and pungs first: random play almost never gets to a kong.
                const auto greedy = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) {
                    return action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong ||
                           (action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong && action.claim != ClaimKind::Chow);
                });
                ASSERT_TRUE(model.Apply(actor, greedy != actions.end() ? *greedy : Choose(actions, Mode::NeverWin, rng)).has_value()) << "seed " << seed;
            }
        }
        EXPECT_GE(mostKongs, 2) << "the playouts reach more than one kong";
        EXPECT_GT(declaredSteps, 0) << "the playouts reach a turn of a declared seat";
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
