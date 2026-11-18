#include "OnlineTable.h"

#include <BECore/Control/Json.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>

namespace BECore::Mahjong {

    namespace {

        constexpr int kNoIndex = -1;
        constexpr int kChowTiles = 3;
        constexpr int kPungTiles = 3;
        constexpr int kKongTiles = 4;
        constexpr int kMaxCount = std::numeric_limits<int>::max();

        template <typename TEnum>
        struct NamedValue {
            StringView name;
            TEnum value;
        };

        constexpr NamedValue<Phase> kTurnPhases[] = {{"discard", Phase::Discard}, {"claim", Phase::Claim}, {"rob_kong", Phase::RobKong}, {"finished", Phase::Finished}};
        constexpr NamedValue<MeldKind> kMeldKinds[] = {{"chow", MeldKind::Chow}, {"pung", MeldKind::Pung}, {"kong", MeldKind::Kong}};
        constexpr NamedValue<ResultKind> kResultKinds[] = {{"win", ResultKind::Win}, {"drawn", ResultKind::Drawn}};
        constexpr NamedValue<WinSource> kWinSources[] = {{"discard", WinSource::Discard}, {"self_draw", WinSource::SelfDraw}, {"robbed_kong", WinSource::RobbedKong}};
        constexpr NamedValue<SessionPhase> kSessionPhases[] = {{"playing", SessionPhase::Playing}, {"hand_over", SessionPhase::HandOver}, {"match_over", SessionPhase::MatchOver}};

        StringView ViewOf(const String& text) {
            return text;
        }

        /// One reading of one view into one table. The path of the member being read is kept in a list, so a failure names it
        /// (`seats[2].melds[0].kind`) and a success builds no text.
        class ViewReader {
        public:
            ViewReader(const Json& view, const Json& actions, OnlineTable& table) : _view(view), _actions(actions), _t(table) {}

            [[nodiscard]] std::expected<void, OnlineViewError> Read() {
                if (!_view.is_object()) {
                    Fail("", "has to be an object");
                } else if (ReadFormat()) {
                    ReadTable();
                }
                if (_failed) {
                    return std::unexpected(std::move(_error));
                }
                return {};
            }

        private:
            struct PathPart {
                StringView key;
                int index = kNoIndex;
            };

            /// The member being read, for the length of a scope.
            class Scope {
            public:
                Scope(ViewReader& reader, StringView key, int index = kNoIndex) : _reader(reader) {
                    _reader._path.push_back(PathPart{key, index});
                }
                ~Scope() {
                    _reader._path.pop_back();
                }
                Scope(const Scope&) = delete;
                Scope& operator=(const Scope&) = delete;

            private:
                ViewReader& _reader;
            };

            // ----- errors -----

            bool Fail(StringView key, StringView what, OnlineViewErrorKind kind = OnlineViewErrorKind::Malformed) {
                if (_failed) {
                    return false;
                }
                _failed = true;
                _error.kind = kind;
                String& text = _error.text;
                text.clear();
                for (const PathPart& part : _path) {
                    if (!text.empty()) {
                        text.push_back('.');
                    }
                    text.append(part.key.data(), part.key.size());
                    if (part.index != kNoIndex) {
                        text.append(Format("[{}]", part.index));
                    }
                }
                if (!key.empty()) {
                    if (!text.empty()) {
                        text.push_back('.');
                    }
                    text.append(key.data(), key.size());
                }
                if (text.empty()) {
                    text = "view";
                }
                text.append(": ");
                text.append(what.data(), what.size());
                return false;
            }

            // ----- members -----

            /// The member @p key of @p object, nullptr (with the failure set) when it is missing.
            const Json* Need(const Json& object, StringView key) {
                const Json* member = FindJsonMember(object, key);
                if (member == nullptr) {
                    Fail(key, "is missing");
                }
                return member;
            }

            bool GetInt(const Json& object, StringView key, int64_t low, int64_t high, int64_t& out) {
                if (Need(object, key) == nullptr) {
                    return false;
                }
                const Optional<int64_t> number = GetJsonInt(object, key);
                if (!number) {
                    return Fail(key, "has to be an integer");
                }
                if (*number < low || *number > high) {
                    return Fail(key, Format("is {}, out of the range {}..{}", *number, low, high).c_str());
                }
                out = *number;
                return true;
            }

