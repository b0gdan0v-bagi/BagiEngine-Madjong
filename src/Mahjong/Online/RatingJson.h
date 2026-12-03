#pragma once

#include <BECore/Control/ControlParams.h>
#include <Mahjong/Game/Payments.h>
#include <limits>

namespace BECore::Mahjong {

    /*
     * The checked reads the record of a rating and the result of a match share. Nothing is read of a member that is missing, of another type
     * or out of its range.
     */

    [[nodiscard]] inline Optional<int> ReadIntWithin(JsonView object, StringView key, int low, int high) {
        const Optional<int64_t> number = GetParamInt(object, key);
        if (!number || *number < low || *number > high) {
            return std::nullopt;
        }
        return static_cast<int>(*number);
    }

    /// An array of exactly one integer per seat
    [[nodiscard]] inline Optional<SeatScores> ReadSeatScores(JsonView object, StringView key) {
        const Optional<JsonView> list = FindParam(object, key);
        if (!list || !list->IsArray() || list->Size() != kSeatCount) {
            return std::nullopt;
        }
        SeatScores scores{};
        size_t seat = 0;
        for (const JsonView item : list->Items()) {
            const Optional<int64_t> score = item.AsInt64();
            if (!score || *score < std::numeric_limits<int>::min() || *score > std::numeric_limits<int>::max()) {
                return std::nullopt;
            }
            scores[seat++] = static_cast<int>(*score);
        }
        return scores;
    }

}  // namespace BECore::Mahjong
