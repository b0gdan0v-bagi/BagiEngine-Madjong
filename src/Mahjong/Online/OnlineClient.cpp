#include "OnlineClient.h"

#include <BECore/Control/ControlParams.h>
#include <BECore/Control/JsonWriter.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Rooms/RoomCode.h>

namespace BECore::Mahjong {

    namespace {

        constexpr size_t kMaxNoticeArgBytes = 32;

        /// A refusal of the ticket of a `create_room` or a `join_room`: the request goes once more as a guest's.
        bool IsRefusedTicket(const RoomClientEvent& event) {
            const bool entry = event.ref == RoomMessageTypes::kCreateRoom || event.ref == RoomMessageTypes::kJoinRoom;
            return entry && (event.code == RoomErrors::kBadTicket || event.code == RoomErrors::kTicketExpired || event.code == RoomErrors::kTicketUsed);
        }

        /// The reason of the `left` that answers the player's own `leave`: no notice.
        constexpr StringView kLeftReasonLeft = "left";

        /// A server's code reaches a notice only as letters, digits and underscores, so a hostile server cannot put a text on the screen.
        String SafeArg(StringView code) {
            String arg;
            for (const char c : code) {
                const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
                if (plain && arg.size() < kMaxNoticeArgBytes) {
                    arg.push_back(c);
                }
            }
            return arg;
        }

        int WholeSecondsUp(std::chrono::milliseconds limit) {
            return static_cast<int>(std::chrono::ceil<std::chrono::seconds>(limit).count());
        }

        /// The closes after which asking again would get the same answer, so the session is no use any more ("Where it stops" bullet of
        /// `engine/src/Modules/RoomClient/CLAUDE.md`).
        bool EndsTheSession(StringView reason) {
            return reason == RoomClientCloseReasons::kRoomGone || reason == RoomClientCloseReasons::kReplaced || reason == RoomClientCloseReasons::kGaveUp;
        }

    }  // namespace

    OnlineClient::OnlineClient(RoomClientSettings settings, UniquePtr<IOnlineTickets> tickets) : _client(std::move(settings)), _tickets(tickets ? std::move(tickets) : MakePageTickets()) {}

    OnlineClient::~OnlineClient() = default;

    // ---- Commands ----------------------------------------------------------------------------------------------------------------

    bool OnlineClient::Report(const std::expected<void, ControlError>& result) {
        if (!result) {
            SetNoticeForCode(result.error().code);
            return false;
        }
        return true;
    }

    bool OnlineClient::Host(StringView url, StringView name, const OnlineRoomOptions& options) {
        const bool handsOk = options.hands == kShortMatchHands || options.hands == kFullMatchHands;
        const bool levelOk = options.level >= kMinLevel && options.level <= kMaxLevel;
        const StringView rulesName = options.rules.Empty() ? kClassicRulesName : options.rules.ToStringView();
        const Optional<int> rulesCode = RulesCodeOf(rulesName);
        const bool rulesOk = rulesCode && FindRulePreset(rulesName) != nullptr;
        const bool turnLimitOk = IsTurnLimitChoice(options.turnLimitSeconds);
        if (!handsOk || !levelOk || !rulesOk || !turnLimitOk) {
            SetNoticeForCode(ControlErrors::kInvalidParams);
            return false;
        }
        const Optional<String> sanitized = SanitizePlayerName(name);
        if (!sanitized) {
            SetNoticeForCode(RoomErrors::kBadName);
            return false;
        }
        EntryRequest entry;
        entry.host = options;
        entry.url.assign(url.data(), url.size());
        entry.name = *sanitized;
        return SubmitEntry(std::move(entry));
    }

    bool OnlineClient::Join(StringView url, StringView code, StringView name) {
        return SubmitJoin(url, code, name, false);
    }

    bool OnlineClient::JoinListed(StringView url, StringView code, StringView name) {
        return SubmitJoin(url, code, name, true);
    }