            bool GetCount(const Json& object, StringView key, int& out, int most = kMaxCount) {
                int64_t number = 0;
                if (!GetInt(object, key, 0, most, number)) {
                    return false;
                }
                out = static_cast<int>(number);
                return true;
            }

            bool GetScore(const Json& object, StringView key, int& out) {
                int64_t number = 0;
                if (!GetInt(object, key, std::numeric_limits<int>::min(), kMaxCount, number)) {
                    return false;
                }
                out = static_cast<int>(number);
                return true;
            }

            bool GetBool(const Json& object, StringView key, bool& out) {
                if (Need(object, key) == nullptr) {
                    return false;
                }
                const Optional<bool> flag = GetJsonBool(object, key);
                if (!flag) {
                    return Fail(key, "has to be true or false");
                }
                out = *flag;
                return true;
            }

            /// A seat 0..3; with @p nullable a JSON null is `kNoSeat`.
            bool GetSeat(const Json& object, StringView key, Seat& out, bool nullable) {
                const Json* member = Need(object, key);
                if (member == nullptr) {
                    return false;
                }
                if (nullable && member->is_null()) {
                    out = kNoSeat;
                    return true;
                }
                int64_t number = 0;
                if (!GetInt(object, key, 0, kSeatCount - 1, number)) {
                    return false;
                }
                out = static_cast<Seat>(number);
                return true;
            }

            bool GetString(const Json& object, StringView key, String& out) {
                if (Need(object, key) == nullptr) {
                    return false;
                }
                const Optional<String> text = GetJsonString(object, key);
                if (!text) {
                    return Fail(key, "has to be a string");
                }
                out = *text;
                return true;
            }

            template <typename TEnum, size_t N>
            bool GetNamed(const Json& object, StringView key, const NamedValue<TEnum> (&names)[N], TEnum& out) {
                if (!GetString(object, key, _word)) {
                    return false;
                }
                for (const NamedValue<TEnum>& entry : names) {
                    if (entry.name == ViewOf(_word)) {
                        out = entry.value;
                        return true;
                    }
                }
                return Fail(key, Format("'{}' is not a known name", _word.c_str()).c_str());
            }

            bool GetWind(const Json& object, StringView key, Wind& out) {
                if (!GetString(object, key, _word)) {
                    return false;
                }
                for (const Wind wind : {Wind::East, Wind::South, Wind::West, Wind::North}) {
                    if (EnumUtils<Wind>::ToString(wind) == ViewOf(_word)) {
                        out = wind;
                        return true;
                    }
                }
                return Fail(key, Format("'{}' is not a wind", _word.c_str()).c_str());
            }

            /// A tile of the notation in a JSON string.
            bool ReadTileText(const Json& item, StringView key, Tile& out) {
                if (!item.is_string()) {
                    return Fail(key, "has to be a string with a tile");
                }
                //-NoStd: Json holds its strings as std::string
                const auto& text = item.get_ref<const std::string&>();
                const Optional<Tile> tile = TryParse(FromStd(text));
                if (!tile) {
                    return Fail(key, Format("'{}' is not a tile", text.c_str()).c_str());
                }
                out = *tile;
                return true;
            }

            bool GetScoreKind(const Json& object, StringView key, ScoreKind& out) {
                if (!GetString(object, key, _word)) {
                    return false;
                }
                for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
                    if (EnumUtils<ScoreKind>::ToString(kind) == ViewOf(_word)) {
                        out = kind;
                        return true;
                    }
                }
                return Fail(key, Format("'{}' is not a known name", _word.c_str()).c_str());
            }

            bool GetTile(const Json& object, StringView key, Tile& out, bool nullable) {
                const Json* member = Need(object, key);
                if (member == nullptr) {
                    return false;
                }
                if (nullable && member->is_null()) {
                    out = Tile{};
                    return true;
                }
                return ReadTileText(*member, key, out);
            }

