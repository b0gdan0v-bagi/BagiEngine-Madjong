#pragma once

#include <BECore/Control/JsonTape.h>
#include <BECore/Utils/MoveOnlyFunction.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Online/OnlineTable.h>
#include <Mahjong/Online/OnlineTickets.h>
#include <Mahjong/Online/OnlineTurnClock.h>
#include <Mahjong/Online/RatingRecord.h>
#include <RoomClient/RoomClient.h>

namespace BECore::Mahjong {

    /// Where the player is in the life of an online game; the screens and the table switch on it.
    CORE_ENUM(OnlineStage, uint8_t,
              Idle,  // also after a request that was answered with an error
              Connecting,
              Lobby,         // no good view yet
              Game,          // `Table()` is readable
              Reconnecting,  // also while `Resume` is under way; the lobby and the table stay readable, frozen
              Browsing       // a connection that lists the open rooms: no room to show
    )

    /// What the host asks of the game when the room is made (`create_room options`, read by `MahjongSeatedGame::Start`).
    struct OnlineRoomOptions {
        /// The length of the match as its default number, `kShortMatchHands` or `kFullMatchHands`; the room is asked for the hands the
        /// rules make of that length (`MatchHandsOf`).
        int hands = kFullMatchHands;
        /// The level of every computer seat, `kMinLevel` .. `kMaxLevel`.
        int level = LevelNumber(kDefaultLevel);
        /// The host decides for the whole room.
        bool hintsAllowed = false;
        /// Listed for `Browse`; false: joined by its code only.
        bool isPublic = false;
        /// The name of the rule preset the room plays (`Rules/RulePresets.h`), empty for the classic as in `MahjongSettings::rulesName`.
        PoolString rules;
        /// The turn limit asked for the room, one of `kTurnLimitChoices` (`OnlineWire.h`); 0 asks for none, never for the server's own.
        int turnLimitSeconds = 0;
    };

    /// One open room of a list the server sent. A fact the listing does not carry is none.
    struct OnlineListedRoom {
        String code;
        /// The host's name (UTF-8, as the server kept it): untrusted text, shown as given and never used as a format.
        String host;
        /// Seats a person can still take.
        int free = 0;
        Optional<int> hands;
        Optional<int> level;
        Optional<bool> hintsAllowed;
        /// The name of the rule preset, a static text (`OnlineWire.h`); empty when the listing does not say.
        StringView rules;
        /// The room's turn limit in whole seconds, rounded up (a server's own limit may be any value); 0 is none.
        int turnLimitSeconds = 0;
    };

    /// The last list of open rooms, for the `Rooms` page.
    struct OnlineRoomList {
        /// An answer has come since `Browse` started this connection (a re-asked list keeps the old rooms until the new answer).
        bool loaded = false;
        /// Asked for, and neither an answer nor a refusal has come.
        bool pending = false;
        /// The server cut the list at its cap.
        bool more = false;
        Vector<OnlineListedRoom> rooms;
    };

    /// One seat of the lobby, copied so that a screen reads no `RoomClient`.
    struct OnlineLobbySeat {
        BECore::SeatKind kind = BECore::SeatKind::Empty;
        /// A person's name (UTF-8, as the server kept it); empty for the other kinds.
        String name;
        bool connected = false;
        bool mine = false;
        bool host = false;
        /// A person whose connection is down: the room holds the seat for a while.
        bool away = false;
        /// The rating the room shows for a person's account; none for a guest, an account the server has no record of, and a number that
        /// cannot be a rating.
        Optional<int> rating;
    };

    struct OnlineLobby {
        /// The code of the room; empty when there is no lobby to show.
        String room;
        RoomPhase phase = RoomPhase::Lobby;
        Array<OnlineLobbySeat, kSeatCount> seats;
        /// This client is the host of a room that has not started.
        bool canStart = false;
        int humans = 0;
        /// From the public options of the lobby; none when it does not say (an older server).
        Optional<bool> hintsAllowed;
        /// The name of the rule preset from the same options, a static text; empty when the lobby does not say.
        StringView rules;
        /// The turn limit the room runs, as in `OnlineListedRoom`.
        int turnLimitSeconds = 0;
    };

