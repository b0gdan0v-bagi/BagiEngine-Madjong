#pragma once

#include <BECore/Control/ControlTypes.h>
#include <BECore/UI/UIStrings.h>
#include <Mahjong/Online/RatingRecord.h>
#include <RoomClient/RoomClient.h>
#include <Rooms/RoomErrors.h>
#include <Rooms/RoomTypes.h>

namespace BECore::Mahjong {

    /// Codes the client can meet beyond those of `RoomErrors`, `RoomClientErrors` and `RoomClientCloseReasons`.
    namespace OnlineCodes {
        inline constexpr StringView kTooManyFailedJoins = "too_many_failed_joins";
        inline constexpr StringView kServerFull = "server_full";
        /// The server closes a connection in no room that sent nothing it counts (a `ping` is none) for its idle time: a list left on screen.
        inline constexpr StringView kIdle = "idle";
        /// Reasons of a `left` that the room itself sends.
        inline constexpr StringView kRoomClosed = "room_closed";
        inline constexpr StringView kRoomFinished = "room_finished";
    }  // namespace OnlineCodes

    /// Where the player can do nothing different, several codes share a key of `config/UIStrings.xml`.
    struct OnlineCodeWord {
        StringView code;
        StringView key;
    };

    /// For a code the table does not list (a newer server): the only `online.error.*` text with a placeholder, `{code}`.
    inline constexpr StringView kOnlineUnknownKey = "online.error.unknown";

    /// A code that the server or the client gains later is added here, with its words in both languages.
    inline constexpr OnlineCodeWord kKnownOnlineCodes[] = {
        // the room protocol (`RoomErrors`)
        {RoomErrors::kBadMessage, "online.error.server"},
        {RoomErrors::kUnsupportedVersion, "online.error.viewFormat"},
        {RoomErrors::kMessageTooLarge, "online.error.server"},
        {RoomErrors::kRateLimited, "online.error.rateLimited"},
        {RoomErrors::kUnknownGame, "online.error.server"},
        {RoomErrors::kUnknownRoom, "online.error.unknownRoom"},
        {RoomErrors::kRoomFull, "online.error.roomFull"},
        {RoomErrors::kNotInRoom, "online.error.notNow"},
        {RoomErrors::kAlreadyInRoom, "online.error.notNow"},
        {RoomErrors::kNotHost, "online.error.notHost"},
        {RoomErrors::kGameStarted, "online.error.gameStarted"},
        {RoomErrors::kNotStarted, "online.error.notNow"},
        {RoomErrors::kSeatTaken, "online.error.seatTaken"},
        {RoomErrors::kInvalidSeat, "online.error.notNow"},
        {RoomErrors::kStaleAction, "online.error.notNow"},
        {RoomErrors::kIllegalAction, "online.error.notNow"},
        {RoomErrors::kNotYourTurn, "online.error.notNow"},
        {RoomErrors::kBadName, "online.error.badName"},
        {RoomErrors::kBadToken, "online.error.roomGone"},
        {RoomErrors::kTooManyRooms, "online.error.busy"},
        {RoomErrors::kTurnLimitRefused, "online.error.turnLimit"},
        {RoomErrors::kInternalError, "online.error.server"},
        // accounts and ratings
        {RoomErrors::kBadTicket, "online.error.ticket"},
        {RoomErrors::kTicketExpired, "online.error.ticket"},
        {RoomErrors::kTicketUsed, "online.error.ticket"},
        {RoomErrors::kAccountInRoom, "online.error.accountInRoom"},
        {RoomErrors::kNoRecords, "online.error.noRecords"},
        {RoomErrors::kNoAccount, "online.error.noAccount"},
        {RoomErrors::kStorageUnavailable, "online.error.storage"},
        // the game
        {ControlErrors::kInvalidParams, "online.error.server"},
        // the commands of the client (`RoomClientErrors`)
        {RoomClientErrors::kWrongState, "online.error.notNow"},
        {RoomClientErrors::kTransportUnavailable, "online.error.connectFailed"},
        {RoomClientErrors::kConnectFailed, "online.error.connectFailed"},
        {RoomClientErrors::kBadServerMessage, "online.error.server"},
        {RoomClientErrors::kInvalidSession, "online.error.roomGone"},
        // why a connection ended for good (`RoomClientCloseReasons`; `rate_limited` is a server code above)
        {RoomClientCloseReasons::kRoomGone, "online.error.roomGone"},
        {RoomClientCloseReasons::kReplaced, "online.error.replaced"},
        {RoomClientCloseReasons::kGaveUp, "online.error.roomGone"},
        {RoomClientCloseReasons::kConnectTimeout, "online.error.noAnswer"},
        {OnlineCodes::kTooManyFailedJoins, "online.error.rateLimited"},
        {OnlineCodes::kServerFull, "online.error.busy"},
        {OnlineCodes::kIdle, "online.error.idle"},
        // why the room let the player go (`left`)
        {OnlineCodes::kRoomClosed, "online.error.roomGone"},
        {OnlineCodes::kRoomFinished, "online.error.roomGone"},
    };

