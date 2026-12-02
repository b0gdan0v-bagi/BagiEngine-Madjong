#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// Under `hong-kong` a win needs 3 fan, with no declaration: a hand of 2 fan is neither listed nor taken, one of 3 is, and the computer
/// players, which choose from the list, finish whole matches with hands that reach it. The fan of each position is written out here.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kMinimumFan = 3;
        /// The points of 3 fan, which is the minimum of the preset (`totals.raw`).
        constexpr int kMinimumScore = 8;
        constexpr int kNoMinimum = 0;

        const RulePreset& HongKongPreset() {
            const RulePreset* preset = FindRulePreset("hong-kong");
            EXPECT_NE(preset, nullptr);
            static const RulePreset kEmpty;
            return preset != nullptr ? *preset : kEmpty;
        }

        /// The settings of the preset (it plays with the flowers), the minimum replaced when `minimum` is given.
        MahjongSettings SettingsOf(Optional<int> minimum = {}) {
            MahjongSettings settings;
            ApplyPreset(settings, HongKongPreset());
            if (minimum.has_value()) {
                settings.rules.play.minimumScore = *minimum;
            }
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec, Optional<int> minimum = {}) {
            const MahjongSettings settings = SettingsOf(minimum);
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, settings.flowers), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        void PassAll(HandModel& model) {
            while (!model.PendingClaimSeats().empty()) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats()[0]).has_value());
            }
        }

        /// A position one action away from a win of `winner`, played with the given minimum.
        struct WinCase {
            HandModel (*position)(bool threeFan, Optional<int> minimum);
            Seat winner = kNoSeat;
            HandAction action;
        };

        // South (seat 1) has an open pung of 5p (simples: no fan) and draws the 2p that its pair waits for: self-draw 1 and no flower 1.
        // A concealed pung of white dragons is the third fan.
        HandModel SelfDraw(bool threeFan, Optional<int> minimum) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat1] = threeFan ? "5p 5p Wd Wd Wd 4s 5s 6s 7m 8m 9m 2p Nw" : "5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m 2p Nw";
            spec.live = "5p Ew Ew Ew 2p";
            HandModel model = Begin(spec, minimum);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            EXPECT_TRUE(Lap(model, "Nw Ew Ew Ew"));
            EXPECT_EQ(model.CurrentSeat(), kSeat1);
            return model;
        }

        // West (seat 2) holds a pair of 5p besides a complete rest, so it may pung East's 5p whether or not it may win on it. Concealed 1 and
        // no flower 1 make 2 fan; a pung of red dragons instead of a chow makes 3.
        HandModel Discarded(bool threeFan, Optional<int> minimum) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat2] = threeFan ? "5p 5p Rd Rd Rd 4m 5m 6m 7s 8s 9s 2m 2m" : "5p 5p 1s 2s 3s 4m 5m 6m 7s 8s 9s 2m 2m";
            spec.live = "5p 9m";
            HandModel model = Begin(spec, minimum);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            return model;
        }

        // South has punged East's 5p and upgrades it to a kong. West waits on the 5p with a flower laid (no "no flower" fan, and F4 is
        // North's own, so no own flower either): robbed kong 1 and concealed 1 make 2 fan, four chows and a plain pair (common hand) make 3.
        HandModel Robbed(bool threeFan, Optional<int> minimum) {
            FixedWallSpec spec = OpenPungSpec(kSeat1Hand, threeFan ? "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s 2m F4" : "4p 6p 3s 3s 3s 4m 5m 6m 7s 8s 9s 2m F4");
            spec.loose = "2m 9s";
            HandModel model = Begin(spec, minimum);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            PassAll(model);
            EXPECT_TRUE(Lap(model, "Wd Rd Gd Wd"));
            EXPECT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
            return model;
        }

        const WinCase kSelfDraw{&SelfDraw, kSeat1, HandAction::MakeDeclareWin()};
        const WinCase kDiscard{&Discarded, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)};
        const WinCase kRobbery{&Robbed, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)};

        /// The fan of the hand the case wins, played with no minimum.
        int FanOf(const WinCase& testCase, bool threeFan) {
            HandModel model = testCase.position(threeFan, kNoMinimum);
            EXPECT_TRUE(model.Apply(testCase.winner, testCase.action).has_value());
            PassAll(model);
            EXPECT_TRUE(model.Result().has_value() && model.Result()->winner == testCase.winner);
            if (!model.Result().has_value()) {
                return -1;
            }
            const ScoreBreakdown breakdown = ScoreSeat(MakeWinInput(model, *model.Result()));
            EXPECT_FALSE(breakdown.limitHand.has_value());
            return breakdown.doubles;
        }

        /// The win of the case is refused at 2 fan, listed and taken at 3, with no declaration, and the finished hand pays the minimum.
        void ExpectTheMinimumDecides(const WinCase& testCase, Optional<HandError> refusal = {}) {
            ASSERT_EQ(FanOf(testCase, false), kMinimumFan - 1);
            ASSERT_EQ(FanOf(testCase, true), kMinimumFan);

            HandModel two = testCase.position(false, {});
            EXPECT_FALSE(Has(two.LegalActions(testCase.winner), testCase.action));
            ExpectAcceptedExactlyWhenListed(two);
            const String before = Snapshot(two);
            const HandStatus refused = two.Apply(testCase.winner, testCase.action);
            EXPECT_FALSE(refused.has_value());
            if (refusal.has_value()) {
                EXPECT_EQ(Error(refused), refusal);
            }
            EXPECT_EQ(Snapshot(two), before);

            HandModel three = testCase.position(true, {});
            EXPECT_FALSE(three.GetHand(testCase.winner).callingDeclared);
            EXPECT_TRUE(Has(three.LegalActions(testCase.winner), testCase.action));
            ExpectAcceptedExactlyWhenListed(three);
            ASSERT_TRUE(three.Apply(testCase.winner, testCase.action).has_value());
            PassAll(three);
            ASSERT_TRUE(three.Result().has_value());
            EXPECT_EQ(three.Result()->winner, testCase.winner);
            EXPECT_EQ(SettleHand(three).scores[testCase.winner], kMinimumScore);
        }

        /// A hand saved before a win and restored lists what the hand lists and settles as it does; so does the finished hand.
        void ExpectReadsBack(const WinCase& testCase, bool threeFan) {
            HandModel model = testCase.position(threeFan, {});
            const std::expected<HandModel, String> restored = HandModel::Restore(model.Capture());
            ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(restored->LegalActions(seat), model.LegalActions(seat)) << seat;
            }
            if (!threeFan) {
                return;
            }
            HandModel again = *restored;
            ASSERT_TRUE(model.Apply(testCase.winner, testCase.action).has_value());
            ASSERT_TRUE(again.Apply(testCase.winner, testCase.action).has_value());
            PassAll(model);
            PassAll(again);
            EXPECT_EQ(Snapshot(again), Snapshot(model));
            const std::expected<HandModel, String> finished = HandModel::Restore(model.Capture());
            ASSERT_TRUE(finished.has_value()) << finished.error().c_str();
            EXPECT_EQ(Snapshot(*finished), Snapshot(model));
            EXPECT_EQ(SettleHand(*finished).scores, SettleHand(model).scores);
        }

        /// Every win a seat is offered in `model` scores at least the minimum once taken. Returns how many were tried.
        int ExpectOfferedWinsReachTheMinimum(const HandModel& model) {
            int tried = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (const HandAction& action : model.LegalActions(seat)) {
                    if (!WinsTheHand(action)) {
                        continue;
                    }
                    HandModel copy = model;
                    EXPECT_TRUE(copy.Apply(seat, action).has_value());
                    PassAll(copy);
                    if (copy.Result().has_value() && copy.Result()->winner == seat) {
                        ++tried;
                        const ScoreBreakdown breakdown = ScoreSeat(MakeWinInput(copy, *copy.Result()));
                        EXPECT_TRUE(breakdown.doubles >= kMinimumFan || breakdown.limitHand.has_value());
                        EXPECT_GE(breakdown.score, kMinimumScore);
                    }
                }
            }
            return tried;
        }

    }  // namespace

    TEST(HongKongPlayTest, ThePresetAsksThreeFanAndNoDeclaration) {
        const MahjongSettings settings = SettingsOf();
        EXPECT_EQ(settings.rules.play.minimumScore, kMinimumScore);
        EXPECT_FALSE(settings.rules.play.callingRequired);
        EXPECT_TRUE(AsksMinimum(settings.rules));
    }

    TEST(HongKongPlayTest, ASelfDrawOfTwoFanIsNotAWinAndOneOfThreeIs) {
        ExpectTheMinimumDecides(kSelfDraw, HandError::CannotWin);
    }

    TEST(HongKongPlayTest, AMahjongClaimOnADiscardIsRefusedAtTwoFanAndListedAtThree) {
        ExpectTheMinimumDecides(kDiscard, HandError::CannotWin);
        // What the seat may still do with the tile when it cannot win on it.
        HandModel two = Discarded(false, {});
        ASSERT_TRUE(two.AwaitsClaim(kSeat2));
        EXPECT_TRUE(Has(two.LegalActions(kSeat2), HandAction::MakeClaim(ClaimKind::Pung)));
        EXPECT_TRUE(two.Claim(kSeat2, ClaimKind::Pung).has_value());
    }

    TEST(HongKongPlayTest, ARobbedKongIsAWinAtThreeFanOnly) {
        ExpectTheMinimumDecides(kRobbery);
        const HandModel two = Robbed(false, {});
        EXPECT_EQ(two.GetPhase(), Phase::Discard);
        ASSERT_EQ(two.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(two.GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
    }

    TEST(HongKongPlayTest, AWinOfAHandThatNeverDeclaredReadsBackFromTheState) {
        for (const WinCase* testCase : {&kSelfDraw, &kDiscard, &kRobbery}) {
            for (const bool threeFan : {false, true}) {
                SCOPED_TRACE(::testing::Message() << "winner " << testCase->winner << " three fan " << threeFan);
                ExpectReadsBack(*testCase, threeFan);
            }
        }
    }

    TEST(HongKongPlayTest, EveryWinOfferedInPlayReachesThreeFanAndEveryActionIsAcceptedExactlyWhenListed) {
        constexpr uint32_t kSeeds = 10;
        /// A check of every action of every seat copies the hand a few hundred times: not at each step.
        constexpr int kCheckStride = 9;
        int tried = 0;
        for (uint32_t seed = 0; seed < kSeeds; ++seed) {
            SCOPED_TRACE(::testing::Message() << "seed " << seed);
            const MahjongSettings settings = SettingsOf();
            MahjongRng rng(seed);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
            ComputerTable table(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit);
                const int offered = ExpectOfferedWinsReachTheMinimum(model);
                tried += offered;
                if (offered > 0 || step % kCheckStride == 0) {
                    ExpectAcceptedExactlyWhenListed(model);
                }
                ASSERT_TRUE(table.Step(model).has_value()) << "step " << step;
            }
        }
        EXPECT_GT(tried, 0);
    }

    TEST(HongKongPlayTest, TheViewCarriesTheRulesTheComputersAskTheMinimumBy) {
        HandModel model = Discarded(false, {});
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const TableView view = MakeTableView(model, seat);
            EXPECT_TRUE(view.rules == model.GetSettings().rules) << seat;
            EXPECT_EQ(view.rules.play.minimumScore, kMinimumScore);
            EXPECT_EQ(AssumedLimit(view.rules), kDefaultLimit);
            ScoreBreakdown win;
            win.won = true;
            win.doubles = kMinimumFan - 1;
            win.score = kMinimumScore / 4;
            EXPECT_FALSE(ReachesMinimum(view.rules, win));
            win.doubles = kMinimumFan;
            win.score = kMinimumScore;
            EXPECT_TRUE(ReachesMinimum(view.rules, win));
        }
    }

}  // namespace BECore::Mahjong::Tests
