#pragma once

#include <BECore/Control/JsonView.h>
#include <BECore/Format/Format.h>
#include <BECore/Rooms/RoomTestTickets.h>
#include <BECore/Types/Types.h>
#include <Common/JsonDoc.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>

namespace BECore::Mahjong::Tests {

    /**
     * @brief The judge of the Mahjong rooms: what a client may know, decided from the text it received.
     *
     * Mahjong tiles have no ids (two copies of "4p" look alike), so the judge cannot look for a tile of another hand by its name. It
     * checks the **schema** instead: only the known keys at the top of a message, in the state, in each `seats[i]`, in a meld and in
     * `result`; the only list of concealed tiles in a playing hand is `view.hand`, it is the seat's own (`view.seat` is the seat of the
     * client) and has the size that `seats[seat].concealedCount` says; the melds of the other seats are all open; there is no `hands`,
     * no wall and no concealed list of another seat; `result` (all four hands) only when the phase is not `playing`; the messages of
     * the other types carry no tile list at all. A `view` may carry `timeLeftMs`, a non-negative integer, and only with actions: a seat
     * with nothing to do has no clock, so nobody learns of another's. A `lobby` and an entry of `rooms` may carry `turnLimitMs`, a
     * positive integer. What the schema cannot see (a neighbour's tiles in the place of the own ones) is held
     * by the equal-views test of `MahjongRoomsTest.cpp`. A `rooms` list (the answer to `list_rooms`) has no tile list and no token either.
     *
     * Of accounts and ratings: a `joined` may say `account` and a human seat of a `lobby` `account` and an integer `number`; a `record`
     * holds nothing beside the game and, for an account that has one, its number and the record of `Online/RatingRecord.h` as `data`;
     * `account_deleted` holds nothing. No text of the server names one of the test accounts or holds a ticket.
     *
     * `tests/rooms_smoke.py` holds the same rule in Python: change both together.
     */

    namespace RoomsJudgeDetail {

        using Offences = Vector<String>;
        using KeySet = Set<String>;

        constexpr int kJudgedSeatCount = 4;
        constexpr int kJudgedRecordFormat = 2;
        /// A server keeps a record of the format before it until the account's next rated match; it has no `matchHalves`
        constexpr int kJudgedRetiredRecordFormat = 1;
        /// What every ticket starts with
        constexpr StringView kJudgedTicketPrefix = "bt1.";

        inline void Offend(Offences& offences, const String& where, const String& what) {
            offences.push_back(Format("{}: {}", where, what));
        }

        /// The object has every key of @p required and no key beyond @p required and @p optional.
        inline bool CheckKeys(JsonView value, const String& where, const KeySet& required, const KeySet& optional, Offences& offences) {
            if (!value.IsObject()) {
                Offend(offences, where, "is not an object");
                return false;
            }
            bool good = true;
            String key;
            for (const JsonMember item : value.Members()) {
                item.key.ReadText(key);
                if (!required.contains(key) && !optional.contains(key)) {
                    Offend(offences, where, Format("has the key '{}' that the schema does not know", key));
                    good = false;
                }
            }
            for (const String& name : required) {
                if (!value.Find(StringView(name.c_str(), name.size()))) {
                    Offend(offences, where, Format("lacks the key '{}'", name));
                    good = false;
                }
            }
            return good;
        }

        inline bool IsListOf(JsonView value, bool (*isItem)(JsonView)) {
            if (!value.IsArray()) {
                return false;
            }
            for (const JsonView item : value.Items()) {
                if (!isItem(item)) {
                    return false;
                }
            }
            return true;
        }

        inline bool IsString(JsonView value) {
            return value.IsString();
        }

        inline bool IsBool(JsonView value) {
            return value.IsBool();
        }

        inline void CheckList(JsonView object, const char* key, bool (*isItem)(JsonView), const char* what, const String& where, Offences& offences) {
            const JsonView list = Member(object, key);
            if (list.IsValid() && !IsListOf(list, isItem)) {
                Offend(offences, Format("{}.{}", where, key), Format("is not a list of {}", what));
            }
        }

