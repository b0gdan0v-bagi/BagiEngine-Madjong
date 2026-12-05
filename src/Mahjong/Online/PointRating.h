#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * The rating by points: what the points of a match say one seat stands above another, set against what their ratings say, on one
     * scale for computers and people. The room does not use it yet (`Rating.h` is what it uses): docs/rating-by-points.md. Pure over
     * plain numbers; who is counted, who moves and who deserted are the caller's to say, as for `RateMatch`.
     */

    /// The anchor of the scale: what the strongest computer is worth under the classic rules, by definition
    inline constexpr ComputerLevel kPointAnchorLevel{kMaxLevel};
    inline constexpr int kPointAnchorRating = 2000;
    /// The even step of the scale, one level of the computer
    inline constexpr int kRatingPerLevel = 100;
    /// `PointRatingMatch::unit` of the classic rules
    inline constexpr double kClassicRatingUnit = 8.0;

    /// The part of the sum of its pairs' corrections over three that an account moves by over a match of `kFullMatchHands`: more over
    /// its first rated matches, so that it gets near its place soon
    inline constexpr double kNewAccountPointK = 0.10;
    inline constexpr double kSettledAccountPointK = 0.03;
    /// The most one pair can say a rating is off by, either way: one wild match must not throw an account across the scale
    inline constexpr double kMaxPairCorrection = 1000.0;

    /// The numbers of the formula that a measurement varies
    struct PointRatingTuning {
        double newAccountK = kNewAccountPointK;
        double settledK = kSettledAccountPointK;
        /// The rated matches an account moves by `newAccountK` over
        int newAccountMatches = kNewAccountMatches;
        /// The bound of a pair's correction either way, and what a deserter gets downwards; finite and not negative
        double maxCorrection = kMaxPairCorrection;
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
    /// within `tuning.maxCorrection`. A deserter gets the whole of it downwards, whatever the points and the ratings. Of `counted` and
    /// `moves` nothing is read
    [[nodiscard]] double PairCorrection(const RatingSeat& seat, const RatingSeat& other, const PointRatingMatch& match, const PointRatingTuning& tuning = {});

    /// The change of every seat of one match, all from the ratings before it. Allocates nothing
    [[nodiscard]] RatingChanges RateMatchByPoints(const RatingSeats& seats, const PointRatingMatch& match, const PointRatingTuning& tuning = {});

}  // namespace BECore::Mahjong