    /// The key that says @p code; `online.error.unknown` for a code that is not in `kKnownOnlineCodes`.
    [[nodiscard]] StringView OnlineErrorKey(StringView code);

    /// Whether @p code is shown at all: `stale_action` only is not (the fresh view follows and the table is right again).
    [[nodiscard]] bool IsSilentOnlineCode(StringView code);

    /// For a view the client will not read: another `format` (it needs a newer or an older game), a broken view, and rules it does not
    /// have as the room does.
    inline constexpr StringView kOnlineViewFormatKey = "online.error.viewFormat";
    inline constexpr StringView kOnlineBadViewKey = "online.error.badView";
    inline constexpr StringView kOnlineRulesKey = "online.error.rules";

    inline constexpr StringView kOnlineConnectingKey = "online.status.connecting";
    inline constexpr StringView kOnlineReconnectingKey = "online.status.reconnecting";
    inline constexpr StringView kOnlineBrowsingKey = "online.status.browsing";
    inline constexpr StringView kOnlineNoRoomsKey = "online.rooms.empty";

    /// The host's line about his hints setting; the guest's line is `kOnlineWaitHostKey` with the host's choice when the lobby says it.
    inline constexpr StringView kOnlineLobbyHintsAllowedKey = "online.lobby.hintsAllowed";
    inline constexpr StringView kOnlineWaitHostKey = "online.waitHost";
    inline constexpr StringView kOnlineWaitHostHintsAllowedKey = "online.waitHost.hintsAllowed";
    inline constexpr StringView kOnlineWaitHostHintsOffKey = "online.waitHost.hintsOff";
    inline constexpr StringView kOnlineLobbyHintsOffKey = "online.lobby.hintsOff";
    /// A line of the lobby with the room's rules before it: `{rules}` is the preset's word, `{text}` the line as it reads without.
    inline constexpr StringView kOnlineLobbyRulesKey = "online.lobby.rules";
    /// `kOnlineLobbyRulesKey` for rules under which a room rates nothing (`RatingUnitOf`).
    inline constexpr StringView kOnlineLobbyRulesUnratedKey = "online.lobby.rules.unrated";
    /// The same with the room's turn time before it: `{n}` the seconds, `{text}` the line as it reads without.
    inline constexpr StringView kOnlineLobbyTurnLimitKey = "online.lobby.turnLimit";

    /// The own turn time at the table of a limited room: `{n}` the seconds left.
    inline constexpr StringView kOnlineTimeLeftKey = "online.table.timeLeft";
    inline constexpr StringView kOnlineComputerMovedKey = "online.table.computerMoved";
    /// The ready check's count and one of the two lines above in the one row of the end screen: `{ready}` and `{text}`.
    inline constexpr StringView kOnlineReadyAndKey = "online.table.readyAnd";

    /// The own rating after a rated match of the room: `{rating}` and `{change}`, the change signed.
    inline constexpr StringView kOnlineMatchRatingKey = "online.match.rating";
    /// The line above and the coach's tally in their one row of the standings: `{rating}` and `{tally}`.
    inline constexpr StringView kOnlineMatchRatingAndKey = "online.match.ratingAnd";