    bool OnlineClient::SubmitJoin(StringView url, StringView code, StringView name, bool listed) {
        const Optional<String> sanitized = SanitizePlayerName(name);
        if (!sanitized) {
            SetNoticeForCode(RoomErrors::kBadName);
            return false;
        }
        EntryRequest entry;
        entry.url.assign(url.data(), url.size());
        entry.name = *sanitized;
        entry.code.assign(code.data(), code.size());
        entry.listed = listed;
        return SubmitEntry(std::move(entry));
    }

    bool OnlineClient::SubmitEntry(EntryRequest&& entry) {
        DropHeldEntry();
        const bool page = _tickets->HasPage();
        RoomPageTicketStatus status = RoomPageTicketStatus::None;
        if (page) {
            // What could never be sent asks for no ticket and holds nothing
            if (!entry.host && !NormalizeRoomCode(entry.code)) {
                SetNoticeForCode(RoomErrors::kUnknownRoom);
                return false;
            }
            if (!CanSendEntry(entry.url)) {
                SetNoticeForCode(RoomClientErrors::kWrongState);
                return false;
            }
            _tickets->Request();
            status = _tickets->Poll();
        }
        _entry = std::move(entry);
        if (status == RoomPageTicketStatus::Pending) {
            _awaitingTicket = true;
            AcceptEntry();
            Settle();
            return true;
        }
        const String ticket = page ? _tickets->Take() : String();
        const bool sent = SendEntry(ticket);
        if (sent) {
            AcceptEntry();
        }
        Settle();
        return sent;
    }

    bool OnlineClient::CanSendEntry(StringView url) const {
        switch (_client.GetState()) {
            case RoomClientState::Disconnected:
                return true;
            case RoomClientState::Connected:
                return !_requesting && (!_browsing || url == StringView(_browseUrl));
            default:
                return false;
        }
    }

    bool OnlineClient::SendEntry(StringView ticket) {
        std::expected<void, ControlError> result;
        if (_entry.host) {
            const OnlineRoomOptions& options = *_entry.host;
            const StringView rulesName = options.rules.Empty() ? kClassicRulesName : options.rules.ToStringView();
            // The keys in byte order, as the room's options have always been written
            String optionsText;
            JsonWriter writer(optionsText);
            writer.BeginObject();
            // `Host` has checked the preset and that the number is a length's default one
            const MatchLength length = options.hands == kShortMatchHands ? MatchLength::Short : MatchLength::Full;
            writer.Member(kHandsOptionKey, MatchHandsOf(FindRulePreset(rulesName)->rules, length));
            writer.Member(kHintsAllowedKey, options.hintsAllowed);
            writer.Member(kLevelOptionKey, options.level);
            if (!options.rules.Empty()) {
                writer.Member(kRulesOptionKey, options.rules.ToStringView());
            }
            writer.Member(kRulesCodeKey, *RulesCodeOf(rulesName));  // `Host` has checked the preset
            writer.EndObject();
            // Sent also when it is 0: the host gets what was picked or a refusal in words, never the server's own limit unasked
            const std::chrono::milliseconds turnLimit = std::chrono::seconds(options.turnLimitSeconds);
            result = _client.Host(_entry.url, kSeatedGameName, _entry.name, optionsText, options.isPublic, turnLimit, ticket);
        } else {
            result = _client.Join(_entry.url, _entry.code, _entry.name, ticket);
        }
        if (!Report(result)) {
            return false;
        }
        _requesting = true;
        _sentTicket = !ticket.empty();
        // The connection stays a browsing one: an error of this join asks the list again
        _joiningListed = _entry.listed && _browsing;
        return true;
    }

    void OnlineClient::AcceptEntry() {
        if (_entry.host) {
            _hosted = _entry.host;
        } else {
            ForgetHosted();
        }
        if (!_entry.listed) {
            EndBrowsing();
        }
        Bump();
    }

