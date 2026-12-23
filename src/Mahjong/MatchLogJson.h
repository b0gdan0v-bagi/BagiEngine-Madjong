#pragma once

#include <BECore/Control/JsonView.h>
#include <BECore/Control/JsonWriter.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/MatchLog.h>
#include <expected>

namespace BECore::Mahjong {

    /*
     * The events of a match log as JSON, one object per line (JSON lines), key `event`: the text form of `Game/MatchLog.h`, written by
     * `MatchLogWriter`. The version history is in `src/Mahjong/CLAUDE.md`, "Match log".
     *
     * ```
     * {"event":"start","version":8,"seed":N,"settings":{"handsPerMatch","flowers","replayDrawnHand","limit","startingScore","rules":{"name":"classic","hash":"<16 hex
     * digits>"}},"seats":"PCCC","levels":[5,5,2,10],"platform":"desktop"|"web"|"unknown","build":"a1b2c3d","gameVersion":"0.1.0","nickname":"Anna","state":{"deal":{"hands":[[13 tiles]
     * x4],"live":[...],"loose":[...],"east":s,"liveAfterDeal":n},"handsPlayed":n,"honba":n,"scores":[4],"tableStakes":n}}
     * {"event":"hand","number":handsPlayed,"east":s,"roundWind":"East","winds":["East",...],"deal":[{"concealed":["1p",...],"bonus":[...]} x4]}
     * {"event":"action","seat":s,"by":"person"|"computer","action":{...}}
     * {"event":"settlement","kind":"win"|"drawn","winner":s|null,"east":s,"roundWind":"..","scores":[4],"deltas":[4],"seats":[{"breakdown":{...}} x4],"alsoWon":[seats],
     *  "draw":"nine_terminals"|"four_winds"|"four_declarations"|"four_kongs"|"three_wins","stakesLeft":n}
     * {"event":"end","scores":[4],"standings":[seats, best first]}
     * ```
     * `settings.rules` is written always, the classic too: the name of the rule preset (`src/Mahjong/Rules`) and `RulesHash` of the
     * settings' rules. The values are not in the log: the reader takes them from the shipped preset of that name and refuses an unknown
     * name and a hash that is not the preset's, so rules that are no shipped preset cannot be read back. A `start` without it, or of an
     * older version, is the classic.
     * `nickname` and `state` are written only when there is one: `state` is the position a match began from (`Start`'s `FixedStart`;
     * `liveAfterDeal` only when set, `honba` and `tableStakes` only when above 0). Of a settlement `alsoWon` (the further winners), `draw` (an abortive draw) and `stakesLeft` are
     * written only when a hand has them, which takes rules no shipped preset has, so they bring no new version.
     * Tiles are the notation of `Tile.h` (`5p`, `Ew`, `Rd`, `F1`), winds the names of `Wind` (`East` ...), seats the numbers 0..3 and
     * the `seats` letters of `start` those of the control `reset` (P a person, C a computer).
     *
     * The log is the owner's: the deal lists East's 14 tiles and nothing is hidden, which is why it is not the view of a seat. The
     * `action` is exactly what `WriteAction` writes and the `breakdown` what `WriteBreakdown` writes.
     *
     * **Bytes:** a line is compact and every object has its keys in byte order (the files the old writer made were sorted, and the log,
     * the upload and the save are read back by older and newer builds), so every writer here writes its keys in that order by hand.
     * `winner` of a draw is an explicit `null`; `nickname`, `state` and `liveAfterDeal` are left out when there is none.
     *
     * Reading back ignores the `breakdown`s of a settlement (they are for the human reader). Reading is checked: a missing or
     * wrong-typed member, an unknown `event`, a bad tile, seat letter, wind name or level is an error text that names the member;
     * nothing aborts. **Any `version` outside `kMatchLogOldestVersion..kMatchLogFormatVersion` is refused.** A `start` of an older
     * version is read as if the members added later were absent, and a member that its version does not have is not looked at.
     * **The levels:** a `start` of a version before `kMatchLogScaleVersion` holds the numbers of the levels before the scale of even steps
     * (1..10; the names `easy` and `normal` of version 2, no level at all and `hard` read as old 1, old 5 and old 5), and they are
     * converted when parsed (`LevelFromOldNumber`, once: a line is read from its text and never written back old); a later one holds
     * levels of the scale, and one above `kMaxLevel` is refused.
     */

    /// The `version` of the `start` line that is written.
    inline constexpr int kMatchLogFormatVersion = 9;

    /// The oldest `version` that is still read.
    inline constexpr int kMatchLogOldestVersion = 1;

