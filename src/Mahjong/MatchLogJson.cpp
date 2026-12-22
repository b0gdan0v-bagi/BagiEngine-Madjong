#include "MatchLogJson.h"

#include <BECore/Control/ControlParams.h>
#include <BECore/File/TextReader.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Rules/RulePresets.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kEventStart = "start";
        constexpr StringView kEventHand = "hand";
        constexpr StringView kEventAction = "action";
        constexpr StringView kEventSettlement = "settlement";
        constexpr StringView kEventEnd = "end";
        constexpr StringView kByPerson = "person";
        constexpr StringView kByComputer = "computer";
        constexpr StringView kPlatformDesktop = "desktop";
        constexpr StringView kPlatformWeb = "web";
        constexpr StringView kPlatformUnknown = "unknown";
        constexpr StringView kNicknameKey = "nickname";
        constexpr StringView kStateKey = "state";
        constexpr StringView kRulesKey = "rules";
        constexpr unsigned char kFirstPrintableByte = 0x20;
        constexpr unsigned char kDeleteByte = 0x7F;

        StringView EventName(MatchLogKind kind) {
            switch (kind) {
                case MatchLogKind::Start:
                    return kEventStart;
                case MatchLogKind::Hand:
                    return kEventHand;
                case MatchLogKind::Action:
                    return kEventAction;
                case MatchLogKind::Settlement:
                    return kEventSettlement;
                case MatchLogKind::End:
                    return kEventEnd;
            }
            return kEventStart;
        }

        void WriteWinds(JsonWriter& writer, const SeatWinds& winds) {
            writer.BeginArray();
            for (const Wind wind : winds) {
                writer.Value(EnumUtils<Wind>::ToString(wind));
            }
            writer.EndArray();
        }

        void WriteSeatsInOrder(JsonWriter& writer, const Array<Seat, kSeatCount>& seats) {
            writer.BeginArray();
            for (const Seat seat : seats) {
                writer.Value(seat);
            }
            writer.EndArray();
        }

        void WriteLevels(JsonWriter& writer, const SeatLevels& levels) {
            writer.BeginArray();
            for (const ComputerLevel level : levels) {
                writer.Value(LevelNumber(level));
            }
            writer.EndArray();
        }

        void WriteSettings(JsonWriter& writer, const MahjongSettings& settings) {
            writer.BeginObject();
            writer.Member("flowers", settings.flowers);
            writer.Member("handsPerMatch", settings.handsPerMatch);
            writer.Member("limit", settings.limit);
            writer.Member("replayDrawnHand", settings.replayDrawnHand);
            writer.Key(kRulesKey);
            WriteRules(writer, settings);
            writer.Member("startingScore", settings.startingScore);
            writer.EndObject();
        }

        void WriteState(JsonWriter& writer, const FixedStart& state) {
            writer.BeginObject();
            writer.Key("deal");
            WriteFixedDeal(writer, state.deal);
            writer.Member("handsPlayed", state.handsPlayed);
            if (state.honba > 0) {
                writer.Member("honba", state.honba);
            }
            writer.Key("scores");
            WriteSeatScores(writer, state.scores);
            if (state.tableStakes > 0) {
                writer.Member("tableStakes", state.tableStakes);
            }
            writer.EndObject();
        }

        // ----- reading: every read is checked, the error names the member -----

        using Failure = std::unexpected<String>;

        Failure Fail(StringView member, StringView what) {
            return std::unexpected(Format("{}: {}", member, what));
        }

        /// The decoded text of a string value: a view into the document when it holds no escape, else @p scratch.
        StringView TextOf(JsonView value, String& scratch) {
            if (const Optional<StringView> text = value.Text()) {
                return *text;
            }
            value.ReadText(scratch);
            return scratch;
        }

        std::expected<int64_t, String> ReadInt(JsonView object, StringView key, int64_t low, int64_t high) {
            const Optional<int64_t> value = GetParamInt(object, key);
            if (!value) {
                return Fail(key, "has to be an integer");
            }
            if (*value < low || *value > high) {
                return Fail(key, Format("is out of range ({}..{})", low, high));
            }
            return *value;
        }

        std::expected<int, String> ReadIntMember(JsonView object, StringView key) {
            const auto value = ReadInt(object, key, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
            if (!value) {
                return std::unexpected(value.error());
            }
            return static_cast<int>(*value);
        }

        /// An `int` member that may be left out (then 0).
        std::expected<int, String> ReadOptionalIntMember(JsonView object, StringView key) {
            if (!FindParam(object, key)) {
                return 0;
            }
            return ReadIntMember(object, key);
        }

        std::expected<bool, String> ReadBool(JsonView object, StringView key) {
            const Optional<bool> value = GetParamBool(object, key);
            if (!value) {
                return Fail(key, "has to be true or false");
            }
            return *value;
        }

        std::expected<String, String> ReadString(JsonView object, StringView key) {
            const Optional<String> value = GetParamString(object, key);
            if (!value) {
                return Fail(key, "has to be a string");
            }
            return *value;
        }

        std::expected<Seat, String> ReadSeat(JsonView object, StringView key) {
            const auto value = ReadInt(object, key, 0, kSeatCount - 1);
            if (!value) {
                return std::unexpected(value.error());
            }
            return static_cast<Seat>(*value);
        }

        std::expected<Seat, String> ReadSeatOrNull(JsonView object, StringView key) {
            const Optional<JsonView> member = FindParam(object, key);
            if (member && member->IsNull()) {
                return kNoSeat;
            }
            return ReadSeat(object, key);
        }

        std::expected<Wind, String> ReadWindText(StringView text, StringView member) {
            const Optional<Wind> wind = EnumUtils<Wind>::Cast(text);
            if (!wind) {
                return Fail(member, Format("is not a wind: \"{}\"", text));
            }
            return *wind;
        }

        std::expected<Wind, String> ReadWind(JsonView object, StringView key) {
            const auto text = ReadString(object, key);
            if (!text) {
                return std::unexpected(text.error());
            }
            return ReadWindText(*text, key);
        }

        std::expected<JsonView, String> ReadArray(JsonView object, StringView key, size_t size) {
            const Optional<JsonView> member = FindParam(object, key);
            if (!member || !member->IsArray()) {
                return Fail(key, "has to be an array");
            }
            if (member->Size() != size) {
                return Fail(key, Format("has to have {} entries", size));
            }
            return *member;
        }

        std::expected<Tile, String> ReadTileItem(JsonView item, StringView member) {
            if (!item.IsString()) {
                return Fail(member, "has to hold tiles as strings");
            }
            String scratch;
            const StringView text = TextOf(item, scratch);
            const Optional<Tile> tile = TryParse(text);
            if (!tile) {
                return Fail(member, Format("is not a tile: \"{}\"", text));
            }
            return *tile;
        }

        std::expected<Vector<Tile>, String> ReadTiles(JsonView object, StringView key) {
            const Optional<JsonView> member = FindParam(object, key);
            if (!member || !member->IsArray()) {
                return Fail(key, "has to be an array of tiles");
            }
            Vector<Tile> tiles;
            for (const JsonView item : member->Items()) {
                const auto tile = ReadTileItem(item, key);
                if (!tile) {
                    return std::unexpected(tile.error());
                }
                tiles.push_back(*tile);
            }
            return tiles;
        }

        std::expected<SeatScores, String> ReadSeatScores(JsonView object, StringView key) {
            const auto list = ReadArray(object, key, kSeatCount);
            if (!list) {
                return std::unexpected(list.error());
            }
            SeatScores scores{};
            size_t index = 0;
            for (const JsonView item : list->Items()) {
                const Optional<int64_t> value = item.AsInt64();
                if (!value || *value < std::numeric_limits<int>::min() || *value > std::numeric_limits<int>::max()) {
                    return Fail(key, "has to hold integers");
                }
                scores[index++] = static_cast<int>(*value);
            }
            return scores;
        }

        /// A set of seats as an array, in any order, none twice.
        std::expected<Array<bool, kSeatCount>, String> ReadSeatSet(JsonView object, StringView key) {
            const Optional<JsonView> member = FindParam(object, key);
            if (!member || !member->IsArray()) {
                return Fail(key, "has to be an array");
            }
            Array<bool, kSeatCount> seats{};
            for (const JsonView item : member->Items()) {
                const Optional<int64_t> value = item.AsInt64();
                if (!value || *value < 0 || *value >= kSeatCount || seats[static_cast<size_t>(*value)]) {
                    return Fail(key, "has to hold seats 0..3, each once");
                }
                seats[static_cast<size_t>(*value)] = true;
            }
            return seats;
        }

        /// The `levels` of a `start`: of a version before `kMatchLogScaleVersion` they are old numbers (1..10), converted once as
        /// `LevelFromOldNumber` says; of a later one levels of the scale, `kMinLevel`..`kMaxLevel`.
        std::expected<SeatLevels, String> ReadSeatLevels(JsonView object, StringView key, bool oldNumbers) {
            const auto list = ReadArray(object, key, kSeatCount);
            if (!list) {
                return std::unexpected(list.error());
            }
            SeatLevels levels = UniformLevels(kDefaultLevel);
            size_t index = 0;
            for (const JsonView item : list->Items()) {
                const Optional<int64_t> number = item.AsInt64();
                const Optional<ComputerLevel> level = !number ? std::nullopt : oldNumbers ? LevelFromOldNumber(*number) : LevelOf(*number);
                if (!level) {
                    return Fail(key, Format("has to hold integers {}..{}", kMinLevel, oldNumbers ? kRetiredMaxLevel : kMaxLevel));
                }
                levels[index++] = *level;
            }
            return levels;
        }

        /// The error of a read inside the member `parent`, with the path in front (`state.deal.hands[2]: ...`).
        String Under(StringView parent, const String& error) {
            return Format("{}.{}", parent, error);
        }

        /// A list of tiles: an array of notation strings or one text of notation.
        std::expected<Vector<Tile>, String> ReadTileList(JsonView value, StringView member) {
            if (value.IsString()) {
                String scratch;
                const StringView text = TextOf(value, scratch);
                Optional<Vector<Tile>> tiles = ParseTiles(text);
                if (!tiles) {
                    return Fail(member, Format("is not a text of tiles: \"{}\"", text));
                }
                return std::move(*tiles);
            }
            if (!value.IsArray()) {
                return Fail(member, "has to be an array of tiles or a text of tiles");
            }
            Vector<Tile> tiles;
            for (const JsonView item : value.Items()) {
                const auto tile = ReadTileItem(item, member);
                if (!tile) {
                    return std::unexpected(tile.error());
                }
                tiles.push_back(*tile);
            }
            return tiles;
        }

        /// A tile list that may be left out (then empty).
        std::expected<Vector<Tile>, String> ReadOptionalTileList(JsonView object, StringView key) {
            const Optional<JsonView> member = FindParam(object, key);
            if (!member) {
                return Vector<Tile>();
            }
            return ReadTileList(*member, key);
        }

        std::expected<FixedStart, String> StateFromJson(JsonView json) {
            if (!json.IsObject()) {
                return Fail(kStateKey, "has to be an object");
            }
            FixedStart state;
            const String dealPath = Under(kStateKey, "deal");
            const Optional<JsonView> deal = FindParam(json, "deal");
            if (!deal) {
                return Fail(dealPath, "has to be an object");
            }
            auto read = FixedDealFromJson(*deal);
            if (!read) {
                return std::unexpected(Under(dealPath, read.error()));
            }
            state.deal = std::move(*read);
            const auto handsPlayed = ReadIntMember(json, "handsPlayed");
            if (!handsPlayed) {
                return std::unexpected(Under(kStateKey, handsPlayed.error()));
            }
            state.handsPlayed = *handsPlayed;
            const auto scores = ReadSeatScores(json, "scores");
            if (!scores) {
                return std::unexpected(Under(kStateKey, scores.error()));
            }
            state.scores = *scores;
            const auto honba = ReadOptionalIntMember(json, "honba");
            if (!honba) {
                return std::unexpected(Under(kStateKey, honba.error()));
            }
            state.honba = *honba;
            const auto tableStakes = ReadOptionalIntMember(json, "tableStakes");
            if (!tableStakes) {
                return std::unexpected(Under(kStateKey, tableStakes.error()));
            }
            state.tableStakes = *tableStakes;
            return state;
        }

        /// Absent is none; a string that breaks the limits of `kMatchLogNicknameVersion` is refused, not trimmed.
        std::expected<String, String> ReadNickname(JsonView object) {
            if (!FindParam(object, kNicknameKey)) {
                return String();
            }
            auto nickname = ReadString(object, kNicknameKey);
            if (!nickname) {
                return nickname;
            }
            if (nickname->size() > kMaxMatchLogNicknameBytes) {
                return Fail(kNicknameKey, Format("has to be at most {} bytes", kMaxMatchLogNicknameBytes));
            }
            for (const char character : *nickname) {
                const auto byte = static_cast<unsigned char>(character);
                if (byte < kFirstPrintableByte || byte == kDeleteByte) {
                    return Fail(kNicknameKey, "has to hold no control character");
                }
            }
            return nickname;
        }

        std::expected<MatchLogOrigin, String> ReadOrigin(JsonView object) {
            const auto platform = ReadString(object, "platform");
            if (!platform) {
                return std::unexpected(platform.error());
            }
            MatchLogOrigin origin;
            if (*platform == kPlatformDesktop) {
                origin.platform = MatchPlatform::Desktop;
            } else if (*platform == kPlatformWeb) {
                origin.platform = MatchPlatform::Web;
            } else if (*platform != kPlatformUnknown) {
                return Fail("platform", Format("has to be desktop, web or unknown: \"{}\"", *platform));
            }
            const auto build = ReadString(object, "build");
            if (!build) {
                return std::unexpected(build.error());
            }
            const auto gameVersion = ReadString(object, "gameVersion");
            if (!gameVersion) {
                return std::unexpected(gameVersion.error());
            }
            origin.build = *build;
            origin.gameVersion = *gameVersion;
            return origin;
        }

        /// Puts the rules of the preset that @p json names into @p settings, when the log's hash is still the preset's.
        std::expected<void, String> ReadRules(JsonView json, MahjongSettings& settings) {
            if (!json.IsObject()) {
                return Fail(kRulesKey, "has to be an object");
            }
            const auto name = ReadString(json, "name");
            if (!name) {
                return std::unexpected(Under(kRulesKey, name.error()));
            }
            const auto hash = ReadString(json, "hash");
            if (!hash) {
                return std::unexpected(Under(kRulesKey, hash.error()));
            }
            const std::expected<const RulePreset*, PresetIdentityError> preset = ResolvePresetIdentity(*name, *hash);
            if (!preset) {
                if (preset.error().kind == PresetIdentityError::Kind::UnknownName) {
                    return std::unexpected(Under(kRulesKey, Format("name: is no rule preset of this game: \"{}\"", *name)));
                }
                return std::unexpected(
                    Under(kRulesKey, Format("hash: the rules of the preset \"{}\" have the hash {} here, the log says \"{}\"", *name, RulesHashText(preset.error().preset->hash), *hash)));
            }
            ApplyPreset(settings, **preset);
            return {};
        }

        std::expected<MahjongSettings, String> ReadSettings(JsonView object, int version) {
            const Optional<JsonView> member = FindParam(object, "settings");
            if (!member || !member->IsObject()) {
                return Fail("settings", "has to be an object");
            }
            MahjongSettings settings;
            const auto hands = ReadIntMember(*member, "handsPerMatch");
            const auto flowers = ReadBool(*member, "flowers");
            const auto replay = ReadBool(*member, "replayDrawnHand");
            const auto limit = ReadIntMember(*member, "limit");
            const auto starting = ReadIntMember(*member, "startingScore");
            if (!hands) {
                return Fail("settings", hands.error());
            }
            if (!flowers) {
                return Fail("settings", flowers.error());
            }
            if (!replay) {
                return Fail("settings", replay.error());
            }
            if (!limit) {
                return Fail("settings", limit.error());
            }
            if (!starting) {
                return Fail("settings", starting.error());
            }
            settings.replayDrawnHand = *replay;
            if (version >= kMatchLogRulesVersion) {
                if (const Optional<JsonView> rules = FindParam(*member, kRulesKey)) {
                    if (const std::expected<void, String> read = ReadRules(*rules, settings); !read) {
                        return Fail("settings", read.error());
                    }
                }
            }
            // After the rules, which bring values of their own: the log's are what its match was played with
            settings.handsPerMatch = *hands;
            settings.startingScore = *starting;
            settings.limit = *limit;
            if (settings.rules.flowers && !*flowers) {
                const StringView name = RulesNameOf(settings);
                return Fail("settings", Format("flowers: has to be true under the rules preset \"{}\"", name));
            }
            settings.flowers = *flowers;
            return settings;
        }

        std::expected<MatchLogEvent, String> StartFromJson(JsonView json) {
            MatchLogEvent event;
            event.kind = MatchLogKind::Start;
            const auto version = ReadIntMember(json, "version");
            if (!version) {
                return std::unexpected(version.error());
            }
            if (*version < kMatchLogOldestVersion || *version > kMatchLogFormatVersion) {
                return Fail("version", Format("is not a version this reader knows: {}", *version));
            }
            const auto seed = ReadInt(json, "seed", 0, std::numeric_limits<uint32_t>::max());
            if (!seed) {
                return std::unexpected(seed.error());
            }
            event.seed = static_cast<uint32_t>(*seed);
            const auto settings = ReadSettings(json, *version);
            if (!settings) {
                return std::unexpected(settings.error());
            }
            event.settings = *settings;
            const auto letters = ReadString(json, "seats");
            if (!letters) {
                return std::unexpected(letters.error());
            }
            const Optional<SeatSetup> seats = ReadSeats(*letters);
            if (!seats) {
                return Fail("seats", Format("has to be four letters, P for a person and C for a computer: \"{}\"", *letters));
            }
            event.seats = *seats;
            if (*version >= kMatchLogOriginVersion) {
                const auto origin = ReadOrigin(json);
                if (!origin) {
                    return std::unexpected(origin.error());
                }
                event.origin = *origin;
            }
            if (*version >= kMatchLogNicknameVersion) {
                auto nickname = ReadNickname(json);
                if (!nickname) {
                    return std::unexpected(nickname.error());
                }
                event.origin.nickname = std::move(*nickname);
            }
            if (*version >= kMatchLogStateVersion) {
                if (const Optional<JsonView> state = FindParam(json, kStateKey)) {
                    auto read = StateFromJson(*state);
                    if (!read) {
                        return std::unexpected(read.error());
                    }
                    event.state = std::move(*read);
                }
            }
            if (*version >= kMatchLogSeatLevelsVersion) {
                const auto levels = ReadSeatLevels(json, "levels", *version < kMatchLogScaleVersion);
                if (!levels) {
                    return std::unexpected(levels.error());
                }
                event.levels = *levels;
            } else if (*version >= kMatchLogNumberLevelVersion) {
                const auto number = ReadInt(json, "level", kMinLevel, kRetiredMaxLevel);
                if (!number) {
                    return std::unexpected(number.error());
                }
                event.levels = UniformLevels(*LevelFromOldNumber(*number));
            } else if (*version >= kMatchLogLevelVersion) {
                const auto name = ReadString(json, "level");
                if (!name) {
                    return std::unexpected(name.error());
                }
                const StringView levelName = *name;
                if (levelName == kMatchLogRetiredLevelName) {
                    event.levels = UniformLevels(*LevelFromOldNumber(5));
                    return event;
                }
                const Optional<ComputerLevel> level = TryParseLevelName(levelName);
                if (!level) {
                    return Fail("level", Format("has to be easy or normal in version {}: \"{}\"", kMatchLogLevelVersion, *name));
                }
                event.levels = UniformLevels(*level);
            } else {
                event.levels = UniformLevels(*LevelFromOldNumber(5));
            }
            return event;
        }

        std::expected<MatchLogEvent, String> HandFromJson(JsonView json) {
            MatchLogEvent event;
            event.kind = MatchLogKind::Hand;
            const auto number = ReadInt(json, "number", 0, std::numeric_limits<int>::max());
            const auto east = ReadSeat(json, "east");
            const auto round = ReadWind(json, "roundWind");
            if (!number) {
                return std::unexpected(number.error());
            }
            if (!east) {
                return std::unexpected(east.error());
            }
            if (!round) {
                return std::unexpected(round.error());
            }
            event.number = static_cast<int>(*number);
            event.east = *east;
            event.roundWind = *round;

            const auto winds = ReadArray(json, "winds", kSeatCount);
            if (!winds) {
                return std::unexpected(winds.error());
            }
            size_t index = 0;
            for (const JsonView item : winds->Items()) {
                if (!item.IsString()) {
                    return Fail("winds", "has to hold wind names as strings");
                }
                String scratch;
                const auto wind = ReadWindText(TextOf(item, scratch), "winds");
                if (!wind) {
                    return std::unexpected(wind.error());
                }
                event.winds[index++] = *wind;
            }

            const auto deal = ReadArray(json, "deal", kSeatCount);
            if (!deal) {
                return std::unexpected(deal.error());
            }
            index = 0;
            for (const JsonView entry : deal->Items()) {
                const auto concealed = ReadTiles(entry, "concealed");
                if (!concealed) {
                    return Fail(Format("deal[{}]", index), concealed.error());
                }
                const auto bonus = ReadTiles(entry, "bonus");
                if (!bonus) {
                    return Fail(Format("deal[{}]", index), bonus.error());
                }
                event.concealed[index] = *concealed;
                event.bonus[index] = *bonus;
                ++index;
            }
            return event;
        }

        std::expected<MatchLogEvent, String> ActionFromEventJson(JsonView json) {
            MatchLogEvent event;
            event.kind = MatchLogKind::Action;
            const auto seat = ReadSeat(json, "seat");
            if (!seat) {
                return std::unexpected(seat.error());
            }
            event.seat = *seat;
            const auto by = ReadString(json, "by");
            if (!by) {
                return std::unexpected(by.error());
            }
            if (*by == kByPerson) {
                event.by = SeatKind::Person;
            } else if (*by == kByComputer) {
                event.by = SeatKind::Computer;
            } else {
                return Fail("by", "has to be \"person\" or \"computer\"");
            }
            const Optional<JsonView> action = FindParam(json, "action");
            if (!action || !action->IsObject()) {
                return Fail("action", "has to be an object");
            }
            const std::expected<ControlAction, ControlError> parsed = ActionFromJson(*action);
            if (!parsed) {
                return Fail("action", parsed.error().message);
            }
            if (parsed->nextHand) {
                return Fail("action", "next_hand is no action of a seat");
            }
            event.action = parsed->hand;
            return event;
        }

        std::expected<MatchLogEvent, String> SettlementFromJson(JsonView json) {
            MatchLogEvent event;
            event.kind = MatchLogKind::Settlement;
            HandSettlement& settlement = event.settlement;
            const auto kind = ReadString(json, "kind");
            if (!kind) {
                return std::unexpected(kind.error());
            }
            const Optional<ResultKind> resultKind = ValueOf(kResultKindNames, *kind);
            if (!resultKind) {
                return Fail("kind", "has to be \"win\" or \"drawn\"");
            }
            settlement.kind = *resultKind;
            const auto winner = ReadSeatOrNull(json, "winner");
            const auto east = ReadSeat(json, "east");
            const auto round = ReadWind(json, "roundWind");
            const auto scores = ReadSeatScores(json, "scores");
            const auto deltas = ReadSeatScores(json, "deltas");
            if (!winner) {
                return std::unexpected(winner.error());
            }
            if (!east) {
                return std::unexpected(east.error());
            }
            if (!round) {
                return std::unexpected(round.error());
            }
            if (!scores) {
                return std::unexpected(scores.error());
            }
            if (!deltas) {
                return std::unexpected(deltas.error());
            }
            settlement.winner = *winner;
            settlement.east = *east;
            settlement.roundWind = *round;
            settlement.scores = *scores;
            settlement.deltas = *deltas;
            if (FindParam(json, "alsoWon")) {
                const auto alsoWon = ReadSeatSet(json, "alsoWon");
                if (!alsoWon) {
                    return std::unexpected(alsoWon.error());
                }
                settlement.alsoWon = *alsoWon;
            }
            if (FindParam(json, "draw")) {
                const auto name = ReadString(json, "draw");
                if (!name) {
                    return std::unexpected(name.error());
                }
                const Optional<DrawnKind> draw = ValueOf(kDrawnKindNames, *name);
                if (!draw) {
                    return Fail("draw", Format("is not a way a hand is drawn: \"{}\"", *name));
                }
                settlement.draw = *draw;
            }
            if (FindParam(json, "stakesLeft")) {
                const auto stakesLeft = ReadIntMember(json, "stakesLeft");
                if (!stakesLeft) {
                    return std::unexpected(stakesLeft.error());
                }
                settlement.stakesLeft = *stakesLeft;
            }
            return event;
        }

        std::expected<MatchLogEvent, String> EndFromJson(JsonView json) {
            MatchLogEvent event;
            event.kind = MatchLogKind::End;
            const auto scores = ReadSeatScores(json, "scores");
            if (!scores) {
                return std::unexpected(scores.error());
            }
            event.scores = *scores;
            const auto standings = ReadArray(json, "standings", kSeatCount);
            if (!standings) {
                return std::unexpected(standings.error());
            }
            size_t index = 0;
            for (const JsonView item : standings->Items()) {
                const Optional<int64_t> value = item.AsInt64();
                if (!value || *value < 0 || *value >= kSeatCount) {
                    return Fail("standings", "has to hold seats 0..3");
                }
                event.standings[index++] = static_cast<Seat>(*value);
            }
            return event;
        }

    }  // namespace

    StringView PlatformName(MatchPlatform platform) {
        switch (platform) {
            case MatchPlatform::Desktop:
                return kPlatformDesktop;
            case MatchPlatform::Web:
                return kPlatformWeb;
            case MatchPlatform::Unknown:
                break;
        }
        return kPlatformUnknown;
    }

    void WriteFixedDeal(JsonWriter& writer, const FixedDeal& deal) {
        writer.BeginObject();
        if (!deal.dora.empty()) {
            writer.Key("dora");
            WriteTiles(writer, deal.dora);
        }
        writer.Member("east", deal.east);
        writer.Key("hands");
        writer.BeginArray();
        for (const Vector<Tile>& hand : deal.hands) {
            WriteTiles(writer, hand);
        }
        writer.EndArray();
        writer.Key("live");
        WriteTiles(writer, deal.live);
        if (deal.liveAfterDeal) {
            writer.Member("liveAfterDeal", *deal.liveAfterDeal);
        }
        writer.Key("loose");
        WriteTiles(writer, deal.loose);
        if (!deal.ura.empty()) {
            writer.Key("ura");
            WriteTiles(writer, deal.ura);
        }
        writer.EndObject();
    }

    String FixedDealText(const FixedDeal& deal) {
        String text;
        JsonWriter writer(text);
        WriteFixedDeal(writer, deal);
        return text;
    }

    std::expected<FixedDeal, String> FixedDealFromJson(JsonView json) {
        if (!json.IsObject()) {
            return Fail("deal", "has to be an object");
        }
        FixedDeal deal;
        const auto hands = ReadArray(json, "hands", kSeatCount);
        if (!hands) {
            return std::unexpected(hands.error());
        }
        size_t seat = 0;
        for (const JsonView item : hands->Items()) {
            const String member = Format("hands[{}]", seat);
            auto tiles = ReadTileList(item, member);
            if (!tiles) {
                return std::unexpected(tiles.error());
            }
            if (tiles->size() != static_cast<size_t>(kDealtTiles)) {
                return Fail(member, Format("needs {} tiles, has {}", kDealtTiles, tiles->size()));
            }
            deal.hands[seat++] = std::move(*tiles);
        }
        auto live = ReadOptionalTileList(json, "live");
        if (!live) {
            return std::unexpected(live.error());
        }
        deal.live = std::move(*live);
        auto loose = ReadOptionalTileList(json, "loose");
        if (!loose) {
            return std::unexpected(loose.error());
        }
        deal.loose = std::move(*loose);
        auto dora = ReadOptionalTileList(json, "dora");
        if (!dora) {
            return std::unexpected(dora.error());
        }
        deal.dora = std::move(*dora);
        auto ura = ReadOptionalTileList(json, "ura");
        if (!ura) {
            return std::unexpected(ura.error());
        }
        deal.ura = std::move(*ura);
        if (FindParam(json, "east")) {
            const auto east = ReadSeat(json, "east");
            if (!east) {
                return std::unexpected(east.error());
            }
            deal.east = *east;
        }
        if (FindParam(json, "liveAfterDeal")) {
            const auto after = ReadIntMember(json, "liveAfterDeal");
            if (!after) {
                return std::unexpected(after.error());
            }
            deal.liveAfterDeal = *after;
        }
        return deal;
    }

    void WriteEvent(JsonWriter& writer, const MatchLogEvent& event, EventBreakdowns breakdowns) {
        writer.BeginObject();
        switch (event.kind) {
            case MatchLogKind::Start: {
                writer.Member("build", event.origin.build);
                writer.Member("event", EventName(event.kind));
                writer.Member("gameVersion", event.origin.gameVersion);
                writer.Key("levels");
                WriteLevels(writer, event.levels);
                if (!event.origin.nickname.empty()) {
                    writer.Member("nickname", event.origin.nickname);
                }
                writer.Member("platform", PlatformName(event.origin.platform));
                writer.Member("seats", SeatsToLetters(event.seats));
                writer.Member("seed", event.seed);
                writer.Key("settings");
                WriteSettings(writer, event.settings);
                if (event.state) {
                    writer.Key("state");
                    WriteState(writer, *event.state);
                }
                writer.Member("version", kMatchLogFormatVersion);
                break;
            }
            case MatchLogKind::Hand: {
                writer.Key("deal");
                writer.BeginArray();
                for (size_t seat = 0; seat < kSeatCount; ++seat) {
                    writer.BeginObject();
                    writer.Key("bonus");
                    WriteTiles(writer, event.bonus[seat]);
                    writer.Key("concealed");
                    WriteTiles(writer, event.concealed[seat]);
                    writer.EndObject();
                }
                writer.EndArray();
                writer.Member("east", event.east);
                writer.Member("event", EventName(event.kind));
                writer.Member("number", event.number);
                writer.Member("roundWind", EnumUtils<Wind>::ToString(event.roundWind));
                writer.Key("winds");
                WriteWinds(writer, event.winds);
                break;
            }
            case MatchLogKind::Action:
                writer.Key("action");
                WriteAction(writer, event.action);
                writer.Member("by", event.by == SeatKind::Person ? kByPerson : kByComputer);
                writer.Member("event", EventName(event.kind));
                writer.Member("seat", event.seat);
                break;
            case MatchLogKind::Settlement: {
                const HandSettlement& settlement = event.settlement;
                if (eastl::find(settlement.alsoWon.begin(), settlement.alsoWon.end(), true) != settlement.alsoWon.end()) {
                    writer.Key("alsoWon");
                    writer.BeginArray();
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        if (settlement.alsoWon[seat]) {
                            writer.Value(seat);
                        }
                    }
                    writer.EndArray();
                }
                writer.Key("deltas");
                WriteSeatScores(writer, settlement.deltas);
                if (settlement.draw != DrawnKind::Exhaustive) {
                    writer.Member("draw", NameOf(kDrawnKindNames, settlement.draw, "exhaustive"));
                }
                writer.Member("east", settlement.east);
                writer.Member("event", EventName(event.kind));
                writer.Member("kind", NameOf(kResultKindNames, settlement.kind, "drawn"));
                writer.Member("roundWind", EnumUtils<Wind>::ToString(settlement.roundWind));
                writer.Key("scores");
                WriteSeatScores(writer, settlement.scores);
                if (breakdowns == EventBreakdowns::Keep) {
                    writer.Key("seats");
                    writer.BeginArray();
                    for (const ScoreBreakdown& breakdown : settlement.breakdowns) {
                        writer.BeginObject();
                        writer.Key("breakdown");
                        WriteBreakdown(writer, breakdown);
                        writer.EndObject();
                    }
                    writer.EndArray();
                }
                if (settlement.stakesLeft != 0) {
                    writer.Member("stakesLeft", settlement.stakesLeft);
                }
                writer.Key("winner");
                WriteSeatOrNull(writer, settlement.winner);
                break;
            }
            case MatchLogKind::End:
                writer.Member("event", EventName(event.kind));
                writer.Key("scores");
                WriteSeatScores(writer, event.scores);
                writer.Key("standings");
                WriteSeatsInOrder(writer, event.standings);
                break;
        }
        writer.EndObject();
    }

    String EventText(const MatchLogEvent& event, EventBreakdowns breakdowns) {
        String text;
        JsonWriter writer(text);
        WriteEvent(writer, event, breakdowns);
        return text;
    }

    void AppendEventLine(String& out, const MatchLogEvent& event, EventBreakdowns breakdowns) {
        {
            JsonWriter writer(out);
            WriteEvent(writer, event, breakdowns);
        }
        out.push_back('\n');
    }

    std::expected<MatchLogEvent, String> EventFromJson(JsonView json) {
        if (!json.IsObject()) {
            return std::unexpected(String("the line has to be a JSON object"));
        }
        const auto name = ReadString(json, "event");
        if (!name) {
            return std::unexpected(name.error());
        }
        const StringView kind = *name;
        if (kind == kEventStart) {
            return StartFromJson(json);
        }
        if (kind == kEventHand) {
            return HandFromJson(json);
        }
        if (kind == kEventAction) {
            return ActionFromEventJson(json);
        }
        if (kind == kEventSettlement) {
            return SettlementFromJson(json);
        }
        if (kind == kEventEnd) {
            return EndFromJson(json);
        }
        return Fail("event", Format("is not a known event: \"{}\"", *name));
    }

    std::expected<Vector<MatchLogEvent>, String> ParseMatchLog(StringView lines) {
        Vector<MatchLogEvent> events;
        JsonTape tape;
        TextReader reader(lines);
        size_t lineNumber = 0;
        while (const Optional<StringView> line = reader.ReadLine()) {
            ++lineNumber;
            if (line->find_first_not_of(" \t\r") == StringView::npos) {
                continue;
            }
            if (IsJsonNestedDeeperThan(*line, kMaxJsonNesting)) {
                return std::unexpected(Format("line {}: nested deeper than {} levels", lineNumber, kMaxJsonNesting));
            }
            const std::expected<void, JsonParseError> parsed = tape.Parse(*line);
            if (!parsed) {
                return std::unexpected(Format("line {}: not JSON: {} (at byte {})", lineNumber, parsed.error().message, parsed.error().offset));
            }
            std::expected<MatchLogEvent, String> event = EventFromJson(JsonView(tape, 0));
            if (!event) {
                return std::unexpected(Format("line {}: {}", lineNumber, event.error()));
            }
            events.push_back(std::move(*event));
        }
        return events;
    }

}  // namespace BECore::Mahjong
