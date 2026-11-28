#include <BECore/Control/JsonView.h>
#include <Mahjong/Analyzer/AnalyzerCli.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using Args = Vector<StringView>;

        String Owned(StringView text) {
            return String(text.data(), text.size());
        }

        constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        constexpr int kHandLimit = 200;
        constexpr uint32_t kMatchSeed = 41;
        constexpr const char* kWorlds = "--worlds=12";
        constexpr const char* kFewWorlds = "--worlds=2";
        constexpr const char* kLogName = "match.jsonl";
        constexpr const char* kLogArg = "--log=match.jsonl";
        constexpr const char* kPositionName = "table.txt";
        constexpr const char* kPositionArg = "--position=table.txt";
        constexpr int kOtherJobs = 3;

        // Seat 0 answers a 5p of seat 3 with a pung or a chow.
        constexpr const char* kClaimPosition = "seat 0\n"
                                               "phase claim\n"
                                               "hand 1p 2p 3p 4p 6p 4s 5s 6s 7m 8m 9m 5p 5p\n"
                                               "discards 3 Ww\n"
                                               "pending 5p from 3\n";

        String PlayedLogText(bool withHandEvents) {
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            EXPECT_TRUE(session.StartMatch(settings, kMatchSeed, kAllComputers, kDefaultLevel).has_value());
            for (int hands = 0; session.GetPhase() != SessionPhase::MatchOver && hands < kHandLimit; ++hands) {
                session.RunComputers();
                if (session.GetPhase() == SessionPhase::HandOver) {
                    EXPECT_TRUE(session.NextHand().has_value());
                }
            }
            String text;
            for (const MatchLogEvent& event : log.Events()) {
                if (withHandEvents || event.kind != MatchLogKind::Hand) {
                    AppendEventLine(text, event);
                }
            }
            return text;
        }

        /// Played once per process, so each shard that holds a case reading the log pays for it (about 0.5 s in Debug). The cases stay apart:
        /// the ones that analyse it take 3 to 16 s of their own, and merged they would be one case of about 40 s, slower on a parallel ctest.
        const String& CompleteLog() {
            static const String text = PlayedLogText(true);
            return text;
        }

        Analyzer::FileReader ReaderOf(Map<String, String> files) {
            return [files = std::move(files)](StringView path) -> std::expected<String, String> {
                const auto found = files.find(path);
                if (found == files.end()) {
                    return std::unexpected(String("no such file"));
                }
                return String(found->second.data(), found->second.size());
            };
        }

        Analyzer::FileReader StandardReader() {
            return ReaderOf({{kLogName, CompleteLog()}, {kPositionName, kClaimPosition}});
        }

        struct CliRun {
            int code = 0;
            String out;
            String err;
        };

        CliRun RunWith(const Analyzer::FileReader& reader, const Args& args) {
            Analyzer::AnalyzerCliOutput output;
            CliRun run;
            run.code = Analyzer::RunAnalyzerCli(Span<const StringView>(args.data(), args.size()), reader, output);
            run.out = output.out.c_str();
            run.err = output.err.c_str();
            return run;
        }

        CliRun RunCli(const Args& args) {
            return RunWith(StandardReader(), args);
        }

        std::expected<Analyzer::AnalyzerArgs, String> Parse(const Args& args) {
            return Analyzer::ParseAnalyzerArgs(Span<const StringView>(args.data(), args.size()));
        }

        String ErrorOf(const Args& args) {
            const std::expected<Analyzer::AnalyzerArgs, String> parsed = Parse(args);
            EXPECT_FALSE(parsed.has_value());
            return parsed.has_value() ? String() : String(parsed.error().c_str());
        }

        size_t Count(const String& text, const String& part) {
            size_t count = 0;
            for (size_t at = text.find(part); at != String::npos; at = text.find(part, at + part.size())) {
                ++count;
            }
            return count;
        }

        bool Has(const String& text, const String& part) {
            return text.find(part) != String::npos;
        }

        /// The rows of the table of the first report in `text`: the lines between the `action` header line and the next empty line.
        size_t TableRows(const String& text) {
            const size_t header = text.find("\naction ");
            EXPECT_NE(header, String::npos);
            const size_t begin = text.find('\n', header + 1);
            const size_t end = text.find("\n\n", begin);
            const String table = text.substr(begin + 1, (end == String::npos ? text.size() : end) - begin - 1);
            return Count(table, "\n") + (table.empty() || table.back() == '\n' ? 0 : 1);
        }

        /// The decisions of a seat in hand 1 of the played log.
        Vector<Analyzer::LogPosition> DecisionsOf(Seat seat) {
            const std::expected<Vector<MatchLogEvent>, String> events = ParseMatchLog(CompleteLog());
            EXPECT_TRUE(events.has_value());
            if (!events.has_value()) {
                return {};
            }
            const std::expected<Vector<Analyzer::LogPosition>, String> positions = Analyzer::PositionsOfSeat(*events, 1, seat);
            EXPECT_TRUE(positions.has_value());
            return positions.has_value() ? *positions : Vector<Analyzer::LogPosition>();
        }

    }  // namespace

    TEST(AnalyzerCliTest, TheDefaultsAreTheDefaultsOfTheConfigAndEveryOptionIsRead) {
        const Args minimal{kPositionArg};
        const std::expected<Analyzer::AnalyzerArgs, String> defaults = Parse(minimal);
        ASSERT_TRUE(defaults.has_value());
        EXPECT_EQ(defaults->positionFile, kPositionName);
        EXPECT_EQ(defaults->config.worlds, Analyzer::kDefaultWorlds);
        EXPECT_EQ(defaults->config.seed, Analyzer::kDefaultSeed);
        EXPECT_EQ(defaults->jobs, Analyzer::kDefaultJobs);
        EXPECT_FALSE(defaults->json);
        EXPECT_FALSE(defaults->help);

        const Args oneDecision{kLogArg, "--hand=2", "--action=5", "--worlds=30", "--seed=9", "--jobs=2", "--json"};
        const std::expected<Analyzer::AnalyzerArgs, String> decision = Parse(oneDecision);
        ASSERT_TRUE(decision.has_value()) << decision.error().c_str();
        EXPECT_EQ(decision->logFile, kLogName);
        EXPECT_EQ(decision->hand, 2);
        ASSERT_TRUE(decision->action.has_value());
        EXPECT_EQ(*decision->action, 5);
        EXPECT_FALSE(decision->seat.has_value());
        EXPECT_EQ(decision->config.worlds, 30);
        EXPECT_EQ(decision->config.seed, 9U);
        EXPECT_EQ(decision->jobs, 2);
        EXPECT_TRUE(decision->json);

        const std::expected<Analyzer::AnalyzerArgs, String> seat = Parse({kLogArg, "--hand=1", "--seat=3"});
        ASSERT_TRUE(seat.has_value());
        ASSERT_TRUE(seat->seat.has_value());
        EXPECT_EQ(*seat->seat, 3);
        EXPECT_FALSE(seat->action.has_value());

        const std::expected<Analyzer::AnalyzerArgs, String> allCores = Parse({kPositionArg, "--jobs=0"});
        ASSERT_TRUE(allCores.has_value());
        EXPECT_GE(allCores->jobs, 1);
        EXPECT_LE(allCores->jobs, Analyzer::kMaxJobs);
    }

    TEST(AnalyzerCliTest, HelpWinsWhereverItStandsAndAnalyzesNothing) {
        const std::expected<Analyzer::AnalyzerArgs, String> parsed = Parse({"--hand=x", "--worlds", "--help"});
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_TRUE(parsed->help);
        const std::expected<Analyzer::AnalyzerArgs, String> off = Parse({kPositionArg, "--help=false"});
        ASSERT_TRUE(off.has_value()) << off.error().c_str();
        EXPECT_FALSE(off->help);
        const CliRun run = RunCli({"--help"});
        EXPECT_EQ(run.code, Analyzer::kExitOk);
        EXPECT_TRUE(Has(run.out, "usage: BagiMahjongAnalyzer"));
        EXPECT_TRUE(Has(run.out, "--worlds=N"));
        EXPECT_TRUE(run.err.empty());
    }

    TEST(AnalyzerCliTest, EveryBadArgumentNamesTheProblemAndExitsWithTwo) {
        struct Case {
            Args args;
            const char* message;
        };
        const Case cases[] = {
            {{}, "give the position: --log=FILE"},
            {{"--positon=table.txt"}, "--positon: Unknown flag '--positon', did you mean '--position'?"},
            {{"--position"}, "--position: needs a value"},
            {{"--position", kPositionName}, "--position: needs a value"},
            {{kPositionArg, "--worlds", "30"}, "--worlds: needs a value"},
            {{kLogArg, kPositionArg}, "cannot be combined"},
            {{kLogArg, "--action=0"}, "--log needs --hand"},
            {{kLogArg, "--hand=1"}, "needs --action=I"},
            {{kLogArg, "--hand=1", "--action=0", "--seat=1"}, "--action and --seat cannot be combined"},
            {{kPositionArg, "--hand=1"}, "--hand is for --log"},
            {{kPositionArg, "--action=1"}, "--action is for --log"},
            {{kPositionArg, "--seat=1"}, "--seat is for --log"},
            {{kLogArg, "--hand=x", "--action=0"}, "--hand: Invalid integer value 'x'"},
            {{kPositionArg, "--seed=-5"}, "--seed: Invalid integer value '-5'"},
            {{kPositionArg, "--seed=4294967296"}, "--seed: Invalid integer value '4294967296' (out of range)"},
        };
        for (const Case& item : cases) {
            EXPECT_TRUE(Has(ErrorOf(item.args), item.message)) << item.message;
            const CliRun run = RunCli(item.args);
            EXPECT_EQ(run.code, Analyzer::kExitBadArguments) << item.message;
            EXPECT_TRUE(run.out.empty());
            EXPECT_TRUE(Has(run.err, item.message)) << run.err;
            EXPECT_TRUE(Has(run.err, "usage: BagiMahjongAnalyzer"));
        }
    }

    TEST(AnalyzerCliTest, TheEndsOfEveryRangeAreAcceptedAndOnePastThemIsRefused) {
        struct Range {
            const char* option;
            int smallest;
            int largest;
        };
        const Range ranges[] = {
            {"--seat", 0, kSeatCount - 1},
            {"--worlds", Analyzer::kMinWorlds, Analyzer::kMaxWorlds},
            {"--jobs", 0, Analyzer::kMaxJobs},
        };
        for (const Range& range : ranges) {
            // `--seat` is read only with a log, the others with any source.
            const auto parse = [&range](int value) {
                const String argument = Format("{}={}", range.option, value);
                return StringView(range.option) == "--seat" ? Parse({kLogArg, "--hand=1", argument}) : Parse({kPositionArg, argument});
            };
            for (const int value : {range.smallest, range.largest}) {
                const std::expected<Analyzer::AnalyzerArgs, String> parsed = parse(value);
                EXPECT_TRUE(parsed.has_value()) << range.option << " " << value;
            }
            for (const int value : {range.smallest - 1, range.largest + 1}) {
                const std::expected<Analyzer::AnalyzerArgs, String> parsed = parse(value);
                ASSERT_FALSE(parsed.has_value()) << range.option << " " << value;
                EXPECT_EQ(parsed.error(), Format("{}: Value {} is outside the range [{}, {}]", range.option, value, range.smallest, range.largest));
            }
        }
        // The hand and the action have no upper end of their own: the log says what exists.
        EXPECT_TRUE(Parse({kLogArg, "--hand=1", "--action=0"}).has_value());
        EXPECT_EQ(ErrorOf({kLogArg, "--hand=0", "--action=0"}), "--hand: Value 0 is outside the range [1, 2147483647]");
        EXPECT_EQ(ErrorOf({kLogArg, "--hand=1", "--action=-1"}), "--action: Value -1 is outside the range [0, 2147483647]");
    }

    TEST(AnalyzerCliTest, TheFirstOfARepeatedFlagWinsAndAnArgumentThatIsNoFlagIsIgnored) {
        const std::expected<Analyzer::AnalyzerArgs, String> parsed = Parse({kPositionArg, "--verbose", "normal", "-worlds=7", "--worlds=3", "--worlds=4"});
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(parsed->positionFile, kPositionName);
        EXPECT_EQ(parsed->config.worlds, 3);
    }

    TEST(AnalyzerCliTest, OneLogDecisionGivesTheHeaderAndARowPerLegalAction) {
        const std::expected<Vector<MatchLogEvent>, String> events = ParseMatchLog(CompleteLog());
        ASSERT_TRUE(events.has_value());
        const std::expected<Analyzer::LogPosition, String> position = Analyzer::PositionFromLog(*events, 1, 0);
        ASSERT_TRUE(position.has_value());

        const CliRun run = RunCli({kLogArg, "--hand=1", "--action=0", kWorlds});
        EXPECT_EQ(run.code, Analyzer::kExitOk) << run.err;
        EXPECT_TRUE(run.err.empty());
        EXPECT_TRUE(Has(run.out, "EV of every legal action"));
        EXPECT_TRUE(Has(run.out, "not an equilibrium"));
        EXPECT_TRUE(Has(run.out, Format("position: {}, hand 1, action 0", kLogName)));
        EXPECT_EQ(TableRows(run.out), position->view.legal.size());
        EXPECT_EQ(Count(run.out, "logged"), 1U);
        EXPECT_EQ(Count(run.out, "position:"), 1U);
    }

    TEST(AnalyzerCliTest, ASeatGivesOneReportPerDecisionAndASkipLineForASingleLegalAction) {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Vector<Analyzer::LogPosition> decisions = DecisionsOf(seat);
            size_t compared = 0;
            for (const Analyzer::LogPosition& decision : decisions) {
                compared += decision.view.legal.size() > 1 ? 1 : 0;
            }
            const String seatArg = Format("--seat={}", seat);
            const CliRun text = RunCli({kLogArg, "--hand=1", seatArg, kFewWorlds});
            EXPECT_EQ(text.code, Analyzer::kExitOk) << text.err;
            EXPECT_EQ(Count(text.out, "position:"), compared) << "seat " << seat;
            EXPECT_EQ(Count(text.out, "skipped: "), decisions.size() - compared) << "seat " << seat;
            const CliRun json = RunCli({kLogArg, "--hand=1", seatArg, kFewWorlds, "--json"});
            EXPECT_EQ(json.code, Analyzer::kExitOk);
            EXPECT_EQ(Count(json.out, "\n"), decisions.size());
            EXPECT_EQ(Count(json.out, "\"skipped\":"), decisions.size() - compared);
            ExpectCanonical(StringView(json.out.c_str(), json.out.size()));
        }
    }

    TEST(AnalyzerCliTest, TheJsonModeIsOneObjectPerLineThatParses) {
        const CliRun run = RunCli({kLogArg, "--hand=1", "--action=0", kWorlds, "--json"});
        ASSERT_EQ(run.code, Analyzer::kExitOk) << run.err;
        ASSERT_EQ(Count(run.out, "\n"), 1U);
        const ParsedDoc json{StringView(run.out.c_str(), run.out.size())};
        EXPECT_EQ(Member(json, "version").AsInt64(), Analyzer::kAnalysisJsonVersion);
        String source;
        EXPECT_TRUE(Member(json, "source").ReadText(source));
        EXPECT_EQ(source, kLogName);
        EXPECT_EQ(Member(json, "hand").AsInt64(), 1);
        EXPECT_TRUE(Member(json, "actions").IsArray());
        ExpectCanonical(StringView(run.out.c_str(), run.out.size()));
    }

    // `tests/golden/analysis_*.json` are the lines `BagiMahjongAnalyzer --json` printed before the writer left the DOM (keys sorted by byte, `null`
    // members present, `0.0` kept, a quote, a backslash and a letter beyond ASCII in a source name). The runs: 6 worlds, seed 5.

    TEST(AnalyzerCliTest, EveryKindOfJsonLineIsTheBytesTheOldToolWrote) {
        constexpr StringView kClaimsLog = "tests/golden/match_v5_claims.jsonl";
        constexpr StringView kClaimFile = "tests/golden/position_claim.txt";
        constexpr StringView kOddName = "a \"b\"\\c \xC3\xA9.txt";
        const Analyzer::FileReader reader =
            ReaderOf({{Owned(kClaimsLog), GoldenText("match_v5_claims.jsonl")}, {Owned(kClaimFile), GoldenText("position_claim.txt")}, {Owned(kOddName), GoldenText("position_claim.txt")}});
        struct Case {
            const char* golden;
            Args args;
        };
        const String claimsLogArg = Format("--log={}", kClaimsLog);
        const String claimFileArg = Format("--position={}", kClaimFile);
        const String oddFileArg = Format("--position={}", kOddName);
        const Vector<Case> cases = {
            {"analysis_claim_chow.json", {claimsLogArg, "--hand=1", "--action=21", "--worlds=6", "--seed=5", "--json"}},
            {"analysis_discard.json", {claimsLogArg, "--hand=1", "--action=0", "--worlds=6", "--seed=5", "--json"}},
            {"analysis_claim_mahjong.json", {claimsLogArg, "--hand=1", "--action=78", "--worlds=6", "--seed=5", "--json"}},
            {"analysis_one_world.json", {claimsLogArg, "--hand=1", "--action=21", "--worlds=1", "--seed=5", "--json"}},
            {"analysis_position.json", {claimFileArg, "--worlds=6", "--seed=5", "--json"}},
            {"analysis_source_escapes.json", {oddFileArg, "--worlds=6", "--seed=5", "--json"}},
        };
        for (const Case& item : cases) {
            const CliRun run = RunWith(reader, item.args);
            ASSERT_EQ(run.code, Analyzer::kExitOk) << item.golden << ": " << run.err;
            EXPECT_EQ(run.out, GoldenLine(item.golden) + "\n") << item.golden;
            ExpectCanonical(StringView(run.out.c_str(), run.out.size()));
        }
    }

    // The two skipped lines are hand-derived fixtures: no log of 300 matches has a decision with one legal action and the command line cannot
    // make one, so the old `SkippedJson` was called on two hand-made positions (`analysis_skipped_*.json`).
    TEST(AnalyzerCliTest, TheSkippedLineIsTheBytesTheOldToolWrote) {
        Analyzer::LogPosition pass;
        pass.hand = 3;
        pass.actionIndex = 17;
        pass.seat = 2;
        pass.view.legal.push_back(HandAction::MakePass());
        EXPECT_EQ(Analyzer::FormatSkippedJson("logs/matches/a.jsonl", pass), GoldenLine("analysis_skipped_pass.json"));

        Analyzer::LogPosition discard;
        discard.hand = 1;
        discard.actionIndex = 0;
        discard.seat = 0;
        discard.view.legal.push_back(HandAction::MakeDiscard(T("5p"), true));
        const String text = Analyzer::FormatSkippedJson("logs/matches/a \"b\"\\c \xC3\xA9.jsonl", discard);
        EXPECT_EQ(text, GoldenLine("analysis_skipped_discard.json"));
        ExpectCanonical(StringView(text.c_str(), text.size()));
    }

    TEST(AnalyzerCliTest, TheBytesAreTheSameAtAnyNumberOfJobs) {
        const String jobs = Format("--jobs={}", kOtherJobs);
        for (const bool json : {false, true}) {
            Args one{kLogArg, "--hand=1", "--action=2", kWorlds, "--seed=5", "--jobs=1"};
            Args several = one;
            several.back() = jobs;
            if (json) {
                one.push_back("--json");
                several.push_back("--json");
            }
            const CliRun first = RunCli(one);
            const CliRun second = RunCli(several);
            ASSERT_EQ(first.code, Analyzer::kExitOk) << first.err;
            ASSERT_EQ(second.code, Analyzer::kExitOk) << second.err;
            EXPECT_FALSE(first.out.empty());
            EXPECT_EQ(first.out, second.out) << (json ? "json" : "text");
            EXPECT_EQ(first.out, RunCli(one).out);
        }
        const CliRun claim = RunCli({kPositionArg, kWorlds, "--jobs=1"});
        EXPECT_EQ(claim.out, RunCli({kPositionArg, kWorlds, jobs}).out);
    }

    TEST(AnalyzerCliTest, ALogWithoutItsHandEventsGivesTheSameBytes) {
        const Analyzer::FileReader reader = ReaderOf({{"complete.jsonl", CompleteLog()}, {"bare.jsonl", PlayedLogText(false)}});
        ASSERT_NE(CompleteLog(), PlayedLogText(false));
        for (const char* seat : {"--seat=0", "--seat=2"}) {
            const CliRun complete = RunWith(reader, {"--log=complete.jsonl", "--hand=2", seat, kFewWorlds});
            const CliRun bare = RunWith(reader, {"--log=bare.jsonl", "--hand=2", seat, kFewWorlds});
            ASSERT_EQ(complete.code, Analyzer::kExitOk) << complete.err;
            ASSERT_EQ(bare.code, Analyzer::kExitOk) << bare.err;
            // The report names the file it came from: that is the one line allowed to differ.
            String normalized = bare.out;
            for (size_t at = normalized.find("bare.jsonl"); at != String::npos; at = normalized.find("bare.jsonl", at)) {
                normalized.replace(at, String("bare.jsonl").size(), "complete.jsonl");
            }
            EXPECT_EQ(complete.out, normalized) << "seat " << seat;
        }
    }

    TEST(AnalyzerCliTest, AHandWrittenPositionIsReadThroughTheReader) {
        const CliRun run = RunCli({kPositionArg, kWorlds});
        EXPECT_EQ(run.code, Analyzer::kExitOk) << run.err;
        EXPECT_TRUE(Has(run.out, Format("position: {}", kPositionName)));
        EXPECT_TRUE(Has(run.out, "claim pung"));
        EXPECT_TRUE(Has(run.out, "pass"));
        EXPECT_FALSE(Has(run.out, "logged"));
    }

    TEST(AnalyzerCliTest, AFailureStopsWithExitOneAndNamesWhatFailed) {
        const Analyzer::FileReader reader = ReaderOf({{kLogName, CompleteLog()}, {"bad.txt", "seat 0\nhand 1p 2p 3p\nfrobnicate 3\n"}, {"empty.jsonl", ""}, {"junk.jsonl", "not json\n"}});
        const CliRun badText = RunWith(reader, {"--position=bad.txt"});
        EXPECT_EQ(badText.code, Analyzer::kExitAnalysisFailed);
        EXPECT_TRUE(badText.out.empty());
        EXPECT_TRUE(Has(badText.err, "bad.txt: line ")) << badText.err;

        const CliRun missing = RunWith(reader, {"--position=absent.txt"});
        EXPECT_EQ(missing.code, Analyzer::kExitAnalysisFailed);
        EXPECT_TRUE(Has(missing.err, "no such file"));

        const CliRun junk = RunWith(reader, {"--log=junk.jsonl", "--hand=1", "--action=0"});
        EXPECT_EQ(junk.code, Analyzer::kExitAnalysisFailed);
        EXPECT_TRUE(Has(junk.err, "junk.jsonl"));

        const CliRun farHand = RunWith(reader, {kLogArg, "--hand=99", "--action=0"});
        EXPECT_EQ(farHand.code, Analyzer::kExitAnalysisFailed);
        EXPECT_TRUE(Has(farHand.err, kLogName));
        const CliRun farAction = RunWith(reader, {kLogArg, "--hand=1", "--action=99999"});
        EXPECT_EQ(farAction.code, Analyzer::kExitAnalysisFailed);
    }

}  // namespace BECore::Mahjong::Tests
