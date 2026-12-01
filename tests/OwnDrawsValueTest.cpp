#include <Mahjong/Game/OwnDrawsValue.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kScores[] = {0, 20, 70, 130, 500};
        constexpr int kHighScore = 90;
        constexpr int kLowScore = 10;

        TypicalScores TypicalOf(int winner, int loser) {
            return {winner, loser};
        }

        // The payoffs under the classic.
        int64_t ClassicWinPayoff(int score, bool seatIsEast) {
            return WinPayoff(score, seatIsEast, WinSource::SelfDraw, RuleSet{});
        }
        int64_t ClassicNotWinning(int standing, bool seatIsEast, const TypicalScores& typical) {
            return NotWinningValue(standing, seatIsEast, typical, RuleSet{});
        }

        /// The change of `seat` when `winner` wins with `winnerScore`, `seat` stands at `standing` and the two others at `loser`.
        int DeltaOf(Seat seat, Seat winner, Seat east, int winnerScore, int standing, int loser) {
            SeatScores scores{};
            for (Seat other = 0; other < kSeatCount; ++other) {
                scores[other] = loser;
            }
            scores[seat] = standing;
            scores[winner] = winnerScore;
            return ClassicSettle(scores, winner, east)[seat];
        }

        /// The sum over the three seats that can win of the change of `seat` (not the winner), in points.
        int SumOverWinners(Seat seat, Seat east, int winnerScore, int standing, int loser) {
            int sum = 0;
            for (Seat winner = 0; winner < kSeatCount; ++winner) {
                if (winner != seat) {
                    sum += DeltaOf(seat, winner, east, winnerScore, standing, loser);
                }
            }
            return sum;
        }

    }  // namespace

    TEST(OwnDrawsValueTest, TheRoundingIsHalfUp) {
        EXPECT_EQ(RoundedDiv(0, 3), 0);
        EXPECT_EQ(RoundedDiv(1, 3), 0);
        EXPECT_EQ(RoundedDiv(2, 3), 1);
        EXPECT_EQ(RoundedDiv(1, 2), 1);
        EXPECT_EQ(RoundedDiv(3, 2), 2);
        EXPECT_EQ(RoundedDiv(5, 1), 5);
    }

    TEST(OwnDrawsValueTest, TheSignedRoundingIsHalfAwayFromZero) {
        EXPECT_EQ(RoundedDivSigned(1, 2), 1);
        EXPECT_EQ(RoundedDivSigned(-1, 2), -1);
        EXPECT_EQ(RoundedDivSigned(-4, 3), -1);
        EXPECT_EQ(RoundedDivSigned(-5, 3), -2);
        EXPECT_EQ(RoundedDivSigned(5, 3), 2);
        EXPECT_EQ(RoundedDivSigned(0, 3), 0);
    }

    TEST(OwnDrawsValueTest, AWinPaysWhatSettleGivesTheWinner) {
        for (const int score : kScores) {
            for (Seat winner = 0; winner < kSeatCount; ++winner) {
                for (Seat east = 0; east < kSeatCount; ++east) {
                    const SeatScores scores = {score, score, score, score};
                    EXPECT_EQ(ClassicWinPayoff(score, winner == east), ClassicSettle(scores, winner, east)[winner] * kMilliPerPoint) << "score " << score << " winner " << winner << " east " << east;
                }
            }
        }
    }

    TEST(OwnDrawsValueTest, AWinOfEastIsSixTimesTheScoreAndOfAnotherSeatFourTimes) {
        // The factor is 2: East is paid 3 x 2 x s, another seat 2 x s from East and s from each of the two others.
        EXPECT_EQ(ClassicWinPayoff(130, true), 6 * 130 * kMilliPerPoint);
        EXPECT_EQ(ClassicWinPayoff(130, false), 4 * 130 * kMilliPerPoint);
    }

    TEST(OwnDrawsValueTest, ALimitHandScoreDoesNotOverflow) {
        EXPECT_EQ(ClassicWinPayoff(kMaxLimit, true), 6 * static_cast<int64_t>(kMaxLimit) * kMilliPerPoint);
        EXPECT_GT(ClassicNotWinning(kMaxLimit, true, kTypicalScores), 0);
        EXPECT_GT(ClassicNotWinning(kMaxLimit, false, kTypicalScores), 0);
    }

    TEST(OwnDrawsValueTest, TheClassicPayoffsAndStandingValuesAreTheirClosedFormsForEveryEastFactor) {
        for (int factor = 1; factor <= kMaxEastPaymentFactor; ++factor) {
            RuleSet rules;
            rules.eastPaymentFactor = factor;
            for (const bool east : {true, false}) {
                // East receives or pays the factor on every payment. Another seat has it with East only, which is one of the three.
                const int64_t weight = east ? factor : factor + kSeatCount - 2;
                const int64_t winners = east ? (kSeatCount - 1) * weight : weight;
                for (const int score : {0, 7, 20, 90, 500, kMaxLimit}) {
                    for (const WinSource source : EnumUtils<WinSource>::Values()) {
                        EXPECT_EQ(WinPayoff(score, east, source, rules), winners * score * kMilliPerPoint) << "factor " << factor << " east " << east << " score " << score;
                    }
                    const int64_t points = (kSeatCount - 2) * static_cast<int64_t>(score - kTypicalScores.loser) - kTypicalScores.winner;
                    const int64_t standing = RoundedDivSigned(weight * points * kMilliPerPoint, east ? 1 : kSeatCount - 1);
                    EXPECT_EQ(NotWinningValue(score, east, rules), standing) << "factor " << factor << " east " << east << " standing " << score;
                }
            }
        }
    }

    TEST(OwnDrawsValueTest, AWinPaysWhatThePaymentOfThePresetSays) {
        // The winner's score from each seat, twice that for a self-draw.
        const RuleSet bySource = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins, select(pay.selfDraw, 2, 1) * pay.payeeScore, 0)" />)x");
        for (const bool east : {true, false}) {
            EXPECT_EQ(WinPayoff(100, east, WinSource::SelfDraw, bySource), 600 * kMilliPerPoint);
            EXPECT_EQ(WinPayoff(100, east, WinSource::Discard, bySource), 300 * kMilliPerPoint);
            EXPECT_EQ(WinPayoff(100, east, WinSource::RobbedKong, bySource), 300 * kMilliPerPoint);
        }
        // Only the seat that gave the tile pays, East four times: a third of the wins on another's tile come from East.
        const RuleSet byGiver = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins &amp;&amp; pay.payerGaveWin, pay.payeeScore * select(pay.payerEast, 4, 1), 0)" />)x");
        EXPECT_EQ(WinPayoff(100, false, WinSource::Discard, byGiver), 200 * kMilliPerPoint);
        EXPECT_EQ(WinPayoff(100, true, WinSource::Discard, byGiver), 100 * kMilliPerPoint);
        EXPECT_EQ(WinPayoff(100, false, WinSource::SelfDraw, byGiver), 0);
        // A third that does not divide is rounded to the nearest milli-point.
        EXPECT_EQ(WinPayoff(1, false, WinSource::Discard, ClassicWithTable(R"x(<payment amount="select(pay.payeeWins &amp;&amp; pay.payerGaveWin &amp;&amp; pay.payerEast, pay.payeeScore, 0)" />)x")),
                  333);
    }

    TEST(OwnDrawsValueTest, AStandingHandIsWorthWhatThePaymentOfThePresetSays) {
        // Losers do not settle among themselves: the seat pays the winner alone, whatever it stands at.
        const RuleSet winnerOnly = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins, pay.payeeScore, 0)" />)x");
        for (const int standing : kScores) {
            EXPECT_EQ(NotWinningValue(standing, false, TypicalOf(kHighScore, kLowScore), winnerOnly), -kHighScore * kMilliPerPoint) << standing;
        }
    }

    TEST(OwnDrawsValueTest, AStandingHandOfEastIsSettledExactlyAsTheTableDoes) {
        // East pays every winner at x2 and settles with the two losers at x2, so each winner gives the same change and the mean is exact.
        for (const int standing : kScores) {
            const TypicalScores typical = TypicalOf(kHighScore, kLowScore);
            const int sum = SumOverWinners(kSeat0, kSeat0, typical.winner, standing, typical.loser);

            EXPECT_EQ(sum % (kSeatCount - 1), 0) << "standing " << standing;
            EXPECT_EQ(ClassicNotWinning(standing, true, typical), sum / (kSeatCount - 1) * kMilliPerPoint) << "standing " << standing;
        }
    }

    TEST(OwnDrawsValueTest, AStandingHandOfAnotherSeatIsTheMeanOverTheWinnersOfTheTable) {
        // The mean over the three winners is sum / 3 points = sum x 1000 / 3 milli-points; the value is that rounded half away from zero.
        for (const Seat seat : {kSeat1, kSeat2, kSeat3}) {
            for (const int standing : kScores) {
                const TypicalScores typical = TypicalOf(kHighScore, kLowScore);
                const int sum = SumOverWinners(seat, kSeat0, typical.winner, standing, typical.loser);
                const int64_t mean = sum * kMilliPerPoint;
                const int64_t value = ClassicNotWinning(standing, false, typical);

                EXPECT_LE(std::abs(value * (kSeatCount - 1) - mean), (kSeatCount - 1) / 2) << "seat " << seat << " standing " << standing;
            }
        }
    }

    TEST(OwnDrawsValueTest, TheWorkedStandingValues) {
        // Winner 90, loser 10, standing 70: points = 2 x (70 - 10) - 90 = 30. East: x2 = 60 points. Another seat: x4/3 = 40 points exactly.
        const TypicalScores typical = TypicalOf(kHighScore, kLowScore);

        EXPECT_EQ(ClassicNotWinning(70, true, typical), 60 * kMilliPerPoint);
        EXPECT_EQ(ClassicNotWinning(70, false, typical), 40 * kMilliPerPoint);
        // Standing 10 (= the loser): points = -90, a pure payment to the winner: East -180, another seat -120.
        EXPECT_EQ(ClassicNotWinning(10, true, typical), -180 * kMilliPerPoint);
        EXPECT_EQ(ClassicNotWinning(10, false, typical), -120 * kMilliPerPoint);
    }

    TEST(OwnDrawsValueTest, ARepeatingFractionIsRoundedToTheNearestMilliPoint) {
        // Another seat, standing 0, winner 10, loser 0: points = -10, x4/3 = -13.333 points, -13333 milli-points (away from zero at a half).
        EXPECT_EQ(ClassicNotWinning(0, false, TypicalOf(10, 0)), -13333);
        // Standing 20, winner 20, loser 0: points = 2 x 20 - 20 = 20, x4/3 = 26.667 points, 26667 milli-points.
        EXPECT_EQ(ClassicNotWinning(20, false, TypicalOf(20, 0)), 26667);
    }

    TEST(OwnDrawsValueTest, ABetterStandingHandIsWorthMore) {
        for (const bool east : {true, false}) {
            int64_t previous = NotWinningValue(0, east, RuleSet{});
            for (const int score : {10, 40, 160, 500}) {
                const int64_t value = NotWinningValue(score, east, RuleSet{});
                EXPECT_GT(value, previous) << "east " << east << " score " << score;
                previous = value;
            }
        }
    }

    TEST(OwnDrawsValueTest, NobodyHasWonAtTheStartAndTheChanceFallsWithEveryDraw) {
        for (int opponents = 0; opponents <= kMaxDeclaredOpponents; ++opponents) {
            EXPECT_EQ(Alive(0, opponents), kOwnDrawsProbBase) << "opponents " << opponents;
            int64_t previous = Alive(0, opponents);
            for (int draws = 1; draws <= 30; ++draws) {
                const int64_t alive = Alive(draws, opponents);
                // Rounding half up keeps a positive chance at the end of a long horizon: it falls strictly until it is one millionth.
                if (previous > 1) {
                    EXPECT_LT(alive, previous) << "opponents " << opponents << " draws " << draws;
                } else {
                    EXPECT_EQ(alive, previous) << "opponents " << opponents << " draws " << draws;
                }
                EXPECT_GT(alive, 0);
                previous = alive;
            }
        }
    }

    TEST(OwnDrawsValueTest, MoreDeclaredOpponentsMeanLessChanceToStayAlive) {
        for (const int draws : {1, 5, 12}) {
            for (int opponents = 1; opponents <= kMaxDeclaredOpponents; ++opponents) {
                EXPECT_LT(Alive(draws, opponents), Alive(draws, opponents - 1)) << "draws " << draws << " opponents " << opponents;
            }
        }
    }

    TEST(OwnDrawsValueTest, OneRoundSurvivesWithTheComplementOfTheTableChance) {
        for (int opponents = 0; opponents <= kMaxDeclaredOpponents; ++opponents) {
            const int64_t expected = kOwnDrawsProbBase - kOpponentWinPerRoundPermille[opponents] * (kOwnDrawsProbBase / kPermilleBase);
            EXPECT_EQ(Alive(1, opponents), expected) << "opponents " << opponents;
        }
    }

    TEST(OwnDrawsValueTest, ANumberOfOpponentsOutsideTheTableIsClamped) {
        EXPECT_EQ(Alive(4, -1), Alive(4, 0));
        EXPECT_EQ(Alive(4, kMaxDeclaredOpponents + 5), Alive(4, kMaxDeclaredOpponents));
        EXPECT_EQ(Alive(-3, 1), kOwnDrawsProbBase);
    }

    TEST(OwnDrawsValueTest, ARoundOfDiscardsHitsWithOneMinusTheMissesOfEachDiscard) {
        // One discard hits with q = kDiscardHitPermille / 1000 of the share; the chance that at least one of the three hits is 1 - (1 - q)^3.
        // Each of the three products is rounded to a millionth, so the integer result is within a few millionths of the real one.
        constexpr double kTolerance = 4.0 / kOwnDrawsProbBase;
        for (const int64_t share : {int64_t{0}, int64_t{1}, kOwnDrawsProbBase / 100, kOwnDrawsProbBase / 4, kOwnDrawsProbBase}) {
            const double q = std::min(1.0, kDiscardHitPermille / static_cast<double>(kPermilleBase) * static_cast<double>(share) / kOwnDrawsProbBase);
            const double expected = 1.0 - std::pow(1.0 - q, kOpponentDiscardsPerRound);
            EXPECT_NEAR(static_cast<double>(DiscardRoundChance(share)) / kOwnDrawsProbBase, expected, kTolerance) << "share " << share;
        }
        EXPECT_EQ(DiscardRoundChance(0), 0);
    }

    TEST(OwnDrawsValueTest, ABiggerShareOfWinningCopiesMeansABiggerChanceOfAHitInTheRound) {
        int64_t previous = -1;
        for (int64_t share = 0; share <= kOwnDrawsProbBase; share += kOwnDrawsProbBase / 20) {
            const int64_t chance = DiscardRoundChance(share);
            EXPECT_GE(chance, previous) << "share " << share;
            EXPECT_LE(chance, kOwnDrawsProbBase) << "share " << share;
            previous = chance;
        }
    }

}  // namespace BECore::Mahjong::Tests
