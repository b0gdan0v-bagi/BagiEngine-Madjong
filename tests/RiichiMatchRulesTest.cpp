#include <Mahjong/Game/Match.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// The rules of a match of the riichi kind: who deals next, the round wind, honba and when the match ends. Made-up settlements over
/// the classic's settings with the switches set one by one.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr int kHonbaPayment = 100;

        MahjongSettings Settings() {
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            settings.rules.dealerRepeats = true;
            settings.rules.honbaPayment = kHonbaPayment;
            return settings;
        }

        HandSettlement WinOf(Seat winner) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Win;
            settlement.winner = winner;
            return settlement;
        }

        HandSettlement DrawnWith(std::initializer_list<Seat> waiting, DrawnKind draw = DrawnKind::Exhaustive) {
            HandSettlement settlement;
            settlement.draw = draw;
            for (const Seat seat : waiting) {
                settlement.waiting[seat] = true;
            }
            return settlement;
        }

        Match StartedMatch(const MahjongSettings& settings) {
            Match match;
            EXPECT_TRUE(match.Start(settings, kSeed).has_value());
            return match;
        }

        void Apply(Match& match, const HandSettlement& settlement) {
            ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        }

    }  // namespace

    TEST(RiichiMatchRulesTest, TheDealStaysOrPassesByTheOutcome) {
        constexpr Seat kEast = 2;
        constexpr MatchProgress kBefore{5, kEast};
        constexpr MatchProgress kStays = kBefore;
        constexpr MatchProgress kPasses{6, 3};

        HandSettlement eastSecond = WinOf(3);
        eastSecond.alsoWon[kEast] = true;
        HandSettlement nagashiOfAnother = DrawnWith({kEast});
        nagashiOfAnother.nagashi[1] = true;
        HandSettlement nagashiOfEast = DrawnWith({1});
        nagashiOfEast.nagashi[kEast] = true;

        struct Case {
            const char* name;
            HandSettlement settlement;
            MatchProgress after;
        };
        const Case cases[] = {
            {"East wins", WinOf(kEast), kStays},
            {"East is the second of two winners", eastSecond, kStays},
            {"another seat wins", WinOf(3), kPasses},
            {"East waits at a drawn wall", DrawnWith({kEast}), kStays},
            {"East does not wait at a drawn wall", DrawnWith({0, 1, 3}), kPasses},
            {"nobody waits", DrawnWith({}), kPasses},
            {"nagashi with a waiting East", nagashiOfAnother, kStays},
            {"nagashi of an East that does not wait", nagashiOfEast, kPasses},
            {"nine terminals", DrawnWith({}, DrawnKind::NineTerminals), kStays},
            {"four winds", DrawnWith({}, DrawnKind::FourWinds), kStays},
            {"four declarations", DrawnWith({}, DrawnKind::FourDeclarations), kStays},
            {"four kongs", DrawnWith({}, DrawnKind::FourKongs), kStays},
            {"three wins", DrawnWith({}, DrawnKind::ThreeWins), kStays},
        };

        for (const bool replay : {false, true}) {
            MahjongSettings settings = Settings();
            settings.replayDrawnHand = replay;
            for (const Case& test : cases) {
                EXPECT_EQ(NextProgress(kBefore, test.settlement, settings), test.after) << test.name << ", replay " << replay;
            }
        }
        EXPECT_EQ(NextProgress({0, 3}, WinOf(1), Settings()), (MatchProgress{1, 0})) << "the deal wraps";
    }

    TEST(RiichiMatchRulesTest, ARoundWindIsADealPerSeat) {
        EXPECT_EQ(HandsPerRound(Settings()), kSeatCount);
        EXPECT_EQ(RoundWindOf(0, Settings()), Wind::East);
        EXPECT_EQ(RoundWindOf(3, Settings()), Wind::East);
        EXPECT_EQ(RoundWindOf(4, Settings()), Wind::South);
        EXPECT_EQ(RoundWindOf(8, Settings()), Wind::West);

        MahjongSettings without = Settings();
        without.rules.dealerRepeats = false;
        EXPECT_EQ(HandsPerRound(without), kShortMatchHands / kRoundsPerMatch);
    }

    TEST(RiichiMatchRulesTest, HonbaCountTheDrawsAndTheWinsOfEastInARow) {
        Match match = StartedMatch(Settings());
        EXPECT_EQ(match.Honba(), 0);
        const auto expectHonba = [&match](int honba) {
            EXPECT_EQ(match.Honba(), honba);
            EXPECT_EQ(match.Hand().Honba(), honba);
        };

        Apply(match, WinOf(match.East()));
        expectHonba(1);
        Apply(match, DrawnWith({}));
        expectHonba(2);
        HandSettlement both = WinOf(NextSeat(match.East()));
        both.alsoWon[match.East()] = true;
        Apply(match, both);
        expectHonba(3);
        Apply(match, WinOf(NextSeat(match.East())));
        expectHonba(0);

        Apply(match, DrawnWith({}));
        ASSERT_TRUE(match.Start(Settings(), kSeed).has_value());
        expectHonba(0);
    }

    TEST(RiichiMatchRulesTest, HonbaAreCountedWithoutRepeatsUpToTheirBoundAndOnlyWhereTheRulesPayThem) {
        MahjongSettings settings = Settings();
        settings.rules.dealerRepeats = false;
        Match match = StartedMatch(settings);
        for (int hand = 0; hand <= kMaxHonba; ++hand) {
            Apply(match, DrawnWith({}));
        }
        EXPECT_EQ(match.Honba(), kMaxHonba);

        settings.rules.honbaPayment = 0;
        Match unpaid = StartedMatch(settings);
        Apply(unpaid, DrawnWith({}));
        EXPECT_EQ(unpaid.Honba(), 0);
    }

    TEST(RiichiMatchRulesTest, AWaitingEastKeepsTheDealAtADrawnWallWithNoTenpaiPayments) {
        FixedWallSpec spec;
        spec.hands[0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
        spec.hands[1] = "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 1s 2s 3s";
        spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
        spec.hands[3] = "1m 4m 5m 8p 9p 1s 9s Sw Ww Nw Rd Wd Gd";
        spec.live = "Gd Wd";
        spec.liveAfterDeal = 2;
        FixedStart start;
        start.deal = MakeFixedDeal(spec);

        for (const bool repeats : {true, false}) {
            MahjongSettings settings = Settings();
            settings.rules.dealerRepeats = repeats;
            Match match;
            ASSERT_TRUE(match.Start(settings, kSeed, start).has_value());
            ASSERT_TRUE(match.Hand().Discard(kSeat0, T("Gd"), false).has_value());
            ASSERT_TRUE(match.Hand().Discard(kSeat1, T("Wd"), false).has_value());
            const auto settled = match.EndHand();
            ASSERT_TRUE(settled.has_value());

            EXPECT_EQ(settled->waiting, (Array<bool, kSeatCount>{repeats, repeats, false, false}));
            EXPECT_EQ(settled->deltas, SeatScores{});
            EXPECT_EQ(match.East(), kSeat0) << "the classic replays the hand, the repeats keep a waiting East";
            EXPECT_EQ(match.HandsPlayed(), 0);
        }
    }

}  // namespace BECore::Mahjong::Tests
