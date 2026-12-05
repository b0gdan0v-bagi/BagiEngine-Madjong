#include "OnlineRatingQuery.h"

#include <Mahjong/Online/OnlineWire.h>
#include <Rooms/RoomErrors.h>

namespace BECore::Mahjong {

    namespace {

        OnlineRatingState StateOfRefusal(StringView code) {
            if (code == RoomErrors::kNoRecords) {
                return OnlineRatingState::NoRatings;
            }
            const bool signIn = code == RoomErrors::kBadTicket || code == RoomErrors::kTicketExpired || code == RoomErrors::kTicketUsed || code == RoomErrors::kNoAccount;
            return signIn ? OnlineRatingState::SignIn : OnlineRatingState::Unreachable;
        }

    }  // namespace

    OnlineRatingQuery::OnlineRatingQuery(RoomClientSettings settings, UniquePtr<IOnlineTickets> tickets) : _client(std::move(settings)), _tickets(tickets ? std::move(tickets) : MakePageTickets()) {}

    OnlineRatingQuery::~OnlineRatingQuery() = default;

    void OnlineRatingQuery::Start(StringView url) {
        Drop();
        if (url.empty() || !_tickets->HasPage()) {
            SetState(OnlineRatingState::Unavailable);
            return;
        }
        _url.assign(url.data(), url.size());
        _tickets->Request();
        _awaitingTicket = true;
        SetState(OnlineRatingState::Asking);
    }

    void OnlineRatingQuery::Stop() {
        Drop();
        SetState(OnlineRatingState::Idle);
    }

    void OnlineRatingQuery::Update(RoomTime now) {
        _client.Poll(now);
        _events.clear();
        _client.DrainEvents(_events);
        for (const RoomClientEvent& event : _events) {
            if (_state != OnlineRatingState::Asking) {
                break;
            }
            Handle(event);
        }
        if (_awaitingTicket && _tickets->Poll() != RoomPageTicketStatus::Pending) {
            _awaitingTicket = false;
            Send(_tickets->Take());
        }
    }

    void OnlineRatingQuery::Send(StringView ticket) {
        if (ticket.empty()) {
            Finish(OnlineRatingState::SignIn);
        } else if (!_client.RequestRecord(_url, kSeatedGameName, ticket)) {
            Finish(OnlineRatingState::Unreachable);
        }
    }

    void OnlineRatingQuery::Handle(const RoomClientEvent& event) {
        switch (event.kind) {
            case RoomClientEventKind::RecordChanged:
                OnRecord();
                break;
            case RoomClientEventKind::Error:
                Finish(StateOfRefusal(event.code));
                break;
            case RoomClientEventKind::Closed:
                Finish(OnlineRatingState::Unreachable);
                break;
            default:
                break;
        }
    }

    void OnlineRatingQuery::OnRecord() {
        const RecordMessage& message = _client.GetRecord();
        if (StringView(message.game) != kSeatedGameName) {
            return;
        }
        // A retired record is an account with no rated match by the rating of today
        if (message.record.data.empty() || IsRetiredRatingRecord(message.record.data)) {
            Finish(OnlineRatingState::NoMatches);
            return;
        }
        const Optional<RatingRecord> record = ReadRatingRecord(message.record.data);
        if (record) {
            _record = *record;
        }
        Finish(record ? OnlineRatingState::Rated : OnlineRatingState::Unreachable);
    }

    void OnlineRatingQuery::Finish(OnlineRatingState state) {
        // Its `Closed` comes with the next drain, which no longer asks
        _client.Disconnect();
        SetState(state);
    }

    void OnlineRatingQuery::Drop() {
        if (_awaitingTicket) {
            _awaitingTicket = false;
            _tickets->Take();
        }
        _client.Disconnect();
        // So that nothing of the question before answers the next one
        _events.clear();
        _client.DrainEvents(_events);
        _events.clear();
        _record = {};
    }

    void OnlineRatingQuery::SetState(OnlineRatingState state) {
        if (_state != state) {
            _state = state;
            ++_version;
        }
    }

}  // namespace BECore::Mahjong