    void OnlineClient::PollTicket() {
        if (!_awaitingTicket || _tickets->Poll() == RoomPageTicketStatus::Pending) {
            return;
        }
        _awaitingTicket = false;
        // Empty when the page gave none: the player enters as a guest
        const String ticket = _tickets->Take();
        if (!SendEntry(ticket)) {
            ForgetHosted();
            EndBrowsing();
        }
        Settle();
    }

    void OnlineClient::DropHeldEntry() {
        if (!_awaitingTicket) {
            return;
        }
        ForgetEntry();
        ForgetHosted();
        Settle();
    }

    void OnlineClient::ForgetEntry() {
        _sentTicket = false;
        if (_awaitingTicket) {
            _awaitingTicket = false;
            _tickets->Take();
        }
    }

    bool OnlineClient::Browse(StringView url) {
        DropHeldEntry();
        if (_stage == OnlineStage::Browsing) {
            if (_rooms.pending) {
                return false;
            }
            return Report(AskForRooms(url));
        }
        if (_stage != OnlineStage::Idle) {
            SetNoticeForCode(RoomClientErrors::kWrongState);
            return false;
        }
        const bool sent = Report(_client.ListRooms(url, kSeatedGameName));
        if (sent) {
            EndBrowsing();
            _browsing = true;
            _browseUrl.assign(url.data(), url.size());
            _rooms.pending = true;
            Bump();
        }
        Settle();
        return sent;
    }

    std::expected<void, ControlError> OnlineClient::AskForRooms(StringView url) {
        std::expected<void, ControlError> result = _client.ListRooms(url, kSeatedGameName);
        if (result) {
            _rooms.pending = true;
            Bump();
        }
        return result;
    }

    bool OnlineClient::Resume(const RoomSession& session) {
        DropHeldEntry();
        const bool sent = Report(_client.Resume(session));
        if (sent) {
            ForgetHosted();
            // The caller has this session stored already, so the revision stays
            _kept = session;
        }
        Settle();
        return sent;
    }

    bool OnlineClient::ChooseSeat(int seat) {
        if (_stage != OnlineStage::Lobby || seat < 0 || seat >= kSeatCount) {
            return false;
        }
        const bool sent = Report(_client.ChooseSeat(seat));
        Settle();
        return sent;
    }

    bool OnlineClient::Start() {
        if (_stage != OnlineStage::Lobby) {
            return false;
        }
        return Report(_client.Start());
    }

    bool OnlineClient::Act(size_t index) {
        // The client already holds the actions of a view the model did not read; the screen still shows the table before it
        if (_stage != OnlineStage::Game || !_tableIsLatest || index >= _table.actions.size()) {
            return false;
        }
        // Parsed again: a tape borrows the text, which the client replaces with every view
        if (!_actionsTape.Parse(_client.GetActionsText())) {
            return false;
        }
        const JsonView actions(_actionsTape, 0);
        if (!actions.IsArray() || index >= actions.Size()) {
            return false;
        }
        size_t at = 0;
        for (const JsonView item : actions.Items()) {
            if (at++ == index) {
                const bool sent = Report(_client.SendAction(item.Raw()));
                if (sent) {
                    _turnClock.OnSent();
                }
                return sent;
            }
        }
        return false;
    }

    bool OnlineClient::Leave() {
        if (_stage == OnlineStage::Browsing || _awaitingTicket) {
            // No room is joined yet
            ForgetEntry();
            ForgetHosted();
            EndBrowsing();
            CloseConnection();
            Settle();
            return true;
        }
        const bool wasReconnecting = _client.GetState() == RoomClientState::Reconnecting;
        const bool sent = Report(_client.Leave());
        if (sent) {
            ForgetSession();
            ForgetHosted();
            if (wasReconnecting) {
                // There was no connection to ask on: the client closed itself
                CloseConnection();
                ForgetView();
            }
        }
        Settle();
        return sent;
    }

