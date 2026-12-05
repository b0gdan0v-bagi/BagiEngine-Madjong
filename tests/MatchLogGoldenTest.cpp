#include <BECore/File/Path.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/MatchUpload.h>
#include <Mahjong/Save/MatchSave.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MatchLogTestSupport.h>

/**
 * The bytes of the match log against logs the old writer (the nlohmann DOM, keys sorted, compact) wrote: `tests/golden/match_*.jsonl` are real
 * files of `logs/matches/` (a game's build id and version, never a name), one small log of every format version 1 to 7 and two of version 5
 * that hold every claim, an upgraded kong, a win and settlements. `match_v8.jsonl` is the version 7 file with what version 8 adds, `match_v9.jsonl` the version 8 file with levels of the scale of even
 * steps (6, 1, 3, 8: a 6 that no conversion of an old number gives). No file of the old writer holds a `drawn` settlement, a `nickname` or a `state`, nor a short one an `end`: the literals at the end
 * stand for them. The breakdowns of a settlement are not read back, so the settlements compared whole are those a replay echoes (`WithBreakdowns`).
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        struct Fixture {
            const char* file;
            int version;
        };

        constexpr Fixture kFixtures[] = {
            {"match_v1.jsonl", 1}, {"match_v2.jsonl", 2}, {"match_v3.jsonl", 3}, {"match_v4.jsonl", 4},        {"match_v5.jsonl", 5},          {"match_v6.jsonl", 6},
            {"match_v7.jsonl", 7}, {"match_v8.jsonl", 8}, {"match_v9.jsonl", 9}, {"match_v5_claims.jsonl", 5}, {"match_v5_kong_win.jsonl", 5},
        };

        /// The logs the current writer has to reproduce byte for byte, apart from what a newer version adds to their first line
        /// (`AsCurrentVersion`).
        constexpr const char* kByteFixtures[] = {"match_v7.jsonl", "match_v8.jsonl", "match_v9.jsonl", "match_v5_claims.jsonl", "match_v5_kong_win.jsonl"};

        /// What the writer adds to the `settings` of a start older than version 8, before `startingScore`: every such match was classic.
        constexpr const char* kClassicRulesMember = R"("rules":{"hash":"c54865f1b66b5faf","name":"classic"},)";

        class MatchLogGoldenTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }
        };

        StringView View(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        String FixtureText(const char* file) {
            const Path path = Path(__FILE__).Parent() / "golden" / file;
            String text = BECore::Tests::ReadFile(path);
            EXPECT_FALSE(text.empty()) << path.CStr();
            return text;
        }

        /// The lines of @p text without their `\n`; the text ends in one.
        Vector<String> LinesOf(const String& text) {
            Vector<String> lines;
            StringView rest = View(text);
            while (!rest.empty()) {
                const size_t end = rest.find('\n');
                lines.push_back(String(rest.substr(0, end)));
                rest = end == StringView::npos ? StringView() : rest.substr(end + 1);
            }
            return lines;
        }

        /// The events of a fixture, or none after a failure.
        Vector<MatchLogEvent> EventsOf(const String& text) {
            const auto events = ParseMatchLog(View(text));
            EXPECT_TRUE(events.has_value()) << (events ? "" : events.error().c_str());
            return events ? *events : Vector<MatchLogEvent>();
        }

        /// The `levels` member of a first line of a version before the scale, converted: the numbers it holds are old ones.
        String WithConvertedLevels(String line) {
            const StringView key = "\"levels\":[";
            const size_t open = line.find(key.data(), 0, key.size());
            EXPECT_NE(open, String::npos) << line.c_str();
            const size_t close = line.find(']', open);
            String converted;
            for (size_t at = open + key.size(); at < close; ++at) {
                if (line[at] == ',') {
                    converted.push_back(',');
                    continue;
                }
                const size_t end = std::min(line.find_first_of(",]", at), close);
                const int number = std::atoi(String(line.substr(at, end - at)).c_str());
                converted += Format("{}", LevelNumber(*LevelFromOldNumber(number)));
                at = end - 1;
            }
            line.replace(open + key.size(), close - open - key.size(), converted);
            return line;
        }

        /// The first line of an older log as the current writer writes it: with the current `version`, the levels of the scale and the
        /// members it always writes (`nickname` and `state` are only added when there is one).
        String AsCurrentVersion(const String& line, int version) {
            if (version == kMatchLogFormatVersion) {
                return line;
            }
            String current = version < kMatchLogScaleVersion ? WithConvertedLevels(line) : line;
            if (version < kMatchLogRulesVersion) {
                const size_t before = current.find("\"startingScore\":");
                EXPECT_NE(before, String::npos) << line.c_str();
                current.insert(before, kClassicRulesMember);
            }
            return JsonWith(View(current), "/version", Format("{}", kMatchLogFormatVersion));
        }

        int VersionOf(const char* file) {
            for (const Fixture& fixture : kFixtures) {
                if (StringView(fixture.file) == file) {
                    return fixture.version;
                }
            }
            ADD_FAILURE() << file;
            return 0;
        }

        /// The events with every settlement as a replay echoes it, breakdowns included (a log does not read them back).
        Vector<MatchLogEvent> WithBreakdowns(const char* file, const Vector<MatchLogEvent>& events) {
            Match match;
            MatchLog echo;
            const ReplayStatus replayed = ReplayMatchLog(events, match, &echo);
            EXPECT_TRUE(replayed.has_value()) << file;
            Vector<MatchLogEvent> settlements;
            for (const MatchLogEvent& event : echo.Events()) {
                if (event.kind == MatchLogKind::Settlement) {
                    settlements.push_back(event);
                }
            }
            Vector<MatchLogEvent> result = events;
            size_t next = 0;
            for (MatchLogEvent& event : result) {
                if (event.kind != MatchLogKind::Settlement) {
                    continue;
                }
                if (next >= settlements.size()) {
                    ADD_FAILURE() << file << ": the replay echoed fewer settlements than the log holds";
                    break;
                }
                event = settlements[next++];
            }
            return result;
        }

        /// The lines a fixture has to give back: the first with the current `version`.
        Vector<String> ExpectedLines(const char* file, const Vector<String>& lines) {
            Vector<String> expected;
            for (size_t index = 0; index < lines.size(); ++index) {
                expected.push_back(index == 0 ? AsCurrentVersion(lines[index], VersionOf(file)) : lines[index]);
            }
            return expected;
        }

    }  // namespace

    TEST_F(MatchLogGoldenTest, EveryLogOfTheOldWriterLoads) {
        for (const Fixture& fixture : kFixtures) {
            const String text = FixtureText(fixture.file);
            const Vector<String> lines = LinesOf(text);
            const Vector<MatchLogEvent> events = EventsOf(text);
            ASSERT_EQ(events.size(), lines.size()) << fixture.file;
            ASSERT_FALSE(events.empty()) << fixture.file;
            EXPECT_EQ(events.front().kind, MatchLogKind::Start) << fixture.file;
            EXPECT_EQ(events.front().origin.platform, fixture.version >= kMatchLogOriginVersion ? MatchPlatform::Desktop : MatchPlatform::Unknown) << fixture.file;
            EXPECT_EQ(events.front().origin.gameVersion.empty(), fixture.version < kMatchLogOriginVersion) << fixture.file;
            EXPECT_TRUE(events.front().origin.nickname.empty()) << fixture.file;
            EXPECT_FALSE(events.front().state.has_value()) << fixture.file;
        }
    }

    TEST_F(MatchLogGoldenTest, TheLevelsOfEveryVersionAreRead) {
        EXPECT_EQ(EventsOf(FixtureText("match_v1.jsonl")).front().levels, UniformLevels(ComputerLevel{7})) << "no level: the old Normal, converted";
        EXPECT_EQ(EventsOf(FixtureText("match_v2.jsonl")).front().levels, UniformLevels(ComputerLevel{7})) << "the name normal, converted";
        EXPECT_EQ(EventsOf(FixtureText("match_v3.jsonl")).front().levels, UniformLevels(ComputerLevel{5})) << "one number: old 4";
        EXPECT_EQ(EventsOf(FixtureText("match_v4.jsonl")).front().levels, UniformLevels(ComputerLevel{7})) << "four numbers: old 5";
        const SeatLevels mixed{ComputerLevel{7}, ComputerLevel{1}, ComputerLevel{1}, ComputerLevel{1}};
        EXPECT_EQ(EventsOf(FixtureText("match_v5.jsonl")).front().levels, mixed) << "old 5 is 7, old 1 stays 1";
        const SeatLevels scale{ComputerLevel{6}, ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{8}};
        EXPECT_EQ(EventsOf(FixtureText("match_v9.jsonl")).front().levels, scale) << "version 9: the levels of the scale, not converted";
    }

    TEST_F(MatchLogGoldenTest, TheFixturesAreCanonical) {
        for (const Fixture& fixture : kFixtures) {
            ExpectCanonical(View(FixtureText(fixture.file)));
        }
    }

    TEST_F(MatchLogGoldenTest, TheCurrentWriterWritesTheBytesOfTheOldOne) {
        for (const char* file : kByteFixtures) {
            const String text = FixtureText(file);
            const Vector<String> lines = LinesOf(text);
            const Vector<MatchLogEvent> events = WithBreakdowns(file, EventsOf(text));
            ASSERT_EQ(events.size(), lines.size()) << file;
            const Vector<String> expected = ExpectedLines(file, lines);
            for (size_t index = 0; index < events.size(); ++index) {
                EXPECT_EQ(EventText(events[index]), expected[index]) << file << " line " << index + 1;
            }
            String appended;
            AppendEventLine(appended, events.front());
            EXPECT_EQ(appended, expected.front() + "\n") << file << ": the first line is a start, which the file and the text share";
        }
    }

    TEST_F(MatchLogGoldenTest, TheUploadLinesAreTheBytesOfTheFile) {
        for (const char* file : kByteFixtures) {
            const String text = FixtureText(file);
            const Vector<MatchLogEvent> events = WithBreakdowns(file, EventsOf(text));
            FakeUploadSink sink;
            MatchUploader uploader;
            uploader.SetSink(&sink);
            uploader.SetMatchIdSource([] { return String("golden"); });
            uploader.SetConsent(UploadConsent::Granted, true);
            for (const MatchLogEvent& event : events) {
                uploader.OnEvent(event);
            }
            uploader.Abandon();
            const auto assembled = AssemblePieces(sink.pieces);
            ASSERT_TRUE(assembled.has_value()) << file << ": " << (assembled ? "" : assembled.error().c_str());
            const Vector<String> uploaded = LinesOf(*assembled);
            const Vector<String> expected = ExpectedLines(file, LinesOf(text));
            ASSERT_EQ(uploaded.size(), expected.size()) << file;
            for (size_t index = 0; index < expected.size(); ++index) {
                EXPECT_EQ(uploaded[index], expected[index]) << file << " line " << index + 1;
            }
        }
    }

    TEST_F(MatchLogGoldenTest, TheSaveIsTheFileWithoutHandsEndsAndBreakdowns) {
        for (const char* file : kByteFixtures) {
            const String text = FixtureText(file);
            const Vector<String> lines = LinesOf(text);
            const Vector<MatchLogEvent> events = EventsOf(text);
            ASSERT_EQ(events.size(), lines.size()) << file;
            String expected;
            Vector<MatchLogEvent> kept;
            for (size_t index = 0; index < events.size(); ++index) {
                const MatchLogKind kind = events[index].kind;
                if (kind == MatchLogKind::Hand || kind == MatchLogKind::End) {
                    continue;
                }
                kept.push_back(events[index]);
                const String line = index == 0 ? AsCurrentVersion(lines[index], VersionOf(file)) : lines[index];
                // The save omits the breakdowns of a settlement (`EventBreakdowns::Omit`).
                expected += kind == MatchLogKind::Settlement ? JsonWithout(View(line), "/seats") : line;
                expected += '\n';
            }
            const String saved = MatchSaveText(events);
            EXPECT_EQ(saved, expected) << file;

            const auto read = ParseMatchSaveText(View(saved));
            ASSERT_TRUE(read.has_value()) << file << ": " << (read ? "" : read.error().c_str());
            EXPECT_EQ(*read, kept) << file;
        }
    }

    namespace {

        /// What no log of the old writer holds. The expected bytes are those of the old dump, made by Python for the object the format
        /// documents (`python3 -c 'import json,sys; print(json.dumps(json.loads(sys.stdin.read()), sort_keys=True, separators=(",", ":"), ensure_ascii=False))'`),
        /// not by this writer.
        constexpr const char* kNicknameStart =
            R"json({"build":"a\"b\\c","event":"start","gameVersion":"0.1.0","levels":[6,1,8,3],"nickname":"Tëster","platform":"web","seats":"PCCC","seed":4000000001,"settings":{"flowers":false,"handsPerMatch":16,"limit":500,"replayDrawnHand":true,"rules":{"hash":"c54865f1b66b5faf","name":"classic"},"startingScore":2000},"version":9})json";

        constexpr const char* kStateStart =
            R"json({"build":"a1b2c3d","event":"start","gameVersion":"0.1.0","levels":[6,1,8,3],"platform":"desktop","seats":"PCCC","seed":4000000001,"settings":{"flowers":false,"handsPerMatch":16,"limit":500,"replayDrawnHand":true,"rules":{"hash":"c54865f1b66b5faf","name":"classic"},"startingScore":2000},"state":{"deal":{"east":2,"hands":[["1p","2p","3p","4p","5p","6p","7p","8p","9p","1s","2s","3s","4s"],["1m","2m","3m","4m","5m","6m","7m","8m","9m","5s","6s","7s","8s"],["1p","2p","3p","4p","5p","6p","7p","8p","9p","9s","Ew","Ew","Ew"],["1m","2m","3m","4m","5m","6m","7m","8m","9m","Sw","Sw","Sw","Ww"]],"live":["Ww","Nw","Gd","Rd"],"loose":["Wd","Wd"]},"handsPlayed":3,"scores":[2100,1900,-50,2050]},"version":9})json";

        constexpr const char* kStateStartAfterDeal =
            R"json({"build":"a1b2c3d","event":"start","gameVersion":"0.1.0","levels":[6,1,8,3],"platform":"desktop","seats":"PCCC","seed":4000000001,"settings":{"flowers":false,"handsPerMatch":16,"limit":500,"replayDrawnHand":true,"rules":{"hash":"c54865f1b66b5faf","name":"classic"},"startingScore":2000},"state":{"deal":{"east":2,"hands":[["1p","2p","3p","4p","5p","6p","7p","8p","9p","1s","2s","3s","4s"],["1m","2m","3m","4m","5m","6m","7m","8m","9m","5s","6s","7s","8s"],["1p","2p","3p","4p","5p","6p","7p","8p","9p","9s","Ew","Ew","Ew"],["1m","2m","3m","4m","5m","6m","7m","8m","9m","Sw","Sw","Sw","Ww"]],"live":["Ww","Nw","Gd","Rd"],"liveAfterDeal":70,"loose":["Wd","Wd"]},"handsPlayed":3,"scores":[2100,1900,-50,2050]},"version":9})json";

        /// A drawn hand as the save writes it (no `seats`): the winner is an explicit `null`.
        constexpr const char* kDrawnSettlement = R"json({"deltas":[0,0,0,0],"east":1,"event":"settlement","kind":"drawn","roundWind":"East","scores":[2000,2000,2000,2000],"winner":null})json";

        /// The `end` line of a log of version 2 (`match_v2` logs are cut off before one), as the old writer wrote it.
        constexpr const char* kEnd = R"json({"event":"end","scores":[1690,1700,3150,1460],"standings":[2,1,0,3]})json";

        MatchLogEvent OneEvent(const char* line) {
            const Vector<MatchLogEvent> events = EventsOf(String(line));
            EXPECT_EQ(events.size(), 1u) << line;
            return events.empty() ? MatchLogEvent() : events.front();
        }

    }  // namespace

    TEST_F(MatchLogGoldenTest, AStartWithANicknameAndEscapedTextIsWrittenAsTheOldDumpWroteIt) {
        const MatchLogEvent start = OneEvent(kNicknameStart);
        EXPECT_EQ(start.origin.nickname, "Tëster");
        EXPECT_EQ(start.origin.build, "a\"b\\c");
        EXPECT_EQ(start.origin.platform, MatchPlatform::Web);
        EXPECT_EQ(EventText(start), kNicknameStart);
    }

    TEST_F(MatchLogGoldenTest, AStartFromAPositionIsWrittenAsTheOldDumpWroteIt) {
        for (const bool afterDeal : {false, true}) {
            const char* line = afterDeal ? kStateStartAfterDeal : kStateStart;
            const MatchLogEvent start = OneEvent(line);
            ASSERT_TRUE(start.state.has_value()) << line;
            EXPECT_EQ(start.state->handsPlayed, 3);
            EXPECT_EQ(start.state->deal.east, 2);
            EXPECT_EQ(start.state->deal.liveAfterDeal.has_value(), afterDeal);
            EXPECT_EQ(EventText(start), line);
        }
    }

    TEST_F(MatchLogGoldenTest, ADrawnSettlementWritesItsNullWinnerAndAnEndItsStandings) {
        const MatchLogEvent drawn = OneEvent(kDrawnSettlement);
        EXPECT_EQ(drawn.settlement.kind, ResultKind::Drawn);
        EXPECT_EQ(drawn.settlement.winner, kNoSeat);
        EXPECT_EQ(EventText(drawn, EventBreakdowns::Omit), kDrawnSettlement);

        EXPECT_EQ(EventText(OneEvent(kEnd)), kEnd);
    }

    TEST_F(MatchLogGoldenTest, TheLiteralsAreCanonical) {
        for (const char* line : {kNicknameStart, kStateStart, kStateStartAfterDeal, kDrawnSettlement, kEnd}) {
            ExpectCanonical(line);
        }
    }

}  // namespace BECore::Mahjong::Tests