            /// The member @p key as an array; nullptr (failure set) when it is missing or is not one.
            const Json* GetArray(const Json& object, StringView key) {
                const Json* member = Need(object, key);
                if (member != nullptr && !member->is_array()) {
                    Fail(key, "has to be a list");
                    return nullptr;
                }
                return member;
            }

            /// Calls @p read(item) for each element of the list @p key, with the path `key[i]` while it reads. A list of more than @p most
            /// items is refused before any is read: the rules say how many a table can hold.
            template <typename TRead>
            bool ForEach(const Json& object, StringView key, size_t most, TRead&& read) {
                const Json* list = GetArray(object, key);
                if (list == nullptr) {
                    return false;
                }
                if (list->size() > most) {
                    return Fail(key, Format("has {} items, at most {}", list->size(), most).c_str());
                }
                int index = 0;
                for (const Json& item : *list) {
                    Scope scope(*this, key, index++);
                    if (!read(item)) {
                        return false;
                    }
                }
                return true;
            }

            /// Calls @p read(member) for the object @p key, with the path `key` while it reads.
            template <typename TRead>
            bool InObject(const Json& object, StringView key, TRead&& read) {
                const Json* member = Need(object, key);
                if (member == nullptr) {
                    return false;
                }
                if (!member->is_object()) {
                    return Fail(key, "has to be an object");
                }
                Scope scope(*this, key);
                return read(*member);
            }

            bool GetTiles(const Json& object, StringView key, size_t most, Vector<Tile>& out) {
                out.clear();
                return ForEach(object, key, most, [&](const Json& item) {
                    Tile tile;
                    if (!ReadTileText(item, "", tile)) {
                        return false;
                    }
                    out.push_back(tile);
                    return true;
                });
            }

            /// Four numbers, one per seat.
            bool GetSeatScores(const Json& object, StringView key, SeatScores& out) {
                const Json* list = GetArray(object, key);
                if (list == nullptr) {
                    return false;
                }
                if (list->size() != static_cast<size_t>(kSeatCount)) {
                    return Fail(key, "has to be a list of four numbers");
                }
                size_t index = 0;
                for (const Json& item : *list) {
                    if (!item.is_number_integer() || item.get<int64_t>() < std::numeric_limits<int>::min() || item.get<int64_t>() > kMaxCount) {
                        Scope scope(*this, key, static_cast<int>(index));
                        return Fail("", "has to be an integer");
                    }
                    out[index++] = static_cast<int>(item.get<int64_t>());
                }
                return true;
            }

            // ----- the pieces -----

            bool ReadFormat() {
                const Json* member = FindJsonMember(_view, "format");
                if (member == nullptr) {
                    return Fail("format", "is missing", OnlineViewErrorKind::Format);
                }
                const Optional<int64_t> number = GetJsonInt(_view, "format");
                if (!number) {
                    return Fail("format", "has to be an integer", OnlineViewErrorKind::Format);
                }
                if (*number != kOnlineViewFormat) {
                    return Fail("format", Format("is {}, this client reads {}", *number, kOnlineViewFormat).c_str(), OnlineViewErrorKind::Format);
                }
                _t.format = kOnlineViewFormat;
                return true;
            }

            bool ReadMeld(const Json& item, Meld& meld) {
                if (!item.is_object()) {
                    return Fail("", "has to be an object");
                }
                if (!GetNamed(item, "kind", kMeldKinds, meld.kind)) {
                    return false;
                }
                const Json* tiles = GetArray(item, "tiles");
                if (tiles == nullptr) {
                    return false;
                }
                const size_t expected = static_cast<size_t>(meld.kind == MeldKind::Kong ? kKongTiles : (meld.kind == MeldKind::Chow ? kChowTiles : kPungTiles));
                if (tiles->size() != expected) {
                    return Fail("tiles", Format("has {} tiles, a {} has {}", tiles->size(), EnumUtils<MeldKind>::ToString(meld.kind), expected).c_str());
                }
                {
                    int index = 0;
                    for (const Json& tile : *tiles) {
                        Scope scope(*this, "tiles", index);
                        Tile read;
                        if (!ReadTileText(tile, "", read)) {
                            return false;
                        }
                        if (index++ == 0) {
                            meld.first = read;
                        }
                    }
                }
                return GetBool(item, "concealed", meld.concealed) && GetSeat(item, "from", meld.from, true) && GetBool(item, "fromDiscard", meld.fromDiscard) &&
                       GetTile(item, "claimed", meld.claimed, true);
            }

