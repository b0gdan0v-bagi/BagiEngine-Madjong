#include <Mahjong/Game/Payments.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        // The worked payment: South (seat 1) wins with 130; East (seat 0) scored 60, seat 2 30, seat 3 nothing.
        constexpr int kWorkedWinnerScore = 130;
        constexpr int kWorkedEastScore = 60;
        constexpr int kWorkedSeat2Score = 30;
        constexpr int kWorkedSeat3Score = 0;
        constexpr int kWorkedWinnerDelta = 520;
        constexpr int kWorkedEastDelta = -80;
        constexpr int kWorkedSeat2Delta = -160;
        constexpr int kWorkedSeat3Delta = -280;

        // The largest score a playable match has (`kMaxLimit`), written out: the settlements below are the most a seat can move by.
        constexpr int kLargestScore = 1'000'000;

        // Scores in steps of the rounding, to try every shape of table.
        constexpr int kScoreSteps[] = {0, 10, 30, 130, 500};

        void ExpectDeltas(const SeatScores& actual, const SeatScores& expected) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(actual[seat], expected[seat]) << "seat " << seat;
            }
        }

    }  // namespace

    TEST(PaymentsTest, TheLargestSettlementsAreSixTimesTheLargestScoreAndZeroSum) {
        // East wins with the largest score, the others have none: three payments of twice the score.
        const SeatScores eastWins = ClassicSettle({kLargestScore, 0, 0, 0}, kSeat0, kSeat0);
        ExpectDeltas(eastWins, {6 * kLargestScore, -2 * kLargestScore, -2 * kLargestScore, -2 * kLargestScore});

        // East loses to seat 1 and scored nothing while seats 2 and 3 scored the most: East pays the winner and both gaps, doubled.
        const SeatScores eastLoses = ClassicSettle({0, kLargestScore, kLargestScore, kLargestScore}, kSeat1, kSeat0);
        ExpectDeltas(eastLoses, {-6 * kLargestScore, 4 * kLargestScore, kLargestScore, kLargestScore});

        for (const SeatScores& deltas : {eastWins, eastLoses}) {
            EXPECT_EQ(Sum(deltas), 0);
        }
    }

    TEST(PaymentsTest, AtAFactorOfOneEastPaysLikeAnySeat) {
        // Seat 2 wins with 100; East (seat 0) has 60, seat 1 20, seat 3 30.
        const SeatScores deltas = ClassicSettle({60, 20, 100, 30}, kSeat2, kSeat0, 1);

        ExpectDeltas(deltas, {-100 + 40 + 30, -100 - 40 - 10, 300, -100 - 30 + 10});
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(PaymentsTest, TheLargestFactorAndScoreStayZeroSum) {
        const SeatScores eastWins = ClassicSettle({kLargestScore, 0, 0, 0}, kSeat0, kSeat0, kMaxEastPaymentFactor);
        ExpectDeltas(eastWins, {24 * kLargestScore, -8 * kLargestScore, -8 * kLargestScore, -8 * kLargestScore});

        const SeatScores eastLoses = ClassicSettle({0, kLargestScore, kLargestScore, kLargestScore}, kSeat1, kSeat0, kMaxEastPaymentFactor);
        ExpectDeltas(eastLoses, {-24 * kLargestScore, 10 * kLargestScore, 7 * kLargestScore, 7 * kLargestScore});

        for (const SeatScores& deltas : {eastWins, eastLoses}) {
            EXPECT_EQ(Sum(deltas), 0);
        }
    }

    TEST(PaymentsTest, TheWorkedPayment) {
        const SeatScores scores = {kWorkedEastScore, kWorkedWinnerScore, kWorkedSeat2Score, kWorkedSeat3Score};

        const SeatScores deltas = ClassicSettle(scores, kSeat1, kSeat0);

        ExpectDeltas(deltas, {kWorkedEastDelta, kWorkedWinnerDelta, kWorkedSeat2Delta, kWorkedSeat3Delta});
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(PaymentsTest, EastAsTheWinnerIsPaidDoubleByEveryLoserAndTheLosersSettleSingle) {
        // East 100: each loser pays 100 x 2. Seat 1 (40) is above seats 2 and 3 (20 each), which pay it 20; seats 2 and 3 are equal.
        const SeatScores deltas = ClassicSettle({100, 40, 20, 20}, kSeat0, kSeat0);

        ExpectDeltas(deltas, {600, -160, -220, -220});
    }

    TEST(PaymentsTest, EastAsALoserPaysDoubleToTheWinnerAndInEveryPairItIsIn) {
        // Seat 2 wins with 100; seat 0 (East) 60, seat 1 20, seat 3 30. Seat 0 pays 200, seats 1 and 3 pay 100. East is above both:
        // seat 1 pays it (60 - 20) x 2 = 80 and seat 3 (60 - 30) x 2 = 60. Seat 1 pays seat 3 the single 10: East is not in that pair.
        const SeatScores deltas = ClassicSettle({60, 20, 100, 30}, kSeat2, kSeat0);

        ExpectDeltas(deltas, {-200 + 80 + 60, -100 - 80 - 10, 400, -100 - 60 + 10});
    }

    TEST(PaymentsTest, EastThatIsLowerPaysTheDifferenceDoubled) {
        // Seat 1 wins with 50; East (seat 0) has 0, seat 2 30, seat 3 30. East pays 100 and (30 - 0) x 2 = 60 to each of seats 2 and 3.
        const SeatScores deltas = ClassicSettle({0, 50, 30, 30}, kSeat1, kSeat0);

        ExpectDeltas(deltas, {-100 - 60 - 60, 100 + 50 + 50, -50 + 60, -50 + 60});
    }

    TEST(PaymentsTest, TheLosersSettleSingleWhenEastIsTheWinner) {
        // East (seat 0) wins with 10; seats 1, 2, 3 have 0, 40, 80: seat 1 pays 40 to seat 2 and 80 to seat 3, seat 2 pays 40 to seat 3.
        const SeatScores deltas = ClassicSettle({10, 0, 40, 80}, kSeat0, kSeat0);

        ExpectDeltas(deltas, {60, -20 - 40 - 80, -20 + 40 - 40, -20 + 80 + 40});
    }

    TEST(PaymentsTest, EqualLoserScoresMoveNothingBetweenThem) {
        // Seat 1 wins with 100; East (seat 0) and seats 2 and 3 all have 50: each pays the winner only, East double.
        const SeatScores deltas = ClassicSettle({50, 100, 50, 50}, kSeat1, kSeat0);

        ExpectDeltas(deltas, {-200, 400, -100, -100});
    }

    TEST(PaymentsTest, ALoserThatOutscoredTheWinnerStillPaysTheWinner) {
        // Seat 1 wins with 30; seat 2 has 200, seat 0 (East) and seat 3 have 0.
        // Seat 0 pays 30 x 2 = 60 and (200 - 0) x 2 = 400 to seat 2; seat 3 pays 30 and 200 to seat 2.
        const SeatScores deltas = ClassicSettle({0, 30, 200, 0}, kSeat1, kSeat0);

        ExpectDeltas(deltas, {-60 - 400, 120, -30 + 400 + 200, -30 - 200});
    }

    TEST(PaymentsTest, ADrawnHandPaysNothing) {
        const SeatScores scores = {kWorkedEastScore, kWorkedWinnerScore, kWorkedSeat2Score, kWorkedSeat3Score};

        ExpectDeltas(ClassicSettle(scores, kNoSeat, kSeat0), {0, 0, 0, 0});
    }

    // East at seat 2: no seat number is special, so the four cases below fix the payments to the wind that is East, each worked out
    // from the rule (the winner is paid its score by every loser; losers settle by the difference; any payment with East is doubled).

    TEST(PaymentsTest, EastAtSeat2AsTheWinnerIsPaidDoubleAndTheLosersSettleSingle) {
        // Seat 2 (East) wins with 100: seats 0, 1, 3 pay 100 x 2 = 200 each, East +600. The losers (20, 40, 30) settle single, East is
        // not in the pairs: seat 0 pays seat 1 40 - 20 = 20 and seat 3 30 - 20 = 10; seat 3 pays seat 1 40 - 30 = 10.
        const SeatScores deltas = ClassicSettle({20, 40, 100, 30}, kSeat2, kSeat2);

        ExpectDeltas(deltas, {-200 - 20 - 10, -200 + 20 + 10, 600, -200 + 10 - 10});
    }

    TEST(PaymentsTest, EastAtSeat2ALoserAboveTheOthersPaysTheWinnerDoubleAndIsPaidDouble) {
        // Seat 3 wins with 100; East (seat 2) scored 60, seat 0 20, seat 1 30. East pays 100 x 2 = 200, seats 0 and 1 pay 100.
        // Seat 0 pays seat 1 30 - 20 = 10 single (East is not in that pair), and East (60 - 20) x 2 = 80; seat 1 pays East (60 - 30) x 2 = 60.
        const SeatScores deltas = ClassicSettle({20, 30, 60, 100}, kSeat3, kSeat2);

        ExpectDeltas(deltas, {-100 - 10 - 80, -100 + 10 - 60, -200 + 80 + 60, 400});
    }

    TEST(PaymentsTest, EastAtSeat2NextToTheWinnerIsPaidTheDifferencesDoubled) {
        // Seat 1 wins with 80; East (seat 2) scored 40, seat 0 10, seat 3 0. Seat 0 pays 80, East 80 x 2 = 160, seat 3 80; the winner +320.
        // Seat 0 pays East (40 - 10) x 2 = 60. Seat 3 pays seat 0 10 - 0 = 10 single and East (40 - 0) x 2 = 80.
        const SeatScores deltas = ClassicSettle({10, 80, 40, 0}, kSeat1, kSeat2);

        ExpectDeltas(deltas, {-80 - 60 + 10, 320, -160 + 60 + 80, -80 - 10 - 80});
    }

    TEST(PaymentsTest, EastAtSeat2BelowTheOtherLosersPaysThemTheDifferencesDoubled) {
        // Seat 0 wins with 50; East (seat 2) scored 0, seats 1 and 3 30. Seats 1 and 3 pay 50, East 50 x 2 = 100; the winner +200.
        // Seats 1 and 3 are equal, so they settle nothing between them; East is lower than both and pays each (30 - 0) x 2 = 60.
        const SeatScores deltas = ClassicSettle({50, 30, 0, 30}, kSeat0, kSeat2);

        ExpectDeltas(deltas, {200, -50 + 60, -100 - 60 - 60, -50 + 60});
    }

    TEST(PaymentsTest, TheSettlementMovesWithTheSeatsWhateverSeatIsEastOrWins) {
        // A seat number is a name: seat s of the moved table is seat s - r of the original, so its change is the original's.
        for (const int a : kScoreSteps) {
            for (const int b : kScoreSteps) {
                for (const int c : kScoreSteps) {
                    for (const int d : kScoreSteps) {
                        const SeatScores scores = {a, b, c, d};
                        for (Seat winner = 0; winner < kSeatCount; ++winner) {
                            for (Seat east = 0; east < kSeatCount; ++east) {
                                const SeatScores base = ClassicSettle(scores, winner, east);
                                for (Seat rotation = 1; rotation < kSeatCount; ++rotation) {
                                    SeatScores moved{};
                                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                                        moved[(seat + rotation) % kSeatCount] = scores[seat];
                                    }
                                    const SeatScores deltas = ClassicSettle(moved, (winner + rotation) % kSeatCount, (east + rotation) % kSeatCount);
                                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                                        ASSERT_EQ(deltas[(seat + rotation) % kSeatCount], base[seat])
                                            << a << " " << b << " " << c << " " << d << " winner " << winner << " east " << east << " rotated by " << rotation << " seat " << seat;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    TEST(PaymentsTest, TheChangeSumsToZeroForEveryTableOfScoresWinnerAndEast) {
        for (const int a : kScoreSteps) {
            for (const int b : kScoreSteps) {
                for (const int c : kScoreSteps) {
                    for (const int d : kScoreSteps) {
                        const SeatScores scores = {a, b, c, d};
                        for (Seat winner = 0; winner < kSeatCount; ++winner) {
                            for (Seat east = 0; east < kSeatCount; ++east) {
                                const SeatScores deltas = ClassicSettle(scores, winner, east);
                                ASSERT_EQ(Sum(deltas), 0) << a << " " << b << " " << c << " " << d << " winner " << winner << " east " << east;
                                // The winner is never out of pocket: it is paid by every loser, whatever the losers settle between them.
                                EXPECT_GE(deltas[winner], 0);
                                if (east == winner) {
                                    // East is in no pair of losers: a loser's pairs add up to its score minus each other loser's, never doubled.
                                    for (Seat loser = 0; loser < kSeatCount; ++loser) {
                                        if (loser == winner) {
                                            continue;
                                        }
                                        int pairs = 0;
                                        for (Seat other = 0; other < kSeatCount; ++other) {
                                            pairs += (other == winner || other == loser) ? 0 : scores[loser] - scores[other];
                                        }
                                        EXPECT_EQ(deltas[loser], -kEastPaymentFactor * scores[winner] + pairs) << a << " " << b << " " << c << " " << d << " east " << east << " loser " << loser;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    TEST(PaymentsTest, UnderAPresetsFormulaTheLosersNeedNotSettleAmongThemselves) {
        const RuleSet rules = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins, pay.payeeScore, 0) * select(pay.payerEast || pay.payeeEast, rules.eastPaymentFactor, 1)" />)x");
        const SeatScores scores = {kWorkedEastScore, kWorkedWinnerScore, kWorkedSeat2Score, kWorkedSeat3Score};

        const SeatScores deltas = Settle(scores, {.winner = kSeat1, .east = kSeat0, .from = kSeat1}, rules);

        ExpectDeltas(deltas, {-2 * kWorkedWinnerScore, 4 * kWorkedWinnerScore, -kWorkedWinnerScore, -kWorkedWinnerScore});
    }

    TEST(PaymentsTest, UnderAPresetsFormulaTheSeatThatGaveTheWinningTilePaysForAll) {
        const RuleSet rules =
            ClassicWithTable(R"x(<payment amount="select(pay.payeeWins &amp;&amp; pay.payerGaveWin, 3 * pay.payeeScore, select(pay.payeeWins &amp;&amp; pay.selfDraw, pay.payeeScore, 0))" />)x");
        const SeatScores scores = {kWorkedEastScore, 100, kWorkedSeat2Score, kWorkedSeat3Score};
        HandEnding ending{.winner = kSeat1, .east = kSeat0, .from = kSeat2, .source = WinSource::Discard};

        ExpectDeltas(Settle(scores, ending, rules), {0, 300, -300, 0});

        ending.from = kSeat3;
        ending.source = WinSource::RobbedKong;
        ExpectDeltas(Settle(scores, ending, rules), {0, 300, 0, -300});

        ending.from = kSeat1;
        ending.source = WinSource::SelfDraw;
        ExpectDeltas(Settle(scores, ending, rules), {-100, 300, -100, -100});
    }

    TEST(PaymentsTest, AnAnswerIsHeldToWhatOnePaymentMayBe) {
        // Everyone is asked to give the winner far more than anything, and the others less than nothing.
        const RuleSet rules = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins, 2147483647, -2147483647)" />)x");

        const SeatScores deltas = Settle({10, 20, 30, 40}, {.winner = kSeat1, .east = kSeat0, .from = kSeat1}, rules);

        ExpectDeltas(deltas, {-kMaxPayment, 3 * kMaxPayment, -kMaxPayment, -kMaxPayment});
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(PaymentsTest, AFormulaReadsScoresHeldToWhatAScoreMayBe) {
        const RuleSet rules = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins, pay.payeeScore + pay.payerScore, 0)" />)x");

        const SeatScores deltas = Settle({-50, std::numeric_limits<int>::max(), 0, 10}, {.winner = kSeat1, .east = kSeat0, .from = kSeat1}, rules);

        ExpectDeltas(deltas, {-kLargestScore, 3 * kLargestScore + 10, -kLargestScore, -kLargestScore - 10});
    }

    TEST(PaymentsTest, ADrawnHandPaysNothingWhateverTheFormulaSays) {
        const RuleSet rules = ClassicWithTable(R"x(<payment amount="select(pay.payeeEast, 7, 0)" />)x");

        ExpectDeltas(Settle({100, 50, 30, 0}, {.winner = kNoSeat, .east = kSeat0}, rules), {0, 0, 0, 0});
        ExpectDeltas(Settle({100, 50, 30, 0}, {.winner = kSeat2, .east = kSeat0, .from = kSeat2}, rules), {21, -7, -7, -7});
    }

}  // namespace BECore::Mahjong::Tests
