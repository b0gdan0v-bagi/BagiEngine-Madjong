#include <Common/Require.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreHand.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// Seven pairs of any suits (`RuleSet::sevenPairsAnySuits`): the shape and its waits, the actions of a hand and the reading of a winner.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kMixedWait = "1p 1p 5p 5p 3m 3m 7m 7m 2s 2s Ew Ew Rd";
        constexpr const char* kMixedPairs = "1p 1p 5p 5p 3m 3m 7m 7m 2s 2s Ew Ew Rd Rd";
        constexpr const char* kFourOfAKind = "1p 1p 1p 1p 3m 3m 7m 7m 2s 2s Ew Ew Rd Rd";

        /// The classic with the switch on, without the limit row that would take every mixed seven pairs.
        RuleSet PairsOfAnySuits() {
            RuleSet rules;
            rules.sevenPairsAnySuits = true;
            rules.limitHands.sevenPairsOneSuit = false;
            return rules;
        }

        /// East waits for Rd after it lets its first draw, Nw, go; South draws an Rd.
        HandModel Begin(const RuleSet& rules) {
            FixedWallSpec spec;
            spec.hands[0] = kMixedWait;
            spec.hands[1] = "1m 2m 4m 5m 8m 9m 1s 3s 4s 6s 7s Sw Ww";
            spec.hands[2] = "2p 3p 4p 6p 7p 8p 9p 8s 9s Nw Wd Gd 1m";
            spec.hands[3] = "5s 6s 7s 8s 9s 6m 7m 8m 2m 3p 4p 5p 6p";
            spec.live = "Nw Rd";
            MahjongSettings settings;
            settings.rules = rules;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        bool Lists(const HandModel& model, Seat seat, const HandAction& action) {
            const Vector<HandAction> actions = model.LegalActions(seat);
            return eastl::find(actions.begin(), actions.end(), action) != actions.end();
        }

    }  // namespace

    TEST(RiichiSevenPairsTest, MixedPairsAreAWinningShapeOnlyWithTheSwitch) {
        const TileCounts pairs = Counts(kMixedPairs);
        EXPECT_FALSE(IsSevenPairs(pairs));
        EXPECT_FALSE(IsWinningShape(pairs, 0));
        EXPECT_TRUE(IsSevenPairs(pairs, true));
        EXPECT_TRUE(IsWinningShape(pairs, 0, true));
        EXPECT_FALSE(IsSevenPairs(Counts(kFourOfAKind), true));
    }

    TEST(RiichiSevenPairsTest, TheWaitOfMixedPairsIsOnlyThereWithTheSwitch) {
        const TileCounts counts = Counts(kMixedWait);
        EXPECT_FALSE(IsWaiting(counts, 0, TileCounts{}));
        EXPECT_TRUE(WinningTiles(counts, 0, TileCounts{}).empty());
        EXPECT_TRUE(IsWaiting(counts, 0, TileCounts{}, true));
        EXPECT_EQ(WinningTiles(counts, 0, TileCounts{}, true), Vector<Tile>{T("Rd")});
    }

    TEST(RiichiSevenPairsTest, AHandDeclaresTheWaitAndWinsItOnADiscard) {
        HandModel model = Begin(PairsOfAnySuits());
        const HandAction declaring = HandAction::MakeDiscard(T("Nw"), true);
        ASSERT_TRUE(Lists(model, kSeat0, declaring));
        ASSERT_TRUE(model.Apply(kSeat0, declaring).has_value());
        ASSERT_TRUE(model.Apply(kSeat1, HandAction::MakeDiscard(T("Rd"))).has_value());
        const HandAction claim = HandAction::MakeClaim(ClaimKind::Mahjong);
        ASSERT_TRUE(Lists(model, kSeat0, claim));
        ASSERT_TRUE(model.Apply(kSeat0, claim).has_value());

        const ScoreBreakdown score = ScoreSeat(MakeWinInput(model, BECore::Tests::Require(model.Result())));
        EXPECT_EQ(LinePoints(score, ScoreKind::Win), kWinning);
        EXPECT_EQ(CountLines(score, ScoreKind::Pair), 0) << "a winner by seven pairs has no pair";
    }

    TEST(RiichiSevenPairsTest, WithoutTheSwitchTheWaitIsNotDeclared) {
        const HandModel model = Begin(RuleSet());
        EXPECT_FALSE(Lists(model, kSeat0, HandAction::MakeDiscard(T("Nw"), true)));
    }

    TEST(RiichiSevenPairsTest, ASeatThatDoesNotWinKeepsItsPair) {
        ScoreInput input = MakeInput(kMixedPairs);
        input.rules = PairsOfAnySuits();
        EXPECT_EQ(CountLines(ScoreSeat(input), ScoreKind::Pair), 1);
    }

}  // namespace BECore::Mahjong::Tests
