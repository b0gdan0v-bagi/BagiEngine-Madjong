#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/Seats.h>

namespace BECore::Mahjong {

    /*
     * The seats of a rated match and what a match did to them, over plain numbers: what a seat of a room is to the rating (counted,
     * deserted) is the caller's to say. The formula is `PointRating.h`; the reasons of its numbers: docs/online-rating.md.
     */

    /// What an account with no rated match has
    inline constexpr int kStartRating = 1500;
    inline constexpr int kMinRating = 100;
    inline constexpr int kMaxRating = 9999;

    /// How a seat came out of a match
    struct RatingStanding {
        /// Left the match: it is read below what it would have got by staying, whatever the points
        bool deserted = false;
        /// The final score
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

}  // namespace BECore::Mahjong
