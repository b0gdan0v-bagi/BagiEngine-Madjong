#pragma once

#include <BECore/Types/Types.h>
#include <RoomClient/RoomPageTicket.h>

namespace BECore::Mahjong {

    /**
     * @brief Where a client of a room server gets account tickets (`engine/.claude/rules/rooms-accounts.md`): the page of a browser build,
     * a test's signer. One request at a time.
     *
     * A ticket is a secret that works once and not for long: it is asked for right before it is sent, and never logged or kept.
     *
     * One thread.
     */
    class IOnlineTickets {
    public:
        virtual ~IOnlineTickets() = default;

        /// Whether there is anywhere to ask. Without it nothing is requested and nobody is told that their match is not rated.
        [[nodiscard]] virtual bool HasPage() const = 0;
        /// Asks for a fresh ticket; what an earlier request brought or still waits for is given up.
        virtual void Request() = 0;
        /// As `RoomPageTicket::Poll`: while it says `Pending`, call it in every frame.
        [[nodiscard]] virtual RoomPageTicketStatus Poll() = 0;
        /// Ends the request: the ticket when `Poll` said `Ready`, else empty, and a request under way is given up. The source keeps none of it.
        virtual String Take() = 0;
    };

    /// The tickets of the page that serves a browser build (`RoomPageTicket`); every other build has no page.
    [[nodiscard]] UniquePtr<IOnlineTickets> MakePageTickets();

}  // namespace BECore::Mahjong
