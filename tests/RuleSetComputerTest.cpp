#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/OwnDraws.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/RuleSet.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>

/// The computer player under rules that are not the classic ones: it reads them from its view.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kRngSeed = 7;
        // 14 tiles of East: with the green dragon gone it waits on the red dragon and on 5p, and the dragon makes the dearer win.
        constexpr const char* kPairWait = "1s 2s 3s 4s 5s 6s 7m 8m 9m Rd Rd 5p 5p Gd";

        HandModel Begin(const FixedWallSpec& spec, const RuleSet& rules) {
            MahjongSettings settings;
            settings.rules = rules;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// East's view on its first turn, waiting once it throws the green dragon it has drawn.
        TableView FirstTurnWaiting(bool callingRequired) {
            RuleSet rules;
            rules.play.callingRequired = callingRequired;
            return MakeTableView(Begin(SpecOf(kTwoSidedWait, "Gd 9s"), rules), kSeat0);
        }

        TurnDecision Decide(const TableView& view, const LevelProfile& profile = kNormalProfile) {
            MahjongRng rng(kRngSeed);
            return DecideTurn(view, rng, profile);
        }

    }  // namespace

    TEST(RuleSetComputerTest, TheViewCarriesTheRulesOfTheHand) {
        RuleSet rules;
        rules.doubles.dragonSet = 0;
        rules.play.chowAllowed = false;
        rules.eastPaymentFactor = 1;

        const HandModel model = Begin(QuietSpec(), rules);

        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(MakeTableView(model, seat).rules, rules) << "seat " << seat;
        }
    }

    TEST(RuleSetComputerTest, AValueTileIsOneWhosePungDoublesUnderTheRules) {
        const auto keep = [](const char* tile, const RuleSet& rules) { return KeepValue(T(tile), Wind::South, Wind::East, rules); };

        RuleSet noDragons;
        noDragons.doubles.dragonSet = 0;
        EXPECT_FALSE(IsValueTile(T("Rd"), Wind::South, Wind::East, noDragons));
        EXPECT_EQ(keep("Rd", noDragons), kKeepWorthless);
        EXPECT_EQ(keep("Sw", noDragons), kKeepValueTile);

        RuleSet noOwnWind;
        noOwnWind.doubles.ownWindSet = 0;
        EXPECT_EQ(keep("Sw", noOwnWind), kKeepWorthless);
        EXPECT_EQ(keep("Ew", noOwnWind), kKeepValueTile);
        // A wind that is both keeps the double the other rule gives it.
        EXPECT_TRUE(IsValueTile(T("Ew"), Wind::East, Wind::East, noOwnWind));

        RuleSet noRoundWind;
        noRoundWind.doubles.roundWindSet = 0;
        EXPECT_EQ(keep("Ew", noRoundWind), kKeepWorthless);
        EXPECT_EQ(keep("Sw", noRoundWind), kKeepValueTile);
        noRoundWind.doubles.ownWindSet = 0;
        EXPECT_FALSE(IsValueTile(T("Ew"), Wind::East, Wind::East, noRoundWind));
    }

    TEST(RuleSetComputerTest, APungThatNoLongerDoublesIsNotClaimedAtAnEqualShanten) {
        TableView view = MakeTableView(SouthWindowModel(Format("{} Rd Rd", kPartials), "Rd"), kSeat1);
        MahjongRng rng(kRngSeed);
        ASSERT_EQ(ChooseClaimAction(view, rng), HandAction::MakeClaim(ClaimKind::Pung));

        view.rules.doubles.dragonSet = 0;

        EXPECT_EQ(ChooseClaimAction(view, rng), HandAction::MakePass());
    }

    TEST(RuleSetComputerTest, WhereCallingIsNotRequiredTheHandIsDeclaredOnlyForItsDouble) {
        const HandAction declared = HandAction::MakeDiscard(T("Gd"), true);
        const HandAction undeclared = HandAction::MakeDiscard(T("Gd"));
        LevelProfile pickWait = kNormalProfile;
        pickWait.ownDrawsPickWait = true;
        LevelProfile forgetful = kNormalProfile;
        forgetful.skipDeclarationPercent = kPercentBase;

        for (const LevelProfile& profile : {kNormalProfile, pickWait}) {
            TableView view = FirstTurnWaiting(false);
            const TurnDecision first = Decide(view, profile);
            EXPECT_EQ(first.step, TurnStep::Declare);
            EXPECT_EQ(first.action, declared);

            view.own.discardCount = 1;
            const TurnDecision later = Decide(view, profile);
            EXPECT_EQ(later.step, TurnStep::KeepWaiting);
            EXPECT_EQ(later.action, undeclared);
            EXPECT_TRUE(Has(view.legal, later.action));
        }

        TableView noDouble = FirstTurnWaiting(false);
        noDouble.rules.doubles.callingFirstHand = 0;
        // No declaration is made, so a seat that forgets to declare keeps the wait all the same.
        const TurnDecision kept = Decide(noDouble, forgetful);
        EXPECT_EQ(kept.step, TurnStep::KeepWaiting);
        EXPECT_EQ(kept.action, undeclared);

        TableView required = FirstTurnWaiting(true);
        required.own.discardCount = 1;
        required.rules.doubles.callingFirstHand = 0;
        EXPECT_EQ(Decide(required).action, declared);
    }

    TEST(RuleSetComputerTest, WhereCallingIsNotRequiredDeclaringLaterLosesNoRound) {
        TableView view = MakeView(kPairWait);
        const OwnDrawsModel model{.depth = 1};
        const Vector<DiscardValue> laterRequired = ValueLater(view, model);

        view.rules.play.callingRequired = false;
        const Vector<DiscardValue> now = ValueWaits(view);
        const Vector<DiscardValue> later = ValueLater(view, model);

        const DiscardValue* required = Find(laterRequired, "Gd");
        const DiscardValue* declared = Find(now, "Gd");
        const DiscardValue* undeclared = Find(later, "Gd");
        ASSERT_TRUE(required != nullptr && declared != nullptr && undeclared != nullptr);
        EXPECT_LT(required->winChance, declared->winChance);
        EXPECT_EQ(undeclared->winChance, declared->winChance);
        // What is lost is the double of the declaration with the first discard.
        EXPECT_LT(undeclared->meanWinScore, declared->meanWinScore);
    }

    TEST(RuleSetComputerTest, AWinPaysWhatSettleGivesUnderAnotherEastFactor) {
        constexpr int kScore = 130;
        for (const int factor : {1, 3, kMaxEastPaymentFactor}) {
            for (Seat winner = 0; winner < kSeatCount; ++winner) {
                for (Seat east = 0; east < kSeatCount; ++east) {
                    const SeatScores scores = {kScore, kScore, kScore, kScore};
                    EXPECT_EQ(WinPayoff(kScore, winner == east, factor), Settle(scores, winner, east, factor)[winner] * kMilliPerPoint)
                        << "factor " << factor << " winner " << winner << " east " << east;
                }
            }
        }
        // With no factor for East, standing next to a winner costs East what it costs anybody.
        EXPECT_EQ(NotWinningValue(70, true, 1), NotWinningValue(70, false, 1));
    }

    TEST(RuleSetComputerTest, TheOwnDrawsValuePaysByTheEastFactorOfTheRules) {
        TableView view = MakeView(kPairWait);
        const Vector<DiscardValue> classic = ValueWaits(view);
        view.rules.eastPaymentFactor = 1;
        const Vector<DiscardValue> level = ValueWaits(view);

        const DiscardValue* doubled = Find(classic, "Gd");
        const DiscardValue* plain = Find(level, "Gd");
        ASSERT_TRUE(doubled != nullptr && plain != nullptr);
        EXPECT_EQ(plain->winChance, doubled->winChance);
        EXPECT_EQ(plain->meanWinScore, doubled->meanWinScore);
        EXPECT_NE(plain->expected, doubled->expected);
    }

    TEST(RuleSetComputerTest, AWinBelowTheMinimumScoreIsNoWinToTheOwnDrawsValue) {
        TableView view = MakeView(kPairWait);
        const Vector<DiscardValue> classic = ValueWaits(view);
        const DiscardValue* any = Find(classic, "Gd");
        ASSERT_NE(any, nullptr);

        // The mean of a cheap and a dear wait as the minimum leaves the dear one.
        view.rules.play.minimumScore = any->meanWinScore;
        const Vector<DiscardValue> dearOnly = ValueWaits(view);
        const DiscardValue* dear = Find(dearOnly, "Gd");
        ASSERT_NE(dear, nullptr);
        EXPECT_GT(dear->winChance, 0);
        EXPECT_LT(dear->winChance, any->winChance);
        EXPECT_GE(dear->meanWinScore, view.rules.play.minimumScore);

        view.rules.play.minimumScore = kDefaultLimit;
        const Vector<DiscardValue> beyond = ValueWaits(view);
        const DiscardValue* none = Find(beyond, "Gd");
        ASSERT_NE(none, nullptr);
        EXPECT_EQ(none->winChance, 0);
        EXPECT_EQ(none->meanWinScore, 0);
    }

    TEST(RuleSetComputerTest, UnderAMinimumScoreADiscardWinsOnlyWithTheKindsADiscardMayWinWith) {
        TableView view = MakeView(kPairWait);
        // Only a win drawn from the wall reaches the limit.
        view.rules.points.winTileFromWall = kMaxRulePoints;
        view.rules.play.minimumScore = kDefaultLimit;

        const Vector<DiscardValue> drawn = ValueWaits(view);
        const Vector<DiscardValue> withDiscards = ValueWaits(view, OwnDrawsModel{.discardWins = true});

        const DiscardValue* alone = Find(drawn, "Gd");
        const DiscardValue* both = Find(withDiscards, "Gd");
        ASSERT_TRUE(alone != nullptr && both != nullptr);
        EXPECT_GT(alone->winChance, 0);
        EXPECT_EQ(both->winChance, alone->winChance);
        EXPECT_EQ(both->expected, alone->expected);
    }

}  // namespace BECore::Mahjong::Tests
