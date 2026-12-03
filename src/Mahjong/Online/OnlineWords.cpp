#include "OnlineWords.h"

#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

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
        return Tr(strings, kOnlineLobbyRulesKey, {{"rules", StringView(name)}, {"text", StringView(line)}});
    }

    String OnlineSeatText(const UIStrings& strings, BECore::SeatKind kind, StringView name, bool mine, bool connected) {
        switch (kind) {
            case BECore::SeatKind::Empty:
                return Tr(strings, "online.seat.empty");
            case BECore::SeatKind::Computer:
                return Tr(strings, "online.seat.computer");
            case BECore::SeatKind::Human:
                break;
        }
        if (mine) {
            return Tr(strings, "online.seat.you", {{"name", name}});
        }
        if (!connected) {
            return Tr(strings, "online.seat.away", {{"name", name}});
        }
        return String(name.data(), name.size());
    }

}  // namespace BECore::Mahjong