    void OnlineClient::Disconnect() {
        ForgetEntry();
        CloseConnection();
        EndBrowsing();
        ForgetHosted();
        _requesting = false;
        _awaitingClose = false;
        ForgetView();
        Settle();
    }

    bool OnlineClient::CanChoose(int seat) const {
        if (_stage != OnlineStage::Lobby || _lobby.phase != RoomPhase::Lobby || seat < 0 || seat >= kSeatCount) {
            return false;
        }
        return _lobby.seats[static_cast<size_t>(seat)].kind == BECore::SeatKind::Empty;
    }

    // ---- Frame -------------------------------------------------------------------------------------------------------------------

    void OnlineClient::Update(RoomTime now) {
        _frameTime = now;
        _client.Poll(now);
        HandleEvents();
        PollTicket();
        _turnClock.Advance(now, _stage == OnlineStage::Game);
    }

    void OnlineClient::Update() {
        Update(_clock ? _clock() : std::chrono::steady_clock::now());
    }

    void OnlineClient::HandleEvents() {
        _events.clear();
        _client.DrainEvents(_events);
        for (const RoomClientEvent& event : _events) {
            if (!Handle(event)) {
                break;
            }
        }
        Settle();
    }

    bool OnlineClient::Handle(const RoomClientEvent& event) {
        switch (event.kind) {
            case RoomClientEventKind::Connected:
                break;
            case RoomClientEventKind::Joined:
                OnJoined();
                break;
            case RoomClientEventKind::Resumed:
                OnResumed();
                break;
            case RoomClientEventKind::LobbyChanged:
                _lobbyDirty = true;
                break;
            case RoomClientEventKind::ViewChanged:
                return OnView();
            case RoomClientEventKind::Error:
                OnError(event);
                break;
            case RoomClientEventKind::Left:
                OnLeft(event);
                break;
            case RoomClientEventKind::ConnectionLost:
                // The state says the rest: Reconnecting when the client will retry, a Closed follows when not
                break;
            case RoomClientEventKind::Closed:
                OnClosed(event);
                break;
            case RoomClientEventKind::RoomList:
                OnRoomList();
                break;
            case RoomClientEventKind::RecordChanged:
                OnRecord();
                break;
            case RoomClientEventKind::AccountDeleted:
                // No command of this model deletes an account
                break;
        }
        return true;
    }

    void OnlineClient::OnJoined() {
        _requesting = false;
        _sentTicket = false;
        EndBrowsing();
        ForgetView();
        KeepSession(_client.GetSession());
        OnEnteredRoom();
        Bump();
    }

    void OnlineClient::OnResumed() {
        _requesting = false;
        // The table and the lobby of before stay until the new ones come; the token is the same
        KeepSession(_client.GetSession());
        OnEnteredRoom();
        Bump();
    }

    void OnlineClient::OnEnteredRoom() {
        _unrated = _tickets->HasPage() && !_client.HasAccount();
        if (_client.HasAccount()) {
            // After a return too: the match may have been rated meanwhile. A connection that is gone again asks on the next return
            static_cast<void>(_client.RequestRecord(_client.GetSession().url, kSeatedGameName));
        }
    }

    void OnlineClient::OnRecord() {
        const RecordMessage& message = _client.GetRecord();
        if (StringView(message.game) != kSeatedGameName) {
            return;
        }
        const Optional<RatingRecord> record = ReadRatingRecord(message.record.data);
        if (record != _ownRecord) {
            _ownRecord = record;
            Bump();
        }
        if (record && IsRecordOfTable(*record) && record != _matchRating) {
            _matchRating = record;
            Bump();
        }
    }

    bool OnlineClient::IsRecordOfTable(const RatingRecord& record) const {
        if (!_hasTable || _table.phase != SessionPhase::MatchOver) {
            return false;
        }
        for (size_t seat = 0; seat < _table.seats.size(); ++seat) {
            if (_table.seats[seat].score != record.lastScores[seat]) {
                return false;
            }
        }
        return true;
    }

