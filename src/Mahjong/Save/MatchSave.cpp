#include "MatchSave.h"

#include <BECore/File/TextReader.h>
#include <Generated/MatchSave.gen.hpp>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Online/OnlineSession.h>
#include <Rooms/RoomProtocol.h>

namespace BECore::Mahjong {

    namespace {

        /// The line number (from 1) of the `index`th event of a text: the lines that are not blank, as `ParseMatchLog` counts them.
        size_t LineOfEvent(StringView text, size_t index) {
            TextReader reader(text);
            size_t lineNumber = 0;
            size_t seen = 0;
            while (const Optional<StringView> line = reader.ReadLine()) {
                ++lineNumber;
                if (line->find_first_not_of(" \t\r") != StringView::npos) {
                    if (seen == index) {
                        return lineNumber;
                    }
                    ++seen;
                }
            }
            return lineNumber;
        }

        size_t CountLines(StringView text) {
            TextReader reader(text);
            size_t count = 0;
            while (const Optional<StringView> line = reader.ReadLine()) {
                if (line->find_first_not_of(" \t\r") != StringView::npos) {
                    ++count;
                }
            }
            return count;
        }

        constexpr char kLevelsSeparator = ',';

        /// The four levels of a `levels` text ("5,2,6,10"), or nothing when it is not exactly four numbers 1..10.
        Optional<SeatLevels> ParseLevelsText(StringView text) {
            SeatLevels levels = UniformLevels(kDefaultLevel);
            for (size_t seat = 0; seat < levels.size(); ++seat) {
                const bool last = seat + 1 == levels.size();
                const size_t end = text.find(kLevelsSeparator);
                if ((end == StringView::npos) != last) {
                    return std::nullopt;
                }
                const Optional<ComputerLevel> level = TryParseLevel(text.substr(0, end));
                if (!level) {
                    return std::nullopt;
                }
                levels[seat] = *level;
                text = last ? StringView() : text.substr(end + 1);
            }
            return levels;
        }

    }  // namespace

    String MatchSaveText(const Vector<MatchLogEvent>& events) {
        String text;
        for (const MatchLogEvent& event : events) {
            if (event.kind == MatchLogKind::Hand || event.kind == MatchLogKind::End) {
                continue;
            }
            AppendEventLine(text, event, event.kind == MatchLogKind::Settlement ? EventBreakdowns::Omit : EventBreakdowns::Keep);
        }
        return text;
    }

    std::expected<Vector<MatchLogEvent>, String> ParseMatchSaveText(StringView text) {
        if (const size_t lines = CountLines(text); lines > kMaxSavedEvents) {
            return std::unexpected(Format("the saved match has {} lines, more than the {} allowed", lines, kMaxSavedEvents));
        }
        std::expected<Vector<MatchLogEvent>, String> events = ParseMatchLog(text);
        if (!events) {
            return events;
        }
        if (events->empty()) {
            return std::unexpected(String("the saved match is empty"));
        }
        for (size_t index = 0; index < events->size(); ++index) {
            const MatchLogKind kind = (*events)[index].kind;
            if (index == 0 && kind != MatchLogKind::Start) {
                return std::unexpected(Format("line {}: the saved match has to begin with a start", LineOfEvent(text, index)));
            }
            if (kind == MatchLogKind::Hand || kind == MatchLogKind::End) {
                return std::unexpected(Format("line {}: a saved match holds no {} event", LineOfEvent(text, index), EnumUtils<MatchLogKind>::ToString(kind)));
            }
        }
        return events;
    }

    bool ContinuesSavedMatch(const Vector<MatchLogEvent>& base, const Vector<MatchLogEvent>& later) {
        return later.size() >= base.size() && std::equal(base.begin(), base.end(), later.begin());
    }

    MahjongPrefsSave MakePrefs(StringView language, bool hintsOn, const SeatSetup& seats, int handsPerMatch, ComputerLevel level, AnimationSpeed speed, bool coach, StringView theme, StringView rules,
                               SoundLevel sound) {
        return MakePrefs(language, hintsOn, seats, handsPerMatch, UniformLevels(level), speed, coach, theme, rules, sound);
    }

    MahjongPrefsSave MakePrefs(StringView language, bool hintsOn, const SeatSetup& seats, int handsPerMatch, const SeatLevels& levels, AnimationSpeed speed, bool coach, StringView theme,
                               StringView rules, SoundLevel sound) {
        MahjongPrefsSave prefs;
        prefs.language.assign(language.data(), language.size());
        prefs.hintsOn = hintsOn || coach;
        prefs.coach = coach;
        prefs.seats = SeatsToLetters(seats);
        prefs.hands = handsPerMatch;
        const StringView text = LevelText(FirstComputerLevel(seats, levels));
        prefs.level.assign(text.data(), text.size());
        if (levels != UniformLevels(levels[0])) {
            for (size_t seat = 0; seat < levels.size(); ++seat) {
                if (seat > 0) {
                    prefs.levels.push_back(kLevelsSeparator);
                }
                const StringView number = LevelText(levels[seat]);
                prefs.levels.append(number.data(), number.size());
            }
        } else if (std::ranges::none_of(seats, [](SeatKind kind) { return kind == SeatKind::Computer; })) {
            // `level` is the default when nobody is a computer, so it cannot carry the one level of the table
            const StringView number = LevelText(levels[0]);
            prefs.level.assign(number.data(), number.size());
        }
        const StringView speedText = SpeedText(speed);
        prefs.speed.assign(speedText.data(), speedText.size());
        prefs.theme.assign(theme.data(), theme.size());
        prefs.rules.assign(rules.data(), rules.size());
        const StringView soundText = SoundLevelText(sound);
        prefs.sound.assign(soundText.data(), soundText.size());
        return prefs;
    }