            bool ReadMelds(const Json& object, StringView key, Vector<Meld>& out) {
                out.clear();
                return ForEach(object, key, kViewMaxMelds, [&](const Json& item) {
                    Meld meld;
                    if (!ReadMeld(item, meld)) {
                        return false;
                    }
                    out.push_back(meld);
                    return true;
                });
            }

            bool ReadSeat(const Json& item, OnlineSeat& seat) {
                if (!item.is_object()) {
                    return Fail("", "has to be an object");
                }
                return GetWind(item, "wind", seat.wind) && GetScore(item, "score", seat.score) && GetCount(item, "concealedCount", seat.concealedCount, kViewMaxConcealed) &&
                       ReadMelds(item, "melds", seat.melds) && GetCount(item, "concealedKongs", seat.concealedKongs, kViewMaxMelds) && GetTiles(item, "bonus", kViewMaxBonus, seat.bonus) &&
                       GetCount(item, "discardCount", seat.discardCount, kViewMaxPile) && GetBool(item, "calling", seat.calling);
            }

            bool ReadTurn(const Json& turn) {
                return GetNamed(turn, "phase", kTurnPhases, _t.turn.phase) && GetSeat(turn, "current", _t.turn.current, true) && GetTile(turn, "pendingTile", _t.turn.pendingTile, true) &&
                       GetBool(turn, "yourTurn", _t.turn.yourTurn);
            }

            bool ReadSeats() {
                const Json* list = GetArray(_view, "seats");
                if (list == nullptr) {
                    return false;
                }
                if (list->size() != static_cast<size_t>(kSeatCount)) {
                    return Fail("seats", "has to be a list of four");
                }
                int index = 0;
                for (const Json& item : *list) {
                    Scope scope(*this, "seats", index);
                    if (!ReadSeat(item, _t.seats[static_cast<size_t>(index)])) {
                        return false;
                    }
                    ++index;
                }
                return true;
            }

            bool ReadDiscards() {
                _t.discards.clear();
                return ForEach(_view, "discards", kViewMaxPile, [&](const Json& item) {
                    DiscardEntry entry;
                    if (!item.is_object()) {
                        return Fail("", "has to be an object");
                    }
                    if (!GetTile(item, "tile", entry.tile, false) || !GetSeat(item, "seat", entry.seat, false)) {
                        return false;
                    }
                    _t.discards.push_back(entry);
                    return true;
                });
            }

            bool ReadReady() {
                const Json* list = GetArray(_view, "ready");
                if (list == nullptr) {
                    return false;
                }
                if (list->size() != static_cast<size_t>(kSeatCount)) {
                    return Fail("ready", "has to be a list of four");
                }
                size_t index = 0;
                for (const Json& item : *list) {
                    if (!item.is_boolean()) {
                        Scope scope(*this, "ready", static_cast<int>(index));
                        return Fail("", "has to be true or false");
                    }
                    _t.ready[index++] = item.get<bool>();
                }
                return true;
            }

            bool ReadActions() {
                _t.actions.clear();
                if (!_actions.is_array()) {
                    Scope scope(*this, "actions");
                    return Fail("", "has to be a list");
                }
                int index = 0;
                for (const Json& item : _actions) {
                    const std::expected<ControlAction, ControlError> action = ActionFromJson(item);
                    if (!action) {
                        Scope scope(*this, "actions", index);
                        return Fail("", action.error().message.c_str());
                    }
                    _t.actions.push_back(*action);
                    ++index;
                }
                return true;
            }

            bool ReadResultSeat(const Json& item, OnlineResultSeat& seat) {
                if (!item.is_object()) {
                    return Fail("", "has to be an object");
                }
                return GetTiles(item, "concealed", kViewMaxConcealed, seat.concealed) && ReadMelds(item, "melds", seat.melds) && GetTiles(item, "bonus", kViewMaxBonus, seat.bonus);
            }