        inline void CheckNumber(JsonView object, const char* key, const String& where, Offences& offences) {
            const JsonView number = Member(object, key);
            if (number.IsValid() && !number.IsInteger()) {
                Offend(offences, Format("{}.{}", where, key), "is not an integer");
            }
        }

        inline void CheckMeld(JsonView meld, const String& where, bool mustBeOpen, Offences& offences) {
            if (!CheckKeys(meld, where, {"kind", "tiles", "concealed", "from", "fromDiscard", "claimed"}, {}, offences)) {
                return;
            }
            CheckList(meld, "tiles", IsString, "tiles", where, offences);
            const JsonView concealed = Member(meld, "concealed");
            if (!concealed.IsBool()) {
                Offend(offences, Format("{}.concealed", where), "is not a boolean");
            } else if (mustBeOpen && concealed.AsBool().value_or(false)) {
                Offend(offences, where, "is a concealed meld of another seat");
            }
        }

        inline void CheckMelds(JsonView owner, const String& where, bool mustBeOpen, Offences& offences) {
            const JsonView melds = Member(owner, "melds");
            if (!melds.IsArray()) {
                Offend(offences, Format("{}.melds", where), "is not a list");
                return;
            }
            size_t index = 0;
            for (const JsonView meld : melds.Items()) {
                CheckMeld(meld, Format("{}.melds[{}]", where, index++), mustBeOpen, offences);
            }
        }

        inline bool IsNumber(JsonView value) {
            return value.IsInteger();
        }

        /// A member of a rule that is one boolean per seat.
        inline void CheckSeatFlags(JsonView object, const char* key, const String& where, Offences& offences) {
            const JsonView flags = Member(object, key);
            if (flags.IsValid() && (!IsListOf(flags, IsBool) || flags.Size() != kJudgedSeatCount)) {
                Offend(offences, Format("{}.{}", where, key), "is not four booleans");
            }
        }

        /// The concealed kongs a seat shows where the rules lay them open: concealed kongs alone, as many as it counts.
        inline void CheckShownKongs(JsonView entry, const String& where, Offences& offences) {
            const JsonView kongs = Member(entry, "shownKongs");
            if (!kongs.IsValid()) {
                return;
            }
            const String at = Format("{}.shownKongs", where);
            if (!kongs.IsArray()) {
                Offend(offences, at, "is not a list");
                return;
            }
            size_t index = 0;
            for (const JsonView kong : kongs.Items()) {
                const String item = Format("{}[{}]", at, index++);
                CheckMeld(kong, item, false, offences);
                if (!Member(kong, "kind").TextEquals("kong") || Member(kong, "concealed").AsBool() != true) {
                    Offend(offences, item, "is no concealed kong");
                }
            }
            if (Member(entry, "concealedKongs").AsInt64() != static_cast<int64_t>(index)) {
                Offend(offences, at, "does not have the size that concealedKongs says");
            }
        }

        inline void CheckSeatEntry(JsonView entry, int index, int viewer, Offences& offences) {
            const String where = Format("view.seats[{}]", index);
            if (!CheckKeys(entry, where, {"wind", "score", "concealedCount", "melds", "concealedKongs", "bonus", "discardCount", "calling"}, {"shownKongs"}, offences)) {
                return;
            }
            CheckShownKongs(entry, where, offences);
            CheckMelds(entry, where, index != viewer, offences);
            CheckList(entry, "bonus", IsString, "tiles", where, offences);
            for (const char* key : {"score", "concealedCount", "concealedKongs", "discardCount"}) {
                CheckNumber(entry, key, where, offences);
            }
        }

