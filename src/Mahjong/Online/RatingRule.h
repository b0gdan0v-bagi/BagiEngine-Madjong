#pragma once

#include <BECore/Control/JsonWriter.h>
#include <Games/SeatedRecords.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Payments.h>

namespace BECore::Mahjong {

    /*
     * What a match in a room does to the ratings: the record rule of the engine (`Games/SeatedRecords.h`) over `RateMatchByPoints`, and what the
     * game tells it of a match. What counts for a seat and why: docs/online-rating.md, "What counts".
     */

    /// What the rule needs of a match besides who sat where. It goes from the room to the rule and is kept nowhere
    struct RatingMatchResult {
        /// The name of the rule preset
        String rules;
        int hands = kFullMatchHands;
        /// The level number of every computer seat
        int level = kDefaultLevelNumber;
        /// The final scores are fixed: the match is over, or nothing but the ready check after its last hand is left
        bool decided = false;
        /// The final scores of a decided match, else the scores so far
        SeatScores scores{};
        /// A computer chose a hand action for the seat during the hand in progress, the last one of a match that is over
        Array<bool, kSeatCount> computerPlayed{};

        bool operator==(const RatingMatchResult&) const = default;
    };

    /// The object of `ISeatedGame::WriteMatchResult`
    void WriteRatingMatchResult(JsonWriter& writer, const RatingMatchResult& result);

    /// None for a text that is not that object
    [[nodiscard]] Optional<RatingMatchResult> ReadRatingMatchResult(StringView text);

    /// The rule a room server registers with Mahjong. It reads constants only, as the storage's thread requires of it
    [[nodiscard]] SeatedRecordRule MakeMahjongRecordRule();

}  // namespace BECore::Mahjong