            bool ReadScoreLine(const Json& item, ScoreLine& line) {
                if (!item.is_object()) {
                    return Fail("", "has to be an object");
                }
                return GetScoreKind(item, "kind", line.kind) && GetTile(item, "tile", line.tile, true) && GetCount(item, "points", line.points) && GetCount(item, "doubles", line.doubles);
            }

            /// The breakdown of one seat as `BreakdownToJson` writes it; the lines are bounded by what a hand can score.
            bool ReadBreakdown(const Json& json, ScoreBreakdown& out) {
                out.lines.clear();
                const bool lines = ForEach(json, "lines", static_cast<size_t>(kViewMaxScoreLines), [&](const Json& item) {
                    ScoreLine line;
                    if (!ReadScoreLine(item, line)) {
                        return false;
                    }
                    out.lines.push_back(line);
                    return true;
                });
                if (!lines || !GetBool(json, "won", out.won) || !GetCount(json, "points", out.points) || !GetCount(json, "doubles", out.doubles) || !GetCount(json, "raw", out.raw) ||
                    !GetCount(json, "score", out.score)) {
                    return false;
                }
                out.limitHand.reset();
                const Json* limit = Need(json, "limitHand");
                if (limit == nullptr) {
                    return false;
                }
                if (limit->is_null()) {
                    return true;
                }
                ScoreKind kind = ScoreKind::Win;
                if (!GetScoreKind(json, "limitHand", kind)) {
                    return false;
                }
                out.limitHand = kind;
                return true;
            }

            /// Only the winner's breakdown is read: the score table shows the winner's lines. A win with none to show is not a view of a
            /// table.
            bool ReadWinnersBreakdown(const Json& seats, OnlineResult& result) {
                result.breakdown.lines.clear();
                result.breakdown.won = false;
                result.breakdown.points = result.breakdown.doubles = result.breakdown.raw = result.breakdown.score = 0;
                result.breakdown.limitHand.reset();
                if (result.kind != ResultKind::Win) {
                    return true;
                }
                if (!IsSeat(result.winner)) {
                    return Fail("winner", "is null in a win");
                }
                Scope scope(*this, "seats", result.winner);
                const bool read = InObject(seats[static_cast<size_t>(result.winner)], "breakdown", [&](const Json& breakdown) { return ReadBreakdown(breakdown, result.breakdown); });
                if (read && !result.breakdown.won) {
                    Scope inner(*this, "breakdown");
                    return Fail("won", "is false for the winner of a won hand");
                }
                return read;
            }

            bool ReadResult(const Json& json, OnlineResult& result) {
                if (!GetNamed(json, "kind", kResultKinds, result.kind) || !GetSeat(json, "winner", result.winner, true) || !GetTile(json, "winningTile", result.winningTile, true)) {
                    return false;
                }
                const Json* source = Need(json, "source");
                if (source == nullptr) {
                    return false;
                }
                result.source = WinSource::SelfDraw;
                if (!source->is_null() && !GetNamed(json, "source", kWinSources, result.source)) {
                    return false;
                }
                if (!GetSeat(json, "from", result.from, true) || !GetBool(json, "loose", result.loose) || !GetBool(json, "lastLiveTile", result.lastLiveTile)) {
                    return false;
                }
                const Json* list = GetArray(json, "seats");
                if (list == nullptr) {
                    return false;
                }
                if (list->size() != static_cast<size_t>(kSeatCount)) {
                    return Fail("seats", "has to be a list of four");
                }
                int index = 0;
                for (const Json& item : *list) {
                    Scope scope(*this, "seats", index);
                    if (!ReadResultSeat(item, result.seats[static_cast<size_t>(index)])) {
                        return false;
                    }
                    ++index;
                }
                return GetSeatScores(json, "scores", result.scores) && GetSeatScores(json, "deltas", result.deltas) && ReadWinnersBreakdown(*list, result) && CheckWinningTile(result);
            }

