#include "OnlineTable.h"

#include <BECore/Control/ControlParams.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/Online/OnlineWire.h>

namespace BECore::Mahjong {

    namespace {

        constexpr int kNoIndex = -1;
        constexpr int kMaxCount = std::numeric_limits<int>::max();
        /// The deepest path a view has: `result.seats[i].melds[k].tiles[n]`, or `result.seats[w].breakdown.lines[i]`.
        constexpr int kMaxPathDepth = 8;

        /// One reading of one view into one table. The path of the member being read is kept in a fixed list, so a failure names it
        /// (`seats[2].melds[0].kind`) and a success builds no text and allocates nothing (a name with an escape is the exception: it is decoded
        /// into a string, and no name of the format has one).
        class ViewReader {
        public:
            ViewReader(JsonView view, JsonView actions, OnlineTable& table) : _view(view), _actions(actions), _t(table) {}

            [[nodiscard]] std::expected<void, OnlineViewError> Read() {
                if (!_view.IsObject()) {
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
                    if (_reader._depth < kMaxPathDepth) {
                        _reader._path[static_cast<size_t>(_reader._depth)] = PathPart{key, index};
                    }
                    ++_reader._depth;
                }
                ~Scope() {
                    --_reader._depth;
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
                for (int i = 0; i < std::min(_depth, kMaxPathDepth); ++i) {
                    const PathPart& part = _path[static_cast<size_t>(i)];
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

            /// The member @p key of @p object, nullopt (with the failure set) when it is missing. `null` is a member.
            Optional<JsonView> Need(JsonView object, StringView key) {
                Optional<JsonView> member = FindParam(object, key);
                if (!member) {
                    Fail(key, "is missing");
                }
                return member;
            }

            bool ReadInt(JsonView member, StringView key, int64_t low, int64_t high, int64_t& out) {
                const Optional<int64_t> number = member.AsInt64();
                if (!number) {
                    return Fail(key, "has to be an integer");
                }
                if (*number < low || *number > high) {
                    return Fail(key, Format("is {}, out of the range {}..{}", *number, low, high));
                }
                out = *number;
                return true;
            }

            bool GetInt(JsonView object, StringView key, int64_t low, int64_t high, int64_t& out) {
                const Optional<JsonView> member = Need(object, key);
                return member && ReadInt(*member, key, low, high, out);
            }

            bool GetCount(JsonView object, StringView key, int& out, int most = kMaxCount) {
                int64_t number = 0;
                if (!GetInt(object, key, 0, most, number)) {
                    return false;
                }
                out = static_cast<int>(number);
                return true;
            }

            bool GetScore(JsonView object, StringView key, int& out) {
                int64_t number = 0;
                if (!GetInt(object, key, std::numeric_limits<int>::min(), kMaxCount, number)) {
                    return false;
                }
                out = static_cast<int>(number);
                return true;
            }

            bool GetBool(JsonView object, StringView key, bool& out) {
                const Optional<JsonView> member = Need(object, key);
                if (!member) {
                    return false;
                }
                const Optional<bool> flag = member->AsBool();
                if (!flag) {
                    return Fail(key, "has to be true or false");
                }
                out = *flag;
                return true;
            }

            /// A seat 0..3; with @p nullable a JSON null is `kNoSeat`.
            bool GetSeat(JsonView object, StringView key, Seat& out, bool nullable) {
                const Optional<JsonView> member = Need(object, key);
                if (!member) {
                    return false;
                }
                if (nullable && member->IsNull()) {
                    out = kNoSeat;
                    return true;
                }
                int64_t number = 0;
                if (!ReadInt(*member, key, 0, kSeatCount - 1, number)) {
                    return false;
                }
                out = static_cast<Seat>(number);
                return true;
            }

            /// The text of the string @p item (valid until the next call); a string with an escape is decoded into `_word`.
            StringView TextOf(JsonView item) {
                if (const Optional<StringView> text = item.Text()) {
                    return *text;
                }
                item.ReadText(_word);
                return _word;
            }

            bool GetString(JsonView object, StringView key, StringView& out) {
                const Optional<JsonView> member = Need(object, key);
                if (!member) {
                    return false;
                }
                if (!member->IsString()) {
                    return Fail(key, "has to be a string");
                }
                out = TextOf(*member);
                return true;
            }

            template <typename TEnum, size_t N>
            bool GetNamed(JsonView object, StringView key, const NamedValue<TEnum> (&names)[N], TEnum& out) {
                StringView text;
                if (!GetString(object, key, text)) {
                    return false;
                }
                if (const Optional<TEnum> value = ValueOf(names, text)) {
                    out = *value;
                    return true;
                }
                return Fail(key, Format("'{}' is not a known name", text));
            }

            /// A value of a `CORE_ENUM` by its name.
            template <typename TEnum>
            bool GetEnum(JsonView object, StringView key, TEnum& out) {
                StringView text;
                if (!GetString(object, key, text)) {
                    return false;
                }
                for (const TEnum value : EnumUtils<TEnum>::Values()) {
                    if (EnumUtils<TEnum>::ToString(value) == text) {
                        out = value;
                        return true;
                    }
                }
                return Fail(key, Format("'{}' is not a known name", text));
            }

            /// A tile of the notation in a JSON string.
            bool ReadTileText(JsonView item, StringView key, Tile& out) {
                if (!item.IsString()) {
                    return Fail(key, "has to be a string with a tile");
                }
                const StringView text = TextOf(item);
                const Optional<Tile> tile = TryParse(text);
                if (!tile) {
                    return Fail(key, Format("'{}' is not a tile", text));
                }
                out = *tile;
                return true;
            }

            bool GetTile(JsonView object, StringView key, Tile& out, bool nullable) {
                const Optional<JsonView> member = Need(object, key);
                if (!member) {
                    return false;
                }
                if (nullable && member->IsNull()) {
                    out = Tile{};
                    return true;
                }
                return ReadTileText(*member, key, out);
            }

            /// The member @p key as an array; nullopt (failure set) when it is missing or is not one.
            Optional<JsonView> GetArray(JsonView object, StringView key) {
                const Optional<JsonView> member = Need(object, key);
                if (member && !member->IsArray()) {
                    Fail(key, "has to be a list");
                    return std::nullopt;
                }
                return member;
            }

            /// Calls @p read(item) for each element of the list @p key, with the path `key[i]` while it reads. A list of more than @p most
            /// items is refused before any is read: the rules say how many a table can hold.
            template <typename TRead>
            bool ForEach(JsonView object, StringView key, size_t most, TRead&& read) {
                const Optional<JsonView> list = GetArray(object, key);
                if (!list) {
                    return false;
                }
                if (list->Size() > most) {
                    return Fail(key, Format("has {} items, at most {}", list->Size(), most));
                }
                int index = 0;
                for (const JsonView item : list->Items()) {
                    Scope scope(*this, key, index++);
                    if (!read(item)) {
                        return false;
                    }
                }
                return true;
            }

            /// Calls @p read(member) for the object @p key, with the path `key` while it reads.
            template <typename TRead>
            bool InObject(JsonView object, StringView key, TRead&& read) {
                const Optional<JsonView> member = Need(object, key);
                if (!member) {
                    return false;
                }
                if (!member->IsObject()) {
                    return Fail(key, "has to be an object");
                }
                Scope scope(*this, key);
                return read(*member);
            }

            bool GetTiles(JsonView object, StringView key, size_t most, Vector<Tile>& out) {
                out.clear();
                return ForEach(object, key, most, [&](JsonView item) {
                    Tile tile;
                    if (!ReadTileText(item, "", tile)) {
                        return false;
                    }
                    out.push_back(tile);
                    return true;
                });
            }

            /// Four numbers, one per seat.
            bool GetSeatScores(JsonView object, StringView key, SeatScores& out) {
                const Optional<JsonView> list = GetArray(object, key);
                if (!list) {
                    return false;
                }
                if (list->Size() != static_cast<size_t>(kSeatCount)) {
                    return Fail(key, "has to be a list of four numbers");
                }
                size_t index = 0;
                for (const JsonView item : list->Items()) {
                    const Optional<int64_t> value = item.AsInt64();
                    if (!value || *value < std::numeric_limits<int>::min() || *value > kMaxCount) {
                        Scope scope(*this, key, static_cast<int>(index));
                        return Fail("", "has to be an integer");
                    }
                    out[index++] = static_cast<int>(*value);
                }
                return true;
            }

            // ----- the pieces -----

            bool ReadFormat() {
                const Optional<JsonView> member = FindParam(_view, "format");
                if (!member) {
                    return Fail("format", "is missing", OnlineViewErrorKind::Format);
                }
                const Optional<int64_t> number = member->AsInt64();
                if (!number) {
                    return Fail("format", "has to be an integer", OnlineViewErrorKind::Format);
                }
                if (*number != kOnlineViewFormat) {
                    return Fail("format", Format("is {}, this client reads {}", *number, kOnlineViewFormat), OnlineViewErrorKind::Format);
                }
                _t.format = kOnlineViewFormat;
                return true;
            }

            bool ReadMeld(JsonView item, Meld& meld) {
                if (!item.IsObject()) {
                    return Fail("", "has to be an object");
                }
                if (!GetNamed(item, "kind", kMeldKindNames, meld.kind)) {
                    return false;
                }
                const Optional<JsonView> tiles = GetArray(item, "tiles");
                if (!tiles) {
                    return false;
                }
                const size_t expected = static_cast<size_t>(MeldTileCount(meld.kind));
                if (tiles->Size() != expected) {
                    return Fail("tiles", Format("has {} tiles, a {} has {}", tiles->Size(), EnumUtils<MeldKind>::ToString(meld.kind), expected));
                }
                {
                    int index = 0;
                    for (const JsonView tile : tiles->Items()) {
                        Scope scope(*this, "tiles", index);
                        Tile read;
                        if (!ReadTileText(tile, "", read)) {
                            return false;
                        }
                        // The red five lies where `MeldFaces` puts it: the lowest tile of a chow can be it.
                        meld.red = meld.red || read.IsRed();
                        if (index++ == 0) {
                            meld.first = read.Plain();
                        }
                    }
                }
                return GetBool(item, "concealed", meld.concealed) && GetSeat(item, "from", meld.from, true) && GetBool(item, "fromDiscard", meld.fromDiscard) &&
                       GetTile(item, "claimed", meld.claimed, true);
            }

            bool ReadMelds(JsonView object, StringView key, Vector<Meld>& out) {
                out.clear();
                return ForEach(object, key, kViewMaxMelds, [&](JsonView item) {
                    Meld meld;
                    if (!ReadMeld(item, meld)) {
                        return false;
                    }
                    out.push_back(meld);
                    return true;
                });
            }

            /// The rules of the view's preset; `ReadRules` has to have succeeded.
            [[nodiscard]] const RuleSet& Rules() const {
                return _t.rules->rules;
            }

            /// Concealed kongs only, as many as the seat counts.
            bool ReadShownKongs(JsonView item, OnlineSeat& seat) {
                if (!ReadMelds(item, "shownKongs", seat.shownKongs)) {
                    return false;
                }
                if (seat.shownKongs.size() != static_cast<size_t>(seat.concealedKongs)) {
                    return Fail("shownKongs", Format("has {} items, concealedKongs says {}", seat.shownKongs.size(), seat.concealedKongs));
                }
                const bool kongs = eastl::all_of(seat.shownKongs.begin(), seat.shownKongs.end(), [](const Meld& meld) { return meld.concealed && meld.kind == MeldKind::Kong; });
                return kongs || Fail("shownKongs", "holds a meld that is no concealed kong");
            }

            bool GetIndicators(JsonView object, StringView key, DoraIndicators& out) {
                out.clear();
                return ForEach(object, key, kMostDoraIndicators, [&](JsonView item) {
                    Tile tile;
                    if (!ReadTileText(item, "", tile)) {
                        return false;
                    }
                    out.push_back(tile);
                    return true;
                });
            }

            /// Four booleans, one per seat.
            bool GetSeatFlags(JsonView object, StringView key, Array<bool, kSeatCount>& out) {
                const Optional<JsonView> list = GetArray(object, key);
                if (!list) {
                    return false;
                }
                if (list->Size() != static_cast<size_t>(kSeatCount)) {
                    return Fail(key, "has to be a list of four");
                }
                size_t index = 0;
                for (const JsonView item : list->Items()) {
                    const Optional<bool> flag = item.AsBool();
                    if (!flag) {
                        Scope scope(*this, key, static_cast<int>(index));
                        return Fail("", "has to be true or false");
                    }
                    out[index++] = *flag;
                }
                return true;
            }

            bool ReadSeat(JsonView item, OnlineSeat& seat) {
                if (!item.IsObject()) {
                    return Fail("", "has to be an object");
                }
                seat.shownKongs.clear();
                return GetEnum(item, "wind", seat.wind) && GetScore(item, "score", seat.score) && GetCount(item, "concealedCount", seat.concealedCount, kViewMaxConcealed) &&
                       ReadMelds(item, "melds", seat.melds) && GetCount(item, "concealedKongs", seat.concealedKongs, kViewMaxMelds) && GetTiles(item, "bonus", kViewMaxBonus, seat.bonus) &&
                       GetCount(item, "discardCount", seat.discardCount, kViewMaxPile) && GetBool(item, "calling", seat.calling) && (!Rules().shownConcealedKong || ReadShownKongs(item, seat));
            }

            bool ReadTurn(JsonView turn) {
                return GetNamed(turn, "phase", kTurnPhaseNames, _t.turn.phase) && GetSeat(turn, "current", _t.turn.current, true) && GetTile(turn, "pendingTile", _t.turn.pendingTile, true) &&
                       GetBool(turn, "yourTurn", _t.turn.yourTurn);
            }

            bool ReadSeats() {
                const Optional<JsonView> list = GetArray(_view, "seats");
                if (!list) {
                    return false;
                }
                if (list->Size() != static_cast<size_t>(kSeatCount)) {
                    return Fail("seats", "has to be a list of four");
                }
                int index = 0;
                for (const JsonView item : list->Items()) {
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
                return ForEach(_view, "discards", kViewMaxPile, [&](JsonView item) {
                    DiscardEntry entry;
                    if (!item.IsObject()) {
                        return Fail("", "has to be an object");
                    }
                    if (!GetTile(item, "tile", entry.tile, false) || !GetSeat(item, "seat", entry.seat, false)) {
                        return false;
                    }
                    _t.discards.push_back(entry);
                    return true;
                });
            }

            bool ReadActions() {
                _t.actions.clear();
                if (!_actions.IsArray()) {
                    Scope scope(*this, "actions");
                    return Fail("", "has to be a list");
                }
                int index = 0;
                for (const JsonView item : _actions.Items()) {
                    const std::expected<ControlAction, ControlError> action = ActionFromJson(item);
                    if (!action) {
                        Scope scope(*this, "actions", index);
                        return Fail("", action.error().message);
                    }
                    _t.actions.push_back(*action);
                    ++index;
                }
                return true;
            }

            bool ReadResultSeat(JsonView item, OnlineResultSeat& seat) {
                if (!item.IsObject()) {
                    return Fail("", "has to be an object");
                }
                return GetTiles(item, "concealed", kViewMaxConcealed, seat.concealed) && ReadMelds(item, "melds", seat.melds) && GetTiles(item, "bonus", kViewMaxBonus, seat.bonus);
            }

            bool ReadScoreLine(JsonView item, ScoreLine& line) {
                if (!item.IsObject()) {
                    return Fail("", "has to be an object");
                }
                return GetEnum(item, "kind", line.kind) && GetTile(item, "tile", line.tile, true) && GetCount(item, "points", line.points) && GetCount(item, "doubles", line.doubles);
            }

            /// The breakdown of one seat as `WriteBreakdown` writes it; the lines are bounded by what a hand can score.
            bool ReadBreakdown(JsonView json, ScoreBreakdown& out) {
                out.lines.clear();
                const bool lines = ForEach(json, "lines", static_cast<size_t>(kViewMaxScoreLines), [&](JsonView item) {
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
                const Optional<JsonView> limit = Need(json, "limitHand");
                if (!limit) {
                    return false;
                }
                if (limit->IsNull()) {
                    return true;
                }
                ScoreKind kind = ScoreKind::Win;
                if (!GetEnum(json, "limitHand", kind)) {
                    return false;
                }
                out.limitHand = kind;
                return true;
            }

            /// Only the winners' breakdowns are read: the score table shows their lines. A win with none to show is not a view of a
            /// table.
            bool ReadWinnersBreakdowns(const Array<JsonView, kSeatCount>& seats, OnlineResult& result) {
                for (ScoreBreakdown& breakdown : result.breakdowns) {
                    breakdown.ClearKeepingCapacity();
                }
                if (result.kind != ResultKind::Win) {
                    return true;
                }
                if (!IsSeat(result.winner)) {
                    return Fail("winner", "is null in a win");
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const size_t index = static_cast<size_t>(seat);
                    if (seat != result.winner && !result.alsoWon[index]) {
                        continue;
                    }
                    Scope scope(*this, "seats", seat);
                    ScoreBreakdown& out = result.breakdowns[index];
                    if (!InObject(seats[index], "breakdown", [&](JsonView breakdown) { return ReadBreakdown(breakdown, out); })) {
                        return false;
                    }
                    if (!out.won) {
                        Scope inner(*this, "breakdown");
                        return Fail("won", "is false for a winner of a won hand");
                    }
                }
                return true;
            }

            /// The further winners of one tile: of a win, each once and none of them `winner`.
            bool ReadAlsoWon(JsonView json, OnlineResult& result) {
                return ForEach(json, "alsoWon", static_cast<size_t>(kSeatCount - 1), [&](JsonView item) {
                    int64_t number = 0;
                    if (!ReadInt(item, "", 0, kSeatCount - 1, number)) {
                        return false;
                    }
                    bool& flag = result.alsoWon[static_cast<size_t>(number)];
                    if (result.kind != ResultKind::Win || static_cast<Seat>(number) == result.winner || flag) {
                        return Fail("", "is no further winner of the hand");
                    }
                    flag = true;
                    return true;
                });
            }

            /// The members of the result that only some rules have (`winner` and `kind` are read).
            bool ReadRuleResult(JsonView json, OnlineResult& result) {
                const RuleSet& rules = Rules();
                result.alsoWon = {};
                result.draw = DrawnKind::Exhaustive;
                result.waiting = {};
                result.nagashi = {};
                result.stakesLeft = 0;
                result.voidedStake = kNoSeat;
                result.uraIndicators.clear();
                if (rules.allRonWin && !ReadAlsoWon(json, result)) {
                    return false;
                }
                if (rules.abortiveDraws && !GetNamed(json, "draw", kDrawnKindNames, result.draw)) {
                    return false;
                }
                if ((rules.drawPool > 0 || rules.dealerRepeats) && !GetSeatFlags(json, "waiting", result.waiting)) {
                    return false;
                }
                if (rules.nagashiScore > 0 && !GetSeatFlags(json, "nagashi", result.nagashi)) {
                    return false;
                }
                if (rules.callingStake > 0) {
                    // A drawn hand leaves the stakes of its declarations on top of the earlier ones.
                    if (!GetCount(json, "stakesLeft", result.stakesLeft, kMaxTableStakes + kSeatCount)) {
                        return false;
                    }
                    if (FindParam(json, "voidedStake") && !GetSeat(json, "voidedStake", result.voidedStake, false)) {
                        return false;
                    }
                }
                return !rules.doraWall || !FindParam(json, "uraIndicators") || GetIndicators(json, "uraIndicators", result.uraIndicators);
            }

            bool ReadResult(JsonView json, OnlineResult& result) {
                if (!GetNamed(json, "kind", kResultKindNames, result.kind) || !GetSeat(json, "winner", result.winner, true) || !GetTile(json, "winningTile", result.winningTile, true)) {
                    return false;
                }
                const Optional<JsonView> source = Need(json, "source");
                if (!source) {
                    return false;
                }
                result.source = WinSource::SelfDraw;
                if (!source->IsNull() && !GetNamed(json, "source", kWinSourceNames, result.source)) {
                    return false;
                }
                if (!GetSeat(json, "from", result.from, true) || !GetBool(json, "loose", result.loose) || !GetBool(json, "lastLiveTile", result.lastLiveTile)) {
                    return false;
                }
                const Optional<JsonView> list = GetArray(json, "seats");
                if (!list) {
                    return false;
                }
                if (list->Size() != static_cast<size_t>(kSeatCount)) {
                    return Fail("seats", "has to be a list of four");
                }
                Array<JsonView, kSeatCount> seatViews;
                int index = 0;
                for (const JsonView item : list->Items()) {
                    Scope scope(*this, "seats", index);
                    if (!ReadResultSeat(item, result.seats[static_cast<size_t>(index)])) {
                        return false;
                    }
                    seatViews[static_cast<size_t>(index++)] = item;
                }
                return GetSeatScores(json, "scores", result.scores) && GetSeatScores(json, "deltas", result.deltas) && ReadRuleResult(json, result) && ReadWinnersBreakdowns(seatViews, result) &&
                       CheckWinningTile(result);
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

            /// The seat that acts is named whenever a hand is going on (`WriteTableState` writes null only in a finished turn).
            bool CheckCurrentSeat() {
                const bool going = _t.phase == SessionPhase::Playing && _t.turn.phase != Phase::Finished;
                if (going && !IsSeat(_t.turn.current)) {
                    Scope scope(*this, "turn");
                    return Fail("current", "is null while a hand is going on");
                }
                return true;
            }

            /// The lengths of a match are the rules' own (`MatchHandsOf`), and rules with a target score play one wind past it.
            bool ReadHandCounts() {
                if (!GetCount(_view, "handsTotal", _t.handsTotal, kMaxHandsPerMatch)) {
                    return false;
                }
                const RuleSet& rules = Rules();
                if (!MatchLengthOf(rules, _t.handsTotal)) {
                    return Fail("handsTotal", Format("is {}, a match has {} or {} hands", _t.handsTotal, MatchHandsOf(rules, MatchLength::Short), MatchHandsOf(rules, MatchLength::Full)));
                }
                MahjongSettings settings;
                ApplyPreset(settings, *_t.rules);
                settings.handsPerMatch = _t.handsTotal;
                return GetCount(_view, "handsPlayed", _t.handsPlayed, MaxHandsPlayed(settings));
            }

            /// What lies on the table and the viewer's furiten: members that only some rules have.
            bool ReadRuleMembers() {
                const RuleSet& rules = Rules();
                _t.doraIndicators.clear();
                _t.honba = 0;
                _t.tableStakes = 0;
                _t.furiten = false;
                if (rules.doraWall && !GetIndicators(_view, "doraIndicators", _t.doraIndicators)) {
                    return false;
                }
                if (rules.honbaPayment > 0 && !GetCount(_view, "honba", _t.honba, kMaxHonba)) {
                    return false;
                }
                if (rules.callingStake > 0 && !GetCount(_view, "tableStakes", _t.tableStakes, kMaxTableStakes)) {
                    return false;
                }
                return !rules.furiten || _t.phase != SessionPhase::Playing || GetBool(_view, "furiten", _t.furiten);
            }

            bool ReadRules() {
                return InObject(_view, "rules", [&](JsonView rules) {
                    StringView name;
                    if (!GetString(rules, "name", name)) {
                        return false;
                    }
                    // The name is judged before the hash is read, so a view of an unknown preset is reported by its name.
                    if (FindRulePreset(name) == nullptr) {
                        return Fail("name", Format("'{}' is no rule preset of this game", name), OnlineViewErrorKind::Rules);
                    }
                    StringView hash;
                    if (!GetString(rules, "hash", hash)) {
                        return false;
                    }
                    const std::expected<const RulePreset*, PresetIdentityError> preset = ResolvePresetIdentity(name, hash);
                    if (!preset) {
                        return Fail("hash", Format("is '{}', the preset has {} here", hash, RulesHashText(preset.error().preset->hash)), OnlineViewErrorKind::Rules);
                    }
                    _t.rules = *preset;
                    return true;
                });
            }

            /// The room's setting; missing or not a boolean is false, never a read error (additive key: `src/Mahjong/Online/CLAUDE.md`).
            void ReadHintsAllowed() {
                _t.hintsAllowed = GetParamBool(_view, kHintsAllowedKey).value_or(false);
            }

            void ReadTable() {
                int64_t number = 0;
                ReadHintsAllowed();
                const bool good = ReadRules() && GetNamed(_view, "phase", kSessionPhaseNames, _t.phase) && GetSeat(_view, "seat", _t.seat, false) && GetEnum(_view, "seatWind", _t.seatWind) &&
                                  GetEnum(_view, "roundWind", _t.roundWind) && GetSeat(_view, "east", _t.east, false) && GetTiles(_view, "hand", kViewMaxConcealed, _t.hand) &&
                                  InObject(_view, "turn", [&](JsonView turn) { return ReadTurn(turn); }) && ReadSeats() && ReadDiscards() && GetCount(_view, "wall", _t.wall, kViewMaxPile) &&
                                  ReadHandCounts() && CheckCurrentSeat() && GetInt(_view, "version", 0, std::numeric_limits<int64_t>::max(), number) && GetSeatFlags(_view, "ready", _t.ready) &&
                                  ReadRuleMembers() && ReadActions();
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
                InObject(_view, "result", [&](JsonView json) { return ReadResult(json, *_t.result); });
            }

            JsonView _view;
            JsonView _actions;
            OnlineTable& _t;
            Array<PathPart, kMaxPathDepth> _path;
            int _depth = 0;
            String _word;
            OnlineViewError _error;
            bool _failed = false;
        };

    }  // namespace

    HandResult HandResultOf(const OnlineResult& result) {
        return {.kind = result.kind,
                .winner = result.winner,
                .winningTile = result.winningTile,
                .source = result.source,
                .from = result.from,
                .loose = result.loose,
                .lastLiveTile = result.lastLiveTile,
                .alsoWon = result.alsoWon,
                .draw = result.draw};
    }

    std::expected<void, OnlineViewError> ReadOnlineView(JsonView view, JsonView actions, OnlineTable& out, OnlineTable& scratch) {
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

    std::expected<void, OnlineViewError> ReadOnlineView(JsonView view, JsonView actions, OnlineTable& out) {
        OnlineTable scratch;
        return ReadOnlineView(view, actions, out, scratch);
    }

}  // namespace BECore::Mahjong
