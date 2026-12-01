#include <EASTL/algorithm.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// A hand follows the procedure switches of its rules (`PlayRules`), in play and in `Restore`. Pure logic: no engine services.
namespace BECore::Mahjong::Tests {

    namespace {

        PlayRules CallingNotRequired() {
            PlayRules play = ClassicRules().play;
            play.callingRequired = false;
            return play;
        }

        PlayRules NoChow() {
            PlayRules play = ClassicRules().play;
            play.chowAllowed = false;
            return play;
        }

        PlayRules NoRobbing() {
            PlayRules play = ClassicRules().play;
            play.robbingKongAllowed = false;
            return play;
        }

        MahjongSettings SettingsUnder(const PlayRules& play) {
            MahjongSettings settings;
            settings.rules.play = play;
            return settings;
        }

        HandModel MakeModelUnder(const FixedWallSpec& spec, const PlayRules& play) {
            HandModel model;
            EXPECT_TRUE(model.Begin(SettingsUnder(play), MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// `Restore(Capture(model))` succeeds, keeps the rules and offers every seat the same actions.
        ::testing::AssertionResult RestoresTheSame(const HandModel& model) {
            const std::expected<HandModel, String> restored = HandModel::Restore(model.Capture());
            if (!restored.has_value()) {
                return ::testing::AssertionFailure() << "Restore refused a captured state: " << restored.error().c_str();
            }
            if (restored->GetSettings().rules != model.GetSettings().rules) {
                return ::testing::AssertionFailure() << "the rules differ";
            }
            if (Snapshot(*restored) != Snapshot(model)) {
                return ::testing::AssertionFailure() << "the hands differ:\n  " << Snapshot(model).c_str() << "\n  " << Snapshot(*restored).c_str();
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (restored->LegalActions(seat) != model.LegalActions(seat)) {
                    return ::testing::AssertionFailure() << "seat " << seat << " is offered other actions";
                }
            }
            return ::testing::AssertionSuccess();
        }

        /// What every position of these cases keeps: `Apply` takes exactly what is listed, and the hand restores.
        void ExpectConsistent(const HandModel& model) {
            ExpectAcceptedExactlyWhenListed(model);
            EXPECT_TRUE(RestoresTheSame(model));
        }

        // East waits on the red dragon and draws it first.
        FixedWallSpec FirstDrawWinSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
            spec.live = "Rd";
            return spec;
        }

        // East draws and may throw the 5p, which seat 2 (not the next seat) waits on.
        FixedWallSpec DiscardWinSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat2] = kSeat2Waits;
            spec.live = "5p 9m";
            return spec;
        }

        /// Seat 1 to act with an open pung of 5p and the fourth 5p drawn; seats 2 and 3 wait on it. `declaring` as in `PlayOpenPung`.
        /// The two waiting seats pass the first 5p where the rules would let them win on it.
        HandModel UpgradeModelUnder(const PlayRules& play, std::initializer_list<Seat> declaring = {}) {
            HandModel model = MakeModelUnder(OpenPungSpec(kSeat1Hand, kSeat2Waits, kSeat3Waits), play);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            for (const Seat seat : model.PendingClaimSeats()) {
                EXPECT_TRUE(model.Pass(seat).has_value());
            }
            EXPECT_TRUE(Lap(model, "Wd Rd Gd Wd", declaring));
            EXPECT_EQ(model.CurrentSeat(), kSeat1);
            return model;
        }

    }  // namespace