            /// A win on a discard put the tile into the winner's hand (`HandModel::ResolveClaims`); a result without it is not one a
            /// server sends, and the table would look for a tile that is not there.
            bool CheckWinningTile(const OnlineResult& result) {
                if (result.kind != ResultKind::Win || result.source != WinSource::Discard) {
                    return true;
                }
                if (!IsSeat(result.winner)) {
                    return Fail("winner", "is null in a win on a discard");
                }
                const Vector<Tile>& held = result.seats[static_cast<size_t>(result.winner)].concealed;
                if (eastl::find(held.begin(), held.end(), result.winningTile) == held.end()) {
                    return Fail("winningTile", "is not among the concealed tiles of the winner");
                }
                return true;
            }

            /// The seat that acts is named whenever a hand is going on (`TableStateToJson` writes null only in a finished turn).
            bool CheckCurrentSeat() {
                const bool going = _t.phase == SessionPhase::Playing && _t.turn.phase != Phase::Finished;
                if (going && !IsSeat(_t.turn.current)) {
                    Scope scope(*this, "turn");
                    return Fail("current", "is null while a hand is going on");
                }
                return true;
            }

            bool ReadHandCounts() {
                if (!GetCount(_view, "handsPlayed", _t.handsPlayed, kFullMatchHands) || !GetCount(_view, "handsTotal", _t.handsTotal, kFullMatchHands)) {
                    return false;
                }
                if (_t.handsTotal != kShortMatchHands && _t.handsTotal != kFullMatchHands) {
                    return Fail("handsTotal", Format("is {}, a match has {} or {} hands", _t.handsTotal, kShortMatchHands, kFullMatchHands).c_str());
                }
                if (_t.handsPlayed > _t.handsTotal) {
                    return Fail("handsPlayed", Format("is {}, more than the {} hands of the match", _t.handsPlayed, _t.handsTotal).c_str());
                }
                return true;
            }

            /// The room's setting; missing or not a boolean is false, never a read error (additive key: `src/Mahjong/Online/CLAUDE.md`).
            void ReadHintsAllowed() {
                const Optional<bool> flag = GetJsonBool(_view, kHintsAllowedKey);
                _t.hintsAllowed = flag.value_or(false);
            }

            void ReadTable() {
                int64_t number = 0;
                ReadHintsAllowed();
                const bool good = GetNamed(_view, "phase", kSessionPhases, _t.phase) && GetSeat(_view, "seat", _t.seat, false) && GetWind(_view, "seatWind", _t.seatWind) &&
                                  GetWind(_view, "roundWind", _t.roundWind) && GetSeat(_view, "east", _t.east, false) && GetTiles(_view, "hand", kViewMaxConcealed, _t.hand) &&
                                  InObject(_view, "turn", [&](const Json& turn) { return ReadTurn(turn); }) && ReadSeats() && ReadDiscards() && GetCount(_view, "wall", _t.wall, kViewMaxPile) &&
                                  ReadHandCounts() && CheckCurrentSeat() && GetInt(_view, "version", 0, std::numeric_limits<int64_t>::max(), number) && ReadReady() && ReadActions();
                if (!good) {
                    return;
                }
                _t.version = static_cast<uint64_t>(number);
                if (_t.phase == SessionPhase::Playing) {
                    _t.result.reset();
                    return;
                }
                if (!_t.result) {
                    _t.result.emplace();
                }
                InObject(_view, "result", [&](const Json& json) { return ReadResult(json, *_t.result); });
            }

            const Json& _view;
            const Json& _actions;
            OnlineTable& _t;
            Vector<PathPart> _path;
            String _word;
            OnlineViewError _error;
            bool _failed = false;
        };

    }  // namespace

    std::expected<void, OnlineViewError> ReadOnlineView(const Json& view, const Json& actions, OnlineTable& out, OnlineTable& scratch) {
        std::expected<void, OnlineViewError> read = ViewReader(view, actions, scratch).Read();
        if (read) {
            std::swap(out, scratch);
        }
        return read;
    }

    void ListHandActions(const OnlineTable& table, Vector<HandAction>& out) {
        out.clear();
        for (const ControlAction& action : table.actions) {
            if (!action.nextHand) {
                out.push_back(action.hand);
            }
        }
    }

    std::expected<void, OnlineViewError> ReadOnlineView(const Json& view, const Json& actions, OnlineTable& out) {
        OnlineTable scratch;
        return ReadOnlineView(view, actions, out, scratch);
    }

}  // namespace BECore::Mahjong