    /// One thing for a screen to say: a key of `config/UIStrings.xml` (`OnlineWords.h`), the code for the one key that names it, and a
    /// serial so a screen shows each notice once (0: none yet).
    struct OnlineNotice {
        StringView key;
        String arg;
        uint32_t serial = 0;
    };

    /// What `OnlineClient::Update()` reads as the time of the frame: a test's own clock. A small capture stays in the inline buffer.
    using OnlineClock = MoveOnlyFunction<RoomTime()>;

    /**
     * @brief The model of an online game over one `RoomClient`: the screens read it and send commands, nothing here draws.
     *
     * A component calls `Update()` once per frame and redraws when `Version()` moved. A command that cannot be sent makes a notice; a
     * server's refusal comes later, from `Update()`. The model keeps no game: `Table()` is the last good view, and `Act(i)` sends the
     * server's own i-th action (a client reads `actions`, not `turn.yourTurn`). Rules and reasons: `src/Mahjong/Online/CLAUDE.md`
     * ("The client model").
     *
     * Not copyable, one thread.
     */
    class OnlineClient {
    public:
        /// @p tickets says who the player is to a room server; empty takes the page's (`MakePageTickets`).
        explicit OnlineClient(RoomClientSettings settings = {}, UniquePtr<IOnlineTickets> tickets = {});
        ~OnlineClient();

        OnlineClient(const OnlineClient&) = delete;
        OnlineClient& operator=(const OnlineClient&) = delete;

        // ---- Commands ----
        //
        // Where the build has a page, `Host`, `Join` and `JoinListed` first ask it for an account ticket and go out with it from a later
        // `Update()`: true then says that the command was taken, and a refusal to send it comes as a notice. `Leave`, `Disconnect` and any
        // other of these commands, `Browse` and `Resume` give a waiting one up.

        /// Creates a room on the server at @p url. Wrong @p options or a name the server would refuse: a notice and no connection.
        bool Host(StringView url, StringView name, const OnlineRoomOptions& options = {});
        /// Enters the room @p code (any case). A code that cannot be one is `unknown_room` at once; a bad name is `bad_name`.
        bool Join(StringView url, StringView code, StringView name);
        /// Starts browsing the open rooms of @p url (from `Idle`: opens a connection) or asks again on the open one (from `Browsing`; nothing
        /// while an ask is unanswered); any other stage gets the `wrong_state` notice. The model never polls: a screen presses Refresh.
        bool Browse(StringView url);
        /// `Join` of a listed code on the connection that lists. A refusal keeps that connection, makes its notice and asks the list again,
        /// so the player is back on a list without the gone room.
        bool JoinListed(StringView url, StringView code, StringView name);
        /// Comes back into the room of a session that an earlier run kept; `invalid_session` for one that cannot be a room and a token.
        bool Resume(const RoomSession& session);
        /// Asks for a seat, in the lobby only (no notice elsewhere).
        bool ChooseSeat(int seat);
        /// The host starts the game, in the lobby only.
        bool Start();
        /// Sends `Table().actions[index]` as the server listed it, stamped with the version of the view. Only in `Game`, and not after a
        /// view that was not read until a good one comes (the screen shows an older table than the client holds): no notice then, so a
        /// click during a reconnect does nothing. Never resent: a `stale_action` is silent and the fresh view follows.
        bool Act(size_t index);
        /// Leaves the room and forgets the session; the model closes the connection once the server answered. While `Browsing` it ends the
        /// browsing and closes the connection.
        bool Leave();
        /// Closes the connection and keeps the session; the room, lobby and table are forgotten. No notice.
        void Disconnect();

        // ---- Frame ----

        /// Once per frame. Allocates nothing when nothing came.
        void Update(RoomTime now);
        /// `Update` at the time of the clock of `SetClock`, `steady_clock` when none is set.
        void Update();
        /// For a test that moves time by hand; the game never sets one.
        void SetClock(OnlineClock clock) {
            _clock = eastl::move(clock);
        }

        // ---- State ----

        [[nodiscard]] OnlineStage Stage() const {
            return _stage;
        }