    TEST(RuleSetHandModelTest, ASelfDrawWinsWithoutTheDeclarationWhereNoneIsRequired) {
        HandModel classic = MakeModelUnder(FirstDrawWinSpec(), ClassicRules().play);
        EXPECT_FALSE(Has(classic.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        EXPECT_EQ(Error(classic.DeclareWin(kSeat0)), HandError::NotCalling);

        HandModel model = MakeModelUnder(FirstDrawWinSpec(), CallingNotRequired());
        ExpectConsistent(model);
        EXPECT_TRUE(Has(model.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        // The declaration itself stays open.
        EXPECT_TRUE(Has(model.LegalActions(kSeat0), HandAction::MakeDiscard(T("Rd"), true)));

        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->winner, kSeat0);
        EXPECT_EQ(model.Result()->source, WinSource::SelfDraw);
        EXPECT_FALSE(model.GetHand(kSeat0).callingDeclared);
        ExpectConsistent(model);
    }

    TEST(RuleSetHandModelTest, ADiscardIsClaimedForMahjongWithoutTheDeclarationWhereNoneIsRequired) {
        HandModel classic = MakeModelUnder(DiscardWinSpec(), ClassicRules().play);
        ASSERT_TRUE(classic.Discard(kSeat0, T("5p")).has_value());
        EXPECT_FALSE(classic.AwaitsClaim(kSeat2));

        HandModel model = MakeModelUnder(DiscardWinSpec(), CallingNotRequired());
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(model.AwaitsClaim(kSeat2));
        ExpectConsistent(model);

        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->winner, kSeat2);
        EXPECT_EQ(model.Result()->source, WinSource::Discard);
        ExpectConsistent(model);
    }

    TEST(RuleSetHandModelTest, AMahjongClaimWithoutAWinningHandIsRefusedAsSuchWhereNoDeclarationIsRequired) {
        // Seat 1 is in the window with a pung only.
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat1] = kSeat1Hand;
        spec.live = "5p";
        HandModel classic = MakeModelUnder(spec, ClassicRules().play);
        ASSERT_TRUE(classic.Discard(kSeat0, T("5p")).has_value());
        EXPECT_EQ(Error(classic.Claim(kSeat1, ClaimKind::Mahjong)), HandError::NotCalling);

        HandModel model = MakeModelUnder(spec, CallingNotRequired());
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Mahjong)), HandError::CannotWin);
    }

    TEST(RuleSetHandModelTest, AKongIsRobbedWithoutTheDeclarationWhereNoneIsRequired) {
        HandModel model = UpgradeModelUnder(CallingNotRequired());

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ExpectConsistent(model);
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_TRUE(model.Pass(kSeat3).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->winner, kSeat2);
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
        ExpectConsistent(model);
    }

    TEST(RuleSetHandModelTest, NoChowIsListedOrTakenWhereTheRulesHaveNone) {
        HandModel classic = MakeModelUnder(ChowSpec(), ClassicRules().play);
        ASSERT_TRUE(classic.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(classic.AwaitsClaim(kSeat1));

        // The only claim there was is a chow, so no window opens.
        HandModel model = MakeModelUnder(ChowSpec(), NoChow());
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Chow, T("4p"))), HandError::WrongPhase);
        ExpectConsistent(model);
    }

    TEST(RuleSetHandModelTest, ASeatThatMayStillPungIsRefusedTheChowWhereTheRulesHaveNone) {
        FixedWallSpec spec = ChowSpec();
        spec.hands[kSeat1] = "4p 6p 5p 5p 8s 2m 5m 8m Sw Ww Nw Rd Wd";
        HandModel model = MakeModelUnder(spec, NoChow());
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(model.AwaitsClaim(kSeat1));
        ExpectConsistent(model);

        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Chow, T("4p"))), HandError::IllegalClaim);
        EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
    }

    TEST(RuleSetHandModelTest, AnUpgradeIsCompletedAtOnceWhereNoKongCanBeRobbed) {
        HandModel classic = UpgradeModelUnder(ClassicRules().play, {kSeat2});
        ASSERT_TRUE(classic.UpgradeKong(kSeat1, T("5p")).has_value());
        ASSERT_EQ(classic.GetPhase(), Phase::RobKong);

        HandModel model = UpgradeModelUnder(NoRobbing(), {kSeat2});
        ASSERT_TRUE(model.GetHand(kSeat2).callingDeclared);
        ExpectConsistent(model);

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(model.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(model.GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
        ExpectConsistent(model);
    }

    TEST(RuleSetHandModelTest, RestoreRefusesWhatTheRulesDoNotAllow) {
        HandModel chowed = MakeModelUnder(ChowSpec(), ClassicRules().play);
        ASSERT_TRUE(chowed.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(chowed.Claim(kSeat1, ClaimKind::Chow, T("4p")).has_value());
        HandState state = chowed.Capture();
        state.settings.rules.play = NoChow();
        EXPECT_FALSE(HandModel::Restore(state).has_value());

        HandModel robbing = UpgradeModelUnder(ClassicRules().play, {kSeat2});
        ASSERT_TRUE(robbing.UpgradeKong(kSeat1, T("5p")).has_value());
        state = robbing.Capture();
        state.settings.rules.play = NoRobbing();
        EXPECT_FALSE(HandModel::Restore(state).has_value());
    }

    TEST(RuleSetHandModelTest, RandomPlayUnderEveryCombinationOfTheSwitchesEndsAndRestores) {
        constexpr int kCombinations = 8;
        constexpr uint32_t kSeedsPerCombination = 6;
        /// Every so many steps every action the actor could try is tried (it is the slow check).
        constexpr int kBruteForceEvery = 8;
        for (int combination = 0; combination < kCombinations; ++combination) {
            PlayRules play = ClassicRules().play;
            play.callingRequired = (combination & 1) == 0;
            play.chowAllowed = (combination & 2) == 0;
            play.robbingKongAllowed = (combination & 4) == 0;
            for (uint32_t seed = 0; seed < kSeedsPerCombination; ++seed) {
                SCOPED_TRACE(::testing::Message() << "combination " << combination << " seed " << seed);
                MahjongRng rng(seed);
                const MahjongSettings settings = SettingsUnder(play);
                HandModel model;
                ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
                for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit);
                    ASSERT_TRUE(play.robbingKongAllowed || model.GetPhase() != Phase::RobKong);
                    ASSERT_TRUE(RestoresTheSame(model)) << "step " << step;
                    const Seat actor = NextActor(model, rng);
                    ASSERT_NE(actor, kNoSeat);
                    if (step % kBruteForceEvery == 0) {
                        ASSERT_TRUE(AcceptedExactlyWhenListed(model, actor)) << "step " << step;
                    }
                    const Vector<HandAction> actions = model.LegalActions(actor);
                    ASSERT_FALSE(actions.empty());
                    ASSERT_TRUE(model.Apply(actor, Choose(actions, Mode::SeekWin, rng)).has_value());
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const Vector<Meld>& melds = model.GetHand(seat).melds;
                    EXPECT_TRUE(play.chowAllowed || eastl::none_of(melds.begin(), melds.end(), [](const Meld& meld) { return meld.kind == MeldKind::Chow; }));
                }
                EXPECT_TRUE(RestoresTheSame(model));
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
