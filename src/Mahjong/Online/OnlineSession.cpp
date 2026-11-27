#include "OnlineSession.h"

#include <BECore/Control/ControlParams.h>
#include <BECore/Control/JsonWriter.h>
#include <Rooms/RoomCode.h>
#include <Rooms/RoomProtocol.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kSessionUrlKey = "url";
        constexpr StringView kSessionRoomKey = "room";
        constexpr StringView kSessionTokenKey = "token";

    }  // namespace

    String SessionToText(const RoomSession& session) {
        String text;
        JsonWriter writer(text);
        // Keys in byte order: the saves written before this writer were sorted
        writer.BeginObject();
        writer.Member(kSessionRoomKey, session.room);
        writer.Member(kSessionTokenKey, session.token);
        writer.Member(kSessionUrlKey, session.url);
        writer.EndObject();
        return text;
    }

    Optional<RoomSession> SessionFromView(JsonView json) {
        const Optional<String> url = GetParamString(json, kSessionUrlKey);
        const Optional<String> room = GetParamString(json, kSessionRoomKey);
        const Optional<String> token = GetParamString(json, kSessionTokenKey);
        if (!url || !room || !token || url->empty()) {
            return std::nullopt;
        }
        const Optional<String> code = NormalizeRoomCode(*room);
        if (!code || !IsWellFormedToken(*token)) {
            return std::nullopt;
        }
        RoomSession session;
        session.url = *url;
        session.room = *code;
        session.token = *token;
        return session;
    }

}  // namespace BECore::Mahjong