        /// Grows when the stage, the lobby, the table, the notice, the session to keep or one of `OwnRecord()`, `MatchRating()` and
        /// `PlaysUnrated()` changes: a component redraws on a moved version only.
        [[nodiscard]] uint64_t Version() const {
            return _version;
        }

        [[nodiscard]] const OnlineLobby& Lobby() const {
            return _lobby;
        }

        /// Whether `Table()` holds a view: the last good one, kept through a reconnect and a bad view.
        [[nodiscard]] bool HasTable() const {
            return _hasTable;
        }

        [[nodiscard]] const OnlineTable& Table() const {
            return _table;
        }

        /// The record of the account of this player's seat as the server last sent it in this room; none without a room or an account, before
        /// the answer, and for an account with no rated match.
        [[nodiscard]] const Optional<RatingRecord>& OwnRecord() const {
            return _ownRecord;
        }

        /// The record that rated the match on `Table()` (the rating and its change); none until it has come. Such a record arrives after
        /// the last view of the match.
        [[nodiscard]] const Optional<RatingRecord>& MatchRating() const {
            return _matchRating;
        }

        /// This player's seat has no account although the build has a page to sign in on (no ticket, or one the server did not take):
        /// the matches of this seat change no rating.
        [[nodiscard]] bool PlaysUnrated() const {
            return _unrated;
        }

        /// This seat's turn time as of the last `Update`. What it says moves its own version only, never `Version()`: a second that
        /// passes changes no table.
        [[nodiscard]] const OnlineTurnClock& TurnClock() const {
            return _turnClock;
        }

        /// The latest notice; `serial` 0 before the first.
        [[nodiscard]] const OnlineNotice& Notice() const {
            return _notice;
        }

        /// The session to `Resume` later; invalid when there is none. The token is a secret: never log or show it.
        [[nodiscard]] const RoomSession& SessionToKeep() const {
            return _kept;
        }

        /// Grows when `SessionToKeep()` should be saved (a new one) or erased (forgotten).
        [[nodiscard]] uint32_t SessionRevision() const {
            return _sessionRevision;
        }

        [[nodiscard]] const String& Room() const {
            return _client.GetRoom();
        }

        [[nodiscard]] int Seat() const {
            return _client.GetSeat();
        }

        [[nodiscard]] bool IsHost() const {
            return _client.IsHost();
        }

        /// Whether the lobby of a room that has not started shows @p seat free to take.
        [[nodiscard]] bool CanChoose(int seat) const;

        /// What this client asked for when it made the room it is in; null for a joined or resumed room and once the room is left or gone
        /// (the lobby does not carry the options, so only the host can say them).
        [[nodiscard]] const OnlineRoomOptions* HostedOptions() const {
            return _hosted ? &*_hosted : nullptr;
        }

        /// The open rooms of the last answer; empty outside `Browsing`. `Version()` moves when an answer refills it.
        [[nodiscard]] const OnlineRoomList& Rooms() const {
            return _rooms;
        }

        /// For what the model does not copy (the texts of the view and the actions).
        [[nodiscard]] const RoomClient& Client() const {
            return _client;
        }

    private:
        /// A `Host` or a join as the player asked for it: kept while it waits for its ticket and until the server answered, since a
        /// refused ticket sends it once more.
        struct EntryRequest {
            /// Of a `Host`; none for a join.
            Optional<OnlineRoomOptions> host;
            String url;
            /// Sanitized
            String name;
            /// Of a join
            String code;
            /// A join of a code from the list of open rooms
            bool listed = false;
        };

        void HandleEvents();
        /// False when the model closed the connection: what is queued behind belongs to it.
        bool Handle(const RoomClientEvent& event);
        void OnJoined();
        void OnResumed();
        bool OnView();
        void OnError(const RoomClientEvent& event);
        void OnLeft(const RoomClientEvent& event);
        void OnRoomList();
        void OnRecord();
        void OnClosed(const RoomClientEvent& event);
        /// After `joined`, of a return too.
        void OnEnteredRoom();
        /// Whether `Table()` is the finished match that @p record rated.
        [[nodiscard]] bool IsRecordOfTable(const RatingRecord& record) const;

