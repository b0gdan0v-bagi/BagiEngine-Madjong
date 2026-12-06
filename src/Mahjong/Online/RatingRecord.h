#pragma once

#include <BECore/Types/Types.h>
#include <Games/SeatedRecords.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * What a server keeps about the rating of one account, and the one reader and writer of its text for the server and the client. The
     * text is kept in a database: a change of its keys or of their meaning is a new `format`. A record of an older format is
     * **retired**: it reads as no record and the next rated match writes the new one over it; any other record that does not read is
     * left as it is: docs/online-rating.md, "The record".
     */

    inline constexpr int kRatingRecordFormat = 2;
    /// The format before the rating by points, whose ratings are on another scale
    inline constexpr int kRetiredRatingRecordFormat = 1;

    /// A bound over the rated matches of a record, so that counting on cannot overflow
    inline constexpr int kMaxRatedMatches = 1'000'000'000;
    inline constexpr int kMaxMatchHalves = kHalvesPerFullMatch * kMaxRatedMatches;

    struct RatingRecord {
        int rating = kStartRating;
        /// The rated matches of the account
        int matches = 0;
        /// What the last rated match did to the rating
        int lastChange = 0;
        /// The final scores of that match by seat. They name nobody; a client tells by them that the change belongs to the match it shows
        SeatScores lastScores{};
        /// The rated matches in halves of a full match (a short one is one): what the fast start of the formula counts
        int matchHalves = 0;

        bool operator==(const RatingRecord&) const = default;
    };

    /// None for a text that is not a record of `kRatingRecordFormat` within its bounds, the empty text and a retired record included:
    /// what an account with no record is has to be said by the caller
    [[nodiscard]] Optional<RatingRecord> ReadRatingRecord(StringView data);

    /// True for a text that is a whole record of the retired format: the account has no rated match by the rating by points
    [[nodiscard]] bool IsRetiredRatingRecord(StringView data);

    [[nodiscard]] String WriteRatingRecord(const RatingRecord& record);

    /// The record as a store keeps it: the text, and the rating as the number every member of a room may see
    [[nodiscard]] SeatedRecord MakeSeatedRecord(const RatingRecord& record);

}  // namespace BECore::Mahjong