    bool OnlineClient::OnView() {
        if (!_client.HasView()) {
            return true;
        }
        // The deadline is the envelope's, so it holds for a view that does not read too
        _turnClock.OnView(_frameTime, _client.GetTurnDeadline());
        const bool viewParsed = _viewTape.Parse(_client.GetViewText()).has_value();
        const JsonView view(_viewTape, 0);
        if (viewParsed && (!view.IsObject() || view.Size() == 0)) {
            // The room says `view {}` while nobody has started the game: there is no table yet
            return true;
        }
        std::expected<void, OnlineViewError> read;
        if (!viewParsed || !_actionsTape.Parse(_client.GetActionsText())) {
            read = std::unexpected(OnlineViewError{OnlineViewErrorKind::Malformed, viewParsed ? "actions: not JSON" : "view: not JSON"});
        } else {
            read = ReadOnlineView(view, JsonView(_actionsTape, 0), _table, _scratch);
        }
        if (read) {
            _hasTable = true;
            _tableIsLatest = true;
            if (_matchRating && !IsRecordOfTable(*_matchRating)) {
                _matchRating.reset();
            }
            Bump();
            return true;
        }
        if (read.error().kind != OnlineViewErrorKind::Malformed) {
            // Reconnecting would give the same answer
            SetNotice(read.error().kind == OnlineViewErrorKind::Rules ? kOnlineRulesKey : kOnlineViewFormatKey);
            ForgetSession();
            CloseConnection();
            ForgetView();
            return false;
        }
        LOG_WARNING("Online: a view was not read: {}", read.error().text.c_str());
        _tableIsLatest = false;
        SetNotice(kOnlineBadViewKey);
        return true;
    }

    void OnlineClient::OnError(const RoomClientEvent& event) {
        if (event.ref == RoomMessageTypes::kListRooms) {
            // A refused list is no answer to a join: the connection and the last list stay
            _rooms.pending = false;
            SetNoticeForCode(event.code);
            return;
        }
        if (event.code == RoomErrors::kStaleAction) {
            _turnClock.OnStale();
        }
        // The connection of a refused request stays open and serves the same one again; the notice says that no rating will move
        if (_sentTicket && IsRefusedTicket(event) && _client.GetState() == RoomClientState::Connected && SendEntry({})) {
            SetNoticeForCode(event.code);
            return;
        }
        // The client counts any error as the answer to a request that waits for `joined`
        _requesting = false;
        _sentTicket = false;
        if (!IsSilentOnlineCode(event.code)) {
            SetNoticeForCode(event.code);
        }
        if (_joiningListed) {
            // The room may be gone or full: the player gets the notice and a fresh list on the same connection
            _joiningListed = false;
            if (_browsing && !AskForRooms(_browseUrl)) {
                EndBrowsing();
            }
        }
    }

    void OnlineClient::OnRoomList() {
        if (!_browsing) {
            return;
        }
        const RoomListMessage& list = _client.GetRoomList();
        size_t count = 0;
        _rooms.rooms.resize(list.rooms.size());
        for (const RoomListing& listing : list.rooms) {
            if (listing.started) {
                continue;
            }
            OnlineListedRoom& room = _rooms.rooms[count++];
            room.code = listing.room;
            room.host = listing.host;
            room.free = std::max(0, listing.seats - listing.taken);
            room.hands.reset();
            room.level.reset();
            const RoomOptions options = ReadRoomOptions(listing.options);
            room.hintsAllowed = options.hintsAllowed;
            room.hands = options.hands;
            room.level = options.level;
            room.rules = options.rules;
            room.turnLimitSeconds = WholeSecondsUp(listing.turnLimit);
        }
        _rooms.rooms.resize(count);
        _rooms.loaded = true;
        _rooms.pending = false;
        _rooms.more = list.more;
        Bump();
    }