        inline void CheckResult(JsonView result, Offences& offences) {
            const String where = "view.result";
            if (!CheckKeys(result, where, {"kind", "winner", "winningTile", "source", "from", "loose", "lastLiveTile", "seats", "scores", "deltas"},
                           {"alsoWon", "draw", "nagashi", "stakesLeft", "uraIndicators", "voidedStake", "waiting"}, offences)) {
                return;
            }
            CheckList(result, "alsoWon", IsNumber, "seats", where, offences);
            CheckList(result, "uraIndicators", IsString, "tiles", where, offences);
            CheckSeatFlags(result, "nagashi", where, offences);
            CheckSeatFlags(result, "waiting", where, offences);
            CheckNumber(result, "stakesLeft", where, offences);
            CheckNumber(result, "voidedStake", where, offences);
            if (const JsonView draw = Member(result, "draw"); draw.IsValid() && !draw.IsString()) {
                Offend(offences, "view.result.draw", "is not a string");
            }
            const JsonView seats = Member(result, "seats");
            if (!seats.IsArray() || seats.Size() != kJudgedSeatCount) {
                Offend(offences, Format("{}.seats", where), "is not a list of four");
                return;
            }
            int index = 0;
            for (const JsonView entry : seats.Items()) {
                const String at = Format("{}.seats[{}]", where, index++);
                if (!CheckKeys(entry, at, {"concealed", "melds", "bonus", "breakdown"}, {}, offences)) {
                    continue;
                }
                CheckList(entry, "concealed", IsString, "tiles", at, offences);
                CheckList(entry, "bonus", IsString, "tiles", at, offences);
                CheckMelds(entry, at, false, offences);
                CheckKeys(Member(entry, "breakdown"), Format("{}.breakdown", at), {"won", "lines", "points", "doubles", "raw", "score", "limitHand"}, {}, offences);
            }
        }

        inline void CheckState(JsonView state, int seat, Offences& offences) {
            const String where = "view";
            if (!CheckKeys(
                    state, where,
                    {"phase", "seat", "seatWind", "roundWind", "east", "hand", "turn", "seats", "discards", "wall", "handsPlayed", "handsTotal", "version", "ready", "format", "hintsAllowed", "rules"},
                    {"result", "doraIndicators", "furiten", "honba", "tableStakes"}, offences)) {
                return;
            }
            String phaseName;
            Member(state, "phase").ReadText(phaseName);
            const bool playing = phaseName == "playing";
            const bool known = playing || phaseName == "hand_over" || phaseName == "match_over";
            if (!known) {
                Offend(offences, "view.phase", "is not playing, hand_over or match_over");
            }
            if (playing && Member(state, "result").IsValid()) {
                Offend(offences, "view.result", "is sent while the hand is played (it shows all four hands)");
            }
            const JsonView seatOfView = Member(state, "seat");
            if (!seatOfView.IsInteger() || seatOfView.AsInt64() != seat) {
                Offend(offences, "view.seat", "is not the seat of the client");
            }
            for (const char* key : {"wall", "east", "handsPlayed", "handsTotal", "version", "format"}) {
                CheckNumber(state, key, where, offences);
            }
            for (const char* key : {"honba", "tableStakes"}) {
                CheckNumber(state, key, where, offences);
            }
            CheckList(state, "doraIndicators", IsString, "tiles", where, offences);
            // the viewer's own, of a hand that is played
            if (const JsonView furiten = Member(state, "furiten"); furiten.IsValid()) {
                if (!furiten.IsBool()) {
                    Offend(offences, "view.furiten", "is not a boolean");
                }
                if (!playing) {
                    Offend(offences, "view.furiten", "is sent after the hand");
                }
            }
            CheckList(state, "hand", IsString, "tiles", where, offences);
            CheckKeys(Member(state, "turn"), "view.turn", {"phase", "current", "pendingTile", "yourTurn"}, {}, offences);
            const JsonView ready = Member(state, "ready");
            if (!IsListOf(ready, IsBool) || ready.Size() != kJudgedSeatCount) {
                Offend(offences, "view.ready", "is not four booleans");
            }
            if (!Member(state, "hintsAllowed").IsBool()) {
                Offend(offences, "view.hintsAllowed", "is not a boolean");
            }
            // the preset's name and hash, never the values of the rules
            if (const JsonView rules = Member(state, "rules"); CheckKeys(rules, "view.rules", {"hash", "name"}, {}, offences)) {
                for (const char* key : {"hash", "name"}) {
                    if (!Member(rules, key).IsString()) {
                        Offend(offences, Format("view.rules.{}", key), "is not a string");
                    }
                }
            }
            const JsonView discards = Member(state, "discards");
            if (!discards.IsArray()) {
                Offend(offences, "view.discards", "is not a list");
            } else {
                for (const JsonView discard : discards.Items()) {
                    CheckKeys(discard, "view.discards[]", {"tile", "seat"}, {}, offences);
                }
            }

            const JsonView seats = Member(state, "seats");
            if (!seats.IsArray() || seats.Size() != kJudgedSeatCount) {
                Offend(offences, "view.seats", "is not a list of four");
                return;
            }
            for (int index = 0; index < kJudgedSeatCount; ++index) {
                CheckSeatEntry(BECore::Tests::ItemAt(seats, static_cast<size_t>(index)), index, seat, offences);
            }
            // the one concealed list of the playing hand is the seat's own, and it is as long as the seat's own count says
            const JsonView own = seat >= 0 && seat < kJudgedSeatCount ? Member(BECore::Tests::ItemAt(seats, static_cast<size_t>(seat)), "concealedCount") : JsonView();
            const JsonView hand = Member(state, "hand");
            const Optional<uint64_t> ownCount = own.IsInteger() ? own.AsUint64() : std::nullopt;
            if (!ownCount || !hand.IsArray() || hand.Size() != *ownCount) {
                Offend(offences, "view.hand", "does not have the size that the own concealedCount says");
            }
            if (const JsonView result = Member(state, "result"); result.IsValid()) {
                CheckResult(result, offences);
            }
        }