    std::expected<PrefsValues, String> ReadPrefs(const MahjongPrefsSave& prefs) {
        PrefsValues values;
        if (prefs.language.empty()) {
            return std::unexpected(String("the language is empty"));
        }
        values.language = prefs.language;
        values.hintsMode = prefs.coach ? HintsMode::Coach : (prefs.hintsOn ? HintsMode::Hints : HintsMode::Off);
        const Optional<SeatSetup> seats = ReadSeats(prefs.seats);
        if (!seats) {
            return std::unexpected(Format("the seats '{}' are not four letters P or C", prefs.seats));
        }
        values.seats = *seats;
        if (prefs.hands != kFullMatchHands && prefs.hands != kShortMatchHands) {
            return std::unexpected(Format("the hands {} are not {} or {}", prefs.hands, kFullMatchHands, kShortMatchHands));
        }
        values.handsPerMatch = prefs.hands;
        if (!prefs.levels.empty()) {  // one level per seat: it wins over `level`
            const Optional<SeatLevels> levels = ParseLevelsText(StringView(prefs.levels.c_str(), prefs.levels.size()));
            if (!levels) {
                return std::unexpected(Format("the levels '{}' are not four numbers {}..{} separated by commas", prefs.levels, kMinLevel, kMaxLevel));
            }
            values.levels = *levels;
        } else {
            // A copy written before the scale of numbers holds a name (`easy` | `normal`): read as the level of that name
            const StringView levelText(prefs.level.c_str(), prefs.level.size());
            Optional<ComputerLevel> level = TryParseLevel(levelText);
            if (!level) {
                level = TryParseLevelName(levelText);
            }
            if (!level) {
                return std::unexpected(Format("the level '{}' is not {}", prefs.level, LevelRangeText()));
            }
            values.levels = UniformLevels(*level);
        }
        const Optional<AnimationSpeed> speed = TryParseSpeed(StringView(prefs.speed.c_str(), prefs.speed.size()));
        if (!speed) {
            return std::unexpected(Format("the speed '{}' is not slow, normal or fast", prefs.speed));
        }
        values.speed = *speed;
        values.theme = prefs.theme;
        values.rules = prefs.rules;
        const Optional<SoundLevel> sound = TryParseSoundLevel(StringView(prefs.sound.c_str(), prefs.sound.size()));
        if (!sound) {
            return std::unexpected(Format("the sound '{}' is not off, quiet or full", prefs.sound));
        }
        values.sound = *sound;
        return values;
    }

    MahjongOnlineSave MakeOnlineSave(StringView name, const RoomSession& session) {
        MahjongOnlineSave save;
        save.name.assign(name.data(), name.size());
        if (session.IsValid()) {
            save.session = SessionToText(session);
        }
        return save;
    }

    std::expected<OnlineValues, String> ReadOnline(const MahjongOnlineSave& save) {
        OnlineValues values;
        if (!save.name.empty()) {
            if (!SanitizePlayerName(save.name)) {
                return std::unexpected(String("the name is not one a room accepts"));
            }
            values.name = save.name;
        }
        if (!save.session.empty()) {
            const StringView text(save.session.c_str(), save.session.size());
            if (IsJsonNestedDeeperThan(text, kMaxJsonNesting)) {
                return std::unexpected(String("the session is nested too deep"));
            }
            JsonTape tape;
            if (!tape.Parse(text)) {
                return std::unexpected(String("the session is not JSON"));
            }
            Optional<RoomSession> session = SessionFromView(JsonView(tape, 0));
            if (!session) {
                return std::unexpected(String("the session is not a room with a token"));
            }
            values.session = eastl::move(*session);
        }
        return values;
    }

    void MatchRecorder::OnEvent(const MatchLogEvent& event) {
        if (_next != nullptr) {
            _next->OnEvent(event);
        }
        switch (event.kind) {
            case MatchLogKind::Start:
                _recording = _wantRecording;
                _finished = false;
                _events.clear();
                ++_counter;
                if (_recording) {
                    _events.push_back(event);
                }
                break;
            case MatchLogKind::Action:
            case MatchLogKind::Settlement:
                if (_recording) {
                    _events.push_back(event);
                    ++_counter;
                }
                break;
            case MatchLogKind::End:
                _finished = true;
                ++_counter;
                break;
            case MatchLogKind::Hand:
                break;
        }
    }

}  // namespace BECore::Mahjong
