#include <Common/EngineEnvironment.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/RulesGoldenSupport.h>
#include <tests/SessionTestSupport.h>

// The record of stored match logs: `golden/rules/logs/`, each a whole match or the last hand of one, which replays to its end and
// echoes the stored bytes, the breakdowns included. The computers and the scripts below only make the files: the check reads a file and
// replays it, so a change of a player moves no log. The first line is not compared: the format version it names may grow.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        constexpr const char* kRecord = "match logs";

        // ----- the logs -----

        /// A short match of four computers.
        struct ComputerMatch {
            uint32_t seed;
            SeatLevels levels;
        };

        /// The last hand of a match, laid out and played by a script.
        struct ScriptedHand {
            GoldenScript script;
            /// What the hand's win has to hold: a limit hand, or the double of a robbed kong.
            ScoreKind shows;
        };

        struct Log {
            const char* name;
            const char* set;
            Optional<ComputerMatch> match;
            Optional<ScriptedHand> hand;
        };

        constexpr SeatLevels kMixedLevels{ComputerLevel::Normal, ComputerLevel::Easy, ComputerLevel::Normal, ComputerLevel::Easy};

        /// The names of every log, in the order of `Logs()`.
        constexpr Array<const char*, 23> kLogNames = {
            "classic-match-a",        "classic-match-b",      "classic-flowers-match-a", "classic-flowers-match-b",  "no-calling-match-a", "no-calling-match-b", "no-east-factor-match-a",
            "no-east-factor-match-b", "no-one-suit-match-a",  "no-one-suit-match-b",     "concealed-pungs-one-suit", "honours-only",       "terminals-only",     "all-green",
            "seven-pairs-honours",    "seven-pairs-one-suit", "big-three-dragons",       "big-four-winds",           "four-kongs",         "thirteen-orphans",   "last-tile-one-dot",
            "loose-tile-five-dots",   "robbed-kong"};

        /// Three hands beside East's, which holds `east`, with no dots among them.
        [[nodiscard]] FixedWallSpec WithoutDots(const char* east, const char* live) {
            FixedWallSpec spec;
            spec.hands = {String(east), String("1s 4s 7s 1m 4m 7m 2s 5s 8s 2m 5m 8m 9m"), String("1s 4s 7s 1m 4m 7m 3s 6s 9s 3m 6m 9m 9s"), String("2s 5s 8s 2m 5m 8m 3s 6s 9s 3m 6m 9m 1s")};
            spec.live = live;
            return spec;
        }

        /// East holds `east`, the others the same hand each.
        [[nodiscard]] FixedWallSpec Beside(const char* east, const char* others, const char* live) {
            FixedWallSpec spec;
            spec.hands = {String(east), String(others), String(others), String(others)};
            spec.live = live;
            return spec;
        }

        /// East draws its winning tile and declares the win.
        [[nodiscard]] ScriptedHand SelfDraw(FixedWallSpec spec, ScoreKind shows) {
            return {{eastl::move(spec), {{0, HandAction::MakeDeclareWin()}}}, shows};
        }

        /// Seat 2 holds `hand` beside `spec`'s other seats, declares with its first discard and claims the last tile of `live`.
        [[nodiscard]] ScriptedHand Claimed(FixedWallSpec spec, const char* hand, const char* live, ScoreKind shows) {
            spec.hands[2] = hand;
            spec.live = live;
            return {{eastl::move(spec), GoldenClaimedWin(live, kFirstDiscard)}, shows};
        }

        [[nodiscard]] Log WholeMatch(const char* name, const char* set, uint32_t seed, const SeatLevels& levels) {
            return {name, set, ComputerMatch{seed, levels}, std::nullopt};
        }

        [[nodiscard]] Log OneHand(const char* name, const char* set, ScriptedHand hand) {
            return {name, set, std::nullopt, eastl::move(hand)};
        }

        [[nodiscard]] Vector<Log> Logs() {
            const SeatLevels normal = UniformLevels(ComputerLevel::Normal);
            const FixedWallSpec noDots = WithoutDots("1s 4s 7s 1m 4m 7m 3s 6s 9s 3m 6m 9m 9s", "");

            Vector<Log> logs;
            logs.push_back(WholeMatch("classic-match-a", "classic", 61001, normal));
            logs.push_back(WholeMatch("classic-match-b", "classic", 61002, kMixedLevels));
            logs.push_back(WholeMatch("classic-flowers-match-a", "classic-flowers", 61003, normal));
            logs.push_back(WholeMatch("classic-flowers-match-b", "classic-flowers", 61004, kMixedLevels));
            logs.push_back(WholeMatch("no-calling-match-a", "no-calling", 61005, normal));
            logs.push_back(WholeMatch("no-calling-match-b", "no-calling", 61006, kMixedLevels));
            logs.push_back(WholeMatch("no-east-factor-match-a", "no-east-factor", 61007, normal));
            logs.push_back(WholeMatch("no-east-factor-match-b", "no-east-factor", 61008, kMixedLevels));
            logs.push_back(WholeMatch("no-one-suit-match-a", "no-one-suit", 61009, normal));
            logs.push_back(WholeMatch("no-one-suit-match-b", "no-one-suit", 61010, kMixedLevels));

            logs.push_back(OneHand("concealed-pungs-one-suit", "no-calling", SelfDraw(WithoutDots("1p 1p 1p 2p 2p 2p 4p 4p 4p 6p 6p 6p 8p", "8p"), ScoreKind::ConcealedPungsOneSuit)));
            logs.push_back(OneHand("honours-only", "no-calling", SelfDraw(WithoutDots("Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Wd", "Wd"), ScoreKind::HonoursOnly)));

            // Beside a winner of terminals, hands of the ranks 2 to 8.
            FixedWallSpec simples;
            simples.hands = {String("2p 5p 8p 2s 5s 8s 2m 5m 8m 3p 6p 3s 6s"), String("3p 6p 2s 5s 8s 3m 6m 4p 7p 4s 7s 4m 7m"), String(), String("2p 5p 3s 6s 3m 6m 4p 7p 4s 7s 4m 7m 8p")};
            logs.push_back(OneHand("terminals-only", "classic", Claimed(simples, "1p 1p 1p 9p 9p 9p 1s 1s 1s 9s 9s 9s 1m", "Rd Wd Gd 1m", ScoreKind::TerminalsOnly)));

            // Beside a winner of bamboo, hands of dots and characters.
            FixedWallSpec noBamboo;
            noBamboo.hands = {String("1p 4p 7p 1m 4m 7m 2p 5p 8p 2m 5m 8m 9p"), String("3p 6p 9p 3m 6m 9m 1p 4p 7p 1m 4m 7m 9m"), String(), String("2p 5p 8p 2m 5m 8m 3p 6p 9p 3m 6m 1m 4m")};
            logs.push_back(OneHand("all-green", "classic", Claimed(noBamboo, "2s 2s 2s 3s 3s 3s 4s 4s 4s 6s 6s 8s 8s", "Rd Wd Gd 6s", ScoreKind::AllGreen)));

            logs.push_back(OneHand("seven-pairs-honours", "no-east-factor", Claimed(noDots, "Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd", "4p 5p 7p Gd", ScoreKind::SevenPairsHonours)));
            logs.push_back(OneHand("seven-pairs-one-suit", "no-one-suit", Claimed(noDots, "1p 1p 2p 2p 4p 4p 5p 5p 7p 7p 8p 8p 9p", "Rd Wd Gd 9p", ScoreKind::SevenPairsOneSuit)));
            logs.push_back(OneHand("big-three-dragons", "no-east-factor", Claimed(noDots, "Rd Rd Rd Wd Wd Wd Gd Gd 2p 2p 2p 5p 5p", "Ew Sw Ww Gd", ScoreKind::BigThreeDragons)));
            logs.push_back(OneHand("big-four-winds", "classic", Claimed(noDots, "Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw 5p 5p", "Rd Wd Gd Nw", ScoreKind::BigFourWinds)));

            // East declares a kong four times; the loose tiles bring the next one and the pair.
            Log kongs = OneHand("four-kongs", "no-calling", SelfDraw(Beside("1s 1s 1s 1s 2s 2s 2s 2s 3s 3s 3s 4s 4s", "1p 4p 7p 2p 5p 8p 3p 6p 9p 5m 8m 3m 6m", "3s"), ScoreKind::FourKongs));
            kongs.hand->script.spec.loose = "4s 4s 9m 9m";
            Vector<GoldenStep>& steps = kongs.hand->script.steps;
            for (const char* tile : {"4s", "3s", "2s", "1s"}) {
                steps.insert(steps.begin(), {0, HandAction::MakeConcealedKong(GoldenTileOf(tile))});
            }
            logs.push_back(eastl::move(kongs));

            logs.push_back(OneHand("thirteen-orphans", "classic-flowers", Claimed(simples, "1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd", "4p 5p 6p 1p", ScoreKind::ThirteenOrphans)));

            constexpr const char* kDotsAndHonours = "2p 5p 8p 3p 6p 9p 4p 7p Ew Sw Ww Nw Rd";
            ScriptedHand lastTile = SelfDraw(Beside("2s 3s 4s 4s 5s 6s 7m 8m 9m 2m 3m 4m 1p", kDotsAndHonours, "1p"), ScoreKind::LastTileOneDot);
            lastTile.script.spec.liveAfterDeal = 1;
            logs.push_back(OneHand("last-tile-one-dot", "no-calling", eastl::move(lastTile)));

            Log loose =
                OneHand("loose-tile-five-dots", "no-calling", SelfDraw(Beside("Ew Ew Ew 2s 3s 4s 4s 5s 6s 7m 8m 9m 5p", "1p 4p 7p 2p 8p 3p 6p 9p Sw Ww Nw Rd Wd", "Ew"), ScoreKind::LooseTileFiveDots));
            loose.hand->script.spec.loose = "5p";
            loose.hand->script.steps.insert(loose.hand->script.steps.begin(), {0, HandAction::MakeConcealedKong(GoldenTileOf("Ew"))});
            logs.push_back(eastl::move(loose));

            ScriptedHand robbed{GoldenUpgradedKong(true), ScoreKind::RobbedKong};
            robbed.script.steps.push_back({2, HandAction::MakeClaim(ClaimKind::Mahjong)});
            logs.push_back(OneHand("robbed-kong", "classic", eastl::move(robbed)));

            EXPECT_EQ(logs.size(), kLogNames.size());
            for (size_t index = 0; index < logs.size() && index < kLogNames.size(); ++index) {
                EXPECT_STREQ(logs[index].name, kLogNames[index]);
            }
            return logs;
        }

        // ----- writing a log -----

        [[nodiscard]] bool InWindow(const Match& match) {
            return match.Hand().GetPhase() == Phase::Claim || match.Hand().GetPhase() == Phase::RobKong;
        }

        /// The script's seats act through the session, which asks the seats of a window in its own order: the others pass.
        void PlayScript(TableSession& session, const Match& match, const Vector<GoldenStep>& steps) {
            for (const GoldenStep& step : steps) {
                while (InWindow(match) && session.Actor() != step.seat) {
                    ASSERT_TRUE(session.PerformPerson(HandAction::MakePass()).has_value());
                }
                if (step.seat == kNoSeat) {
                    continue;
                }
                ASSERT_EQ(session.Actor(), step.seat);
                ASSERT_TRUE(session.PerformPerson(step.action).has_value()) << "seat " << step.seat << ", kind " << static_cast<int>(step.action.kind);
            }
        }

        void WriteLog(const Log& log) {
            SCOPED_TRACE(log.name);
            MahjongSettings settings = GoldenSettings(GoldenPreset(log.set));
            settings.handsPerMatch = kShortMatchHands;
            // A match of exactly that many hands.
            settings.replayDrawnHand = false;
            Match match;
            TableSession session(match);
            MatchLog events;
            session.SetLogSink(&events);
            if (log.match) {
                ASSERT_TRUE(session.StartMatch(settings, log.match->seed, kAllComputers, log.match->levels).has_value());
                ASSERT_TRUE(PlayOutMatch(session));
            } else {
                FixedStart state;
                state.deal = MakeFixedDeal(log.hand->script.spec);
                state.handsPlayed = kShortMatchHands - 1;
                state.scores.fill(settings.startingScore);
                ASSERT_TRUE(session.StartMatch(settings, 1, kAllPeople, UniformLevels(ComputerLevel::Normal), state).has_value());
                ASSERT_NO_FATAL_FAILURE(PlayScript(session, match, log.hand->script.steps));
                ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
                ASSERT_TRUE(session.NextHand().has_value());
                ASSERT_EQ(session.GetPhase(), SessionPhase::MatchOver);
            }
            String text;
            for (const MatchLogEvent& event : events.Events()) {
                AppendEventLine(text, event, EventBreakdowns::Keep);
            }
            WriteGoldenRules(Format("logs/{}.jsonl", log.name), text);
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

    INSTANTIATE_TEST_SUITE_P(RulesGoldenMatchLogs, RulesGoldenMatchLog, ::testing::ValuesIn(kLogNames), GoldenSetTestName);

    TEST_F(RulesGoldenMatchLogTest, EveryLimitHandIsSettledAndEveryShippedPresetFinishesAMatch) {
        Array<int, EnumUtils<ScoreKind>::Count()> seen{};
        Vector<String> finished;
        for (const Log& log : Logs()) {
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
                    shows = shows || (log.hand && line.kind == log.hand->shows);
                }
            }
            EXPECT_EQ(shows, log.hand.has_value()) << log.name << " does not settle what it was laid out for";
            if (log.match && replayed.finished) {
                finished.push_back(replayed.set);
            }
        }
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            if (kind >= ScoreKind::ConcealedPungsOneSuit) {
                EXPECT_GT(seen[static_cast<size_t>(kind)], 0) << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
            }
        }
        for (size_t index = 0; index < kShippedGoldenRuleSets; ++index) {
            EXPECT_NE(eastl::find(finished.begin(), finished.end(), StringView(kGoldenRuleSets[index])), finished.end()) << kGoldenRuleSets[index];
        }
    }

    TEST_F(RulesGoldenMatchLogTest, DISABLED_WriteMatchLogs) {
        for (const Log& log : Logs()) {
            WriteLog(log);
        }
    }

}  // namespace BECore::Mahjong::Tests