    OnlineClient::RoomOptions OnlineClient::ReadRoomOptions(StringView text) {
        RoomOptions options;
        if (!_optionsTape.Parse(text)) {
            return options;
        }
        const JsonView object(_optionsTape, 0);
        options.hintsAllowed = GetParamBool(object, kHintsAllowedKey);
        if (const Optional<int64_t> number = GetParamInt(object, kLevelOptionKey)) {
            if (const Optional<ComputerLevel> level = LevelOf(*number)) {
                options.level = LevelNumber(*level);
            }
        }
        if (const Optional<int64_t> code = GetParamInt(object, kRulesCodeKey)) {
            options.rules = RulesNameOfCode(*code);
        }
        // After the rules, which say how many hands a match of each length has; a room that does not say them counts as the classic
        const RulePreset* preset = FindRulePreset(options.rules.empty() ? kClassicRulesName : options.rules);
        if (const Optional<int64_t> hands = GetParamInt(object, kHandsOptionKey); hands && preset != nullptr && MatchLengthOf(preset->rules, *hands)) {
            options.hands = static_cast<int>(*hands);
        }
        return options;
    }

    void OnlineClient::OnLeft(const RoomClientEvent& event) {
        _requesting = false;
        ForgetHosted();
        ForgetView();
        ForgetSession();
        if (event.code == RoomClientCloseReasons::kReplaced) {
            // The server closes next, and that close carries the notice
            _awaitingClose = true;
        } else if (event.code != kLeftReasonLeft) {
            SetNoticeForCode(event.code);
        }
    }

    void OnlineClient::OnClosed(const RoomClientEvent& event) {
        _requesting = false;
        ForgetEntry();
        EndBrowsing();
        ForgetHosted();
        _awaitingClose = false;
        ForgetView();
        if (EndsTheSession(event.code)) {
            ForgetSession();
        }
        if (event.code.empty() && event.message == OnlineCodes::kIdle) {
            // An ordinary close (1000) whose reason is the server's: a connection in no room that was left alone
            SetNoticeForCode(OnlineCodes::kIdle);
        } else if (event.code.empty()) {
            // A connection that did not open, or that the server ended without a reason
            SetNoticeForCode(RoomClientErrors::kConnectFailed);
        } else {
            SetNoticeForCode(event.code);
        }
    }

    // ---- Keeping the model up to date ---------------------------------------------------------------------------------------------

    void OnlineClient::Settle() {
        if (_client.GetState() == RoomClientState::Connected && !_requesting && !_awaitingTicket && !_awaitingClose && !_browsing) {
            // After a refused request or a `left`: left open, the server would close it later with a notice nobody asked for
            CloseConnection();
        }
        SyncLobby();
        SyncStage();
    }

    void OnlineClient::SyncLobby() {
        const bool seatMoved = _client.GetSeat() != _lobbySeat || _client.IsHost() != _lobbyHost;
        if (_lobbyDirty || seatMoved) {
            RebuildLobby();
        }
    }

    void OnlineClient::RebuildLobby() {
        _lobbyDirty = false;
        _lobbySeat = _client.GetSeat();
        _lobbyHost = _client.IsHost();

        const LobbySnapshot& source = _client.GetLobby();
        _lobby.room = source.room;
        _lobby.phase = source.phase;
        _lobby.humans = 0;
        for (OnlineLobbySeat& seat : _lobby.seats) {
            seat.kind = BECore::SeatKind::Empty;
            seat.name.clear();
            seat.connected = false;
            seat.mine = false;
            seat.host = false;
            seat.away = false;
            seat.rating.reset();
        }
        for (const LobbySeat& from : source.seats) {
            if (from.seat < 0 || from.seat >= kSeatCount) {
                continue;
            }
            OnlineLobbySeat& seat = _lobby.seats[static_cast<size_t>(from.seat)];
            const bool human = from.kind == BECore::SeatKind::Human;
            seat.kind = from.kind;
            if (human) {
                seat.name = from.name;
                ++_lobby.humans;
            }
            seat.connected = human && from.connected;
            seat.mine = from.seat == _lobbySeat;
            seat.host = from.seat == source.hostSeat;
            seat.away = human && !from.connected;
            if (human && from.number && *from.number >= kMinRating && *from.number <= kMaxRating) {
                seat.rating = static_cast<int>(*from.number);
            }
        }
        _lobby.canStart = _lobbyHost && source.phase == RoomPhase::Lobby;
        const RoomOptions options = ReadRoomOptions(source.options);
        _lobby.hintsAllowed = options.hintsAllowed;
        _lobby.rules = options.rules;
        _lobby.turnLimitSeconds = WholeSecondsUp(source.turnLimit);
        Bump();
    }

