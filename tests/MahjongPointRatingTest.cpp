#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Online/PointRating.h>
#include <cmath>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr double kStepTolerance = 1e-9;

        /// The classic rules, a full and a short match
        constexpr PointRatingMatch kFull{16, 8.0};
        constexpr PointRatingMatch kShort{8, 8.0};

        RatingSeat Account(int rating, int points) {
            return RatingSeat{true, true, rating, 0, {false, points}};
        }

        RatingSeat Computer(int rating, int points) {
            return RatingSeat{true, false, rating, 0, {false, points}};
        }

        RatingSeat Guest(int points) {
            return RatingSeat{false, false, 1500, 0, {false, points}};
        }

        RatingSeat Deserter(RatingSeat seat) {
            seat.standing.deserted = true;
            return seat;
        }

        PointRatingTuning Limit(double gap) {
            PointRatingTuning tuning;
            tuning.farOpponentGap = gap;
            return tuning;
        }

        /// After twenty full matches
        RatingSeat Settled(RatingSeat seat) {
            seat.matchHalves = 40;
            return seat;
        }

    }  // namespace

    TEST(MahjongPointRatingTest, APairIsReadByItsPointsAHandInUnitsOfTheRules) {
        // 512 points over 16 hands are 32 a hand between the two, 24 a hand over the mean of a table of three equal opponents
        EXPECT_NEAR(SeenDifference(2128, 1616, {16, 8.0}), 300.0, kStepTolerance);
        EXPECT_NEAR(SeenDifference(1616, 2128, {16, 8.0}), -300.0, kStepTolerance);
        EXPECT_NEAR(SeenDifference(2128, 1616, {8, 8.0}), 600.0, kStepTolerance);
        EXPECT_NEAR(SeenDifference(2128, 1616, {16, 24.0}), 100.0, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, ACorrectionIsWhatThePointsShowBeyondTheRatingsHeldToTheCap) {
        // Shows 300 where the ratings say -100
        EXPECT_NEAR(PairCorrection(Account(1900, 2128), Computer(2000, 1616), kFull), 400.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(Account(2000, 1616), Computer(1900, 2128), kFull), -400.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(Account(1000, 2128), Computer(2000, 1616), kFull), 1300.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(Account(500, 2128), Computer(2500, 1616), kFull), 1500.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(Account(3000, 1616), Computer(1000, 2128), kFull), -1500.0, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, FourAccountsOfOneRatingMoveByTheirMarginsAHand) {
        // 300, 100, -100 and -300 over the mean of the table in 16 hands: the mean of a seat's pairs is 100 x / 8 for its x a hand
        const RatingSeats seats = {Account(1500, 2300), Account(1500, 2100), Account(1500, 1900), Account(1500, 1700)};

        const RatingChanges changes = RateMatchByPoints(seats, kFull);

        const Array<double, kSeatCount> steps = {23.4375, 7.8125, -7.8125, -23.4375};
        const Array<int, kSeatCount> expected = {23, 8, -8, -23};
        for (size_t seat = 0; seat < seats.size(); ++seat) {
            EXPECT_TRUE(changes[seat].rated) << "seat " << seat;
            EXPECT_NEAR(changes[seat].step, steps[seat], kStepTolerance) << "seat " << seat;
            EXPECT_EQ(changes[seat].change, expected[seat]) << "seat " << seat;
            EXPECT_EQ(changes[seat].rating, 1500 + expected[seat]) << "seat " << seat;
        }
    }

    TEST(MahjongPointRatingTest, WithOneKTheStepsOfFourStayersSumToZeroCappedPairsToo) {
        const Array<RatingSeats, 3> matches = {RatingSeats{Account(1200, 900), Account(1537, 2400), Account(1731, 2600), Account(2105, 2100)},
                                               RatingSeats{Account(1200, 9000), Account(2900, 100), Account(1500, 2000), Account(2100, 2000)},
                                               RatingSeats{Account(100, 2000), Account(9999, 2000), Account(1111, 30000), Account(1999, -26000)}};
        // The second and the third are there for the cap
        EXPECT_NEAR(PairCorrection(matches[1][0], matches[1][1], kFull), 1500.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(matches[2][0], matches[2][1], kFull), 1500.0, kStepTolerance);
        for (size_t match = 0; match < matches.size(); ++match) {
            double steps = 0.0;
            int changes = 0;
            for (const RatingChange& change : RateMatchByPoints(matches[match], kFull)) {
                steps += change.step;
                changes += change.change;
            }
            EXPECT_NEAR(steps, 0.0, kStepTolerance) << "match " << match;
            // Each of the four is rounded by at most a half
            EXPECT_LE(std::abs(changes), 2) << "match " << match;
        }
    }

    TEST(MahjongPointRatingTest, AnAccountThatTakesExactlyWhatItsRatingSaysDoesNotMove) {
        // -24 points a hand over 16 hands against three computers 300 above
        const RatingSeats seats = {Account(1700, 1616), Computer(2000, 2128), Computer(2000, 2128), Computer(2000, 2128)};

        const RatingChange change = RateMatchByPoints(seats, kFull)[0];

        EXPECT_TRUE(change.rated);
        EXPECT_NEAR(change.step, 0.0, kStepTolerance);
        EXPECT_EQ(change.change, 0);
        EXPECT_EQ(change.rating, 1700);
    }

    TEST(MahjongPointRatingTest, AHugeMarginIsCappedAndAnAccountMovesSlowerAfterTwentyFullMatches) {
        RatingSeats won = {Account(1500, 90000), Computer(1500, -28000), Computer(1500, -28000), Computer(1500, -28000)};
        RatingSeats lost = {Account(1500, -90000), Computer(1500, 32000), Computer(1500, 32000), Computer(1500, 32000)};

        // The twentieth full match: the cap of 1500 in every pair, k 0.10
        won[0].matchHalves = lost[0].matchHalves = 38;
        EXPECT_EQ(RateMatchByPoints(won, kFull)[0].change, 150);
        EXPECT_EQ(RateMatchByPoints(lost, kFull)[0].change, -150);
        // The twenty-first: k 0.02
        won[0].matchHalves = lost[0].matchHalves = 40;
        EXPECT_EQ(RateMatchByPoints(won, kFull)[0].change, 30);
        EXPECT_EQ(RateMatchByPoints(lost, kFull)[0].change, -30);
    }

    TEST(MahjongPointRatingTest, TheFastStartIsTwentyFullMatchesOrFortyShortOnes) {
        const RatingSeats won = {Account(1500, 90000), Computer(1500, -28000), Computer(1500, -28000), Computer(1500, -28000)};
        for (const PointRatingMatch& length : {kFull, kShort}) {
            RatingSeats seats = won;
            int fast = 0;
            for (int match = 0; match < 100; ++match) {
                const double step = RateMatchByPoints(seats, length)[0].step;
                // The weight of a half of a full match is a half
                const double full = length.hands == kFullMatchHands ? 1.0 : 0.5;
                if (std::abs(step - 150.0 * full) < kStepTolerance) {
                    ++fast;
                } else {
                    EXPECT_NEAR(step, 30.0 * full, kStepTolerance) << "match " << match;
                }
                seats[0].matchHalves += MatchHalvesOf(length.hands);
            }
            EXPECT_EQ(fast, length.hands == kFullMatchHands ? 20 : 40) << length.hands << " hands";
        }
    }

    TEST(MahjongPointRatingTest, AShortMatchWithTheSameMarginAHandMovesHalf) {
        // 12 points a hand over the mean of the table in both
        const RatingSeats full = {Account(2000, 2192), Computer(2000, 1936), Computer(2000, 1936), Computer(2000, 1936)};
        const RatingSeats half = {Account(2000, 2096), Computer(2000, 1968), Computer(2000, 1968), Computer(2000, 1968)};

        EXPECT_NEAR(RateMatchByPoints(full, kFull)[0].step, 15.0, kStepTolerance);
        EXPECT_NEAR(RateMatchByPoints(half, kShort)[0].step, 7.5, kStepTolerance);
        EXPECT_EQ(RateMatchByPoints(half, kShort)[0].change, 8);
    }

    TEST(MahjongPointRatingTest, AComputerIsAnOpponentThatDoesNotMove) {
        const RatingSeats seats = {Account(1500, 1000), Computer(1500, 4000), Computer(1800, 2000), Computer(1200, 1000)};

        const RatingChanges changes = RateMatchByPoints(seats, kFull);

        for (size_t seat = 1; seat < changes.size(); ++seat) {
            EXPECT_FALSE(changes[seat].rated) << "seat " << seat;
            EXPECT_EQ(changes[seat].change, 0) << "seat " << seat;
            EXPECT_EQ(changes[seat].rating, seats[seat].rating) << "seat " << seat;
        }
    }

    TEST(MahjongPointRatingTest, AGuestIsInNoPair) {
        // Two pairs of 117.1875 each, over the divisor of three; the guest far ahead says nothing
        const RatingSeats seats = {Guest(9000), Account(1500, 2100), Computer(1500, 1900), Computer(1500, 1900)};

        const RatingChanges changes = RateMatchByPoints(seats, kFull);

        EXPECT_FALSE(changes[0].rated);
        EXPECT_EQ(changes[0].change, 0);
        EXPECT_NEAR(changes[1].step, 7.8125, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, ASeatWithNoCountedOpponentHasNoRatedMatch) {
        const RatingSeats seats = {Account(1700, 3000), Guest(2000), Guest(2000), Guest(1000)};

        const RatingChange change = RateMatchByPoints(seats, kFull)[0];

        EXPECT_FALSE(change.rated);
        EXPECT_EQ(change.change, 0);
        EXPECT_EQ(change.rating, 1700);
        EXPECT_FALSE(RateMatchByPoints({Deserter(seats[0]), seats[1], seats[2], seats[3]}, kFull)[0].rated);
    }

    TEST(MahjongPointRatingTest, AComputerFarBelowAnAccountIsInNoPairButOneNearIs) {
        const PointRatingTuning limit = Limit(600.0);
        // Three accounts of 1800 and a computer 600 below, who took the most points
        const RatingSeats far = {Account(1800, 2200), Account(1800, 2000), Account(1800, 1800), Computer(1200, 2600)};
        RatingSeats without = far;
        without[3].counted = false;

        const RatingChanges limited = RateMatchByPoints(far, kFull, limit);
        const RatingChanges alone = RateMatchByPoints(without, kFull, limit);

        for (size_t seat = 0; seat < 3; ++seat) {
            EXPECT_TRUE(limited[seat].rated) << "seat " << seat;
            EXPECT_NEAR(limited[seat].step, alone[seat].step, kStepTolerance) << "seat " << seat;
            EXPECT_NE(limited[seat].step, RateMatchByPoints(far, kFull, Limit(0.0))[seat].step) << "seat " << seat;
        }
        // 200 below counts: the same as no limit at all
        RatingSeats near = far;
        near[3].rating = 1600;
        for (size_t seat = 0; seat < 3; ++seat) {
            EXPECT_NEAR(RateMatchByPoints(near, kFull, limit)[seat].step, RateMatchByPoints(near, kFull, Limit(0.0))[seat].step, kStepTolerance) << "seat " << seat;
        }
    }

    TEST(MahjongPointRatingTest, TheLimitIsForComputersAndComesAtTheGapExactly) {
        const RatingSeats seats = {Account(2000, 3000), Account(1300, 2000), Computer(1300, 2000), Computer(1300, 1000)};

        // A person is never left out, however far below: seat 0 has the pair with seat 1 and no other
        const RatingChange atTheGap = RateMatchByPoints(seats, kFull, Limit(700.0))[0];
        EXPECT_TRUE(atTheGap.rated);
        EXPECT_NEAR(atTheGap.step, RateMatchByPoints({seats[0], seats[1], Guest(0), Guest(0)}, kFull)[0].step, kStepTolerance);
        // One rating short of the gap the computers count
        EXPECT_NEAR(RateMatchByPoints(seats, kFull, Limit(701.0))[0].step, RateMatchByPoints(seats, kFull, Limit(0.0))[0].step, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, ASeatWhoseOpponentsAreAllFarBelowHasNoRatedMatch) {
        const RatingSeats seats = {Account(2000, 3000), Computer(1300, 2000), Computer(1300, 2000), Computer(1300, 1000)};

        const RatingChange change = RateMatchByPoints(seats, kFull, Limit(600.0))[0];

        EXPECT_FALSE(change.rated);
        EXPECT_EQ(change.change, 0);
        EXPECT_EQ(change.rating, 2000);
        EXPECT_FALSE(RateMatchByPoints({Deserter(seats[0]), seats[1], seats[2], seats[3]}, kFull, Limit(600.0))[0].rated);
    }

    TEST(MahjongPointRatingTest, TheRatingStopsAtItsBounds) {
        RatingSeats seats = {Account(9995, 90000), Computer(9999, 0), Computer(9999, 0), Computer(9999, 0)};
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].rating, 9999);
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].change, 4);

        seats = {Account(105, -90000), Computer(100, 0), Computer(100, 0), Computer(100, 0)};
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].rating, 100);
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].change, -5);
    }

    TEST(MahjongPointRatingTest, ADeserterLosesItsLossAgainstEveryCountedSeatWhateverItsScore) {
        // Far ahead in points and far below in rating: it would have gained the most by staying
        RatingSeats seats = {Deserter(Account(1000, 90000)), Computer(2000, 0), Computer(2000, 0), Computer(2000, 0)};
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].change, -100);
        EXPECT_EQ(RateMatchByPoints(seats, kShort)[0].change, -50);

        seats[0] = Settled(seats[0]);
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].change, -20);

        // Two counted pairs, the divisor still three: 0.10 * 2000 / 3
        seats = {Deserter(Account(1500, 90000)), Computer(1500, 0), Computer(1500, 0), Guest(0)};
        EXPECT_NEAR(RateMatchByPoints(seats, kFull)[0].step, -200.0 / 3.0, kStepTolerance);
        EXPECT_EQ(RateMatchByPoints(seats, kFull)[0].change, -67);
    }

    TEST(MahjongPointRatingTest, TwoDesertersTakeTheCapAgainstEachOtherToo) {
        const RatingSeats seats = {Deserter(Account(1500, 2100)), Deserter(Account(1500, 1900)), Guest(1000), Guest(900)};

        const RatingChanges changes = RateMatchByPoints(seats, kFull);

        for (size_t seat = 0; seat < 2; ++seat) {
            EXPECT_TRUE(changes[seat].rated) << "seat " << seat;
            EXPECT_NEAR(changes[seat].step, -100.0 / 3.0, kStepTolerance) << "seat " << seat;
            EXPECT_EQ(changes[seat].change, -33) << "seat " << seat;
        }
    }

    TEST(MahjongPointRatingTest, ADeserterThatWouldHaveLostMoreByStayingLosesThatAgainstAnotherDeserter) {
        // The second would have lost the cap to the first by staying, so leaving costs it that, not the loss
        const RatingSeats seats = {Deserter(Account(1500, 90000)), Deserter(Account(1500, -90000)), Guest(1000), Guest(900)};

        const RatingChanges changes = RateMatchByPoints(seats, kFull);

        EXPECT_NEAR(changes[0].step, -100.0 / 3.0, kStepTolerance);
        EXPECT_NEAR(changes[1].step, -150.0 / 3.0, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, ADeserterWhoWouldHaveLostMoreThanItsLossLosesThatMore) {
        // Staying says -1500 here (far behind, rated far above): leaving must not be better, so it is the same
        const RatingSeat leaver = Deserter(Account(3000, 1616));
        const RatingSeat computer = Computer(1000, 2128);
        EXPECT_NEAR(PairCorrection(leaver, computer, kFull), -1500.0, kStepTolerance);
        EXPECT_NEAR(PairCorrection(Account(3000, 1616), computer, kFull), -1500.0, kStepTolerance);
        // Ahead in points: the loss itself
        EXPECT_NEAR(PairCorrection(Deserter(Account(1500, 2128)), Computer(1500, 1616), kFull), -1000.0, kStepTolerance);
    }

    TEST(MahjongPointRatingTest, AStayerReadsADeserterByItsPoints) {
        const RatingSeats seats = {Deserter(Account(1500, 2160)), Account(1500, 2000), Guest(1000), Guest(900)};

        // 160 behind the seat that left: 0.10 * -93.75 / 3
        const RatingChange stayer = RateMatchByPoints(seats, kFull)[1];

        EXPECT_NEAR(stayer.step, -3.125, kStepTolerance);
        EXPECT_EQ(stayer.change, -3);
    }

    namespace {

        /// Over many random matches an account that leaves never ends above the one that finished, under `tuning`
        void ExpectLeavingNeverBetter(const PointRatingTuning& tuning) {
            constexpr int kMatches = 5000;
            constexpr uint32_t kRatings = 3000;
            constexpr uint32_t kPoints = 6000;
            MahjongRng rng(20261205);
            int strictlyWorse = 0;
            int besideADeserter = 0;
            for (int match = 0; match < kMatches; ++match) {
                RatingSeats seats;
                for (RatingSeat& seat : seats) {
                    seat = Account(500 + static_cast<int>(rng.Below(kRatings)), static_cast<int>(rng.Below(kPoints)) - 1000);
                    seat.matchHalves = static_cast<int>(rng.Below(80));
                    seat.moves = rng.Below(4) != 0;
                    seat.counted = seat.moves || rng.Below(3) != 0;
                }
                const size_t leaver = rng.Below(kSeatCount);
                seats[leaver].counted = true;
                seats[leaver].moves = true;
                const size_t second = (leaver + 1 + rng.Below(kSeatCount - 1)) % kSeatCount;
                seats[second].standing.deserted = match % 2 == 1 && seats[second].moves;
                const PointRatingMatch length = match % 4 < 2 ? kFull : kShort;

                const RatingChange finished = RateMatchByPoints(seats, length, tuning)[leaver];
                seats[leaver] = Deserter(seats[leaver]);
                const RatingChange left = RateMatchByPoints(seats, length, tuning)[leaver];

                ASSERT_EQ(left.rated, finished.rated) << "match " << match;
                ASSERT_LE(left.step, finished.step) << "match " << match;
                ASSERT_LE(left.rating, finished.rating) << "match " << match;
                strictlyWorse += left.rating < finished.rating ? 1 : 0;
                besideADeserter += seats[second].standing.deserted && left.rating < finished.rating ? 1 : 0;
            }
            EXPECT_GT(strictlyWorse, kMatches / 2);
            EXPECT_GT(besideADeserter, 0);
        }

    }  // namespace

    TEST(MahjongPointRatingTest, LeavingIsNeverBetterThanFinishing) {
        for (const double gap : {0.0, 300.0}) {
            ExpectLeavingNeverBetter(Limit(gap));
        }
    }

}  // namespace BECore::Mahjong::Tests
