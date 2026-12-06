#include "RatingRule.h"

#include <BECore/Control/JsonTape.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/Online/RatingJson.h>
#include <Mahjong/Online/RatingRecord.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kComputerPlayedKey = "computerPlayed";
        constexpr StringView kDecidedKey = "decided";
        constexpr StringView kHandsKey = "hands";
        constexpr StringView kLevelKey = "level";
        constexpr StringView kRulesKey = "rules";
        constexpr StringView kScoresKey = "scores";

        Optional<Array<bool, kSeatCount>> ReadSeatFlags(JsonView object, StringView key) {
            const Optional<JsonView> list = FindParam(object, key);
            if (!list || !list->IsArray() || list->Size() != kSeatCount) {
                return std::nullopt;
            }
            Array<bool, kSeatCount> flags{};
            size_t seat = 0;
            for (const JsonView item : list->Items()) {
                const Optional<bool> flag = item.AsBool();
                if (!flag) {
                    return std::nullopt;
                }
                flags[seat++] = *flag;
            }
            return flags;
        }

        /// An account that holds two seats would be rated against itself
        bool HoldsAnAccountTwice(const SeatedMatch& match) {
            for (size_t seat = 0; seat < match.seats.size(); ++seat) {
                const String& account = match.seats[seat].account;
                for (size_t other = seat + 1; !account.empty() && other < match.seats.size(); ++other) {
                    if (match.seats[other].account == account) {
                        return true;
                    }
                }
            }
            return false;
        }

        bool RateRoomMatch(const SeatedMatch& match, Span<SeatedRecord> records) {
            if (match.seats.size() != kSeatCount || records.size() != kSeatCount || HoldsAnAccountTwice(match)) {
                return false;
            }
            const Optional<RatingMatchResult> result = ReadRatingMatchResult(match.result);
            if (!result) {
                return false;
            }
            const Optional<ComputerLevel> level = LevelOf(result->level);
            const Optional<int> code = RulesCodeOf(result->rules);
            if (!level || !code) {
                return false;
            }
            // The two lengths a room plays
            if (result->hands != kShortMatchHands && result->hands != kFullMatchHands) {
                return false;
            }
            const Optional<int> computerRating = ComputerRatingOf(*level);
            const Optional<double> unit = RatingUnitOf(*code);
            if (!computerRating || !unit) {
                return false;
            }

            RatingSeats seats;
            Array<RatingRecord, kSeatCount> held;
            for (size_t index = 0; index < seats.size(); ++index) {
                const SeatedMatchSeat& who = match.seats[index];
                RatingSeat& seat = seats[index];
                seat.standing.points = result->scores[index];
                if (!who.person) {
                    seat.counted = true;
                    seat.rating = *computerRating;
                    continue;
                }
                const bool present = who.end == SeatedSeatEnd::Present;
                // A guest has nothing to rate; a match with somebody at the table and no result is none the engine settles
                if (who.account.empty() || (present && !result->decided)) {
                    continue;
                }
                // A retired record is an account that never played by the rating by points: the new record is written over it
                if (!records[index].data.empty() && !IsRetiredRatingRecord(records[index].data)) {
                    const Optional<RatingRecord> read = ReadRatingRecord(records[index].data);
                    // Left as it is: writing over a record this program cannot read would lose it
                    if (!read) {
                        continue;
                    }
                    held[index] = *read;
                }
                seat.counted = true;
                seat.moves = true;
                seat.rating = held[index].rating;
                seat.matchHalves = held[index].matchHalves;
                // Who is gone keeps its place only when it could not have changed it and no computer finished the last hand for it
                seat.standing.deserted = !present && (!result->decided || result->computerPlayed[index]);
            }

            const RatingChanges changes = RateMatchByPoints(seats, PointRatingMatch{result->hands, *unit});
            for (size_t index = 0; index < seats.size(); ++index) {
                if (!changes[index].rated) {
                    continue;
                }
                RatingRecord record = held[index];
                record.rating = changes[index].rating;
                record.matches = std::min(record.matches + 1, kMaxRatedMatches);
                record.matchHalves = std::min(record.matchHalves + MatchHalvesOf(result->hands), kMaxMatchHalves);
                record.lastChange = changes[index].change;
                record.lastScores = result->scores;
                records[index] = MakeSeatedRecord(record);
            }
            return true;
        }

    }  // namespace

    void WriteRatingMatchResult(JsonWriter& writer, const RatingMatchResult& result) {
        writer.BeginObject();
        writer.Key(kComputerPlayedKey);
        writer.BeginArray();
        for (const bool played : result.computerPlayed) {
            writer.Value(played);
        }
        writer.EndArray();
        writer.Member(kDecidedKey, result.decided);
        writer.Member(kHandsKey, result.hands);
        writer.Member(kLevelKey, result.level);
        writer.Member(kRulesKey, result.rules);
        writer.Key(kScoresKey);
        WriteSeatScores(writer, result.scores);
        writer.EndObject();
    }

    Optional<RatingMatchResult> ReadRatingMatchResult(StringView text) {
        JsonTape tape;
        if (!tape.Parse(text)) {
            return std::nullopt;
        }
        const JsonView root(tape, 0);
        Optional<String> rules = GetParamString(root, kRulesKey);
        const Optional<int> hands = ReadIntWithin(root, kHandsKey, 0, kMaxHandsPerMatch);
        const Optional<int> level = ReadIntWithin(root, kLevelKey, kMinLevel, kMaxLevel);
        const Optional<bool> decided = GetParamBool(root, kDecidedKey);
        const Optional<SeatScores> scores = ReadSeatScores(root, kScoresKey);
        const Optional<Array<bool, kSeatCount>> computerPlayed = ReadSeatFlags(root, kComputerPlayedKey);
        if (!rules || !hands || !level || !decided || !scores || !computerPlayed) {
            return std::nullopt;
        }
        return RatingMatchResult{std::move(*rules), *hands, *level, *decided, *scores, *computerPlayed};
    }

    SeatedRecordRule MakeMahjongRecordRule() {
        return &RateRoomMatch;
    }

}  // namespace BECore::Mahjong
