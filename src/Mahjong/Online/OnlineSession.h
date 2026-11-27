#pragma once

#include <BECore/Control/JsonView.h>
#include <RoomClient/RoomClient.h>

namespace BECore::Mahjong {

    /// The session as the text the game's store keeps: `{"room":..,"token":..,"url":..}` (a secret: `token`).
    [[nodiscard]] String SessionToText(const RoomSession& session);

    /// Nullopt for anything that is not an object with a `url`, a `room` that can be a room code and a `token` of the form a room hands
    /// out. The room comes back in upper case.
    [[nodiscard]] Optional<RoomSession> SessionFromView(JsonView json);

}  // namespace BECore::Mahjong
