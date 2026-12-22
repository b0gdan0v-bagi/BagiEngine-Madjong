#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Common/Require.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>

/** The JSON form of the match log (`MatchLogJson.h`); the events come from matches played by four computers on a `TableSession` with an in-memory `MatchLog`. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 41;
        constexpr int kSeedsToPlay = 3;
        constexpr size_t kEastTiles = 14;
        constexpr size_t kOtherTiles = 13;
        constexpr int kBadSeat = 7;
        constexpr const char* kBadTile = "9z";
        /// The level of the matches of this file: the level that a log of the first two versions reads as (old Normal).
        constexpr ComputerLevel kLoggedLevel{7};

        /// Starts a short match of four computers on `seed`; `log` hears it from its first event.
        void StartLoggedMatch(TableSession& session, MatchLog& log, uint32_t seed) {
            session.SetLogSink(&log);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            EXPECT_TRUE(session.StartMatch(settings, seed, kAllComputers, kLoggedLevel).has_value());
        }

        /// The whole log of the match `StartLoggedMatch` starts.
        Vector<MatchLogEvent> PlayedLog(uint32_t seed) {
            Match match;
            TableSession session(match);
            MatchLog log;
            StartLoggedMatch(session, log, seed);
            EXPECT_TRUE(PlayOutMatch(session));
            return log.Events();
        }

        /// The `Start` event of the match `PlayedLog(seed)` plays, without playing it: the session logs it as the match begins.
        /// Empty when nothing was logged.
        Optional<MatchLogEvent> StartEvent(uint32_t seed) {
            Match match;
            TableSession session(match);
            MatchLog log;
            StartLoggedMatch(session, log, seed);
            if (log.Events().empty()) {
                return std::nullopt;
            }
            return log.Events().front();
        }

        /// The first event of `kind`; a failure and a blank event when there is none.
        const MatchLogEvent& First(const Vector<MatchLogEvent>& events, MatchLogKind kind) {
            for (const MatchLogEvent& event : events) {
                if (event.kind == kind) {
                    return event;
                }
            }
            ADD_FAILURE() << "no event of kind " << Name(kind);
            return Require(static_cast<const MatchLogEvent*>(nullptr));
        }

        StringView ViewOf(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        String Num(int64_t number) {
            return Format("{}", number);
        }

        /// The JSON text of a string value, escaped as the writer escapes it.
        String Quoted(StringView text) {
            return WriteToText([&](JsonWriter& writer) { writer.Value(text); });
        }

        String Repeated(char letter, size_t count) {
            String text;
            text.append(count, letter);
            return text;
        }

        /// The line `doc` with the value at `pointer` replaced by the JSON text `raw` (or added), and the line without that member or item.
        String With(const String& doc, StringView pointer, const String& raw) {
            return JsonWith(ViewOf(doc), pointer, ViewOf(raw));
        }

        String Without(const String& doc, StringView pointer) {
            return JsonWithout(ViewOf(doc), pointer);
        }

        ::testing::AssertionResult Has(JsonView object, StringView key) {
            return object.Find(key).has_value() ? ::testing::AssertionSuccess() : ::testing::AssertionFailure() << "missing member '" << String(key).c_str() << "'";
        }

        ::testing::AssertionResult IsText(JsonView value, StringView expected) {
            if (value.IsString() && value.TextEquals(expected)) {
                return ::testing::AssertionSuccess();
            }
            return ::testing::AssertionFailure() << "expected \"" << String(expected).c_str() << "\", got " << String(value.Raw()).c_str();
        }

        ::testing::AssertionResult IsInt(JsonView value, int64_t expected) {
            const Optional<int64_t> number = value.AsInt64();
            if (number && *number == expected) {
                return ::testing::AssertionSuccess();
            }
            return ::testing::AssertionFailure() << "expected " << expected << ", got " << String(value.Raw()).c_str();
        }

        /// The value is exactly the text `expected` (a container whole, in the written order).
        ::testing::AssertionResult IsRaw(JsonView value, const String& expected) {
            if (value.IsValid() && value.Raw() == ViewOf(expected)) {
                return ::testing::AssertionSuccess();
            }
            return ::testing::AssertionFailure() << "expected " << expected.c_str() << ", got " << String(value.Raw()).c_str();
        }

        /// The event of one line of text, or the error text.
        std::expected<MatchLogEvent, String> ReadEvent(const String& line) {
            const JsonDoc doc(ViewOf(line));
            EXPECT_TRUE(doc.IsParsed()) << line.c_str();
            return EventFromJson(doc);
        }

        /// The error text of an event read from `line` ("" when it is accepted).
        String ErrorOf(const String& line) {
            const std::expected<MatchLogEvent, String> event = ReadEvent(line);
            return event ? String() : event.error();
        }

        std::expected<FixedDeal, String> ReadDeal(const String& text) {
            const JsonDoc doc(ViewOf(text));
            EXPECT_TRUE(doc.IsParsed()) << text.c_str();
            return FixedDealFromJson(doc);
        }

        std::expected<Vector<MatchLogEvent>, String> ParseLog(const String& text) {
            return ParseMatchLog(ViewOf(text));
        }

        /// Whether `event` with the member `key` changed to the JSON text `raw` is refused with an error that names `key`.
        ::testing::AssertionResult ChangedMemberIsRefused(const MatchLogEvent& event, StringView key, const String& raw) {
            const String error = ErrorOf(With(EventText(event), Format("/{}", key), raw));
            if (error.empty()) {
                return ::testing::AssertionFailure() << "'" << String(key).c_str() << "' changed and still accepted";
            }
            if (error.find(String(key)) == String::npos) {
                return ::testing::AssertionFailure() << "the error does not name '" << String(key).c_str() << "': " << error.c_str();
            }
            return ::testing::AssertionSuccess();
        }

        /// The lines of `events` as a log file holds them.
        String LogText(const Vector<MatchLogEvent>& events) {
            String text;
            for (const MatchLogEvent& event : events) {
                AppendEventLine(text, event);
            }
            return text;
        }

    }  // namespace

    TEST(MatchLogJsonTest, EveryEventOfAPlayedMatchSurvivesTheRoundTrip) {
        Set<MatchLogKind> kinds;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToPlay; ++seed) {
            const Vector<MatchLogEvent> events = PlayedLog(seed);
            ASSERT_GT(events.size(), 3u);
            for (size_t index = 0; index < events.size(); ++index) {
                const MatchLogEvent& event = events[index];
                kinds.insert(event.kind);
                const String line = EventText(event);
                ExpectCanonical(line);
                EXPECT_EQ(LogText({event}), Format("{}\n", line)) << "the line of the log is the text and a newline";
                const std::expected<MatchLogEvent, String> back = ReadEvent(line);
                ASSERT_TRUE(back.has_value()) << "seed " << seed << " event " << index << ": " << back.error().c_str();
                EXPECT_EQ(*back, event) << "seed " << seed << " event " << index;
            }
        }
        EXPECT_EQ(kinds.size(), 5u) << "all five kinds of event were seen";
    }

    TEST(MatchLogJsonTest, ThePersonAndTheComputerBothRoundTrip) {
        MatchLogEvent event;
        event.kind = MatchLogKind::Action;
        event.seat = 2;
        event.action = HandAction::MakeDiscard(T("5p"), true);
        for (const SeatKind by : {SeatKind::Person, SeatKind::Computer}) {
            event.by = by;
            const String line = EventText(event);
            const JsonDoc json(ViewOf(line));
            EXPECT_TRUE(IsText(Member(json, "by"), by == SeatKind::Person ? "person" : "computer"));
            const auto back = ReadEvent(line);
            ASSERT_TRUE(back.has_value()) << back.error().c_str();
            EXPECT_EQ(*back, event);
        }
    }

    TEST(MatchLogJsonTest, TheActionIsTheControlApisActionJson) {
        Set<ActionKind> seen;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToPlay; ++seed) {
            for (const MatchLogEvent& event : PlayedLog(seed)) {
                if (event.kind != MatchLogKind::Action) {
                    continue;
                }
                seen.insert(event.action.kind);
                const String line = EventText(event);
                const JsonDoc json(ViewOf(line));
                EXPECT_TRUE(IsRaw(Member(json, "action"), WriteToText([&](JsonWriter& writer) { WriteAction(writer, event.action); })));
                EXPECT_TRUE(IsInt(Member(json, "seat"), event.seat));
            }
        }
        EXPECT_TRUE(seen.count(ActionKind::Discard) > 0);
        EXPECT_TRUE(seen.count(ActionKind::Claim) > 0);
        EXPECT_TRUE(seen.count(ActionKind::Pass) > 0) << "computers pass claim windows";
    }

    TEST(MatchLogJsonTest, TheStartEventIsTheFrontOfThePlayedLog) {
        const Vector<MatchLogEvent> played = PlayedLog(kSeed);
        ASSERT_FALSE(played.empty());
        const Optional<MatchLogEvent> start = StartEvent(kSeed);
        ASSERT_TRUE(start.has_value());
        EXPECT_EQ(*start, played.front());
    }

    TEST(MatchLogJsonTest, TheStartLineHasTheDocumentedMembers) {
        const Optional<MatchLogEvent> start = StartEvent(kSeed);
        ASSERT_TRUE(start.has_value());
        const String line = EventText(*start);
        ExpectCanonical(line);
        const JsonDoc json(ViewOf(line));
        EXPECT_TRUE(IsText(Member(json, "event"), "start"));
        EXPECT_TRUE(IsInt(Member(json, "version"), kMatchLogFormatVersion));
        EXPECT_TRUE(IsInt(Member(json, "seed"), kSeed));
        EXPECT_TRUE(IsText(Member(json, "seats"), "CCCC"));
        EXPECT_TRUE(IsRaw(Member(json, "levels"), "[7,7,7,7]"));
        EXPECT_TRUE(IsText(Member(json, "platform"), "unknown")) << "a session that was told no origin says so";
        EXPECT_TRUE(IsText(Member(json, "build"), ""));
        EXPECT_TRUE(IsText(Member(json, "gameVersion"), ""));
        const JsonView settings = Member(json, "settings");
        EXPECT_TRUE(IsInt(Member(settings, "handsPerMatch"), kShortMatchHands));
        EXPECT_TRUE(IsRaw(Member(settings, "flowers"), "false"));
        EXPECT_TRUE(IsRaw(Member(settings, "replayDrawnHand"), "true"));
        EXPECT_TRUE(IsInt(Member(settings, "limit"), kDefaultLimit));
        EXPECT_TRUE(IsInt(Member(settings, "startingScore"), kExpectedStartingScore));
    }

    TEST(MatchLogJsonTest, TheLevelsOfTheStartRoundTripForEveryLevel) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        ASSERT_EQ(start.kind, MatchLogKind::Start);
        for (const ComputerLevel level : kAllLevels) {
            start.levels = UniformLevels(level);
            const String line = EventText(start);
            const JsonDoc json(ViewOf(line));
            const int number = LevelNumber(level);
            EXPECT_TRUE(IsRaw(Member(json, "levels"), Format("[{},{},{},{}]", number, number, number, number))) << "numbers, never names";
            EXPECT_FALSE(Has(json, "level")) << "a start line has no single `level`";
            const auto back = ReadEvent(line);
            ASSERT_TRUE(back.has_value()) << back.error().c_str();
            EXPECT_EQ(back->levels, start.levels);
            EXPECT_EQ(*back, start);
        }
        // Four different levels, each at its own seat
        start.levels = {ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{5}, ComputerLevel{8}};
        const String line = EventText(start);
        const JsonDoc json(ViewOf(line));
        EXPECT_TRUE(IsRaw(Member(json, "levels"), "[1,3,5,8]"));
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->levels, start.levels);
        EXPECT_EQ(*back, start);

        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        const SeatLevels mixed{ComputerLevel{1}, ComputerLevel{2}, ComputerLevel{7}, ComputerLevel{6}};
        ASSERT_TRUE(session.StartMatch(MahjongSettings{}, kSeed, kAllComputers, mixed).has_value());
        const auto parsed = ParseLog(LogText(log.Events()));
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(At(*parsed, 0).levels, mixed);
    }

    TEST(MatchLogJsonTest, AVersionOneStartHasNoLevelAndReadsAsNormal) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const MatchLogEvent& start = *begun;
        const String line = Without(With(EventText(start), "/version", Num(kMatchLogOldestVersion)), "/levels");
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->levels, UniformLevels(kLoggedLevel));
        EXPECT_EQ(*back, start);

        // A version 1 line does not look at a `level` it should not have.
        const auto ignored = ReadEvent(With(line, "/level", "\"hard\""));
        ASSERT_TRUE(ignored.has_value()) << ignored.error().c_str();
        EXPECT_EQ(ignored->levels, UniformLevels(kLoggedLevel));
    }

    TEST(MatchLogJsonTest, AStartNeedsFourLevelsOneToEight) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const MatchLogEvent& start = *begun;
        const String without = Without(EventText(start), "/levels");
        const String missing = ErrorOf(without);
        EXPECT_NE(missing.find("levels"), String::npos) << missing.c_str();

        // A version 4 line that has only the old `level` is refused: it names `levels`
        const String old = ErrorOf(With(without, "/level", "3"));
        EXPECT_NE(old.find("levels"), String::npos) << old.c_str();

        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,5,5,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,5,5,0]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[11,5,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,-1,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,5,\"5\",5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,5,\"normal\",5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,2.5,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "[5,null,5,5]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "5"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "\"5,5,5,5\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "levels", "null"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "version", Num(kMatchLogFormatVersion + 1)));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "version", Num(kMatchLogOldestVersion - 1)));
        EXPECT_GT(kMatchLogFormatVersion, kMatchLogSeatLevelsVersion);
    }

    TEST(MatchLogJsonTest, AVersionFiveStartHoldsEverythingTheTestersLogsNeed) {
        // A match of a person and three computers at known levels from a known origin: the start line says seed, settings, who plays
        // what, the level of each seat and where the match was played; `by` of each action tells the person from the computer.
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        session.SetLogOrigin({MatchPlatform::Web, "a1b2c3d", "0.1.0"});
        const SeatLevels levels{ComputerLevel{6}, ComputerLevel{2}, ComputerLevel{7}, ComputerLevel{1}};
        ASSERT_TRUE(session.StartMatch(MahjongSettings{}, kSeed, kDefaultSeatSetup, levels).has_value());
        const String line = EventText(At(log.Events(), 0));
        const JsonDoc json(ViewOf(line));
        for (const char* key : {"event", "version", "seed", "settings", "seats", "levels", "platform", "build", "gameVersion"}) {
            EXPECT_TRUE(Has(json, key));
        }
        EXPECT_TRUE(IsInt(Member(json, "version"), kMatchLogFormatVersion));
        EXPECT_FALSE(Has(json, "nickname")) << "no nickname typed, no member";
        EXPECT_TRUE(IsText(Member(json, "seats"), "PCCC"));
        EXPECT_TRUE(IsRaw(Member(json, "levels"), "[6,2,7,1]"));
        EXPECT_TRUE(IsText(Member(json, "platform"), "web"));
        EXPECT_TRUE(IsText(Member(json, "build"), "a1b2c3d"));
        EXPECT_TRUE(IsText(Member(json, "gameVersion"), "0.1.0"));
    }

    TEST(MatchLogJsonTest, ActionsSayWhetherAPersonOrAComputerActed) {
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        ASSERT_TRUE(session.StartMatch(MahjongSettings{}, kSeed, kDefaultSeatSetup).has_value());
        const Seat person = session.Actor();
        ASSERT_TRUE(session.ActorIsPerson()) << "seat 0, a person, acts first";
        const auto legal = match.Hand().LegalActions(person);
        ASSERT_FALSE(legal.empty());
        ASSERT_TRUE(session.PerformPerson(legal.front()).has_value());
        session.RunComputers();
        Set<String> seen;
        for (const MatchLogEvent& event : log.Events()) {
            if (event.kind == MatchLogKind::Action) {
                const String line = EventText(event);
                const JsonDoc json(ViewOf(line));
                const String expected = event.seat == person ? "person" : "computer";
                EXPECT_TRUE(IsText(Member(json, "by"), ViewOf(expected)));
                seen.insert(expected);
            }
        }
        EXPECT_EQ(seen, (Set<String>{"person", "computer"}));
    }

    TEST(MatchLogJsonTest, TheOriginRoundTripsForEveryPlatformAndEmptyStrings) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        for (const MatchPlatform platform : {MatchPlatform::Unknown, MatchPlatform::Desktop, MatchPlatform::Web}) {
            for (const MatchLogOrigin& origin : {MatchLogOrigin{platform, "", ""}, MatchLogOrigin{platform, "9f8e7d6", "0.1.0"}}) {
                start.origin = origin;
                const auto back = ReadEvent(EventText(start));
                ASSERT_TRUE(back.has_value()) << back.error().c_str();
                EXPECT_EQ(back->origin, origin);
                EXPECT_EQ(*back, start);
                const auto parsed = ParseLog(LogText({start}));
                ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
                EXPECT_EQ(At(*parsed, 0).origin, origin);
            }
        }
        MatchLogEvent other = start;
        other.origin.build = "different";
        EXPECT_FALSE(other == start);
        other = start;
        other.origin.platform = MatchPlatform::Desktop;
        EXPECT_FALSE(other == start);
        other = start;
        other.origin.gameVersion = "9.9.9";
        EXPECT_FALSE(other == start);
    }

    TEST(MatchLogJsonTest, AVersionFourStartReadsWithAnUnknownOrigin) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        start.origin = {MatchPlatform::Web, "abc", "1.0"};
        const String line = Without(Without(Without(With(EventText(start), "/version", "4"), "/platform"), "/build"), "/gameVersion");
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->origin, MatchLogOrigin{});
        EXPECT_EQ(back->levels, start.levels);

        // A version 4 line does not look at origin members it should not have.
        const auto ignored = ReadEvent(With(line, "/platform", "\"mainframe\""));
        ASSERT_TRUE(ignored.has_value()) << ignored.error().c_str();
        EXPECT_EQ(ignored->origin, MatchLogOrigin{});
    }

    TEST(MatchLogJsonTest, AVersionFiveStartNeedsItsThreeOriginMembers) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        start.origin = {MatchPlatform::Desktop, "abc", "1.0"};
        for (const char* key : {"platform", "build", "gameVersion"}) {
            const String missing = ErrorOf(Without(EventText(start), Format("/{}", key)));
            EXPECT_NE(missing.find(key), String::npos) << key << ": " << missing.c_str();
            EXPECT_TRUE(ChangedMemberIsRefused(start, key, "5"));
            EXPECT_TRUE(ChangedMemberIsRefused(start, key, "null"));
            EXPECT_TRUE(ChangedMemberIsRefused(start, key, "[]"));
        }
        EXPECT_TRUE(ChangedMemberIsRefused(start, "platform", "\"mainframe\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "platform", "\"Desktop\"")) << "the names are lower case";
        EXPECT_TRUE(ChangedMemberIsRefused(start, "platform", "\"\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "version", "0"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "version", Num(kMatchLogFormatVersion + 1)));
    }

    TEST(MatchLogJsonTest, TheNicknameRoundTripsAndIsWrittenOnlyWhenThereIsOne) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        EXPECT_FALSE(Has(JsonDoc(ViewOf(EventText(start))), "nickname"));
        for (const char* nickname : {"Anna", "Anna Lee 7", "\xD0\x90\xD0\xBD\xD0\xBD\xD0\xB0 \xD0\x9F"}) {
            start.origin.nickname = nickname;
            const String line = EventText(start);
            ExpectCanonical(line);
            const JsonDoc json(ViewOf(line));
            EXPECT_TRUE(IsText(Member(json, "nickname"), nickname));
            const auto back = ReadEvent(line);
            ASSERT_TRUE(back.has_value()) << back.error().c_str();
            EXPECT_EQ(back->origin.nickname, nickname);
            EXPECT_EQ(*back, start);
            const auto parsed = ParseLog(LogText({start}));
            ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
            EXPECT_EQ(At(*parsed, 0).origin.nickname, nickname);
        }
        MatchLogEvent other = start;
        other.origin.nickname = "Boris";
        EXPECT_FALSE(other == start);
        other.origin.nickname.clear();
        EXPECT_FALSE(other == start);
        const auto otherBack = ReadEvent(EventText(other));
        ASSERT_TRUE(otherBack.has_value()) << otherBack.error().c_str();
        EXPECT_TRUE(*otherBack == other);
    }

    TEST(MatchLogJsonTest, ALineWithBytesThatAreNoUtf8IsWrittenWithTheReplacement) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        start.origin.nickname = "An\xFF"
                                "na";
        const String line = EventText(start);
        EXPECT_NE(line.find("An\xEF\xBF\xBD"
                            "na"),
                  String::npos)
            << line.c_str();
        const std::expected<MatchLogEvent, String> back = ReadEvent(line);
        ASSERT_TRUE(back.has_value());
        EXPECT_EQ(back->origin.nickname, "An\xEF\xBF\xBD"
                                         "na");
    }

    TEST(MatchLogJsonTest, ANicknameWithAnEscapeReadsAsTheTextItSays) {
        const Optional<MatchLogEvent> start = StartEvent(kSeed);
        ASSERT_TRUE(start.has_value());
        const String line = With(EventText(*start), "/nickname", "\"A\\u00e9\\\"b\\\\\"");
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->origin.nickname, "A\xC3\xA9\"b\\");
    }

    TEST(MatchLogJsonTest, TheNicknameIsCheckedAndAnErrorNamesIt) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        start.origin.nickname = "Anna";
        const String longest = Repeated('a', kMaxMatchLogNicknameBytes);
        EXPECT_TRUE(ReadEvent(With(EventText(start), "/nickname", Quoted(ViewOf(longest)))).has_value());
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", Quoted(ViewOf(Format("{}a", longest))))) << kMaxMatchLogNicknameBytes + 1 << " bytes";
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", "5"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", "null"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", "[]"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", Quoted("An\nna")));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", Quoted(StringView("An\0na", 5)))) << "an embedded NUL";
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", Quoted("An\x7F")));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "nickname", Quoted("\t")));
    }

    TEST(MatchLogJsonTest, ABeforeVersionSixStartReadsWithNoNicknameAndIgnoresOne) {
        Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        MatchLogEvent& start = *begun;
        start.origin = {MatchPlatform::Web, "abc", "1.0", ""};
        for (const int version : {5, 4}) {
            String line = With(EventText(start), "/version", Num(version));
            if (version == 4) {
                line = Without(Without(Without(line, "/platform"), "/build"), "/gameVersion");
            }
            const auto plain = ReadEvent(line);
            ASSERT_TRUE(plain.has_value()) << plain.error().c_str();
            EXPECT_TRUE(plain->origin.nickname.empty());
            // A nickname the version has no place for is not looked at, even one a version 6 reader would refuse.
            for (const String& stray : {Quoted("Anna"), String("5"), Quoted(ViewOf(Repeated('x', kMaxMatchLogNicknameBytes + 1)))}) {
                const auto ignored = ReadEvent(With(line, "/nickname", stray));
                ASSERT_TRUE(ignored.has_value()) << "version " << version << ": " << ignored.error().c_str();
                EXPECT_TRUE(ignored->origin.nickname.empty());
                EXPECT_EQ(ignored->origin, plain->origin);
            }
        }
    }

    TEST(MatchLogJsonTest, AWholeLogWithANicknameInItsStartParsesAndReplays) {
        Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        events.front().origin = {MatchPlatform::Web, "a1b2c3d", "0.1.0", "Anna"};
        const auto parsed = ParseLog(LogText(events));
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(*parsed, events);
        EXPECT_EQ(At(*parsed, 0).origin.nickname, "Anna");
        Match replayed;
        const ReplayStatus status = ReplayMatchLog(*parsed, replayed);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index;
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
    }

    TEST(MatchLogJsonTest, AVersionThreeStartKeepsItsOneLevelAsFourEqualOnes) {
        // A line of version 3, which has one `level` for all seats and no `levels`
        const String line =
            R"({"event":"start","version":3,"seed":41,"settings":{"handsPerMatch":4,"flowers":false,"replayDrawnHand":true,"limit":500,"startingScore":2000},"seats":"PCCC","level":3})";
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->levels, UniformLevels(ComputerLevel{4})) << "old 3";
        EXPECT_EQ(back->seed, 41u);
        EXPECT_EQ(back->seats, (SeatSetup{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}));

        // Version 3 needs its number 1..10; `levels` is not looked at
        for (const char* bad : {"0", "11", "-1", "\"5\"", "\"normal\"", "2.5", "null"}) {
            const String error = ErrorOf(With(line, "/level", bad));
            EXPECT_NE(error.find("level"), String::npos) << bad;
        }
        EXPECT_NE(ErrorOf(Without(line, "/level")).find("level"), String::npos);
    }

    TEST(MatchLogJsonTest, TheLevelsOfALogBeforeTheScaleAreConvertedByTheTableAndThoseOfTheScaleAreNot) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const String current = EventText(*begun);

        // Every old number of every version that has `levels`, converted by the one table
        for (int version = kMatchLogSeatLevelsVersion; version < kMatchLogScaleVersion; ++version) {
            const String before = With(current, "/version", Num(version));
            const auto mixed = ReadEvent(With(before, "/levels", "[5,2,6,8]"));
            ASSERT_TRUE(mixed.has_value()) << version << ": " << mixed.error().c_str();
            EXPECT_EQ(mixed->levels, (SeatLevels{ComputerLevel{7}, ComputerLevel{2}, ComputerLevel{7}, ComputerLevel{8}})) << version;
            const auto all = ReadEvent(With(before, "/levels", "[1,3,4,7]"));
            ASSERT_TRUE(all.has_value()) << version;
            EXPECT_EQ(all->levels, (SeatLevels{ComputerLevel{1}, ComputerLevel{4}, ComputerLevel{5}, ComputerLevel{7}})) << version;
        }

        // The same text at the version of the scale is read as it stands, and a number the scale lacks is refused
        const auto scale = ReadEvent(With(current, "/levels", "[5,2,6,8]"));
        ASSERT_TRUE(scale.has_value()) << scale.error().c_str();
        EXPECT_EQ(scale->levels, (SeatLevels{ComputerLevel{5}, ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{8}}));
        for (const char* retired : {"[9,3,3,3]", "[3,3,3,10]"}) {
            EXPECT_NE(ErrorOf(With(current, "/levels", retired)).find("levels"), String::npos) << retired;
        }
    }

    TEST(MatchLogJsonTest, ARetiredLevelOfALogBeforeTheScaleReadsAsLevelEight) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const String current = With(EventText(*begun), "/version", Num(kMatchLogScaleVersion - 1));

        const auto perSeat = ReadEvent(With(current, "/levels", "[9,10,3,8]"));
        ASSERT_TRUE(perSeat.has_value()) << perSeat.error().c_str();
        EXPECT_EQ(perSeat->levels, (SeatLevels{ComputerLevel{8}, ComputerLevel{8}, ComputerLevel{4}, ComputerLevel{8}}));
        for (const char* bad : {"[1,3,5,11]", "[0,3,5,7]", "[1,3,5,\"9\"]"}) {
            const String error = ErrorOf(With(current, "/levels", bad));
            EXPECT_NE(error.find("levels"), String::npos) << bad;
        }

        const String versionThree = With(Without(current, "/levels"), "/version", Num(kMatchLogNumberLevelVersion));
        for (const char* number : {"9", "10"}) {
            const auto back = ReadEvent(With(versionThree, "/level", number));
            ASSERT_TRUE(back.has_value()) << number << ": " << back.error().c_str();
            EXPECT_EQ(back->levels, UniformLevels(ComputerLevel{8})) << number;
        }
        EXPECT_NE(ErrorOf(With(versionThree, "/level", "11")).find("level"), String::npos);
    }

    TEST(MatchLogJsonTest, AVersionTwoStartNeedsALevelOfTheTwoNamesAndReadsThemAsOneAndFive) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const MatchLogEvent& start = *begun;
        const String versionTwo = With(Without(EventText(start), "/levels"), "/version", Num(kMatchLogLevelVersion));
        for (const auto& [name, level] : {Pair<const char*, ComputerLevel>{"easy", ComputerLevel{1}}, Pair<const char*, ComputerLevel>{"normal", ComputerLevel{7}}}) {
            const auto back = ReadEvent(With(versionTwo, "/level", Quoted(name)));
            ASSERT_TRUE(back.has_value()) << back.error().c_str();
            EXPECT_EQ(back->levels, UniformLevels(level)) << name;
        }
        // `versionTwo` is the current start with `levels` cut out and no `level` added: it is the line with the member missing
        const String missing = ErrorOf(versionTwo);
        EXPECT_NE(missing.find("level"), String::npos) << missing.c_str();
        for (const char* bad : {"Easy", "Hard", "easy ", "expert", "", "1", "5"}) {
            EXPECT_FALSE(ReadEvent(With(versionTwo, "/level", Quoted(bad))).has_value()) << "'" << bad << "'";
        }
        EXPECT_FALSE(ReadEvent(With(versionTwo, "/level", "1")).has_value()) << "version 2 wrote names, not numbers";
        // An unknown name is answered with the two names
        const String unknown = ErrorOf(With(versionTwo, "/level", "\"expert\""));
        EXPECT_NE(unknown.find("easy or normal"), String::npos) << unknown.c_str();
        EXPECT_EQ(unknown.find("hard"), String::npos) << unknown.c_str();
    }

    TEST(MatchLogJsonTest, AVersionTwoStartThatNamesHardReadsAsNormal) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        const MatchLogEvent& start = events.front();
        ASSERT_EQ(start.kind, MatchLogKind::Start);
        ASSERT_EQ(start.levels, UniformLevels(kLoggedLevel));
        const String hard = With(With(Without(EventText(start), "/levels"), "/level", Quoted(kMatchLogRetiredLevelName)), "/version", Num(kMatchLogLevelVersion));
        const auto back = ReadEvent(hard);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(back->levels, UniformLevels(kLoggedLevel));
        EXPECT_EQ(*back, start);

        // The whole file, with its first line written as an old game wrote it, reads back as the same log and replays.
        String text = hard;
        text += '\n';
        for (size_t index = 1; index < events.size(); ++index) {
            AppendEventLine(text, events[index]);
        }
        const auto parsed = ParseLog(text);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(*parsed, events);
        Match replayed;
        const ReplayStatus status = ReplayMatchLog(*parsed, replayed);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index;
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);

        for (const char* bad : {"HARD", "hard "}) {
            EXPECT_FALSE(ReadEvent(With(hard, "/level", Quoted(bad))).has_value()) << "'" << bad << "'";
        }
    }

    TEST(MatchLogJsonTest, ALineNestedTooDeepIsRefusedWithItsLineNumberAndANormalOneStillReads) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        const String first = EventText(events[0]);
        const size_t deep = 10000;
        String bomb;
        bomb.append(deep, '[');
        bomb.append(deep, ']');
        String text = first;
        text += "\n";
        text += bomb;
        text += "\n";
        const auto refused = ParseLog(text);
        ASSERT_FALSE(refused.has_value());
        EXPECT_TRUE(refused.error().find("line 2:") == 0) << refused.error().c_str();
        EXPECT_NE(refused.error().find("nested deeper"), String::npos) << refused.error().c_str();

        // The limit itself: a line at kMaxJsonNesting levels is the parser's to judge, one more is refused before it.
        String at;
        at.append(kMaxJsonNesting, '[');
        at.append(kMaxJsonNesting, ']');
        const auto atLimit = ParseLog(at);
        ASSERT_FALSE(atLimit.has_value());
        EXPECT_EQ(atLimit.error().find("nested deeper"), String::npos) << atLimit.error().c_str();
        String over;
        over.append(kMaxJsonNesting + 1, '[');
        over.append(kMaxJsonNesting + 1, ']');
        const auto beyond = ParseLog(over);
        ASSERT_FALSE(beyond.has_value());
        EXPECT_NE(beyond.error().find("nested deeper"), String::npos) << beyond.error().c_str();

        const auto parsed = ParseLog(LogText(events));
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(*parsed, events);
    }

    TEST(MatchLogJsonTest, TheHandLineListsFourteenTilesForEastAndThirteenForTheOthers) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        const MatchLogEvent& hand = First(events, MatchLogKind::Hand);
        const String line = EventText(hand);
        ExpectCanonical(line);
        const JsonDoc json(ViewOf(line));
        EXPECT_TRUE(IsText(Member(json, "event"), "hand"));
        EXPECT_TRUE(IsInt(Member(json, "number"), 0));
        EXPECT_TRUE(IsInt(Member(json, "east"), hand.east));
        EXPECT_TRUE(IsText(Member(json, "roundWind"), "East"));
        EXPECT_EQ(Member(json, "winds").Size(), 4u);
        const JsonView deal = Member(json, "deal");
        ASSERT_EQ(deal.Size(), 4u);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const JsonView entry = ItemAt(deal, static_cast<size_t>(seat));
            EXPECT_EQ(Member(entry, "concealed").Size(), seat == hand.east ? kEastTiles : kOtherTiles) << "seat " << seat;
            EXPECT_TRUE(Member(entry, "bonus").IsArray());
        }
    }

    TEST(MatchLogJsonTest, TheSettlementLineHoldsTheBreakdownsAndTheWinnersLines) {
        bool won = false;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToPlay; ++seed) {
            for (const MatchLogEvent& event : PlayedLog(seed)) {
                if (event.kind != MatchLogKind::Settlement) {
                    continue;
                }
                const String line = EventText(event);
                ExpectCanonical(line);
                const JsonDoc json(ViewOf(line));
                EXPECT_TRUE(IsText(Member(json, "event"), "settlement"));
                EXPECT_TRUE(IsRaw(Member(json, "scores"), WriteToText([&](JsonWriter& writer) { WriteSeatScores(writer, event.settlement.scores); })));
                EXPECT_TRUE(IsRaw(Member(json, "deltas"), WriteToText([&](JsonWriter& writer) { WriteSeatScores(writer, event.settlement.deltas); })));
                const JsonView seats = Member(json, "seats");
                ASSERT_EQ(seats.Size(), 4u);
                for (size_t seat = 0; seat < seats.Size(); ++seat) {
                    EXPECT_TRUE(IsRaw(Member(ItemAt(seats, seat), "breakdown"), WriteToText([&](JsonWriter& writer) { WriteBreakdown(writer, event.settlement.breakdowns[seat]); })));
                }
                if (event.settlement.kind == ResultKind::Win) {
                    won = true;
                    EXPECT_TRUE(IsText(Member(json, "kind"), "win"));
                    EXPECT_TRUE(IsInt(Member(json, "winner"), event.settlement.winner));
                    const JsonView lines = Member(Member(ItemAt(seats, static_cast<size_t>(event.settlement.winner)), "breakdown"), "lines");
                    EXPECT_TRUE(lines.IsArray());
                    EXPECT_GT(lines.Size(), 0u) << "the winner's lines are in the log";
                } else {
                    EXPECT_TRUE(IsText(Member(json, "kind"), "drawn"));
                    EXPECT_TRUE(Member(json, "winner").IsNull()) << "a draw writes its winner as null, not as no member";
                }
            }
        }
        EXPECT_TRUE(won);
    }

    TEST(MatchLogJsonTest, ADrawnSettlementRoundTripsWithNoWinner) {
        MatchLogEvent event;
        event.kind = MatchLogKind::Settlement;
        event.settlement.kind = ResultKind::Drawn;
        event.settlement.winner = kNoSeat;
        event.settlement.east = 3;
        event.settlement.roundWind = Wind::South;
        event.settlement.scores = {10, 20, 30, 40};
        const String line = EventText(event);
        ExpectCanonical(line);
        EXPECT_NE(line.find("\"winner\":null"), String::npos) << line.c_str();
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, event);
        EXPECT_EQ(back->settlement.winner, kNoSeat);
    }

    TEST(MatchLogJsonTest, WhatOnlySomeRulesFillIsWrittenOnlyWhenSetAndIsPartOfTheSettlement) {
        MatchLogEvent event;
        event.kind = MatchLogKind::Settlement;
        event.settlement.kind = ResultKind::Drawn;
        const String plain = EventText(event);
        for (const char* key : {"alsoWon", "draw", "stakesLeft"}) {
            EXPECT_FALSE(Has(JsonDoc(ViewOf(plain)), key)) << key;
        }

        event.settlement.alsoWon = {false, false, true, true};
        event.settlement.draw = DrawnKind::ThreeWins;
        event.settlement.stakesLeft = 2;
        const String line = EventText(event);
        ExpectCanonical(line);
        const JsonDoc json(ViewOf(line));
        EXPECT_TRUE(IsRaw(Member(json, "alsoWon"), "[2,3]"));
        EXPECT_TRUE(IsText(Member(json, "draw"), "three_wins"));
        EXPECT_TRUE(IsInt(Member(json, "stakesLeft"), 2));
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, event);

        // A replay compares each of them.
        for (const char* pointer : {"/alsoWon", "/draw", "/stakesLeft"}) {
            const auto other = ReadEvent(Without(line, pointer));
            ASSERT_TRUE(other.has_value()) << other.error().c_str();
            EXPECT_FALSE(*other == event) << pointer;
        }

        for (const char* seats : {"2", "[4]", "[-1]", "[1,1]", "[\"1\"]"}) {
            EXPECT_TRUE(ChangedMemberIsRefused(event, "alsoWon", seats)) << seats;
        }
        EXPECT_TRUE(ChangedMemberIsRefused(event, "draw", "\"tie\""));
        EXPECT_TRUE(ChangedMemberIsRefused(event, "draw", "3"));
        EXPECT_TRUE(ChangedMemberIsRefused(event, "stakesLeft", "\"two\""));
    }

    TEST(MatchLogJsonTest, AWholeFileIsReadBackAndReplays) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        String text = LogText(events);
        ExpectCanonical(text);
        const size_t firstBreak = text.find('\n');
        ASSERT_NE(firstBreak, String::npos);
        text.insert(firstBreak + 1, "\n   \n");
        text.insert(firstBreak, "\r");
        const auto parsed = ParseLog(text);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(*parsed, events);

        Match replayed;
        const ReplayStatus status = ReplayMatchLog(*parsed, replayed);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index;
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);

        const auto none = ParseLog("");
        ASSERT_TRUE(none.has_value());
        EXPECT_TRUE(none->empty());
    }

    TEST(MatchLogJsonTest, AMalformedLineIsAnErrorWithItsLineNumber) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        const String valid = EventText(events.front());
        struct Case {
            String line;
            const char* expected;  // a part of the error text
        };
        const Vector<Case> cases = {
            {"[1, 2]", "JSON object"},        {"42", "JSON object"},
            {"{\"seed\": 1}", "event"},       {"{\"event\": \"nonsense\"}", "event"},
            {"{\"event\": 5}", "event"},      {"{\"event\": \"start\", ", "not JSON"},
            {"this is not JSON", "not JSON"}, {With(EventText(First(events, MatchLogKind::Action)), "/seat", Num(kBadSeat)), "seat"},
        };
        for (const Case& test : cases) {
            const String text = Format("{}\n\n{}\n{}\n", valid, test.line, valid);
            const auto parsed = ParseLog(text);
            ASSERT_FALSE(parsed.has_value()) << test.line.c_str();
            EXPECT_EQ(parsed.error().rfind("line 3: ", 0), 0u) << parsed.error().c_str();
            EXPECT_NE(parsed.error().find(test.expected), String::npos) << test.line.c_str() << " -> " << parsed.error().c_str();
        }
        const auto open = ParseLog("{");
        ASSERT_FALSE(open.has_value());
        EXPECT_EQ(open.error().rfind("line 1: ", 0), 0u) << open.error().c_str();
        const auto notAnObject = ParseLog(Format("{}\n{}\n[]", valid, valid));
        ASSERT_FALSE(notAnObject.has_value());
        EXPECT_EQ(notAnObject.error().rfind("line 3: ", 0), 0u) << notAnObject.error().c_str();
    }

    TEST(MatchLogJsonTest, EveryWrongMemberIsRefusedAndNamed) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        const MatchLogEvent& start = events.front();
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seats", "\"PCC\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seats", "\"PCCX\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seats", "4"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seed", "\"7\""));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seed", "-1"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "settings", "{}"));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "version", Num(kMatchLogFormatVersion + 1)));
        {
            const String error = ErrorOf(With(EventText(start), "/settings/limit", "\"many\""));
            EXPECT_NE(error.find("limit"), String::npos) << error.c_str();
        }

        const MatchLogEvent& hand = First(events, MatchLogKind::Hand);
        EXPECT_TRUE(ChangedMemberIsRefused(hand, "east", Num(kBadSeat)));
        EXPECT_TRUE(ChangedMemberIsRefused(hand, "roundWind", "\"Middle\""));
        EXPECT_TRUE(ChangedMemberIsRefused(hand, "winds", "[]"));
        EXPECT_TRUE(ChangedMemberIsRefused(hand, "winds", "[\"East\",\"South\",\"West\",\"Up\"]"));
        EXPECT_TRUE(ChangedMemberIsRefused(hand, "deal", "[]"));
        {
            const String line = With(EventText(hand), "/deal/1/concealed/0", Quoted(kBadTile));
            const String error = ErrorOf(line);
            EXPECT_NE(error.find("concealed"), String::npos) << error.c_str();
            EXPECT_NE(error.find(kBadTile), String::npos) << error.c_str();
            EXPECT_NE(ErrorOf(With(line, "/deal/1/concealed/0", "5")).find("concealed"), String::npos);
        }

        const MatchLogEvent& action = First(events, MatchLogKind::Action);
        EXPECT_TRUE(ChangedMemberIsRefused(action, "seat", Num(kBadSeat)));
        EXPECT_TRUE(ChangedMemberIsRefused(action, "seat", "\"1\""));
        EXPECT_TRUE(ChangedMemberIsRefused(action, "by", "\"robot\""));
        EXPECT_TRUE(ChangedMemberIsRefused(action, "action", "\"discard\""));
        EXPECT_TRUE(ChangedMemberIsRefused(action, "action", "{}"));
        EXPECT_TRUE(ChangedMemberIsRefused(action, "action", WriteToText([](JsonWriter& writer) { WriteNextHandAction(writer); })));
        {
            const String discard = WriteToText([](JsonWriter& writer) { WriteAction(writer, HandAction::MakeDiscard(T("5p"))); });
            const String line = With(With(EventText(action), "/action", discard), "/action/tile", Quoted(kBadTile));
            EXPECT_NE(ErrorOf(line).find("action"), String::npos);
        }

        const MatchLogEvent& settlement = First(events, MatchLogKind::Settlement);
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "scores", "\"many\""));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "scores", "[1,2,3]"));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "deltas", "[1,2,3,\"x\"]"));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "kind", "\"tie\""));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "winner", Num(kBadSeat)));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "east", "null"));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "roundWind", "3"));

        const MatchLogEvent& end = events.back();
        ASSERT_EQ(end.kind, MatchLogKind::End);
        EXPECT_TRUE(ChangedMemberIsRefused(end, "scores", "\"1,2,3,4\""));
        EXPECT_TRUE(ChangedMemberIsRefused(end, "standings", Format("[0,1,2,{}]", kBadSeat)));
        EXPECT_TRUE(ChangedMemberIsRefused(end, "standings", "[0,1]"));

        const String aboveInt64 = "18446744073709551615";  // the largest uint64_t
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "scores", Format("[{},0,0,0]", aboveInt64)));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "deltas", Format("[0,{},0,0]", aboveInt64)));
        EXPECT_TRUE(ChangedMemberIsRefused(end, "scores", Format("[0,0,{},0]", aboveInt64)));
        EXPECT_TRUE(ChangedMemberIsRefused(end, "standings", Format("[0,1,2,{}]", aboveInt64)));

        for (const MatchLogEvent* event : {&start, &hand, &action, &settlement, &end}) {
            const String line = EventText(*event);
            const JsonDoc json(ViewOf(line));
            for (const JsonMember member : json.Root().Members()) {
                const String key = member.key.Text() ? String(*member.key.Text()) : String();
                if (key == "event" || (event->kind == MatchLogKind::Settlement && key == "seats")) {
                    continue;
                }
                const String error = ErrorOf(Without(line, Format("/{}", key)));
                EXPECT_FALSE(error.empty()) << "without '" << key.c_str() << "'";
                EXPECT_NE(error.find(key), String::npos) << error.c_str();
            }
        }
    }

    TEST(MatchLogJsonTest, TheEdgesOfAnIntAndOfAnInt64AreReadOrRefusedWithTheMemberNamed) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        ASSERT_FALSE(events.empty());
        const MatchLogEvent& start = events.front();
        const MatchLogEvent& settlement = First(events, MatchLogKind::Settlement);
        const MatchLogEvent& end = events.back();
        ASSERT_EQ(end.kind, MatchLogKind::End);
        constexpr int64_t kIntMax = std::numeric_limits<int>::max();
        constexpr int64_t kSeedMax = std::numeric_limits<uint32_t>::max();
        constexpr int64_t kInt64Max = std::numeric_limits<int64_t>::max();
        const String pastInt64 = "9223372036854775808";  // INT64_MAX + 1: no integer of the tape's

        // A score is an int and a seed a uint32: the edge of each is read and the next number is refused, and so are the largest
        // INT64 (out of range) and the number past it (not an integer of the tape's).
        const auto edge = ReadEvent(With(EventText(end), "/scores", Format("[{},{},0,0]", kIntMax, std::numeric_limits<int>::min())));
        ASSERT_TRUE(edge.has_value()) << edge.error().c_str();
        EXPECT_EQ(edge->scores[0], std::numeric_limits<int>::max());
        EXPECT_EQ(edge->scores[1], std::numeric_limits<int>::min());
        for (const int64_t value : {kIntMax + 1, kInt64Max}) {
            EXPECT_TRUE(ChangedMemberIsRefused(end, "scores", Format("[0,{},0,0]", value))) << value;
            EXPECT_TRUE(ChangedMemberIsRefused(settlement, "deltas", Format("[0,0,{},0]", value))) << value;
            EXPECT_TRUE(ChangedMemberIsRefused(end, "standings", Format("[0,1,2,{}]", value))) << value;
        }
        EXPECT_TRUE(ChangedMemberIsRefused(end, "scores", Format("[0,{},0,0]", pastInt64)));
        EXPECT_TRUE(ChangedMemberIsRefused(settlement, "deltas", Format("[0,0,{},0]", pastInt64)));
        EXPECT_TRUE(ChangedMemberIsRefused(end, "standings", Format("[0,1,2,{}]", pastInt64)));

        const auto seed = ReadEvent(With(EventText(start), "/seed", Num(kSeedMax)));
        ASSERT_TRUE(seed.has_value()) << seed.error().c_str();
        EXPECT_EQ(seed->seed, std::numeric_limits<uint32_t>::max());
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seed", Num(kSeedMax + 1)));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seed", Num(kInt64Max)));
        EXPECT_TRUE(ChangedMemberIsRefused(start, "seed", pastInt64));
    }

    TEST(MatchLogJsonTest, OfTwoEqualKeysTheFirstIsTheOneRead) {
        // The tape keeps the first, the DOM of the old reader kept the last; the writer never makes a line with two of a key.
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const MatchLogEvent& start = *begun;
        String line = EventText(start);
        ASSERT_EQ(line.back(), '}');
        line.pop_back();
        line += ",\"seed\":99,\"seats\":\"PPPP\",\"levels\":5}";
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, start);
    }

    TEST(MatchLogJsonTest, TheBreakdownsOfASettlementAreNotRequiredToReadItBack) {
        const Vector<MatchLogEvent> events = PlayedLog(kSeed);
        const MatchLogEvent& settlement = First(events, MatchLogKind::Settlement);
        const auto back = ReadEvent(Without(EventText(settlement), "/seats"));
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, settlement);

        // The save leaves them out when it writes the line
        const String saved = EventText(settlement, EventBreakdowns::Omit);
        ExpectCanonical(saved);
        EXPECT_FALSE(Has(JsonDoc(ViewOf(saved)), "seats"));
        EXPECT_EQ(saved, Without(EventText(settlement), "/seats"));
        String appended;
        AppendEventLine(appended, settlement, EventBreakdowns::Omit);
        EXPECT_EQ(appended, Format("{}\n", saved));
        const auto fromSaved = ReadEvent(saved);
        ASSERT_TRUE(fromSaved.has_value()) << fromSaved.error().c_str();
        EXPECT_EQ(*fromSaved, settlement);
    }

    // ----- version 7: the position a match began from -----

    namespace {

        /// The Start event of a match begun from `state` (`TableSession` logs it), the first event of its log.
        MatchLogEvent StartFrom(const FixedStart& state, bool flowers = false) {
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            settings.flowers = flowers;
            EXPECT_TRUE(session.StartMatch(settings, kSeed, kDefaultSeatSetup, UniformLevels(kDefaultLevel), state).has_value());
            return At(log.Events(), 0);
        }

        /// Whether the line `edited` (a start line with its `state` broken) is refused with an error that names `member`.
        ::testing::AssertionResult BrokenStateIsRefused(const String& edited, const char* member) {
            const String error = ErrorOf(edited);
            if (error.empty()) {
                return ::testing::AssertionFailure() << member << ": accepted";
            }
            if (error.find(member) == String::npos) {
                return ::testing::AssertionFailure() << "the error does not name '" << member << "': " << error.c_str();
            }
            return ::testing::AssertionSuccess();
        }

    }  // namespace

    TEST(MatchLogJsonTest, AStartFromAPositionRoundTripsWithAndWithoutLiveAfterDeal) {
        FixedStart state = MakeSamplePosition(2, 5);
        for (const Optional<int> liveAfterDeal : {Optional<int>(), Optional<int>(40)}) {
            state.deal.liveAfterDeal = liveAfterDeal;
            const MatchLogEvent start = StartFrom(state);
            ASSERT_TRUE(start.state.has_value());
            const String line = EventText(start);
            ExpectCanonical(line);
            const JsonDoc json(ViewOf(line));
            EXPECT_TRUE(IsInt(Member(json, "version"), kMatchLogFormatVersion));
            const JsonView written = Member(json, "state");
            EXPECT_TRUE(IsInt(Member(written, "handsPlayed"), 5));
            EXPECT_TRUE(IsRaw(Member(written, "scores"), "[250,120,-40,900]"));
            const JsonView deal = Member(written, "deal");
            EXPECT_TRUE(IsInt(Member(deal, "east"), 2));
            EXPECT_TRUE(IsText(ItemAt(ItemAt(Member(deal, "hands"), 1), 4), "5m"));
            EXPECT_EQ(ItemAt(Member(deal, "hands"), 3).Size(), 13u);
            EXPECT_TRUE(IsRaw(Member(deal, "live"), "[\"Gd\",\"Gd\",\"9m\"]"));
            EXPECT_TRUE(IsRaw(Member(deal, "loose"), "[\"4s\",\"5s\"]"));
            EXPECT_EQ(static_cast<bool>(Has(deal, "liveAfterDeal")), liveAfterDeal.has_value());
            if (liveAfterDeal) {
                EXPECT_TRUE(IsInt(Member(deal, "liveAfterDeal"), *liveAfterDeal));
            }

            const auto back = ReadEvent(line);
            ASSERT_TRUE(back.has_value()) << back.error().c_str();
            EXPECT_EQ(*back, start);
            ASSERT_TRUE(back->state.has_value());
            EXPECT_TRUE(*back->state == state);
        }
    }

    TEST(MatchLogJsonTest, TheReaderKeepsAnyIntAndTheBoundIsTheRulesNotTheReaders) {
        constexpr int kIntMax = std::numeric_limits<int>::max();
        constexpr int kIntMin = std::numeric_limits<int>::min();
        MatchLogEvent start = StartFrom(MakeSamplePosition(2, 5));  // the session refuses what the rules refuse: the event is edited
        ASSERT_TRUE(start.state.has_value());
        const SeatScores huge = {kIntMax, kIntMin, kMaxScore + 1, 0};
        start.state->scores = huge;
        start.settings.limit = kIntMax;
        start.settings.startingScore = kIntMin;

        const auto back = ReadEvent(EventText(start));

        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, start);
        EXPECT_EQ(back->settings.limit, kIntMax);
        EXPECT_EQ(back->settings.startingScore, kIntMin);
        ASSERT_TRUE(back->state.has_value());
        EXPECT_EQ(back->state->scores, huge);
        Match match;
        const ReplayStatus replayed = ReplayMatchLog(Vector<MatchLogEvent>{*back}, match);
        ASSERT_FALSE(replayed.has_value());
        EXPECT_EQ(replayed.error().problem, ReplayProblem::BadSettings) << "the replay is what refuses it";
    }

    TEST(MatchLogJsonTest, AStartFromAPositionWithFlowersKeepsTheBonusTiles) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.live = "F1 F2 T1";
        spec.loose = "T2";
        FixedStart state;
        state.deal = MakeFixedDeal(spec, 1);
        const MatchLogEvent start = StartFrom(state, true);
        const String line = EventText(start);
        ExpectCanonical(line);
        const JsonDoc json(ViewOf(line));
        EXPECT_TRUE(IsRaw(Member(Member(Member(json, "state"), "deal"), "live"), "[\"F1\",\"F2\",\"T1\"]"));
        const auto back = ReadEvent(line);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, start);
    }

    TEST(MatchLogJsonTest, AStartWithoutAPositionIsAVersionSixLineApartFromTheVersion) {
        const Optional<MatchLogEvent> begun = StartEvent(kSeed);
        ASSERT_TRUE(begun.has_value());
        const MatchLogEvent& start = *begun;
        const String line = EventText(start);
        const JsonDoc json(ViewOf(line));
        EXPECT_FALSE(Has(json, "state"));
        EXPECT_TRUE(IsInt(Member(json, "version"), kMatchLogFormatVersion));
        const auto back = ReadEvent(With(line, "/version", Num(kMatchLogStateVersion - 1)));
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, start) << "the version before the state reads the same line the same way";
        constexpr size_t kVersionSixMembers = 9;
        for (const char* key : {"event", "version", "seed", "settings", "seats", "levels", "platform", "build", "gameVersion"}) {
            EXPECT_TRUE(Has(json, key));
        }
        EXPECT_EQ(json.Root().Size(), kVersionSixMembers) << "no member besides those of version 6";
    }

    TEST(MatchLogJsonTest, AStateInAnOlderLineIsNotLookedAt) {
        const MatchLogEvent withState = StartFrom(MakeSamplePosition(1, 3));
        for (const int version : {kMatchLogStateVersion - 1, kMatchLogOriginVersion, kMatchLogOriginVersion - 1}) {
            String line = With(EventText(withState), "/version", Num(version));
            if (version < kMatchLogOriginVersion) {
                for (const char* member : {"/platform", "/build", "/gameVersion"}) {
                    line = Without(line, member);
                }
            }
            const auto back = ReadEvent(line);
            ASSERT_TRUE(back.has_value()) << "version " << version << ": " << back.error().c_str();
            EXPECT_FALSE(back->state.has_value()) << "version " << version;
            // Even a state the reader would refuse is not looked at.
            ASSERT_TRUE(ReadEvent(With(line, "/state", "\"garbage\"")).has_value()) << "version " << version;
        }
        EXPECT_NE(ErrorOf(With(EventText(withState), "/state", "\"garbage\"")).find("state"), String::npos);
    }

    TEST(MatchLogJsonTest, AMalformedStateIsRefusedAndNamed) {
        const MatchLogEvent start = StartFrom(MakeSamplePosition(1, 3));
        const String line = EventText(start);
        EXPECT_TRUE(BrokenStateIsRefused(Without(line, "/state/deal/hands/2/0"), "state.deal.hands[2]")) << "a missing tile";
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/hands/1/3", "\"9z\""), "state.deal.hands[1]")) << "a bad tile";
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/hands/0/0", "7"), "state.deal.hands[0]")) << "a tile that is no text";
        EXPECT_TRUE(BrokenStateIsRefused(Without(line, "/state/deal/hands/0"), "state.deal.hands")) << "three hands";
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/east", "5"), "state.deal.east"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/east", "\"1\""), "state.deal.east"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/live", "[\"1p\",\"zz\"]"), "state.deal.live"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal/liveAfterDeal", "\"many\""), "state.deal.liveAfterDeal"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/deal", "3"), "state.deal"));
        EXPECT_TRUE(BrokenStateIsRefused(Without(line, "/state/deal"), "state.deal"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/scores", "[1,2,3]"), "state.scores")) << "scores of three numbers";
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/scores", "[1,2,3,\"x\"]"), "state.scores"));
        EXPECT_TRUE(BrokenStateIsRefused(Without(line, "/state/scores"), "state.scores"));
        EXPECT_TRUE(BrokenStateIsRefused(With(line, "/state/handsPlayed", "\"3\""), "state.handsPlayed"));
        EXPECT_TRUE(BrokenStateIsRefused(Without(line, "/state/handsPlayed"), "state.handsPlayed"));
        EXPECT_NE(ErrorOf(With(line, "/state", "[]")).find("state"), String::npos);
    }

    TEST(MatchLogJsonTest, ATileListIsAnArrayOfNotationsOrOneText) {
        const String deal = FixedDealText(MakeSamplePosition(1).deal);
        ExpectCanonical(deal);
        const auto reference = ReadDeal(deal);
        ASSERT_TRUE(reference.has_value()) << reference.error().c_str();

        String texts = deal;
        for (size_t seat = 0; seat < kSeatCount; ++seat) {
            String text;
            for (const Tile tile : reference->hands[seat]) {
                AppendFormat(text, "{}{}", text.empty() ? "" : " ", ToString(tile));
            }
            texts = With(texts, Format("/hands/{}", seat), Quoted(ViewOf(text)));
        }
        texts = Without(With(texts, "/live", "\"Gd Gd 9m\""), "/loose");
        const auto fromTexts = ReadDeal(texts);
        ASSERT_TRUE(fromTexts.has_value()) << fromTexts.error().c_str();
        FixedDeal want = *reference;
        want.loose.clear();
        EXPECT_TRUE(*fromTexts == want) << "texts of tiles read as the arrays do; a list left out is empty";

        texts = With(texts, "/hands/0", "\"1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 9z\"");
        const auto bad = ReadDeal(texts);
        ASSERT_FALSE(bad.has_value());
        EXPECT_EQ(bad.error().rfind("hands[0]: ", 0), 0u) << bad.error().c_str();
        EXPECT_FALSE(ReadDeal("[]").has_value());
    }

    TEST(MatchLogJsonTest, AWholeLogOfAMatchFromAPositionReadsBackAndReplaysEqual) {
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        ASSERT_TRUE(session.StartMatch(settings, kSeed, kAllComputers, UniformLevels(kDefaultLevel), MakeSamplePosition(3, 5)).has_value());
        ASSERT_TRUE(PlayOutMatch(session));

        const String text = LogText(log.Events());
        ExpectCanonical(text);
        const auto parsed = ParseLog(text);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(*parsed, log.Events());
        Match replayed;
        MatchLog echo;
        const ReplayStatus status = ReplayMatchLog(*parsed, replayed, &echo);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index << ": " << Name(status.error().problem);
        EXPECT_EQ(echo.Events(), log.Events());
        EXPECT_EQ(replayed.Scores(), match.Scores());
        EXPECT_EQ(replayed.Standings(), match.Standings());
    }

}  // namespace BECore::Mahjong::Tests