    inline constexpr StringView kOnlineCopyKey = "online.copy";
    inline constexpr StringView kOnlineCopiedKey = "online.copied";
    inline constexpr StringView kOnlineCopyFailedKey = "online.copyFailed";
    inline constexpr StringView kOnlinePasteKey = "online.paste";
    /// The notice when a paste did not give a code: the text holds none, the clipboard is empty, the browser refused to be read.
    inline constexpr StringView kOnlinePasteNotCodeKey = "online.paste.notCode";
    inline constexpr StringView kOnlinePasteEmptyKey = "online.paste.empty";
    inline constexpr StringView kOnlinePasteRefusedKey = "online.paste.refused";
    /// The caption under the level of the `Host` form: what a computer of that level is rated.
    inline constexpr StringView kOnlineHostLevelRatingKey = "online.host.levelRating";
    /// The same caption under rules that rate nothing.
    inline constexpr StringView kOnlineHostUnratedKey = "online.host.unrated";

    /// Every fixed key above; a fixed key added above is added here: `MahjongOnlineWords` fails by name when it is not.
    inline constexpr StringView kFixedOnlineKeys[] = {
        kOnlineUnknownKey,       kOnlineViewFormatKey,  kOnlineBadViewKey,           kOnlineRulesKey,           kOnlineConnectingKey,           kOnlineReconnectingKey,
        kOnlineBrowsingKey,      kOnlineNoRoomsKey,     kOnlineLobbyHintsAllowedKey, kOnlineWaitHostKey,        kOnlineWaitHostHintsAllowedKey, kOnlineWaitHostHintsOffKey,
        kOnlineLobbyHintsOffKey, kOnlineLobbyRulesKey,  kOnlineLobbyTurnLimitKey,    kOnlineTimeLeftKey,        kOnlineComputerMovedKey,        kOnlineReadyAndKey,
        kOnlineCopyKey,          kOnlineCopiedKey,      kOnlineCopyFailedKey,        kOnlinePasteKey,           kOnlinePasteNotCodeKey,         kOnlinePasteEmptyKey,
        kOnlinePasteRefusedKey,  kOnlineMatchRatingKey, kOnlineMatchRatingAndKey,    kOnlineHostLevelRatingKey, kOnlineHostUnratedKey,          kOnlineLobbyRulesUnratedKey,
    };

    /// Only `online.error.unknown` has a placeholder, filled with @p arg.
    [[nodiscard]] String OnlineNoticeText(const UIStrings& strings, StringView key, StringView arg = {});

    /// The caption under the level of the form that hosts a room: "Level 3 plays like a rating of 1500" (`ComputerRatingOf`), or that the
    /// match is unrated under the preset @p rules (empty: the classic). Empty for a number that is no level.
    [[nodiscard]] String OnlineLevelRatingText(const UIStrings& strings, int level, StringView rules = {});

    /// @p text, a line of the lobby, with the room's rules and then its turn time before it: @p rules is the preset's name, empty when the
    /// lobby does not say, and said to be unrated where a room rates nothing under it; @p turnLimitSeconds is 0 for a room without a limit.
    /// A part the room has not leaves no trace.
    [[nodiscard]] String OnlineLobbyLine(const UIStrings& strings, StringView rules, int turnLimitSeconds, StringView text);

    /**
     * @brief What a lobby seat says about its occupant: "Empty", "Computer", the name of a person, "{name} (you)", "{name} (away)",
     * "{name} (you, unrated)", and a person's rating after any of the person's texts.
     *
     * @p name is kept as it is (UTF-8, whatever the person typed). @p mine wins over @p away: a client never shows its own seat as away.
     * @param connected only for a person: false is "away".
     * @param rating only for a person; none adds nothing.
     * @param unrated only for the own seat: its player has no account where one can be had (`OnlineClient::PlaysUnrated`).
     */
    [[nodiscard]] String OnlineSeatText(const UIStrings& strings, BECore::SeatKind kind, StringView name, bool mine, bool connected, Optional<int> rating, bool unrated);

    /// The row of the standings that the own rating shares with the coach's tally: @p record is the one that rated the match, none before it
    /// has come and for a seat that is not rated; @p tally is empty without a coach. Empty when there is neither.
    [[nodiscard]] String OnlineMatchOverLine(const UIStrings& strings, const Optional<RatingRecord>& record, StringView tally);

}  // namespace BECore::Mahjong
