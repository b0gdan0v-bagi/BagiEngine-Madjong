#include <Mahjong/Game/Match.h>
#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/Rating.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr double kStepTolerance = 1e-9;

        RatingSeat Account(int rating, int points) {
            return RatingSeat{true, true, rating, 0, {false, points}};
        }

        RatingSeat Computer(int rating, int points) {
            return RatingSeat{true, false, rating, 0, {false, points}};
        }

        RatingSeat Guest(int points) {
            return RatingSeat{false, false, kStartRating, 0, {false, points}};
        }

        RatingSeat Deserter(RatingSeat seat) {
            seat.standing.deserted = true;
            return seat;
        }

        void ExpectChanges(const RatingSeats& seats, const Array<int, kSeatCount>& expected) {
            const RatingChanges changes = RateMatch(seats);
            for (size_t seat = 0; seat < seats.size(); ++seat) {
                EXPECT_EQ(changes[seat].change, expected[seat]) << "seat " << seat;
                EXPECT_EQ(changes[seat].rating, seats[seat].rating + expected[seat]) << "seat " << seat;
            }
        }

    }  // namespace

    TEST(MahjongRatingTest, FourNewAccountsMoveByTheirPlaces) {
        const RatingSeats seats = {Account(kStartRating, 1800), Account(kStartRating, 3000), Account(kStartRating, 1000), Account(kStartRating, 2200)};

        ExpectChanges(seats, {-8, 24, -24, 8});
        for (const RatingChange& change : RateMatch(seats)) {
            EXPECT_TRUE(change.rated);
        }
    }

    TEST(MahjongRatingTest, EqualPointsAreADrawOfThePair) {
        const RatingSeats seats = {Account(kStartRating, 2500), Account(kStartRating, 2000), Account(kStartRating, 2000), Account(kStartRating, 1500)};

        ExpectChanges(seats, {24, 0, 0, -24});
    }

    TEST(MahjongRatingTest, AComputerIsAnOpponentThatDoesNotMove) {
        const RatingSeats seats = {Account(kStartRating, 3000), Computer(kStartRating, 2200), Computer(kStartRating, 1800), Computer(kStartRating, 1000)};

        ExpectChanges(seats, {24, 0, 0, 0});
        const RatingChanges changes = RateMatch(seats);
        for (size_t seat = 1; seat < changes.size(); ++seat) {
            EXPECT_FALSE(changes[seat].rated) << "seat " << seat;
        }
    }

    TEST(MahjongRatingTest, ASeatThatIsNotCountedIsInNoPair) {
        // The guest is ahead of everybody: the account behind it has won both of its pairs and loses nothing to the guest
        const RatingSeats seats = {Guest(4000), Account(kStartRating, 3000), Computer(kStartRating, 600), Computer(kStartRating, 400)};

        ExpectChanges(seats, {0, 16, 0, 0});
        EXPECT_FALSE(RateMatch(seats)[0].rated);
    }

    TEST(MahjongRatingTest, ASeatWithNoCountedOpponentHasNoRatedMatch) {
        const RatingSeats seats = {Account(1700, 3000), Guest(2000), Guest(2000), Guest(1000)};

        ExpectChanges(seats, {0, 0, 0, 0});
        EXPECT_FALSE(RateMatch(seats)[0].rated);
    }

    TEST(MahjongRatingTest, ADeserterIsBelowALowerScoreAndBelowAComputer) {
        const RatingSeats seats = {Deserter(Account(kStartRating, 5000)), Account(kStartRating, 1000), Computer(kStartRating, 1200), Computer(kStartRating, 800)};

        const RatingChanges changes = RateMatch(seats);
        EXPECT_EQ(changes[0].change, -24);
        // Above the deserter and the weaker computer, below the other one
        EXPECT_EQ(changes[1].change, 8);
    }

    TEST(MahjongRatingTest, TwoDesertersDraw) {
        const RatingSeats seats = {Deserter(Account(kStartRating, 5000)), Deserter(Account(kStartRating, 100)), Guest(1000), Guest(900)};

        const RatingChanges changes = RateMatch(seats);
        for (size_t seat = 0; seat < 2; ++seat) {
            EXPECT_TRUE(changes[seat].rated) << "seat " << seat;
            EXPECT_EQ(changes[seat].change, 0) << "seat " << seat;
        }
    }

    TEST(MahjongRatingTest, AnAccountMovesSlowerAfterItsFirstRatedMatches) {
        RatingSeats seats = {Account(kStartRating, 3000), Computer(kStartRating, 1000), Guest(0), Guest(0)};

        seats[0].ratedMatches = kNewAccountMatches - 1;
        EXPECT_EQ(RateMatch(seats)[0].change, 8);
        seats[0].ratedMatches = kNewAccountMatches;
        EXPECT_EQ(RateMatch(seats)[0].change, 4);
    }

    TEST(MahjongRatingTest, WithOneKTheStepsOfFourAccountsSumToZero) {
        const Array<RatingSeats, 3> matches = {RatingSeats{Account(1200, 900), Account(1537, 2400), Account(1731, 2600), Account(2105, 2100)},
                                               RatingSeats{Account(2400, 100), Account(1100, 3900), Account(1111, 2000), Account(1999, 2000)},
                                               RatingSeats{Deserter(Account(1650, 5000)), Account(1503, 1000), Deserter(Account(980, 10)), Account(1777, 1000)}};
        for (size_t match = 0; match < matches.size(); ++match) {
            double steps = 0.0;
            int changes = 0;
            for (const RatingChange& change : RateMatch(matches[match])) {
                steps += change.step;
                changes += change.change;
            }
            EXPECT_NEAR(steps, 0.0, kStepTolerance) << "match " << match;
            // Each of the four is rounded by at most a half
            EXPECT_LE(std::abs(changes), 2) << "match " << match;
        }
    }

    TEST(MahjongRatingTest, AWinOverFarWeakerComputersIsWorthNothing) {
        RatingSeats seats = {Account(2500, 3000), Computer(kStartRating, 1000), Computer(kStartRating, 1000), Computer(kStartRating, 1000)};
        seats[0].ratedMatches = kNewAccountMatches;

        const RatingChange change = RateMatch(seats)[0];
        EXPECT_TRUE(change.rated);
        EXPECT_GT(change.step, 0.0);
        EXPECT_EQ(change.change, 0);
    }

    TEST(MahjongRatingTest, TheRatingStopsAtItsBounds) {
        RatingSeats seats = {Account(kMaxRating - 5, 3000), Computer(kMaxRating, 1000), Computer(kMaxRating, 1000), Computer(kMaxRating, 1000)};
        EXPECT_EQ(RateMatch(seats)[0].rating, kMaxRating);
        EXPECT_EQ(RateMatch(seats)[0].change, 5);

        seats = {Account(kMinRating + 5, 100), Computer(kMinRating, 1000), Computer(kMinRating, 1000), Computer(kMinRating, 1000)};
        EXPECT_EQ(RateMatch(seats)[0].rating, kMinRating);
        EXPECT_EQ(RateMatch(seats)[0].change, -5);
    }

    TEST(MahjongRatingTest, EveryPresetOfARoomHasARatingForEveryLevelAtBothLengths) {
        for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
            for (const int hands : {kShortMatchHands, kFullMatchHands}) {
                for (const ComputerLevel level : kAllLevels) {
                    EXPECT_TRUE(ComputerRatingOf(level, code, hands).has_value()) << "code " << code << " hands " << hands << " level " << LevelNumber(level);
                }
                EXPECT_EQ(ComputerRatingOf(ComputerLevel::Normal, code, hands), kStartRating) << "code " << code << " hands " << hands;
            }
        }
    }

    TEST(MahjongRatingTest, WhatWasNotMeasuredHasNoRating) {
        constexpr int kPresets = static_cast<int>(std::size(kRulesByCode));
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel::Normal, -1, kShortMatchHands).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel::Normal, kPresets, kShortMatchHands).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel::Normal, 0, kShortMatchHands + kRoundsPerMatch).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel::Normal, 0, 0).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel{0}, 0, kShortMatchHands).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel{kMaxLevel + 1}, 0, kShortMatchHands).has_value());
    }

    TEST(MahjongRatingTest, LevelsNineAndTenAreRatedAsLevelEightWhosePlayTheyAre) {
        const ComputerLevel eight{8};
        for (const ComputerLevel level : {ComputerLevel{9}, ComputerLevel{10}}) {
            // A level that gets a player of its own here has to be measured: docs/online-rating.md, "Computers"
            EXPECT_TRUE(ProfileOf(level) == ProfileOf(eight)) << "level " << LevelNumber(level);
            for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
                for (const int hands : {kShortMatchHands, kFullMatchHands}) {
                    EXPECT_EQ(ComputerRatingOf(level, code, hands), ComputerRatingOf(eight, code, hands)) << "code " << code << " hands " << hands << " level " << LevelNumber(level);
                }
            }
        }
    }

    TEST(MahjongRatingTest, TheRatingOfAPairShareInvertsTheExpectation) {
        EXPECT_EQ(RatingOfPairShare(0.5, 1734.0), 1734.0);
        EXPECT_NEAR(RatingOfPairShare(10.0 / 11.0, kStartRating), kStartRating + kRatingScale, kStepTolerance);
        EXPECT_NEAR(RatingOfPairShare(1.0 / 11.0, kStartRating), kStartRating - kRatingScale, kStepTolerance);
    }

    TEST(MahjongRatingTest, AShareOfNothingOrOfEverythingIsHeldToAFiniteRating) {
        EXPECT_EQ(RatingOfPairShare(0.0, kStartRating), RatingOfPairShare(kPairShareMargin, kStartRating));
        EXPECT_EQ(RatingOfPairShare(1.0, kStartRating), RatingOfPairShare(1.0 - kPairShareMargin, kStartRating));
        EXPECT_LT(RatingOfPairShare(0.0, kStartRating), RatingOfPairShare(0.5, kStartRating));
    }

}  // namespace BECore::Mahjong::Tests
