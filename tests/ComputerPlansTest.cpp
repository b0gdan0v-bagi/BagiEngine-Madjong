#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Match.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/MatchTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kRngSeed = 1;
        constexpr int kLiveForValues = 60;
        constexpr Array<int, 3> kPlans = {kHandPlanOneSuit, kHandPlanPungs, kHandPlanConcealed};
        constexpr int kLaterDiscard = 3;

        LevelProfile PlanProfile(int plan, int fromDiscard = 0) {
            LevelProfile profile = kNormalProfile;
            profile.handPlan = plan;
            profile.planFromDiscard = fromDiscard;
            return profile;
        }

        TurnDecision TurnOf(const TableView& view, const LevelProfile& profile) {
            MahjongRng rng(kRngSeed);
            return DecideTurn(view, rng, profile);
        }

        ClaimDecision ClaimOf(const TableView& view, const LevelProfile& profile) {
            MahjongRng rng(kRngSeed);
            return DecideClaim(view, rng, profile);
        }

        /// `profile` and `reference` decide `view` the same way: the action, the step and the place of the rng afterwards.
        ::testing::AssertionResult PlaysAs(const TableView& view, const LevelProfile& profile, const LevelProfile& reference) {
            MahjongRng played(kRngSeed);
            MahjongRng expected(kRngSeed);
            bool same = false;
            if (view.phase == Phase::Discard) {
                const TurnDecision a = DecideTurn(view, played, profile);
                const TurnDecision b = DecideTurn(view, expected, reference);
                same = a.action == b.action && a.step == b.step;
            } else {
                const ClaimDecision a = DecideClaim(view, played, profile);
                const ClaimDecision b = DecideClaim(view, expected, reference);
                same = a.action == b.action && a.step == b.step;
            }
            if (!same) {
                return ::testing::AssertionFailure() << "plan " << profile.handPlan << " chooses otherwise";
            }
            if (RngState(played) != RngState(expected)) {
                return ::testing::AssertionFailure() << "plan " << profile.handPlan << " leaves the rng elsewhere";
            }
            return ::testing::AssertionSuccess();
        }

        ::testing::AssertionResult PlaysAsNormal(const TableView& view, const LevelProfile& profile) {
            return PlaysAs(view, profile, kNormalProfile);
        }

        /// East's first turn: `east` and the drawn `drawn`.
        TableView FirstTurn(const char* east, const char* drawn) {
            return MakeTableView(MakeModel(SpecOf(east, drawn)), kSeat0);
        }

        /// Takes `tiles` out of the hand of `view` and lays `meld` instead: a view made by hand, whose other numbers stay.
        void LayMeld(TableView& view, const char* tiles, const Meld& meld) {
            const Vector<Tile> taken = BECore::Tests::Require(ParseTiles(tiles));
            for (const Tile tile : taken) {
                EXPECT_TRUE(view.own.RemoveConcealed(tile)) << ToStd(ToString(tile));
            }
            view.own.melds.push_back(meld);
        }

        Meld ClaimedChowOfText(const char* first) {
            Meld meld = ClaimedPungOfText(first, kSeat0);
            meld.kind = MeldKind::Chow;
            return meld;
        }

        // Seat 1 may chow East's 5p with 4p 6p and pung its 7s, and Normal does both.
        constexpr const char* kChowOrPungHand = "4p 6p 1s 2s 3s 7s 7s 1m 1m 3m Ew Ew Rd";

        TableView ChowWindow() {
            return MakeTableView(SouthWindowModel(kChowOrPungHand, "5p"), kSeat1);
        }

        TableView PungWindow() {
            return MakeTableView(SouthWindowModel(kChowOrPungHand, "7s"), kSeat1);
        }

        // Dots are the longest suit; Normal throws one of the two lone winds, neither of which East scores for.
        constexpr const char* kLoneHonourHand = "1p 2p 3p 5p 6p 2s 3s 4s 6m 7m Sw 9s 1m";

        const HandAction kPass = HandAction::MakePass();
        const HandAction kPung = HandAction::MakeClaim(ClaimKind::Pung);
        const HandAction kKong = HandAction::MakeClaim(ClaimKind::Kong);

        /// Calls `visit(view)` for the view of every seat that has to decide, in random hands played by the seek-win chooser, so
        /// declared hands, chows, pungs and kongs are all among them. `hands` seeded hands: a level with weights is slow to ask in Debug.
        template <typename Visit>
        void ForEachDecision(Visit&& visit, int hands = 30) {
            constexpr uint32_t kFirstSeed = 900;
            for (uint32_t seed = kFirstSeed; seed < kFirstSeed + static_cast<uint32_t>(hands); ++seed) {
                MahjongRng rng(seed);
                HandModel hand;
                ASSERT_TRUE(BeginSeededHand(hand, seed, rng));
                for (int step = 0; hand.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit);
                    const Seat actor = NextActor(hand, rng);
                    ASSERT_NE(actor, kNoSeat);
                    visit(MakeTableView(hand, actor));
                    ASSERT_TRUE(hand.Apply(actor, Choose(hand.LegalActions(actor), Mode::SeekWin, rng)).has_value());
                }
            }
        }

        /// Every action of a few hands of a match at a table whose four seats play `profile`; a refused action fails the case.
        Vector<HandAction> PlayPlanTable(const LevelProfile& profile, uint32_t seed) {
            constexpr int kHands = 4;
            Vector<HandAction> actions;
            ComputerTable table(seed, profile);
            Match match;
            EXPECT_TRUE(match.Start(SettingsOf(0), seed).has_value());
            for (int hand = 0; hand < kHands && match.GetPhase() == MatchPhase::InHand; ++hand) {
                for (int step = 0; match.Hand().GetPhase() != Phase::Finished; ++step) {
                    const StepResult result = table.Step(match.Hand());
                    if (!result.has_value() || step >= kHandStepLimit) {
                        ADD_FAILURE() << "seed " << seed << " hand " << hand << " step " << step << ": a refused action, or a hand that does not end";
                        return actions;
                    }
                    actions.push_back(*result);
                }
                EXPECT_TRUE(match.EndHand().has_value());
            }
            return actions;
        }

    }  // namespace

    TEST(ComputerPlansTest, PungShantenCountsTripletsAndPairsOnly) {
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 2s 2s 2s 3m 3m 3m Ew Ew Ew Rd Rd"), 0), kShantenComplete);
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 2s 2s 2s 3m 3m 3m Ew Ew Ew Rd"), 0), 0) << "four triplets and a single";
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 2s 2s 2s 3m 3m 3m Ew Ew Rd Rd"), 0), 0) << "three triplets and two pairs";
        EXPECT_EQ(PungShanten(Counts("1p 1p 3p 3p 5s 5s 7s 7s 2m 2m Ew Ew Rd"), 0), 3) << "six pairs";
        EXPECT_EQ(PungShanten(Counts("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Sw Ww Rd"), 0), 8) << "runs count for nothing";
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 2s 4s 6s 8s 2m 4m 6m 8m Ew Rd"), 0), 6);
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 1p 2s 4s 6s 8s 2m 4m 6m 8m Ew"), 0), 6) << "a four of a kind is one set";
        EXPECT_EQ(PungShanten(Counts("1p 1p 1p 2s 2s 5m 9m"), 2), 1);
        EXPECT_EQ(PungShanten(Counts("Rd"), 4), 0);
        EXPECT_EQ(PungShanten(Counts("Rd Rd"), 4), kShantenComplete);
    }

    TEST(ComputerPlansTest, TheTargetSuitIsTheMeldsElseTheLongestThenTheNearestThenTheLowest) {
        TableView view = MakeView("1p 2s 3s 5s 7s 1m 4m Ew Ew Rd Rd Wd Gd");
        EXPECT_EQ(PlanTargetSuit(view), TileSuit::Bamboo);
        view.own.melds.push_back(ClaimedPungOfText("9m", kSeat2));
        EXPECT_EQ(PlanTargetSuit(view), TileSuit::Characters) << "a suit meld decides, whatever the hand holds";
        EXPECT_EQ(PlanTargetSuit(MakeView("1p 4p 7p 1s 4s 7s 2m 3m 4m Ew Sw Rd Wd")), TileSuit::Characters) << "three tiles each, the run is nearest";
        EXPECT_EQ(PlanTargetSuit(MakeView("1p 4p 7p 1s 4s 7s 1m 4m 7m Ew Sw Rd Wd")), TileSuit::Dots);
    }

    TEST(ComputerPlansTest, ThePlanShantenOfAViewCountsOnlyTheTilesOfThePlan) {
        // The same tiles as the plan keeps them, counted by `Shanten` directly.
        const auto keptShanten = [](const TableView& view, TileSuit suit) {
            TileCounts counts = CountTiles(view.own.concealed);
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (Tile{id}.IsSuit() && Tile{id}.Suit() != suit) {
                    counts[id] = 0;
                }
            }
            return Shanten(counts, MeldCountOf(view));
        };

        // Dots and honours make the plan hand; the bamboo and characters runs are whole-hand sets the plan does not count.
        const TableView thirteen = MakeView("1p 2p 3p 5p 6p 8p Ew Ew 1s 2s 3s 4m 5m");
        EXPECT_EQ(PlanTargetSuit(thirteen), TileSuit::Dots);
        EXPECT_EQ(PlanShantenOfView(thirteen), keptShanten(thirteen, TileSuit::Dots));
        EXPECT_GT(PlanShantenOfView(thirteen), Shanten(CountTiles(thirteen.own.concealed), 0)) << "the off-suit sets count for the whole hand only";

        const TableView fourteen = MakeView("1p 2p 3p 5p 6p 8p Ew Ew 1s 2s 3s 4m 5m 7p");
        EXPECT_EQ(PlanShantenOfView(fourteen), keptShanten(fourteen, TileSuit::Dots));
        EXPECT_LE(PlanShantenOfView(fourteen), PlanShantenOfView(thirteen)) << "3n + 2 tiles read as the best discard";

        TableView melded = MakeView("1p 2p 3p 5p 6p Ew Ew 1s 2s 3s 4m");
        melded.own.melds.push_back(ClaimedPungOfText("9s", kSeat2));
        EXPECT_EQ(PlanTargetSuit(melded), TileSuit::Bamboo);
        EXPECT_EQ(PlanShantenOfView(melded), keptShanten(melded, TileSuit::Bamboo));
        EXPECT_EQ(PlanShantenOfView(melded), Shanten(Counts("1s 2s 3s Ew Ew"), 1)) << "the meld counts as a set, the other suits as nothing";
    }

    TEST(ComputerPlansTest, TheOneSuitPlanThrowsAnOffSuitTileAndKeepsTheLoneHonour) {
        const TableView view = FirstTurn(kLoneHonourHand, "Nw");
        const TurnDecision normal = TurnOf(view, kNormalProfile);
        ASSERT_TRUE(normal.action.tile.IsHonour()) << ToStd(ToString(normal.action.tile));

        const TurnDecision planned = TurnOf(view, PlanProfile(kHandPlanOneSuit));

        EXPECT_EQ(planned.step, TurnStep::Discard);
        const TileSuit thrown = planned.action.tile.Suit();
        EXPECT_TRUE(thrown == TileSuit::Bamboo || thrown == TileSuit::Characters) << ToStd(ToString(planned.action.tile));
    }

    TEST(ComputerPlansTest, ThePungsPlanKeepsAPairThatNormalBreaks) {
        const TableView view = FirstTurn("1p 1p 2p 3p 4p 4p 6s 7s 4s 4s 2m 3m 6m", "7m");
        const TurnDecision normal = TurnOf(view, kNormalProfile);
        const TurnDecision planned = TurnOf(view, PlanProfile(kHandPlanPungs));

        ASSERT_EQ(normal.step, TurnStep::Discard);
        ASSERT_EQ(view.own.CountConcealed(normal.action.tile), 2) << ToStd(ToString(normal.action.tile));
        EXPECT_EQ(planned.step, TurnStep::Discard);
        EXPECT_EQ(view.own.CountConcealed(planned.action.tile), 1) << ToStd(ToString(planned.action.tile));
    }

    TEST(ComputerPlansTest, TheOneSuitPlanTakesAClaimOfItsSuit) {
        const TableView view = MakeTableView(SouthWindowModel("1p 2p 5p 5p 7p 8p 9p Ew Ew 2s 6s 3m 9m", "5p"), kSeat1);

        const ClaimDecision decision = ClaimOf(view, PlanProfile(kHandPlanOneSuit));

        EXPECT_EQ(decision.action, kPung);
        EXPECT_EQ(decision.step, ClaimStep::Claim);
    }

    TEST(ComputerPlansTest, TheOneSuitPlanPassesAnOffSuitClaimThatNormalTakes) {
        const TableView view = MakeTableView(SouthWindowModel("1p 2p 4p 5p 7p 8p 3p 3p 5s 5s Ew Nw Rd", "5s"), kSeat1);
        ASSERT_EQ(ClaimOf(view, kNormalProfile).action, kPung);

        const ClaimDecision decision = ClaimOf(view, PlanProfile(kHandPlanOneSuit));

        EXPECT_EQ(decision.action, kPass);
        EXPECT_EQ(decision.step, ClaimStep::NoGain);
    }

    TEST(ComputerPlansTest, TheOneSuitPlanDeclaresNoKongOffItsSuit) {
        const TableView offSuit = FirstTurn("4s 4s 4s 1p 2p 3p 4p 5p 6p 8p 9p Ew Nw", "4s");
        ASSERT_EQ(TurnOf(offSuit, kNormalProfile).action, HandAction::MakeConcealedKong(T("4s")));
        const TurnDecision planned = TurnOf(offSuit, PlanProfile(kHandPlanOneSuit));
        EXPECT_EQ(planned.step, TurnStep::Discard);
        EXPECT_EQ(planned.action, HandAction::MakeDiscard(T("4s")));

        const TableView honour = MakeTableView(MakeModel(ConcealedKongSpec()), kSeat0);
        ASSERT_EQ(TurnOf(honour, kNormalProfile).action, HandAction::MakeConcealedKong(T("Ew")));
        EXPECT_EQ(TurnOf(honour, PlanProfile(kHandPlanOneSuit)).action, HandAction::MakeConcealedKong(T("Ew")));
    }

    TEST(ComputerPlansTest, ThePungsPlanPassesAChowAndTakesAPung) {
        const TableView chow = ChowWindow();
        ASSERT_EQ(ClaimOf(chow, kNormalProfile).action.claim, ClaimKind::Chow);
        EXPECT_EQ(ClaimOf(chow, PlanProfile(kHandPlanPungs)).action, kPass);
        EXPECT_EQ(ClaimOf(chow, PlanProfile(kHandPlanPungs)).step, ClaimStep::NoGain);

        EXPECT_EQ(ClaimOf(PungWindow(), PlanProfile(kHandPlanPungs)).action, kPung);
        EXPECT_EQ(ClaimOf(PungWindow(), PlanProfile(kHandPlanPungs)).step, ClaimStep::Claim);
    }

    TEST(ComputerPlansTest, TheConcealedPlanPassesAPungAndTakesAWin) {
        ASSERT_EQ(ClaimOf(PungWindow(), kNormalProfile).action, kPung);
        EXPECT_EQ(ClaimOf(PungWindow(), PlanProfile(kHandPlanConcealed)).action, kPass);
        EXPECT_EQ(ClaimOf(PungWindow(), PlanProfile(kHandPlanConcealed)).step, ClaimStep::NoGain);

        const TableView win = MakeTableView(ContestedWindow(), kSeat2);
        for (const int plan : kPlans) {
            EXPECT_EQ(ClaimOf(win, PlanProfile(plan)).action, HandAction::MakeClaim(ClaimKind::Mahjong)) << "plan " << plan;
        }
    }

    TEST(ComputerPlansTest, AWaitingHandTakesAKongOnlyWhenThePlanAllowsTheClaim) {
        // An open chow of bamboo, a waiting hand, and East throws the fourth 2p.
        const char* seat2 = "1m 5p 8p 2s 5s 8s 3m 6m 9m Gd Wd 9p 8m";
        TableView offSuit = MakeTableView(SouthWindowModel("2p 2p 2p 1s 2s 3s 4s 5s 6s 7m 8m 9m 9p", "2p", Wind::East, seat2), kSeat1);
        offSuit.liveCount = kLiveForValues;
        LayMeld(offSuit, "1s 2s 3s", ClaimedChowOfText("1s"));
        ASSERT_EQ(ClaimOf(offSuit, kNormalProfile).action, kKong);
        EXPECT_EQ(ClaimOf(offSuit, PlanProfile(kHandPlanOneSuit)).action, kPass);
        EXPECT_EQ(ClaimOf(offSuit, PlanProfile(kHandPlanOneSuit)).step, ClaimStep::WaitingHand);

        // The same with a kong of an honour.
        TableView honour = MakeTableView(SouthWindowModel("Rd Rd Rd 1s 2s 3s 4s 5s 6s 7m 8m 9m 4p", "Rd"), kSeat1);
        honour.liveCount = kLiveForValues;
        TableView concealed = honour;
        LayMeld(honour, "1s 2s 3s", ClaimedChowOfText("1s"));
        EXPECT_EQ(ClaimOf(honour, PlanProfile(kHandPlanOneSuit)).action, kKong);
        EXPECT_EQ(ClaimOf(honour, PlanProfile(kHandPlanOneSuit)).step, ClaimStep::WaitingKong);

        // With no double for a concealed hand Normal opens it for the kong.
        concealed.rules.doubles.fullyConcealed = 0;
        ASSERT_EQ(ClaimOf(concealed, kNormalProfile).action, kKong);
        EXPECT_EQ(ClaimOf(concealed, PlanProfile(kHandPlanConcealed)).action, kPass);
        EXPECT_EQ(ClaimOf(concealed, PlanProfile(kHandPlanConcealed)).step, ClaimStep::WaitingHand);
        EXPECT_EQ(ClaimOf(concealed, PlanProfile(kHandPlanPungs)).action, kKong);
    }

    TEST(ComputerPlansTest, AOneSuitPlanWithMeldsOfTwoSuitsPlaysAsNormal) {
        TableView view = PungWindow();
        LayMeld(view, "1m 1m 3m", ClaimedPungOfText("9m", kSeat0));
        const LevelProfile oneSuit = PlanProfile(kHandPlanOneSuit);
        ASSERT_EQ(ActiveHandPlan(view, oneSuit), kHandPlanOneSuit);
        ASSERT_EQ(ClaimOf(view, oneSuit).action, kPass) << "the 7s is off the suit of the meld";

        LayMeld(view, "1s 2s 3s", ClaimedChowOfText("1s"));

        EXPECT_EQ(ActiveHandPlan(view, oneSuit), kHandPlanSpeed);
        EXPECT_EQ(ClaimOf(view, oneSuit).action, kPung);
        EXPECT_TRUE(PlaysAsNormal(view, oneSuit));
    }

    TEST(ComputerPlansTest, APungsPlanWithAChowPlaysAsNormal) {
        TableView view = ChowWindow();
        const LevelProfile pungs = PlanProfile(kHandPlanPungs);
        ASSERT_EQ(ClaimOf(view, pungs).action, kPass);

        LayMeld(view, "1s 2s 3s", ClaimedChowOfText("1s"));

        EXPECT_EQ(ActiveHandPlan(view, pungs), kHandPlanSpeed);
        EXPECT_EQ(ClaimOf(view, pungs).action.claim, ClaimKind::Chow);
        EXPECT_TRUE(PlaysAsNormal(view, pungs));
    }

    TEST(ComputerPlansTest, AConcealedPlanWithAnOpenMeldPlaysAsNormalAndAConcealedKongKeepsIt) {
        const LevelProfile concealed = PlanProfile(kHandPlanConcealed);
        TableView kong = PungWindow();
        LayMeld(kong, "1s 2s 3s", ConcealedKongOfText("9m"));
        EXPECT_EQ(ActiveHandPlan(kong, concealed), kHandPlanConcealed);

        TableView view = PungWindow();
        LayMeld(view, "1s 2s 3s", ClaimedChowOfText("1s"));

        EXPECT_EQ(ActiveHandPlan(view, concealed), kHandPlanSpeed);
        EXPECT_EQ(ClaimOf(view, concealed).action, kPung);
        EXPECT_TRUE(PlaysAsNormal(view, concealed));
    }

    TEST(ComputerPlansTest, BeforeItsDiscardAndOnceUnreachableAPlanPlaysAsNormalToTheRng) {
        int early = 0;
        int unreachable = 0;
        int active = 0;
        ForEachDecision([&](const TableView& view) {
            for (const int plan : kPlans) {
                for (const int fromDiscard : {0, kLaterDiscard}) {
                    const LevelProfile profile = PlanProfile(plan, fromDiscard);
                    if (ActiveHandPlan(view, profile) != kHandPlanSpeed) {
                        EXPECT_GE(view.own.discardCount, fromDiscard);
                        ++active;
                        continue;
                    }
                    ++(view.own.discardCount < fromDiscard ? early : unreachable);
                    EXPECT_TRUE(PlaysAsNormal(view, profile));
                }
            }
        });
        EXPECT_GT(early, 0);
        EXPECT_GT(unreachable, 0);
        EXPECT_GT(active, 0);
    }

    TEST(ComputerPlansTest, AnActivePlanRunsNoSearchAndRollsNoSkipKnob) {
        LevelProfile busy = PlanProfile(kHandPlanOneSuit);
        busy.searchWorlds = kSearchWorlds;
        busy.skipAcceptancePercent = kPercentBase;
        busy.skipClaimPercent = kPercentBase;
        busy.weighted = true;
        busy.wShanten = 0;

        const TableView turn = FirstTurn(kLoneHonourHand, "Nw");
        MahjongRng busyRng(kRngSeed);
        MahjongRng plainRng(kRngSeed);
        SearchHandoff handoff;
        EXPECT_EQ(DecideTurn(turn, busyRng, busy, &handoff).action, DecideTurn(turn, plainRng, PlanProfile(kHandPlanOneSuit)).action);
        EXPECT_FALSE(handoff.run);
        EXPECT_EQ(RngState(busyRng), RngState(plainRng));

        const TableView window = MakeTableView(SouthWindowModel("1p 2p 5p 5p 7p 8p 9p Ew Ew 2s 6s 3m 9m", "5p"), kSeat1);
        MahjongRng claimRng(kRngSeed);
        EXPECT_EQ(DecideClaim(window, claimRng, busy, &handoff).action, kPung);
        EXPECT_FALSE(handoff.run);
        EXPECT_TRUE(IsUntouched(claimRng, kRngSeed));
    }

    TEST(ComputerPlansTest, AHandSuitsTheOneSuitPlanFromFiveHonoursOrTenTilesOfASuitAndHonours) {
        EXPECT_TRUE(HandSuitsThePlan(FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m Ew Ew Sw Rd Gd", "9p"))) << "five honours";
        EXPECT_TRUE(HandSuitsThePlan(FirstTurn("1p 2p 3p 4p 5p 6p 7p 8p 2s 3s 4s Ew Ew", "9m"))) << "eight dots and two honours";
        EXPECT_FALSE(HandSuitsThePlan(FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Ew Ew Sw Rd", "9p"))) << "four honours";
        EXPECT_FALSE(HandSuitsThePlan(FirstTurn("1p 2p 3p 4p 5p 6p 7p 2s 3s 4s 6m Ew Ew", "9m"))) << "seven dots and two honours";
        EXPECT_FALSE(HandSuitsThePlan(FirstTurn(kLoneHonourHand, "9m"))) << "a scattered hand";

        // The melds count: four honours in the hand and a pung of green dragons are seven.
        TableView melded = FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Ew Ew Sw Rd", "9p");
        LayMeld(melded, "1p 2p 3p", ClaimedPungOfText("Gd", kSeat1));
        EXPECT_TRUE(HandSuitsThePlan(melded));
    }

    namespace {

        /// A view of East's first turn for `thirteen` and `drawn`, and the same view without the draw (the claim window's 13 tiles).
        struct DealtViews {
            TableView fourteen;
            TableView thirteen;
        };

        DealtViews DealtOf(const char* thirteen, const char* drawn) {
            DealtViews views{FirstTurn(thirteen, drawn), FirstTurn(thirteen, drawn)};
            const Vector<Tile> taken = BECore::Tests::Require(ParseTiles(drawn));
            EXPECT_TRUE(views.thirteen.own.RemoveConcealed(taken.front()));
            return views;
        }

        void ExpectDealtClass(const DealtViews& views, bool expected, const char* label) {
            EXPECT_EQ(DealtHandSuitsThePlan(views.thirteen), expected) << label << ", 13 tiles";
            EXPECT_EQ(DealtHandSuitsThePlan(views.fourteen), expected) << label << ", 14 tiles";
        }

    }  // namespace

    TEST(ComputerPlansTest, TheDealtHandClassesHoldAtTheirThresholdAndNotOneBelow) {
        ExpectDealtClass(DealtOf("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m"), true, "four honours");
        ExpectDealtClass(DealtOf("1p 2p 3p 5s 6s 7s 3m 4m 5m 8m Sw Nw Rd", "9s"), false, "three honours");

        ExpectDealtClass(DealtOf("1p 2p 3p 4p 5p 6p 7p 8p 2s 4s 6s 3m 5m", "9m"), true, "eight tiles of a suit");
        ExpectDealtClass(DealtOf("1p 2p 3p 4p 5p 6p 7p 2s 4s 6s 8s 3m 5m", "9m"), false, "seven tiles of a suit");

        ExpectDealtClass(DealtOf("1p 2p 3p 4p 5p 6p 7p Sw Nw 2s 4s 6s 3m", "9m"), true, "seven tiles of a suit and two honours");
        ExpectDealtClass(DealtOf("1p 2p 3p 4p 5p 6p 7p Sw 2s 4s 6s 3m 5m", "9m"), false, "seven tiles of a suit and one honour");
    }

    TEST(ComputerPlansTest, ADealtPairOfAValueTileSuitsThePlanAndAPairOfAnyOtherHonourDoesNot) {
        auto hand = [](const char* tile) { return Format("1p 2p 3p 5s 6s 7s 3m 4m 5m 8m {} {} 9s", tile, tile); };

        ExpectDealtClass(DealtOf(hand("Rd").c_str(), "9p"), true, "a pair of a dragon");
        ExpectDealtClass(DealtOf(hand("Ew").c_str(), "9p"), true, "a pair of the seat wind (and of the round wind)");
        ExpectDealtClass(DealtOf(hand("Sw").c_str(), "9p"), false, "a pair of a wind that is no value tile of East");

        DealtViews seatWind = DealtOf(hand("Sw").c_str(), "9p");
        seatWind.thirteen.seatWind = Wind::South;
        seatWind.fourteen.seatWind = Wind::South;
        ExpectDealtClass(seatWind, true, "a pair of the seat wind, which is South");

        DealtViews roundWind = DealtOf(hand("Sw").c_str(), "9p");
        roundWind.thirteen.roundWind = Wind::South;
        roundWind.fourteen.roundWind = Wind::South;
        ExpectDealtClass(roundWind, true, "a pair of the round wind, which is South");

        DealtViews other = DealtOf(hand("Ew").c_str(), "9p");
        other.thirteen.seatWind = other.fourteen.seatWind = Wind::West;
        other.thirteen.roundWind = other.fourteen.roundWind = Wind::South;
        ExpectDealtClass(other, false, "a pair of East's wind at a West seat in a South round");
    }

    TEST(ComputerPlansTest, TheDealtHandClassesHoldEveryHandTheStatelessRuleSuits) {
        for (const char* east : {"1p 2p 3p 5s 6s 7s 3m 4m Ew Ew Sw Rd Gd", "1p 2p 3p 4p 5p 6p 7p 8p 2s 3s 4s Ew Ew"}) {
            const TableView view = FirstTurn(east, "9p");
            EXPECT_TRUE(HandSuitsThePlan(view));
            EXPECT_TRUE(DealtHandSuitsThePlan(view)) << east;
        }
        ForEachDecision([](const TableView& view) {
            if (view.own.discardCount == 0 && view.own.melds.empty() && HandSuitsThePlan(view)) {
                EXPECT_TRUE(DealtHandSuitsThePlan(view));
            }
        });
    }

    TEST(ComputerPlansTest, TheMemoryReadsTheFirstViewOnceAndKeepsItWhateverTheHandBecomes) {
        const TableView suited = FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m");
        const TableView scattered = FirstTurn(kLoneHonourHand, "9m");

        HandPlanMemory remembered;
        EXPECT_EQ(remembered.GetState(), HandPlanMemory::State::Unread);
        EXPECT_TRUE(remembered.Observe(suited));
        EXPECT_EQ(remembered.GetState(), HandPlanMemory::State::RememberedYes);
        EXPECT_TRUE(remembered.Observe(scattered)) << "a later view of another class does not change the answer";

        HandPlanMemory forgotten;
        EXPECT_FALSE(forgotten.Observe(scattered));
        EXPECT_EQ(forgotten.GetState(), HandPlanMemory::State::RememberedNo);
        EXPECT_FALSE(forgotten.Observe(suited)) << "nor a no, by a view that suits the plan now";

        remembered.StartHand();
        EXPECT_EQ(remembered.GetState(), HandPlanMemory::State::Unread);
        EXPECT_FALSE(remembered.Observe(scattered)) << "the next hand is read again";
    }

    TEST(ComputerPlansTest, AFirstViewWithADiscardOrAMeldIsLateAndSaysNoHoweverTheHandSuits) {
        TableView discarded = FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m");
        discarded.own.discardCount = 1;
        HandPlanMemory late;
        EXPECT_FALSE(late.Observe(discarded));
        EXPECT_EQ(late.GetState(), HandPlanMemory::State::Late);
        EXPECT_FALSE(late.Observe(FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m"))) << "Late stays until the next hand";

        TableView melded = FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m");
        LayMeld(melded, "1p 2p 3p", ClaimedChowOfText("1p"));
        HandPlanMemory withMeld;
        EXPECT_FALSE(withMeld.Observe(melded));
        EXPECT_EQ(withMeld.GetState(), HandPlanMemory::State::Late);

        late.StartHand();
        EXPECT_TRUE(late.Observe(FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd", "9m"))) << "StartHand re-arms a late memory";
    }

    TEST(ComputerPlansTest, TheSuitAndHonourCountTakesTheMeldTilesWithTheirFourthTileOfAKong) {
        TableView view = FirstTurn("1p 2p 3p 4p 5p 6p 7p 9s 3m Ew Ew Sw Rd", "9p");
        LayMeld(view, "1p 2p 3p", ClaimedChowOfText("1p"));
        const SuitHonourCount chow = CountSuitsAndHonours(view.own.concealed, view.own.melds);
        EXPECT_EQ(chow.longestSuit, 8) << "the chow's three dots and the draw count with the hand's dots";
        EXPECT_EQ(chow.honours, 4);

        view.own.melds.push_back(ConcealedKongOfText("Gd"));
        const SuitHonourCount kong = CountSuitsAndHonours(view.own.concealed, view.own.melds);
        EXPECT_EQ(kong.longestSuit, 8);
        EXPECT_EQ(kong.honours, 8) << "a kong is four tiles";
    }

    TEST(ComputerPlansTest, LevelSixPlaysTheOneSuitPlanOnAHandThatSuitsItAndNormalOnAnyOther) {
        const LevelProfile& six = ProfileOf(ComputerLevel{6});
        const TableView honours = FirstTurn("1p 2p 3p 5s 6s 7s 3m 4m Ew Ew Sw Rd Gd", "9p");
        EXPECT_EQ(ActiveHandPlan(honours, six), kHandPlanOneSuit);
        EXPECT_EQ(TurnOf(honours, six).action, TurnOf(honours, PlanProfile(kHandPlanOneSuit)).action);

        const TableView scattered = FirstTurn(kLoneHonourHand, "9m");
        EXPECT_EQ(ActiveHandPlan(scattered, six), kHandPlanSpeed);
        EXPECT_TRUE(PlaysAsNormal(scattered, six));
    }

    TEST(ComputerPlansTest, AChooserByTheHandPlaysAsNormalToTheRngWheneverTheHandDoesNotSuitThePlan) {
        LevelProfile byHand = PlanProfile(kHandPlanOneSuit);
        byHand.planByHand = true;
        int suits = 0;
        int other = 0;
        ForEachDecision([&](const TableView& view) {
            if (ActiveHandPlan(view, byHand) != kHandPlanSpeed) {
                EXPECT_TRUE(HandSuitsThePlan(view));
                ++suits;
                return;
            }
            ++other;
            EXPECT_TRUE(PlaysAsNormal(view, byHand));
        });
        EXPECT_GT(suits, 0);
        EXPECT_GT(other, 0);

        LevelProfile noPlan = kNormalProfile;
        noPlan.planByHand = true;
        ForEachDecision([&](const TableView& view) { EXPECT_TRUE(PlaysAsNormal(view, noPlan)); });
    }

    TEST(ComputerPlansTest, OnlyLevelsAboveNormalHaveAPlanAndTheirsIsChosenByTheHand) {
        for (const ComputerLevel level : kAllLevels) {
            const LevelProfile& profile = ProfileOf(level);
            EXPECT_EQ(profile.classicNet, LevelNumber(level) == kMaxLevel) << ToStd(LevelText(level));
            if (LevelNumber(level) <= LevelNumber(ComputerLevel::Normal)) {
                EXPECT_EQ(profile.handPlan, kHandPlanSpeed) << ToStd(LevelText(level));
                EXPECT_EQ(profile.planLeaveFrom, 0) << ToStd(LevelText(level));
                EXPECT_EQ(profile.planLeaveAbove, 0) << ToStd(LevelText(level));
                EXPECT_EQ(profile.planDecideGap, 0) << ToStd(LevelText(level));
                EXPECT_EQ(profile.planDecideFrom, 0) << ToStd(LevelText(level));
                EXPECT_FALSE(profile.planDecideUnlessLifted) << ToStd(LevelText(level));
                EXPECT_EQ(profile.planWorthMin, 0) << ToStd(LevelText(level));
                continue;
            }
            EXPECT_EQ(profile.handPlan, kHandPlanOneSuit) << ToStd(LevelText(level));
            EXPECT_TRUE(profile.planByHand) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planFromDiscard, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planLeaveFrom, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planLeaveAbove, 0) << ToStd(LevelText(level));
            const bool decides = LevelNumber(level) >= 8;
            EXPECT_EQ(profile.planDecideGap, decides ? kLevel8PlanDecideGap : 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planDecideFrom, decides ? kLevel8PlanDecideFrom : 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planDecideUnlessLifted, decides) << ToStd(LevelText(level));
            EXPECT_EQ(profile.planWorthMin, kPlanWorthMinPermille) << ToStd(LevelText(level));
        }
    }

    namespace {

        constexpr int kLevelSevenHands = 3;

        LevelProfile LeaveProfile(int from, int above) {
            LevelProfile profile = kLevel7Profile;
            profile.planLeaveFrom = from;
            profile.planLeaveAbove = above;
            return profile;
        }

        /// Dots and honours only, so the plan hand of the one-suit plan is the whole hand: 13 tiles at plan shanten 0, 1 and 2 (the
        /// own turn's drawn tile is off the suit and changes no number).
        constexpr const char* kPlanShanten0 = "1p 2p 3p 4p 5p 6p 7p 8p 9p Ew Ew Ew Sw";
        constexpr const char* kPlanShanten1 = "1p 2p 3p 4p 5p 6p 7p 8p Ew Ew Sw Sw Wd";
        constexpr const char* kPlanShanten2 = "1p 2p 3p 4p 5p 6p 9p Ew Ew Sw Sw Wd Nw";

        /// The views of `east` that `ActiveHandPlan` reads: East's own turn with a tile of the other suit drawn, and the window South
        /// answers; each as if the seat had made `discards` discards.
        struct LeaveViews {
            TableView turn;
            TableView window;
        };

        LeaveViews LeaveViewsOf(const char* hand, int discards) {
            LeaveViews views{FirstTurn(hand, "5m"), MakeTableView(SouthWindowModel(hand, "5p"), kSeat1)};
            views.turn.own.discardCount = discards;
            views.window.own.discardCount = discards;
            return views;
        }

    }  // namespace

    TEST(ComputerPlansTest, ALeaveKnobThatIsOffPlaysLevelSevenToTheRng) {
        EXPECT_EQ(LeaveProfile(0, 0), kLevel7Profile);
        const LevelProfile idle = LeaveProfile(0, 4);
        int decisions = 0;
        ForEachDecision(
            [&](const TableView& view) {
                ++decisions;
                EXPECT_TRUE(PlaysAs(view, idle, kLevel7Profile)) << "an above that nothing reads";
            },
            kLevelSevenHands);
        EXPECT_GT(decisions, 0);
    }

    TEST(ComputerPlansTest, ThePlanIsLeftFromTheNthDiscardOnWhenItsShantenIsAboveTheLimit) {
        constexpr int kFrom = 3;
        constexpr int kAbove = 1;
        const LevelProfile leave = LeaveProfile(kFrom, kAbove);
        const auto isActive = [&](const TableView& view) { return ActiveHandPlan(view, leave) == kHandPlanOneSuit; };

        const LeaveViews far = LeaveViewsOf(kPlanShanten2, kFrom);
        ASSERT_EQ(PlanShantenOfView(far.turn), 2);
        ASSERT_EQ(PlanShantenOfView(far.window), 2);
        EXPECT_FALSE(isActive(far.turn)) << "the plan is far at the Nth discard";
        EXPECT_FALSE(isActive(far.window));
        EXPECT_FALSE(isActive(LeaveViewsOf(kPlanShanten2, kFrom + 5).turn)) << "and later";

        const LeaveViews early = LeaveViewsOf(kPlanShanten2, kFrom - 1);
        EXPECT_TRUE(isActive(early.turn)) << "a far plan stays before the Nth discard";
        EXPECT_TRUE(isActive(early.window));

        const LeaveViews edge = LeaveViewsOf(kPlanShanten1, kFrom);
        ASSERT_EQ(PlanShantenOfView(edge.turn), kAbove);
        ASSERT_EQ(PlanShantenOfView(edge.window), kAbove);
        EXPECT_TRUE(isActive(edge.turn)) << "a plan at the limit is not far";
        EXPECT_TRUE(isActive(edge.window));

        const LeaveViews near = LeaveViewsOf(kPlanShanten0, kFrom);
        ASSERT_EQ(PlanShantenOfView(near.turn), 0);
        EXPECT_TRUE(isActive(near.turn));
        EXPECT_TRUE(isActive(near.window));
    }

    TEST(ComputerPlansTest, ALeftPlanDecidesAsTheProfileWithNoPlanWeightsIncluded) {
        const LevelProfile leave = LeaveProfile(3, 1);
        LevelProfile noPlan = kLevel7Profile;
        noPlan.handPlan = kHandPlanSpeed;

        const LeaveViews far = LeaveViewsOf(kPlanShanten2, 3);
        ASSERT_EQ(ActiveHandPlan(far.turn, leave), kHandPlanSpeed);
        EXPECT_TRUE(PlaysAs(far.turn, leave, noPlan));
        EXPECT_TRUE(PlaysAs(far.window, leave, noPlan));

        int left = 0;
        int byItsWeights = 0;
        ForEachDecision(
            [&](const TableView& view) {
                if (ActiveHandPlan(view, leave) != kHandPlanSpeed) {
                    return;
                }
                if (ActiveHandPlan(view, kLevel7Profile) != kHandPlanSpeed) {
                    ++left;
                }
                EXPECT_TRUE(PlaysAs(view, leave, noPlan));
                byItsWeights += PlaysAs(view, leave, kNormalProfile) ? 0 : 1;
            },
            kLevelSevenHands);
        EXPECT_GT(left, 0) << "some decision of the played hands left a plan";
        EXPECT_GT(byItsWeights, 0) << "a left plan plays level 7's weights, which are not Normal's";
    }

    TEST(ComputerPlansTest, ATableThatLeavesAFarPlanPlaysOtherwiseThanLevelSevenAndTheSameAgain) {
        constexpr uint32_t kFirstSeed = 700;
        constexpr uint32_t kSeeds = 2;
        const LevelProfile leave = LeaveProfile(3, 1);
        bool differs = false;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed) {
            const Vector<HandAction> played = PlayPlanTable(leave, seed);
            EXPECT_EQ(PlayPlanTable(leave, seed), played) << "seed " << seed;
            differs = differs || played != PlayPlanTable(kLevel7Profile, seed);
        }
        EXPECT_TRUE(differs);
    }

    namespace {

        // Hands (of dots, a second suit and a few other tiles) by how far the one-suit plan is behind the whole hand
        // (`PlanLagOfView`): the lag of the claim window South answers (13 tiles) and of East's own turn (14 tiles, a 5m drawn).
        constexpr const char* kLagZero = kPlanShanten1;                                     // 0 and 0
        constexpr const char* kLagOneInAWindow = "1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 5m 9m";  // 1 and 2
        constexpr const char* kLagTwo = "1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 7m";           // 2 and 2
        constexpr const char* kLagThree = "1p 2p 3p 4p 5p 6p 7p 1s 2s 3s 7m 8m Ew";         // 3 and 3

        constexpr int kGap = 2;
        constexpr int kFrom = 3;
        /// A `planFromDiscard` that keeps the plan off at the first view of a hand, so a case may see that view and decide later.
        constexpr int kOffAtTheStart = 1;

        /// The plan whatever the hand (Normal's weights) with the decide knobs.
        LevelProfile DecideProfile(int gap, int from, int planFromDiscard = 0) {
            LevelProfile profile = PlanProfile(kHandPlanOneSuit, planFromDiscard);
            profile.planDecideGap = gap;
            profile.planDecideFrom = from;
            return profile;
        }

        /// Shows `decision` the first view of a hand, with no discard of the seat, at which `profile` must have no active plan
        /// (`kOffAtTheStart`, or no plan at all): the seat was asked from the start and has decided nothing.
        void SeeTheStart(PlanDecision& decision, const LevelProfile& profile) {
            EXPECT_FALSE(decision.Observe(LeaveViewsOf(kLagZero, 0).window, profile));
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Unread);
        }

        /// The state after `view` of a seat asked from the start of the hand: `view` itself when it shows no discard, else after the
        /// first view of `SeeTheStart`.
        PlanDecision::State StateAfter(const TableView& view, const LevelProfile& profile) {
            PlanDecision decision;
            if (view.own.discardCount > 0) {
                SeeTheStart(decision, profile);
            }
            decision.Observe(view, profile);
            return decision.GetState();
        }

        /// The two views of `hand` a seat answers at `discards`: the own turn and the claim window.
        Array<TableView, 2> BothViews(const char* hand, int discards) {
            const LeaveViews views = LeaveViewsOf(hand, discards);
            return {views.turn, views.window};
        }

    }  // namespace

    TEST(ComputerPlansTest, TheViewsOfTheDecideTestsHaveTheLagTheyAreBuiltFor) {
        const auto lagOf = [](const char* hand) { return Array<int, 2>{PlanLagOfView(LeaveViewsOf(hand, 0).turn), PlanLagOfView(LeaveViewsOf(hand, 0).window)}; };
        EXPECT_EQ(lagOf(kLagZero), (Array<int, 2>{0, 0}));
        EXPECT_EQ(lagOf(kLagOneInAWindow), (Array<int, 2>{2, 1}));
        EXPECT_EQ(lagOf(kLagTwo), (Array<int, 2>{2, 2}));
        EXPECT_EQ(lagOf(kLagThree), (Array<int, 2>{3, 3}));
    }

    TEST(ComputerPlansTest, TheGapIsReadAtTheFirstActiveDecisionAndTheAnswerIsKept) {
        const LevelProfile profile = DecideProfile(kGap, 0);
        for (const char* hand : {kLagTwo, kLagThree}) {
            for (const TableView& view : BothViews(hand, 0)) {
                PlanDecision decision;
                EXPECT_TRUE(decision.Observe(view, profile)) << hand;
                EXPECT_EQ(decision.GetState(), PlanDecision::State::Refused);
                for (const char* later : {kLagZero, kLagOneInAWindow}) {
                    for (const TableView& laterView : BothViews(later, 5)) {
                        EXPECT_TRUE(decision.Observe(laterView, profile)) << "a no stays a no at " << later;
                    }
                }
            }
        }
        {
            PlanDecision decision;
            EXPECT_FALSE(decision.Observe(LeaveViewsOf(kLagOneInAWindow, 0).window, profile)) << "a gap of 1 plays with G = 2";
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Plays);
            for (const TableView& later : BothViews(kLagThree, 5)) {
                EXPECT_FALSE(decision.Observe(later, profile)) << "a yes stays a yes at a gap of 3";
            }
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Plays);
        }
        for (const TableView& view : BothViews(kLagZero, 0)) {
            EXPECT_EQ(StateAfter(view, profile), PlanDecision::State::Plays);
        }
    }

    TEST(ComputerPlansTest, ThePlanThatTurnsOnLateIsRefusedFromTheNthDiscardOn) {
        const LevelProfile profile = DecideProfile(0, kFrom, kOffAtTheStart);
        for (const TableView& view : BothViews(kLagThree, kFrom - 1)) {
            EXPECT_EQ(StateAfter(view, profile), PlanDecision::State::Plays) << "the gap is not read with G = 0";
        }
        for (const TableView& view : BothViews(kLagThree, kFrom)) {
            EXPECT_EQ(StateAfter(view, profile), PlanDecision::State::Refused);
        }
        for (const TableView& view : BothViews(kLagZero, kFrom + 4)) {
            EXPECT_EQ(StateAfter(view, profile), PlanDecision::State::Refused);
        }

        // A plan that is off until the fourth discard is first active there, and that is the decision.
        const LevelProfile late = DecideProfile(0, kFrom, kFrom + 1);
        for (const TableView& view : BothViews(kLagZero, kFrom)) {
            EXPECT_EQ(StateAfter(view, late), PlanDecision::State::Unread) << "no active plan, no decision";
        }
        PlanDecision decision;
        SeeTheStart(decision, late);
        for (const TableView& view : BothViews(kLagZero, kFrom)) {
            EXPECT_FALSE(decision.Observe(view, late));
        }
        for (const TableView& view : BothViews(kLagZero, kFrom + 1)) {
            PlanDecision fresh = decision;
            EXPECT_TRUE(fresh.Observe(view, late)) << "first active at discard 4: refused";
        }
    }

    TEST(ComputerPlansTest, EitherKnobRefusesWhenBothAreSet) {
        const LevelProfile atTheStart = DecideProfile(kGap, kFrom);
        for (const TableView& view : BothViews(kLagZero, 0)) {
            EXPECT_EQ(StateAfter(view, atTheStart), PlanDecision::State::Plays);
        }
        for (const TableView& view : BothViews(kLagTwo, 0)) {
            EXPECT_EQ(StateAfter(view, atTheStart), PlanDecision::State::Refused) << "the gap";
        }
        const LevelProfile later = DecideProfile(kGap, kFrom, kOffAtTheStart);
        for (const TableView& view : BothViews(kLagZero, kFrom + 2)) {
            EXPECT_EQ(StateAfter(view, later), PlanDecision::State::Refused) << "the late discard";
        }
        EXPECT_EQ(StateAfter(LeaveViewsOf(kLagOneInAWindow, kFrom + 2).window, later), PlanDecision::State::Refused) << "a gap of 1 at discard 5";
        EXPECT_EQ(StateAfter(LeaveViewsOf(kLagOneInAWindow, kFrom - 1).window, later), PlanDecision::State::Plays);
    }

    TEST(ComputerPlansTest, TheFirstActiveDecisionIsReadWithTheLeaveKnobsIncluded) {
        constexpr int kLeaveFrom = 8;
        constexpr int kLeaveAbove = 1;
        LevelProfile profile = DecideProfile(kGap, 0, kOffAtTheStart);
        profile.planLeaveFrom = kLeaveFrom;
        profile.planLeaveAbove = kLeaveAbove;
        const TableView far = LeaveViewsOf(kLagTwo, kLeaveFrom).window;
        ASSERT_EQ(ActiveHandPlan(far, profile), kHandPlanSpeed) << "a far plan the leave hides is not active";

        PlanDecision decision;
        SeeTheStart(decision, profile);
        EXPECT_FALSE(decision.Observe(far, profile));
        EXPECT_EQ(decision.GetState(), PlanDecision::State::Unread) << "the lag of a hidden plan decides nothing";
        EXPECT_FALSE(decision.Observe(LeaveViewsOf(kLagZero, kLeaveFrom + 1).window, profile));
        EXPECT_EQ(decision.GetState(), PlanDecision::State::Plays) << "the next active view decides";
    }

    TEST(ComputerPlansTest, StartHandForgetsAnAnswerAndTheNextViewIsReadAfresh) {
        const LevelProfile profile = DecideProfile(kGap, kFrom);
        for (const bool refuse : {true, false}) {
            const TableView first = LeaveViewsOf(refuse ? kLagTwo : kLagZero, 0).window;
            PlanDecision decision;
            decision.Observe(first, profile);
            ASSERT_EQ(decision.GetState(), refuse ? PlanDecision::State::Refused : PlanDecision::State::Plays);
            decision.StartHand();
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Unread);
            EXPECT_EQ(decision.Observe(LeaveViewsOf(refuse ? kLagZero : kLagTwo, 0).window, profile), !refuse) << "read afresh";
        }
    }

    TEST(ComputerPlansTest, ASeatFirstAskedAfterADiscardOrAMeldIsLateAndRefusesNothingUntilTheNextHand) {
        const LevelProfile profile = DecideProfile(kGap, kFrom);
        TableView discarded = LeaveViewsOf(kLagTwo, 1).window;
        TableView melded = LeaveViewsOf(kLagTwo, 0).turn;
        LayMeld(melded, "1p 2p 3p", ClaimedChowOfText("1p"));
        ASSERT_EQ(melded.own.discardCount, 0);
        const TableView refusing = LeaveViewsOf(kLagTwo, 0).window;
        ASSERT_EQ(StateAfter(refusing, profile), PlanDecision::State::Refused);

        for (const TableView& first : {discarded, melded}) {
            PlanDecision decision;
            EXPECT_FALSE(decision.Observe(first, profile));
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Late);
            for (const TableView& later : {refusing, LeaveViewsOf(kLagThree, kFrom + 2).window}) {
                EXPECT_FALSE(decision.Observe(later, profile));
                EXPECT_EQ(decision.GetState(), PlanDecision::State::Late);
            }
            decision.StartHand();
            EXPECT_EQ(decision.GetState(), PlanDecision::State::Unread);
            EXPECT_TRUE(decision.Observe(refusing, profile)) << "the next hand is decided";
        }

        // Late also where the first view is one the plan is off at: the seat may have answered at an earlier one.
        const LevelProfile offThere = DecideProfile(kGap, kFrom, kFrom);
        ASSERT_EQ(ActiveHandPlan(discarded, offThere), kHandPlanSpeed);
        PlanDecision decision;
        decision.Observe(discarded, offThere);
        EXPECT_EQ(decision.GetState(), PlanDecision::State::Late);
    }

    TEST(ComputerPlansTest, ADecideKnobIsNotReadWhileThePlanIsOffOrWithTheMemory) {
        for (const TableView& view : BothViews(kLagTwo, kFrom)) {
            LevelProfile noPlan = DecideProfile(kGap, kFrom);
            noPlan.handPlan = kHandPlanSpeed;
            EXPECT_EQ(StateAfter(view, noPlan), PlanDecision::State::Unread);
        }
        constexpr uint32_t kSeed = 4;
        const auto sameAs = [&](const LevelProfile& profile, const LevelProfile& reference) {
            ComputerPlayer player(kSeed, profile);
            ComputerPlayer expected(kSeed, reference);
            int decisions = 0;
            ForEachDecision(
                [&](const TableView& view) {
                    ++decisions;
                    EXPECT_EQ(player.Choose(view), expected.Choose(view));
                },
                kLevelSevenHands);
            EXPECT_GT(decisions, 0);
            EXPECT_EQ(player.PlanDecisionState(), PlanDecision::State::Unread);
        };
        LevelProfile noPlan = kNormalProfile;
        noPlan.planDecideGap = 1;
        noPlan.planDecideFrom = 1;
        sameAs(noPlan, kNormalProfile);

        LevelProfile memory = kLevel7Profile;
        memory.planMemory = true;
        LevelProfile memoryAndDecide = memory;
        memoryAndDecide.planDecideGap = 1;
        memoryAndDecide.planDecideFrom = 1;
        sameAs(memoryAndDecide, memory);
    }

    TEST(ComputerPlansTest, AllDecideKnobsOffPlayLevelSevenToTheRngAndAPlayerThatSaidYesPlaysTheProfile) {
        constexpr uint32_t kSeed = 4;
        ComputerPlayer plain(kSeed, kLevel7Profile);
        ComputerPlayer idle(kSeed, kLevel7Profile);
        // The knob that is on, so that the player reads; a yes has to leave every later decision as the profile without the knobs.
        LevelProfile yes = kLevel7Profile;
        yes.planDecideGap = kPlanDecideGapMax;
        ComputerPlayer saidYes(kSeed, yes);
        int decisions = 0;
        ForEachDecision(
            [&](const TableView& view) {
                ++decisions;
                const HandAction expected = plain.Choose(view);
                EXPECT_EQ(idle.Choose(view), expected);
                EXPECT_EQ(saidYes.Choose(view), expected) << "a lag of 8 never happens: every decision is the profile's";
            },
            kLevelSevenHands);
        EXPECT_GT(decisions, 0);
        EXPECT_EQ(idle.PlanDecisionState(), PlanDecision::State::Unread);
    }

    TEST(ComputerPlansTest, ARefusedPlanPlaysTheRestOfTheHandAsTheProfileWithNoPlanAndAYesAsTheProfile) {
        constexpr uint32_t kSeed = 4;
        const LevelProfile cell = DecideProfile(kGap, 0);
        const LevelProfile comparator = PlanProfile(kHandPlanSpeed);
        const LevelProfile plan = PlanProfile(kHandPlanOneSuit);
        const TableView refusing = LeaveViewsOf(kLagTwo, 0).window;
        const TableView agreeing = LeaveViewsOf(kLagZero, 0).window;

        for (const bool refuse : {true, false}) {
            ComputerPlayer player(kSeed, cell);
            ComputerPlayer reference(kSeed, refuse ? comparator : plan);
            const TableView& first = refuse ? refusing : agreeing;
            EXPECT_EQ(player.Choose(first), reference.Choose(first));
            ASSERT_EQ(player.PlanDecisionState(), refuse ? PlanDecision::State::Refused : PlanDecision::State::Plays);
            int decisions = 0;
            ComputerPlayer other(kSeed, refuse ? plan : comparator);
            int apart = 0;
            ForEachDecision([&](const TableView& view) {
                ++decisions;
                const HandAction expected = reference.Choose(view);
                EXPECT_EQ(player.Choose(view), expected);
                apart += other.Choose(view) != expected ? 1 : 0;
            });
            EXPECT_GT(decisions, 0);
            EXPECT_GT(apart, 0) << "the other profile plays differently, so the answer is what decided";
        }
    }

    TEST(ComputerPlansTest, ATableWithAGapKnobPlaysOtherwiseThanLevelSevenAndTheSameAgain) {
        constexpr uint32_t kFirstSeed = 700;
        constexpr uint32_t kSeeds = 3;
        LevelProfile cell = kLevel7Profile;
        cell.planDecideGap = kGap;
        bool differs = false;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed) {
            const Vector<HandAction> played = PlayPlanTable(cell, seed);
            EXPECT_EQ(PlayPlanTable(cell, seed), played) << "seed " << seed;
            differs = differs || played != PlayPlanTable(kLevel7Profile, seed);
        }
        EXPECT_TRUE(differs);
    }

    TEST(ComputerPlansTest, SeatsOfEveryPlanPlayWholeHandsAndOneSeedIsOneGame) {
        constexpr uint32_t kSeed = 700;
        const Vector<HandAction> normal = PlayPlanTable(kNormalProfile, kSeed);
        for (const int plan : kPlans) {
            for (const int fromDiscard : {0, kLaterDiscard}) {
                const LevelProfile profile = PlanProfile(plan, fromDiscard);
                const Vector<HandAction> played = PlayPlanTable(profile, kSeed);
                EXPECT_EQ(PlayPlanTable(profile, kSeed), played) << "plan " << plan << " from " << fromDiscard;
                EXPECT_NE(played, normal) << "plan " << plan << " from " << fromDiscard;
            }
        }
        const Vector<HandAction> six = PlayPlanTable(ProfileOf(ComputerLevel{6}), kSeed);
        EXPECT_EQ(PlayPlanTable(ProfileOf(ComputerLevel{6}), kSeed), six);
        EXPECT_NE(six, normal) << "no seat of level 6 had a hand that suits the plan";
    }

}  // namespace BECore::Mahjong::Tests
