#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/Seats.h>

namespace BECore::Mahjong {

    /*
     * The rating of online players: an Elo over the pairs of the four seats of one match. Pure over plain numbers: what a seat of a room
     * is to it (counted, deserted) is the caller's to say. The formula and the reasons of its numbers: docs/online-rating.md.
     */

    /// What an account with no rated match has
    inline constexpr int kStartRating = 1500;
    inline constexpr int kMinRating = 100;
    inline constexpr int kMaxRating = 9999;

    /// An account moves faster over its first `kNewAccountMatches` rated matches, so that it gets near its place soon
    inline constexpr int kNewAccountK = 48;
    inline constexpr int kSettledAccountK = 24;
    inline constexpr int kNewAccountMatches = 20;

    /// The logistic scale of Elo: a difference of this much is odds of ten to one in a pair
    inline constexpr double kRatingScale = 400.0;

    /// A share of 0 or 1 has no finite rating: `RatingOfPairShare` holds the share this far from both
    inline constexpr double kPairShareMargin = 0.001;

    /// How a seat came out of a match
    struct RatingStanding {
        /// Below every seat that did not desert, whatever the points; two deserters draw
        bool deserted = false;
        /// The final score, read only between two seats that did not desert
        int points = 0;
    };

    /// One seat as the formula sees it
    struct RatingSeat {
        /// A seat that is not counted is in no pair
        bool counted = false;
        /// True for an account; a computer is an opponent whose rating stays
        bool moves = false;
        /// The rating before the match
        int rating = kStartRating;
        /// The rated matches the account had before this one, counted in halves of a full match (`MatchHalvesOf`)
        int matchHalves = 0;
        RatingStanding standing;
    };

    /// What a match did to one seat
    struct RatingChange {
        /// True for a counted seat that moves and had a counted opponent: the match is one of its rated matches
        bool rated = false;
        /// The rating after the match; the one before for a seat that is not rated
        int rating = kStartRating;
        /// `rating` minus the rating before, so smaller than the rounded `step` where a bound of the rating cuts it
        int change = 0;
        /// The step of the formula before the rounding and the bounds
        double step = 0.0;
    };

    using RatingSeats = Array<RatingSeat, kSeatCount>;
    using RatingChanges = Array<RatingChange, kSeatCount>;

    /// The change of every seat of one match, all from the ratings before it
    [[nodiscard]] RatingChanges RateMatch(const RatingSeats& seats);

    /// The rating at which a player is expected to take `share` of its pairs against opponents rated `opponentRating`
    [[nodiscard]] double RatingOfPairShare(double share, double opponentRating);

}  // namespace BECore::Mahjong
