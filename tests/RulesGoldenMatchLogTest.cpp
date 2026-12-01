#include <Common/EngineEnvironment.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/MatchLogJson.h>
#include <tests/RulesGoldenSupport.h>

// The record of stored match logs: `golden/rules/logs/`, each a whole match or one laid-out hand that ends one, which replays to its
// end and echoes the stored bytes, the breakdowns included. The check reads a file and replays it, so a change of a player moves no log.
// The first line is not compared: the format version it names may grow. The logs are of the former C++ rules and are not written again.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kRecord = "match logs";

        // ----- the logs -----

        struct Log {
            const char* name;
            const char* set;
            /// What the win of a laid-out hand holds, a limit hand or the double of a robbed kong; none for a whole match.
            Optional<ScoreKind> shows = std::nullopt;
        };

        constexpr Array<Log, 23> kLogs = {{
            {"classic-match-a", "classic"},
            {"classic-match-b", "classic"},
            {"classic-flowers-match-a", "classic-flowers"},
            {"classic-flowers-match-b", "classic-flowers"},
            {"no-calling-match-a", "no-calling"},
            {"no-calling-match-b", "no-calling"},
            {"no-east-factor-match-a", "no-east-factor"},
            {"no-east-factor-match-b", "no-east-factor"},
            {"no-one-suit-match-a", "no-one-suit"},
            {"no-one-suit-match-b", "no-one-suit"},
            {"concealed-pungs-one-suit", "no-calling", ScoreKind::ConcealedPungsOneSuit},
            {"honours-only", "no-calling", ScoreKind::HonoursOnly},
            {"terminals-only", "classic", ScoreKind::TerminalsOnly},
            {"all-green", "classic", ScoreKind::AllGreen},
            {"seven-pairs-honours", "no-east-factor", ScoreKind::SevenPairsHonours},
            {"seven-pairs-one-suit", "no-one-suit", ScoreKind::SevenPairsOneSuit},
            {"big-three-dragons", "no-east-factor", ScoreKind::BigThreeDragons},
            {"big-four-winds", "classic", ScoreKind::BigFourWinds},
            {"four-kongs", "no-calling", ScoreKind::FourKongs},
            {"thirteen-orphans", "classic-flowers", ScoreKind::ThirteenOrphans},
            {"last-tile-one-dot", "no-calling", ScoreKind::LastTileOneDot},
            {"loose-tile-five-dots", "no-calling", ScoreKind::LooseTileFiveDots},
            {"robbed-kong", "classic", ScoreKind::RobbedKong},
        }};

        [[nodiscard]] Vector<const char*> LogNames() {
            Vector<const char*> names;
            for (const Log& log : kLogs) {
                names.push_back(log.name);
            }
            return names;
        }

        // ----- replaying a log -----

        struct Replayed {
            /// The preset the log's start names.
            String set;
            bool finished = false;
            Vector<MatchLogEvent> echo;
        };

        /// Reads `logs/<name>.jsonl` and replays it, comparing every line the replay echoes but the first with the stored bytes.
        void ReplayStored(const char* name, Replayed& replayed) {
            const String text = ReadGoldenRules(Format("logs/{}.jsonl", name));
            const auto parsed = ParseMatchLog(text);
            ASSERT_TRUE(parsed.has_value()) << name << ": " << (parsed ? "" : parsed.error().c_str());
            ASSERT_FALSE(parsed->empty()) << name;
            replayed.set = String(RulesNameOf(parsed->front().settings));
            Match match;
            MatchLog echo;
            const ReplayStatus status = ReplayMatchLog(*parsed, match, &echo);
            const Vector<StringView> stored = GoldenLinesOf(text);
            const Vector<MatchLogEvent>& events = echo.Events();
            for (size_t index = 1; index < stored.size() && index < events.size(); ++index) {
                String line;
                AppendEventLine(line, events[index], EventBreakdowns::Keep);
                line.pop_back();
                ASSERT_TRUE(SameGoldenLine(kRecord, replayed.set, Format("{} line {}", name, index + 1), stored[index], line));
            }
            ASSERT_TRUE(status.has_value()) << name << ": the replay stops at line " << status.error().index + 1 << ", " << String(EnumUtils<ReplayProblem>::ToString(status.error().problem)).c_str();
            EXPECT_EQ(events.size(), stored.size()) << name;
            replayed.finished = match.GetPhase() == MatchPhase::Finished;
            replayed.echo = events;
        }

        class RulesGoldenMatchLogTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

        class RulesGoldenMatchLog : public RulesGoldenMatchLogTest, public ::testing::WithParamInterface<const char*> {};

    }  // namespace

    TEST_P(RulesGoldenMatchLog, ReplaysToItsEndWithTheStoredLines) {
        Replayed replayed;
        ASSERT_NO_FATAL_FAILURE(ReplayStored(GetParam(), replayed));
        EXPECT_TRUE(replayed.finished) << GetParam();
    }

    INSTANTIATE_TEST_SUITE_P(RulesGoldenMatchLogs, RulesGoldenMatchLog, ::testing::ValuesIn(LogNames()), GoldenSetTestName);

    TEST_F(RulesGoldenMatchLogTest, EveryLimitHandIsSettledAndEveryShippedPresetFinishesAMatch) {
        Array<int, EnumUtils<ScoreKind>::Count()> seen{};
        Vector<String> finished;
        for (const Log& log : kLogs) {
            Replayed replayed;
            ASSERT_NO_FATAL_FAILURE(ReplayStored(log.name, replayed));
            EXPECT_EQ(replayed.set, StringView(log.set)) << log.name;
            bool shows = false;
            for (const MatchLogEvent& event : replayed.echo) {
                if (event.kind != MatchLogKind::Settlement || event.settlement.kind != ResultKind::Win) {
                    continue;
                }
                for (const ScoreLine& line : event.settlement.breakdowns[static_cast<size_t>(event.settlement.winner)].lines) {
                    ++seen[static_cast<size_t>(line.kind)];
                    shows = shows || line.kind == log.shows;
                }
            }
            EXPECT_EQ(shows, log.shows.has_value()) << log.name << " does not settle what it was laid out for";
            if (!log.shows && replayed.finished) {
                finished.push_back(replayed.set);
            }
        }
        for (const GoldenLimitSet& limit : kGoldenOneLimitOff) {
            EXPECT_GT(seen[static_cast<size_t>(limit.off)], 0) << Format("{}", EnumUtils<ScoreKind>::ToString(limit.off)).c_str();
        }
        for (size_t index = 0; index < kShippedGoldenRuleSets; ++index) {
            EXPECT_NE(eastl::find(finished.begin(), finished.end(), StringView(kGoldenRuleSets[index])), finished.end()) << kGoldenRuleSets[index];
        }
    }

}  // namespace BECore::Mahjong::Tests