        /// What the public options of a room (the text a listing or the lobby carries) say; a member that is missing, of another type or
        /// out of range is none, so an older or a hostile server reads as "does not say".
        struct RoomOptions {
            Optional<bool> hintsAllowed;
            Optional<int> hands;
            Optional<int> level;
            /// Empty for none
            StringView rules;
        };
        RoomOptions ReadRoomOptions(StringView text);
        /// Closes a connection that has no room and no request, and brings the lobby and the stage up to date.
        void Settle();
        void SyncLobby();
        void SyncStage();
        void RebuildLobby();
        [[nodiscard]] OnlineStage ComputeStage() const;

        /// Drops the `Closed` the close queues: the model asked for it, so it has nothing to say.
        void CloseConnection();
        void ForgetView();
        void ForgetHosted();
        /// The connection is the caller's to close, or `Settle()`'s.
        void EndBrowsing();
        std::expected<void, ControlError> AskForRooms(StringView url);
        bool SubmitJoin(StringView url, StringView code, StringView name, bool listed);
        /// Takes `Host`, `Join` or `JoinListed`: sends it at once, or holds it until its ticket has come.
        bool SubmitEntry(EntryRequest&& entry);
        /// Whether the client is in a state to send a request for a room on the server at @p url.
        [[nodiscard]] bool CanSendEntry(StringView url) const;
        /// Sends `_entry`; an empty @p ticket enters as a guest. A refusal to send makes its notice.
        bool SendEntry(StringView ticket);
        /// What a command that was taken ends, whether it went out or waits.
        void AcceptEntry();
        void PollTicket();
        /// Gives up a command that waits for its ticket; the ticket of a late answer is never used.
        void DropHeldEntry();
        /// No request of `_entry` is to be sent (again) any more.
        void ForgetEntry();
        void KeepSession(const RoomSession& session);
        void ForgetSession();
        void SetNotice(StringView key, StringView arg = {});
        void SetNoticeForCode(StringView code);
        /// Turns an immediate refusal of a command into a notice; true when the command was sent.
        bool Report(const std::expected<void, ControlError>& result);
        void Bump();

        RoomClient _client;
        UniquePtr<IOnlineTickets> _tickets;
        OnlineClock _clock;
        /// Members, so a frame keeps their capacity.
        Vector<RoomClientEvent> _events;
        Vector<RoomClientEvent> _discarded;
        OnlineTable _table;
        OnlineTable _scratch;
        /// Kept so that a read allocates nothing in the steady state; each borrows the text of the client only while a call reads it.
        JsonTape _viewTape;
        JsonTape _actionsTape;
        JsonTape _optionsTape;
        bool _hasTable = false;
        /// `_table` is the latest view of the client: false after a view that was not read, until the next good one.
        bool _tableIsLatest = false;
        OnlineLobby _lobby;
        Optional<OnlineRoomOptions> _hosted;
        bool _lobbyDirty = false;
        int _lobbySeat = -1;
        bool _lobbyHost = false;
        OnlineStage _stage = OnlineStage::Idle;
        OnlineTurnClock _turnClock;
        /// The time of the running `Update`.
        RoomTime _frameTime;
        uint64_t _version = 0;
        OnlineNotice _notice;
        RoomSession _kept;
        uint32_t _sessionRevision = 0;
        /// A Host / Join waits for `joined` or an error.
        bool _requesting = false;
        EntryRequest _entry;
        /// `_entry` waits for its ticket: nothing is sent yet
        bool _awaitingTicket = false;
        /// The request in flight carries a ticket
        bool _sentTicket = false;
        Optional<RatingRecord> _ownRecord;
        Optional<RatingRecord> _matchRating;
        bool _unrated = false;
        /// `Settle()` keeps the connection open for listing; `ComputeStage()` says `Browsing` while it has no request.
        bool _browsing = false;
        String _browseUrl;
        /// The join that waits for `joined` is of a listed code: an error asks the list again.
        bool _joiningListed = false;
        OnlineRoomList _rooms;
        /// `left {replaced}` came: the server's close follows and carries the notice.
        bool _awaitingClose = false;
    };

}  // namespace BECore::Mahjong
