#pragma once

#include <BECore/Types/Types.h>
#include <Mahjong/Online/OnlineTickets.h>
#include <Mahjong/Online/RatingRecord.h>
#include <Mahjong/Table/OnlineRatingState.h>
#include <RoomClient/RoomClient.h>

namespace BECore::Mahjong {

    /**
     * @brief Reads the record of the signed-in player from a room server, once per `Start`: a ticket from the page, the request over a
     * connection of its own, which is closed on the answer. No room is entered.
     *
     * It never asks by itself: not before `Start`, and not again after an answer or a failure.
     *
     * Not copyable, one thread.
     */
    class OnlineRatingQuery {
    public:
        /// @p tickets says who the player is; empty takes the page's (`MakePageTickets`).
        explicit OnlineRatingQuery(RoomClientSettings settings = {}, UniquePtr<IOnlineTickets> tickets = {});
        ~OnlineRatingQuery();

        OnlineRatingQuery(const OnlineRatingQuery&) = delete;
        OnlineRatingQuery& operator=(const OnlineRatingQuery&) = delete;

        /// Asks the server at @p url anew; what an earlier question still waits for is dropped.
        void Start(StringView url);
        /// Drops the question and its answer.
        void Stop();
        /// Once per frame, also after the answer. Allocates nothing when nothing came.
        void Update(RoomTime now);

        [[nodiscard]] OnlineRatingState State() const {
            return _state;
        }

        /// The record in `Rated`; an empty one in every other state.
        [[nodiscard]] const RatingRecord& Record() const {
            return _record;
        }

        /// Grows when `State()` or `Record()` changes: a screen redraws on a moved version only.
        [[nodiscard]] uint64_t Version() const {
            return _version;
        }

    private:
        void Send(StringView ticket);
        void Handle(const RoomClientEvent& event);
        void OnRecord();
        /// The question has its answer: the connection is closed.
        void Finish(OnlineRatingState state);
        /// Gives up what is under way and forgets what it brought.
        void Drop();
        void SetState(OnlineRatingState state);

        RoomClient _client;
        UniquePtr<IOnlineTickets> _tickets;
        /// A member, so a frame keeps its capacity.
        Vector<RoomClientEvent> _events;
        String _url;
        OnlineRatingState _state = OnlineRatingState::Idle;
        RatingRecord _record;
        bool _awaitingTicket = false;
        uint64_t _version = 0;
    };

}  // namespace BECore::Mahjong
