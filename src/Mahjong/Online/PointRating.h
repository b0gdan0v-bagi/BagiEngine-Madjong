#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * The rating by points: what the points of a match say one seat stands above another, set against what their ratings say, on one
     * scale for computers and people, and the rule of a room (`RatingRule.cpp`): docs/online-rating.md, docs/rating-by-points.md. Pure
     * over plain numbers; who is counted, who moves and who deserted are the caller's to say.
     */

    /// The anchor of the scale: what the strongest computer is worth under the classic rules, by definition
    inline constexpr ComputerLevel kPointAnchorLevel{kMaxLevel};
    inline constexpr int kPointAnchorRating = 2000;
    /// The even step of the scale, one level of the computer
    inline constexpr int kRatingPerLevel = 100;
    /// `PointRatingMatch::unit` of the classic rules: 7.90 points a hand are one level, read from level 1 against three level-8
    /// computers (`docs/rating-by-points.md`, "The pair measured on the new levels")
    inline constexpr double kClassicRatingUnit = 7.90;

    /// The part of the sum of its pairs' corrections over three that an account moves by over a match of `kFullMatchHands`: more over
    /// its first rated matches, so that it gets near its place soon
    inline constexpr double kNewAccountPointK = 0.10;
    /// The rated matches, in full matches, that `kNewAccountPointK` holds for
    inline constexpr int kNewAccountMatches = 20;
    inline constexpr double kSettledAccountPointK = 0.02;
    /// The most one pair can say a rating is off by, either way: one wild match must not throw an account across the scale
    inline constexpr double kMaxPairCorrection = 1500.0;
    /// What a pair costs a seat that left, at the least: a constant of its own, so that the cap can be wider than the loss
    inline constexpr double kDeserterLoss = 1000.0;

    /// A full match is two halves and a short one is one: the first rated matches are counted in them, so that a short match counts
    /// half towards the fast start as it does in the step
    inline constexpr int kHalvesPerFullMatch = 2;

    /// The halves a match of `hands` counts: two for a full one, one for a shorter
    [[nodiscard]] constexpr int MatchHalvesOf(int hands) noexcept {
        return hands >= kFullMatchHands ? kHalvesPerFullMatch : 1;
    }

    /// The numbers of the formula that a measurement varies
    struct PointRatingTuning {
        double newAccountK = kNewAccountPointK;
        double settledK = kSettledAccountPointK;
        /// The rated matches, in full matches, an account moves by `newAccountK` over: `RatingSeat::matchHalves` stays under twice this
        int newAccountMatches = kNewAccountMatches;
        /// The bound of a pair's correction either way; finite and not negative
        double maxCorrection = kMaxPairCorrection;
        /// What a deserter gets against a counted seat at the least, downwards; finite and not negative
        double deserterLoss = kDeserterLoss;
    };

    /// What the formula reads of the match itself
    struct PointRatingMatch {
        /// The `handsPerMatch` of the match, not the hands dealt: the points are read per this many hands, and a match shorter than
        /// `kFullMatchHands` counts less in proportion. At least 1
        int hands = kFullMatchHands;
        /// The points a hand against three equal opponents that are worth `kRatingPerLevel` under the rules of the match. Above 0
        double unit = kClassicRatingUnit;
    };

    /// The rating difference that the final points of a pair show, `points` over `otherPoints`
    [[nodiscard]] double SeenDifference(int points, int otherPoints, const PointRatingMatch& match);

    /// What the pair with `other` says the rating of `seat` is off by: the seen difference less the difference of their ratings, held
    /// within `tuning.maxCorrection`. A deserter gets the smaller of `-tuning.deserterLoss` and what it would get had it stayed, so
    /// that leaving is never better than finishing, whatever the cap. Of `counted` and `moves` nothing is read
    [[nodiscard]] double PairCorrection(const RatingSeat& seat, const RatingSeat& other, const PointRatingMatch& match, const PointRatingTuning& tuning = {});

    /// The change of every seat of one match, all from the ratings before it. Allocates nothing
    [[nodiscard]] RatingChanges RateMatchByPoints(const RatingSeats& seats, const PointRatingMatch& match, const PointRatingTuning& tuning = {});

}  // namespace BECore::Mahjong