        /// What the receiving seat has left of its turn: only a seat that has to act has a clock.
        inline void CheckTimeLeft(JsonView root, Offences& offences) {
            const JsonView left = Member(root, "timeLeftMs");
            if (!left.IsValid()) {
                return;
            }
            if (!left.IsInteger() || !left.AsUint64()) {
                Offend(offences, "message.timeLeftMs", "is not a non-negative integer");
            }
            const JsonView actions = Member(root, "actions");
            if (!actions.IsArray() || actions.Size() == 0) {
                Offend(offences, "message.timeLeftMs", "is sent to a seat with nothing to do");
            }
        }

        /// The turn limit of a room, which a room without one leaves out.
        inline void CheckTurnLimit(JsonView owner, const String& where, Offences& offences) {
            const JsonView limit = Member(owner, "turnLimitMs");
            if (limit.IsValid() && (!limit.IsInteger() || limit.AsUint64().value_or(0) == 0)) {
                Offend(offences, Format("{}.turnLimitMs", where), "is not a positive integer");
            }
        }

        inline void CheckView(JsonView root, int seat, Offences& offences) {
            if (!CheckKeys(root, "message", {"v", "type", "room", "seat", "version", "finished", "view", "actions"}, {"timeLeftMs"}, offences)) {
                return;
            }
            CheckTimeLeft(root, offences);
            const JsonView seatOfMessage = Member(root, "seat");
            if (!seatOfMessage.IsInteger() || seatOfMessage.AsInt64() != seat) {
                Offend(offences, "message.seat", "is not the seat of the client");
            }
            const JsonView actions = Member(root, "actions");
            if (!actions.IsArray()) {
                Offend(offences, "message.actions", "is not a list");
            } else {
                for (const JsonView action : actions.Items()) {
                    CheckKeys(action, "message.actions[]", {"type"}, {"tile", "declareCalling", "claim", "first", "red"}, offences);
                    if (const JsonView red = Member(action, "red"); red.IsValid() && !red.IsBool()) {
                        Offend(offences, "message.actions[].red", "is not a boolean");
                    }
                }
            }
            const JsonView view = Member(root, "view");
            if (view.IsObject() && view.Size() == 0) {
                return;  // the game has not started
            }
            CheckState(view, seat, offences);
        }

        /// The public options of a room: only the keys the game names public, each a boolean or an integer. @p where names the place in an offence.
        inline void CheckPublicOptions(JsonView options, const String& where, Offences& offences) {
            if (!CheckKeys(options, where, {}, {"hands", "level", "hintsAllowed", "rulesCode"}, offences)) {
                return;
            }
            String key;
            for (const JsonMember member : options.Members()) {
                if (!member.value.IsBool() && !member.value.IsInteger()) {
                    member.key.ReadText(key);
                    Offend(offences, Format("{}.{}", where, key), "is not a boolean or an integer");
                }
            }
        }

