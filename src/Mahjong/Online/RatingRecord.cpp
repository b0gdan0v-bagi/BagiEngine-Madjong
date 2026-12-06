#include "RatingRecord.h"

#include <BECore/Control/JsonTape.h>
#include <BECore/Control/JsonWriter.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/RatingJson.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kFormatKey = "format";
        constexpr StringView kLastKey = "last";
        constexpr StringView kChangeKey = "change";
        constexpr StringView kScoresKey = "scores";
        constexpr StringView kMatchHalvesKey = "matchHalves";
        constexpr StringView kMatchesKey = "matches";
        constexpr StringView kRatingKey = "rating";

        constexpr int kMaxChange = kMaxRating - kMinRating;

        /// The record of `format`: the retired one has no `matchHalves`, which then reads 0
        Optional<RatingRecord> ReadFormat(StringView data, int format) {
            JsonTape tape;
            if (!tape.Parse(data)) {
                return std::nullopt;
            }
            const JsonView root(tape, 0);
            const Optional<JsonView> last = FindParam(root, kLastKey);
            if (!last || ReadIntWithin(root, kFormatKey, format, format) == std::nullopt) {
                return std::nullopt;
            }
            const Optional<int> rating = ReadIntWithin(root, kRatingKey, kMinRating, kMaxRating);
            const Optional<int> matches = ReadIntWithin(root, kMatchesKey, 0, kMaxRatedMatches);
            const Optional<int> change = ReadIntWithin(*last, kChangeKey, -kMaxChange, kMaxChange);
            const Optional<SeatScores> scores = ReadSeatScores(*last, kScoresKey);
            const bool retired = format == kRetiredRatingRecordFormat;
            const Optional<int> halves = retired ? Optional<int>(0) : ReadIntWithin(root, kMatchHalvesKey, 0, kMaxMatchHalves);
            if (!rating || !matches || !change || !scores || !halves) {
                return std::nullopt;
            }
            return RatingRecord{*rating, *matches, *change, *scores, *halves};
        }

    }  // namespace

    Optional<RatingRecord> ReadRatingRecord(StringView data) {
        return ReadFormat(data, kRatingRecordFormat);
    }

    bool IsRetiredRatingRecord(StringView data) {
        return ReadFormat(data, kRetiredRatingRecordFormat).has_value();
    }

    String WriteRatingRecord(const RatingRecord& record) {
        String text;
        JsonWriter writer(text);
        writer.BeginObject();
        writer.Member(kFormatKey, kRatingRecordFormat);
        writer.Key(kLastKey);
        writer.BeginObject();
        writer.Member(kChangeKey, record.lastChange);
        writer.Key(kScoresKey);
        WriteSeatScores(writer, record.lastScores);
        writer.EndObject();
        writer.Member(kMatchHalvesKey, record.matchHalves);
        writer.Member(kMatchesKey, record.matches);
        writer.Member(kRatingKey, record.rating);
        writer.EndObject();
        return text;
    }

    SeatedRecord MakeSeatedRecord(const RatingRecord& record) {
        SeatedRecord seated;
        seated.data = WriteRatingRecord(record);
        seated.number = record.rating;
        return seated;
    }

}  // namespace BECore::Mahjong