    OnlineStage OnlineClient::ComputeStage() const {
        if (_awaitingTicket) {
            return OnlineStage::Connecting;
        }
        switch (_client.GetState()) {
            case RoomClientState::Disconnected:
                return OnlineStage::Idle;
            case RoomClientState::Connecting:
                return _browsing && !_requesting ? OnlineStage::Browsing : OnlineStage::Connecting;
            case RoomClientState::Connected:
                if (_requesting) {
                    return OnlineStage::Connecting;
                }
                return _browsing ? OnlineStage::Browsing : OnlineStage::Idle;
            case RoomClientState::InRoom:
                return _hasTable ? OnlineStage::Game : OnlineStage::Lobby;
            case RoomClientState::Reconnecting:
                return OnlineStage::Reconnecting;
        }
        return OnlineStage::Idle;
    }

    void OnlineClient::SyncStage() {
        const OnlineStage stage = ComputeStage();
        if (stage != _stage) {
            _stage = stage;
            Bump();
        }
    }

    void OnlineClient::CloseConnection() {
        _client.Disconnect();
        _discarded.clear();
        _client.DrainEvents(_discarded);
        _discarded.clear();
    }

    void OnlineClient::ForgetView() {
        _hasTable = false;
        _tableIsLatest = false;
        _lobby = OnlineLobby();
        _lobbyDirty = false;
        _lobbySeat = -1;
        _lobbyHost = false;
        _turnClock.Reset();
        _ownRecord.reset();
        _matchRating.reset();
        _unrated = false;
        Bump();
    }

    void OnlineClient::ForgetHosted() {
        if (_hosted) {
            _hosted.reset();
            Bump();
        }
    }

    void OnlineClient::EndBrowsing() {
        const bool somethingToForget = _browsing || _joiningListed || _rooms.loaded || _rooms.pending || _rooms.more || !_rooms.rooms.empty();
        _browsing = false;
        _joiningListed = false;
        _browseUrl.clear();
        _rooms.loaded = false;
        _rooms.pending = false;
        _rooms.more = false;
        _rooms.rooms.clear();
        if (somethingToForget) {
            Bump();
        }
    }

    void OnlineClient::KeepSession(const RoomSession& session) {
        if (_kept.url == session.url && _kept.room == session.room && _kept.token == session.token) {
            return;
        }
        _kept = session;
        ++_sessionRevision;
        Bump();
    }

    void OnlineClient::ForgetSession() {
        if (_kept.url.empty() && _kept.room.empty() && _kept.token.empty()) {
            return;
        }
        _kept = RoomSession();
        ++_sessionRevision;
        Bump();
    }

    void OnlineClient::SetNotice(StringView key, StringView arg) {
        _notice.key = key;
        _notice.arg.assign(arg.data(), arg.size());
        ++_notice.serial;
        Bump();
    }

    void OnlineClient::SetNoticeForCode(StringView code) {
        const StringView key = OnlineErrorKey(code);
        if (key == kOnlineUnknownKey) {
            SetNotice(key, SafeArg(code));
        } else {
            SetNotice(key);
        }
    }

    void OnlineClient::Bump() {
        ++_version;
    }

}  // namespace BECore::Mahjong