        /// `account`, which a message writes only when it is true
        inline void CheckAccountFlag(JsonView owner, const String& where, Offences& offences) {
            const JsonView account = Member(owner, "account");
            if (account.IsValid() && account.AsBool() != true) {
                Offend(offences, Format("{}.account", where), "is not true");
            }
        }

        inline void CheckLobbySeat(JsonView seat, Offences& offences) {
            const String where = "lobby.seats[]";
            if (!CheckKeys(seat, where, {"seat", "kind"}, {"name", "connected", "account", "number"}, offences)) {
                return;
            }
            CheckAccountFlag(seat, where, offences);
            CheckNumber(seat, "number", where, offences);
            if (!Member(seat, "kind").TextEquals("human") && (Member(seat, "account").IsValid() || Member(seat, "number").IsValid())) {
                Offend(offences, where, "is no human and has an account or a number");
            }
        }

        inline void CheckRecordData(JsonView data, Offences& offences) {
            const String where = "record.data";
            if (!CheckKeys(data, where, {"format", "last", "matches", "rating"}, {"matchHalves"}, offences)) {
                return;
            }
            const Optional<int64_t> format = Member(data, "format").AsInt64();
            if (format != kJudgedRecordFormat && format != kJudgedRetiredRecordFormat) {
                Offend(offences, "record.data.format", "is not the format of the record");
            }
            const bool hasHalves = data.Find("matchHalves").has_value();
            if (hasHalves != (format == kJudgedRecordFormat)) {
                Offend(offences, "record.data.matchHalves", "is there or missing against the format");
            }
            if (hasHalves) {
                CheckNumber(data, "matchHalves", where, offences);
            }
            CheckNumber(data, "matches", where, offences);
            CheckNumber(data, "rating", where, offences);
            const JsonView last = Member(data, "last");
            if (!CheckKeys(last, "record.data.last", {"change", "scores"}, {}, offences)) {
                return;
            }
            CheckNumber(last, "change", "record.data.last", offences);
            const JsonView scores = Member(last, "scores");
            if (!IsListOf(scores, [](JsonView score) { return score.IsInteger(); }) || scores.Size() != kJudgedSeatCount) {
                Offend(offences, "record.data.last.scores", "is not four integers");
            }
        }

        inline void CheckRecord(JsonView root, Offences& offences) {
            if (!CheckKeys(root, "record", {"v", "type", "game"}, {"number", "data"}, offences)) {
                return;
            }
            CheckNumber(root, "number", "record", offences);
            const JsonView number = Member(root, "number");
            const JsonView data = Member(root, "data");
            if (number.IsValid() != data.IsValid()) {
                Offend(offences, "record", "has one of 'number' and 'data' without the other");
            } else if (data.IsValid()) {
                CheckRecordData(data, offences);
                if (Member(data, "rating").AsInt64() != number.AsInt64()) {
                    Offend(offences, "record.number", "is not the rating of the data");
                }
            }
        }

        inline void CheckNoSecret(StringView text, Offences& offences) {
            for (const StringView secret : {BECore::Tests::kTestAccount, BECore::Tests::kOtherTestAccount, kJudgedTicketPrefix}) {
                if (text.find(secret) != StringView::npos) {
                    Offend(offences, "message", "names a test account or holds a ticket");
                }
            }
        }

        inline void CheckLobby(JsonView root, Offences& offences) {
            if (!CheckKeys(root, "lobby", {"v", "type", "room", "game", "phase", "host", "seats"}, {"options", "turnLimitMs"}, offences)) {
                return;
            }
            CheckTurnLimit(root, "lobby", offences);
            if (const JsonView options = Member(root, "options"); options.IsValid()) {
                CheckPublicOptions(options, "lobby.options", offences);
            }
            const JsonView seats = Member(root, "seats");
            if (!seats.IsArray()) {
                Offend(offences, "lobby.seats", "is not a list");
                return;
            }
            for (const JsonView seat : seats.Items()) {
                CheckLobbySeat(seat, offences);
            }
        }

