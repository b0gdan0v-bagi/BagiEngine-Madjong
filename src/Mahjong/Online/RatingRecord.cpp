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
        constexpr StringView kMatchesKey = "matches";
        constexpr StringView kRatingKey = "rating";

        constexpr int kMaxChange = kMaxRating - kMinRating;

    }  // namespace

    Optional<RatingRecord> ReadRatingRecord(StringView data) {
        JsonTape tape;
        if (!tape.Parse(data)) {
            return std::nullopt;
        }
        const JsonView root(tape, 0);
        const Optional<JsonView> last = FindParam(root, kLastKey);
        if (!last || ReadIntWithin(root, kFormatKey, kRatingRecordFormat, kRatingRecordFormat) == std::nullopt) {
            return std::nullopt;
        }
        const Optional<int> rating = ReadIntWithin(root, kRatingKey, kMinRating, kMaxRating);
        const Optional<int> matches = ReadIntWithin(root, kMatchesKey, 0, kMaxRatedMatches);
        const Optional<int> change = ReadIntWithin(*last, kChangeKey, -kMaxChange, kMaxChange);
        const Optional<SeatScores> scores = ReadSeatScores(*last, kScoresKey);
        if (!rating || !matches || !change || !scores) {
            return std::nullopt;
        }
        return RatingRecord{*rating, *matches, *change, *scores};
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
