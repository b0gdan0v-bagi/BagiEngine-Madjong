#include "OnlineWords.h"

#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    namespace {

        bool IsUnratedInRooms(StringView rules) {
            const Optional<int> code = RulesCodeOf(rules);
            return code && !RatingUnitOf(*code);
        }

    }  // namespace

    StringView OnlineErrorKey(StringView code) {
        for (const OnlineCodeWord& word : kKnownOnlineCodes) {
            if (word.code == code) {
                return word.key;
            }
        }
        return kOnlineUnknownKey;
    }

    bool IsSilentOnlineCode(StringView code) {
        return code == RoomErrors::kStaleAction;
    }

    String OnlineNoticeText(const UIStrings& strings, StringView key, StringView arg) {
        return Tr(strings, key, {{"code", arg}});
    }

    String OnlineLevelRatingText(const UIStrings& strings, int level, StringView rules) {
        const Optional<ComputerLevel> known = LevelOf(level);
        if (!known) {
            return String();
        }
        if (IsUnratedInRooms(rules)) {
            return Tr(strings, kOnlineHostUnratedKey);
        }
        return Tr(strings, kOnlineHostLevelRatingKey, {{"n", Format("{}", level)}, {"rating", Format("{}", *ComputerRatingOf(*known))}});
    }

    String OnlineLobbyLine(const UIStrings& strings, StringView rules, int turnLimitSeconds, StringView text) {
        String line(text.data(), text.size());
        if (turnLimitSeconds > 0) {
            const String seconds = Format("{}", turnLimitSeconds);
            line = Tr(strings, kOnlineLobbyTurnLimitKey, {{"n", StringView(seconds)}, {"text", text}});
        }
        if (rules.empty()) {
            return line;
        }
        const String name = RulePresetName(strings, rules);
        const StringView key = IsUnratedInRooms(rules) ? kOnlineLobbyRulesUnratedKey : kOnlineLobbyRulesKey;
        return Tr(strings, key, {{"rules", StringView(name)}, {"text", StringView(line)}});
    }

    String OnlineSeatText(const UIStrings& strings, BECore::SeatKind kind, StringView name, bool mine, bool connected, Optional<int> rating, bool unrated) {
        switch (kind) {
            case BECore::SeatKind::Empty:
                return Tr(strings, "online.seat.empty");
            case BECore::SeatKind::Computer:
                return Tr(strings, "online.seat.computer");
            case BECore::SeatKind::Human:
                break;
        }
        String text(name.data(), name.size());
        if (mine) {
            text = Tr(strings, unrated ? "online.seat.unrated" : "online.seat.you", {{"name", name}});
        } else if (!connected) {
            text = Tr(strings, "online.seat.away", {{"name", name}});
        }
        if (!rating) {
            return text;
        }
        const String number = Format("{}", *rating);
        return Tr(strings, "online.seat.rated", {{"text", StringView(text)}, {"rating", StringView(number)}});
    }

    String OnlineMatchOverLine(const UIStrings& strings, const Optional<RatingRecord>& record, StringView tally) {
        if (!record) {
            return String(tally.data(), tally.size());
        }
        const String number = Format("{}", record->rating);
        const String change = Format("{:+}", record->lastChange);
        String rating = Tr(strings, kOnlineMatchRatingKey, {{"rating", StringView(number)}, {"change", StringView(change)}});
        if (tally.empty()) {
            return rating;
        }
        return Tr(strings, kOnlineMatchRatingAndKey, {{"rating", StringView(rating)}, {"tally", tally}});
    }

}  // namespace BECore::Mahjong