        /// `rooms`: the answer to `list_rooms`. No token and no tile list; the options are the public ones of the lobby.
        inline void CheckRooms(JsonView root, Offences& offences) {
            if (!CheckKeys(root, "rooms", {"v", "type", "game", "rooms", "more"}, {}, offences)) {
                return;
            }
            if (!IsBool(Member(root, "more"))) {
                Offend(offences, "rooms.more", "is not a boolean");
            }
            const JsonView rooms = Member(root, "rooms");
            if (!rooms.IsArray()) {
                Offend(offences, "rooms.rooms", "is not a list");
                return;
            }
            for (const JsonView entry : rooms.Items()) {
                if (!CheckKeys(entry, "rooms.rooms[]", {"room", "host", "taken", "seats", "started"}, {"options", "turnLimitMs"}, offences)) {
                    continue;
                }
                CheckTurnLimit(entry, "rooms.rooms[]", offences);
                CheckNumber(entry, "taken", "rooms.rooms[]", offences);
                CheckNumber(entry, "seats", "rooms.rooms[]", offences);
                if (const JsonView options = Member(entry, "options"); options.IsValid()) {
                    CheckPublicOptions(options, "rooms.rooms[].options", offences);
                }
            }
        }

    }  // namespace RoomsJudgeDetail

    /// What is wrong with one text that a client received; empty when nothing. @p seat is the seat the client holds (from its `joined`),
    /// -1 before it has one. A text that is not a JSON object is an offence.
    inline Vector<String> JudgeRoomMessage(StringView text, int seat) {
        using namespace RoomsJudgeDetail;
        Offences offences;
        CheckNoSecret(text, offences);
        const BECore::Tests::JsonDoc parsed(text);
        if (!parsed.IsParsed() || !parsed.Root().IsObject()) {
            offences.push_back("message: is not a JSON object");
            return offences;
        }
        const JsonView root = parsed.Root();
        const JsonView type = Member(root, "type");
        if (!type.IsString()) {
            offences.push_back("message: has no type");
            return offences;
        }
        String name;
        type.ReadText(name);
        if (name == "view") {
            CheckView(root, seat, offences);
        } else if (name == "lobby") {
            CheckLobby(root, offences);
        } else if (name == "joined") {
            CheckKeys(root, "joined", {"v", "type", "room", "player", "token", "seat", "host"}, {"account"}, offences);
            CheckAccountFlag(root, "joined", offences);
        } else if (name == "error") {
            CheckKeys(root, "error", {"v", "type", "code", "message"}, {"ref"}, offences);
        } else if (name == "left") {
            CheckKeys(root, "left", {"v", "type", "reason"}, {}, offences);
        } else if (name == "rooms") {
            CheckRooms(root, offences);
        } else if (name == "record") {
            CheckRecord(root, offences);
        } else if (name == "account_deleted") {
            CheckKeys(root, "account_deleted", {"v", "type"}, {}, offences);
        } else if (name == "pong") {
            CheckKeys(root, "pong", {"v", "type"}, {}, offences);
        } else {
            offences.push_back(Format("message: has the type '{}' that the protocol does not send", name));
        }
        return offences;
    }

    /// The verdicts over a whole run: how many texts were judged and every offence found.
    class RoomsJudgeLog {
    public:
        /// Judges @p text for the client of @p seat; the offences are kept and returned.
        Vector<String> Text(StringView text, int seat) {
            ++_texts;
            Vector<String> offences = JudgeRoomMessage(text, seat);
            _offences.insert(_offences.end(), offences.begin(), offences.end());
            return offences;
        }

        [[nodiscard]] size_t Texts() const {
            return _texts;
        }

        [[nodiscard]] const Vector<String>& Offences() const {
            return _offences;
        }

    private:
        size_t _texts = 0;
        Vector<String> _offences;
    };

    /// The judge saw texts and found no offence in any of them.
    inline void ExpectJudgedClean(const RoomsJudgeLog& log) {
        EXPECT_GT(log.Texts(), 0u);
        EXPECT_TRUE(log.Offences().empty()) << (log.Offences().empty() ? "" : log.Offences().front().c_str());
    }

}  // namespace BECore::Mahjong::Tests