    /// The first `version` whose `start` line has `level` (a name); an older one has none and reads as the old level 5 (converted: `LevelFromOldNumber`).
    inline constexpr int kMatchLogLevelVersion = 2;
    static_assert(kMatchLogLevelVersion >= kMatchLogOldestVersion && kMatchLogLevelVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `level` is a number for the whole table.
    inline constexpr int kMatchLogNumberLevelVersion = 3;
    static_assert(kMatchLogNumberLevelVersion > kMatchLogLevelVersion && kMatchLogNumberLevelVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `start` line has `levels`, a level per seat, a person's seat too (kept for when it becomes a computer).
    inline constexpr int kMatchLogSeatLevelsVersion = 4;
    static_assert(kMatchLogSeatLevelsVersion > kMatchLogNumberLevelVersion && kMatchLogSeatLevelsVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `start` line has `platform`, `build` and `gameVersion` (strings, empty when not known; `unknown` is a
    /// legal platform so that every event round-trips).
    inline constexpr int kMatchLogOriginVersion = 5;
    static_assert(kMatchLogOriginVersion > kMatchLogSeatLevelsVersion && kMatchLogOriginVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `start` line may have `nickname`: written only when the tester typed one (`MatchLogOrigin::nickname`),
    /// at most `kMaxMatchLogNicknameBytes` bytes without a control character, else the line is refused.
    inline constexpr int kMatchLogNicknameVersion = 6;
    static_assert(kMatchLogNicknameVersion > kMatchLogOriginVersion && kMatchLogNicknameVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `start` line may have `state`, the position a match began from; an older line's is not looked at.
    inline constexpr int kMatchLogStateVersion = 7;
    static_assert(kMatchLogStateVersion > kMatchLogNicknameVersion && kMatchLogStateVersion <= kMatchLogFormatVersion);

    /// The first `version` whose `start` line has `settings.rules`, the preset of the match; an older line's is not looked at.
    inline constexpr int kMatchLogRulesVersion = 8;
    static_assert(kMatchLogRulesVersion > kMatchLogStateVersion && kMatchLogRulesVersion <= kMatchLogFormatVersion);

    /// The first `version` whose levels are those of the scale of even steps (`docs/bot-levels.md`); an older line's are converted.
    inline constexpr int kMatchLogScaleVersion = 9;
    static_assert(kMatchLogScaleVersion > kMatchLogRulesVersion && kMatchLogScaleVersion <= kMatchLogFormatVersion);

    /// A level name that files of version 2 hold and no level has now: read as the old level 5 (converted), not refused.
    inline constexpr StringView kMatchLogRetiredLevelName = "hard";

    /// The `platform` text of a `start`: `desktop`, `web` or `unknown`.
    [[nodiscard]] StringView PlatformName(MatchPlatform platform);

    /// Whether the `seats` member of a settlement (the breakdowns of the four hands, for the human reader) is written. The save leaves it
    /// out: a replay needs none and the saved text stays small.
    CORE_ENUM(EventBreakdowns, uint8_t, Keep, Omit)

    /// One event as the object of its line.
    void WriteEvent(JsonWriter& writer, const MatchLogEvent& event, EventBreakdowns breakdowns = EventBreakdowns::Keep);

    /// The object of one event as compact text, with no newline.
    [[nodiscard]] String EventText(const MatchLogEvent& event, EventBreakdowns breakdowns = EventBreakdowns::Keep);

    /// Appends the line of one event to @p out: its text and `\n`. The one place a line of the log is made: the file, the upload buffer
    /// and the save all append through it, so their bytes are the same.
    void AppendEventLine(String& out, const MatchLogEvent& event, EventBreakdowns breakdowns = EventBreakdowns::Keep);

    /// The `deal` object of a position (`start.state.deal`, and of the control's `set_state`): `hands` four lists of 13 tiles, in deal
    /// order, `live` and `loose` (may be left out), `dora` and `ura` (the indicators of a wall that has them; may be left out), `east`
    /// (seat, default 0), `liveAfterDeal` (may be left out). A list of tiles is an array of notation strings or one text of notation.
    /// Checked as far as the text goes (the wall refuses the rest, `TryBuildFixedWall`); the error names the member from the object down
    /// (`hands[2]: needs 13 tiles, has 12`). The writer writes `dora` (when not empty), `east`, `hands`, `live`, `liveAfterDeal` (when
    /// set), `loose` and `ura` (when not empty).
    [[nodiscard]] std::expected<FixedDeal, String> FixedDealFromJson(JsonView json);
    void WriteFixedDeal(JsonWriter& writer, const FixedDeal& deal);
    [[nodiscard]] String FixedDealText(const FixedDeal& deal);

    /// The event of one parsed line, or the error text naming the member that is wrong.
    [[nodiscard]] std::expected<MatchLogEvent, String> EventFromJson(JsonView json);

    /// The deepest nesting of arrays and objects a log line or a saved session may have, checked before the text is parsed
    /// (`IsJsonNestedDeeperThan`). The tape would take 256 levels; a line of the format nests about six deep, so this bound is the
    /// format's own: far above any real line and a file is input from outside.
    inline constexpr size_t kMaxJsonNesting = 32;

    /// A whole log file: lines of JSON, blank lines skipped. The error names the line number (counted from 1) and what is wrong with it,
    /// a line nested deeper than `kMaxJsonNesting` included. Of two equal keys of a line the first counts.
    [[nodiscard]] std::expected<Vector<MatchLogEvent>, String> ParseMatchLog(StringView lines);

}  // namespace BECore::Mahjong
