#pragma once

#include <BECore/Types/Types.h>
#include <Games/SeatedRecords.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Online/Rating.h>

namespace BECore::Mahjong {

    /*
     * What a server keeps about the rating of one account, and the one reader and writer of its text for the server and the client. The
     * text is kept in a database: a change of its keys or of their meaning is a new `format`, and its reader still has to read the old
     * records. A record that does not read is left as it is: docs/online-rating.md, "The record".
     */

    inline constexpr int kRatingRecordFormat = 1;

    /// A bound over the rated matches of a record, so that counting on cannot overflow
    inline constexpr int kMaxRatedMatches = 1'000'000'000;

    struct RatingRecord {
        int rating = kStartRating;
        /// The rated matches of the account
        int matches = 0;
        /// What the last rated match did to the rating
        int lastChange = 0;
        /// The final scores of that match by seat. They name nobody; a client tells by them that the change belongs to the match it shows
        SeatScores lastScores{};

        bool operator==(const RatingRecord&) const = default;
    };

    /// None for a text that is not a record of `kRatingRecordFormat` within its bounds, the empty text included: what an account with no
    /// record is has to be said by the caller
    [[nodiscard]] Optional<RatingRecord> ReadRatingRecord(StringView data);

    [[nodiscard]] String WriteRatingRecord(const RatingRecord& record);

    /// The record as a store keeps it: the text, and the rating as the number every member of a room may see
    [[nodiscard]] SeatedRecord MakeSeatedRecord(const RatingRecord& record);

}  // namespace BECore::Mahjong
