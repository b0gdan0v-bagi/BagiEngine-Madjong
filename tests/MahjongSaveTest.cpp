#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Common/Require.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Save/MatchSave.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/SessionTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeeds[] = {1, 7, 42, 700};
        /// The steps of the checkpoints "in the middle of a hand".
        constexpr int kMidHandSteps[] = {1, 17, 60};
        /// More steps than a match of people and computers takes (a hand is a few hundred).
        constexpr int kStepLimit = 40000;

        constexpr SeatSetup kPCCC{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        constexpr SeatSetup kPPCC{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};
        constexpr SeatSetup kCCCP{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Person};
        constexpr SeatSetup kSetups[] = {kPCCC, kPPCC, kAllComputers, kCCCP};
        constexpr ComputerLevel kLevels[] = {ComputerLevel{6}, ComputerLevel{1}};

        /// A match, its session and a log on it, and the chooser of the people at the table.
        struct Table {
            Match match;
            TableSession session{match};
            MatchLog log;
            MahjongRng rng{1};

            Table() {
                session.SetLogSink(&log);
            }

            void Start(uint32_t seed, const SeatSetup& seats, ComputerLevel level) {
                ASSERT_TRUE(session.StartMatch(ShortMatch(), seed, seats, level).has_value());
                rng = MahjongRng(seed);
            }

            /// One thing happens: a person acts (by the "seek win" chooser), a computer steps, or a hand is settled. False at the
            /// end of the match, and when a call was refused (reported).
            bool Advance() {
                switch (session.GetPhase()) {
                    case SessionPhase::MatchOver:
                        return false;
                    case SessionPhase::HandOver:
                        if (!session.NextHand()) {
                            ADD_FAILURE() << "NextHand was refused";
                            return false;
                        }
                        return true;
                    case SessionPhase::Playing:
                        break;
                }
                if (session.ActorIsPerson()) {
                    const Vector<HandAction> legal = match.Hand().LegalActions(session.Actor());
                    if (legal.empty() || !session.PerformPerson(Choose(legal, Mode::SeekWin, rng))) {
                        ADD_FAILURE() << "the action of the person was refused";
                        return false;
                    }
                    return true;
                }
                if (!session.StepComputer()) {
                    ADD_FAILURE() << "the step of the computer was refused";
                    return false;
                }
                return true;
            }

            /// Plays to the end of the match; the steps taken.
            int PlayOn() {
                int steps = 0;
                while (steps < kStepLimit && Advance()) {
                    ++steps;
                }
                EXPECT_EQ(session.GetPhase(), SessionPhase::MatchOver) << "the match does not end";
                return steps;
            }
        };

        /// What a resumed session must show as the session it was recorded from.
        struct Observation {
            SessionPhase phase = SessionPhase::MatchOver;
            Seat actor = kNoSeat;
            SeatScores scores{};
            size_t history = 0;
            int handsPlayed = 0;
            Seat east = kNoSeat;
            String hand;
            SeatLevels levels = UniformLevels(kDefaultLevel);
            SeatSetup seats = kDefaultSeatSetup;
        };

        Observation Observe(const Table& table) {
            Observation seen;
            seen.phase = table.session.GetPhase();
            seen.actor = table.session.Actor();
            seen.scores = table.match.Scores();
            seen.history = table.match.History().size();
            seen.handsPlayed = table.match.HandsPlayed();
            seen.east = table.match.East();
            seen.hand = Snapshot(table.match.Hand());
            seen.levels = table.session.Levels();
            seen.seats = table.session.Seats();
            return seen;
        }

        void ExpectSame(const Observation& want, const Observation& got, const String& where) {
            EXPECT_EQ(Name(got.phase), Name(want.phase)) << where;
            EXPECT_EQ(got.actor, want.actor) << where;
            EXPECT_EQ(got.scores, want.scores) << where;
            EXPECT_EQ(got.history, want.history) << where;
            EXPECT_EQ(got.handsPlayed, want.handsPlayed) << where;
            EXPECT_EQ(got.east, want.east) << where;
            EXPECT_EQ(got.hand, want.hand) << where;
            EXPECT_EQ(got.levels, want.levels) << where;
            EXPECT_EQ(got.seats, want.seats) << where;
        }

        /// The events a saved match keeps: no `Hand` and no `End` (the replay deals again).
        Vector<MatchLogEvent> WithoutHandsAndEnd(const Vector<MatchLogEvent>& events) {
            Vector<MatchLogEvent> kept;
            for (const MatchLogEvent& event : events) {
                if (event.kind != MatchLogKind::Hand && event.kind != MatchLogKind::End) {
                    kept.push_back(event);
                }
            }
            return kept;
        }

        /// A moment of a recorded match: what the session showed, and the log up to there.
        struct Checkpoint {
            String name;
            Observation seen;
            Vector<MatchLogEvent> full;
        };

        /// Whether the hand `HandOver` waits for is the last one of the match.
        bool SettlesTheMatch(const Table& table) {
            const HandSettlement settled = SettleHand(table.match.Hand());
            const MatchProgress next = NextProgress(MatchProgress{table.match.HandsPlayed(), table.match.East()}, settled.kind, settled.winner, table.match.GetSettings());
            return IsMatchOver(next.handsPlayed, table.match.GetSettings());
        }

        /// Plays a match of `seats` at `level` on `seed` and keeps a checkpoint at the first deal, after 1, 17 and 60 steps, in the
        /// first claim window, at the first and at the last score table, at the start of the second hand and at the end.
        Vector<Checkpoint> RecordMatch(uint32_t seed, const SeatSetup& seats, ComputerLevel level) {
            Vector<Checkpoint> points;
            Table table;
            table.Start(seed, seats, level);
            if (::testing::Test::HasFatalFailure() || table.session.GetPhase() != SessionPhase::Playing) {
                return points;
            }
            bool claim = false;
            bool handOver = false;
            bool lastHandOver = false;
            bool secondHand = false;
            const auto keep = [&](const String& name) { points.push_back(Checkpoint{Format("{} (seed {})", name, seed), Observe(table), table.log.Events()}); };
            keep("first deal");
            for (int steps = 1; steps < kStepLimit; ++steps) {
                if (!table.Advance()) {
                    break;
                }
                for (const int mid : kMidHandSteps) {
                    if (steps == mid) {
                        keep(Format("after {} steps", steps));
                    }
                }
                const SessionPhase phase = table.session.GetPhase();
                if (!claim && phase == SessionPhase::Playing && table.match.Hand().GetPhase() == Phase::Claim) {
                    claim = true;
                    keep("claim window");
                }
                if (!handOver && phase == SessionPhase::HandOver) {
                    handOver = true;
                    keep("first score table");
                }
                if (!lastHandOver && phase == SessionPhase::HandOver && SettlesTheMatch(table)) {
                    lastHandOver = true;
                    keep("last score table");
                }
                if (!secondHand && phase == SessionPhase::Playing && table.match.History().size() == 1) {
                    secondHand = true;
                    keep("start of the second hand");
                }
            }
            EXPECT_EQ(table.session.GetPhase(), SessionPhase::MatchOver);
            keep("finished match");
            return points;
        }

        String Label(const Checkpoint& point, const SeatSetup& seats, ComputerLevel level) {
            return Format("{} {} {}", point.name, SeatsToLetters(seats), LevelText(level));
        }

        /// A started session in the middle of a match, to see what a refused resume leaves.
        struct Busy {
            Table table;

            Busy() {
                table.Start(9, kPCCC, ComputerLevel{1});
                if (::testing::Test::HasFatalFailure()) {
                    return;
                }
                for (int step = 0; step < 6; ++step) {
                    EXPECT_TRUE(table.Advance());
                }
            }

            String State() const {
                const TableSession& session = table.session;
                String text = Format("{} scores", Snapshot(table.match.Hand()));
                for (const int score : table.match.Scores()) {
                    AppendFormat(text, " {}", score);
                }
                AppendFormat(text, " hands {} version {}", table.match.HandsPlayed(), session.Version());
                AppendFormat(text, " viewer {} levels {}{}{}{} phase {}", session.Viewer(), LevelText(session.LevelOf(0)), LevelText(session.LevelOf(1)), LevelText(session.LevelOf(2)),
                             LevelText(session.LevelOf(3)), Name(session.GetPhase()));
                AppendFormat(text, " actor {} seats {}", session.Actor(), SeatsToLetters(session.Seats()));
                return text;
            }
        };

        /// The log of a whole match of four computers, with its `Hand` and `End` events.
        Vector<MatchLogEvent> WholeLog(uint32_t seed = 3) {
            Table table;
            table.Start(seed, kAllComputers, ComputerLevel{6});
            if (::testing::Test::HasFatalFailure()) {
                return {};
            }
            table.PlayOn();
            return table.log.Events();
        }

        size_t IndexOf(const Vector<MatchLogEvent>& events, MatchLogKind kind, size_t from = 0) {
            for (size_t index = from; index < events.size(); ++index) {
                if (events[index].kind == kind) {
                    return index;
                }
            }
            return events.size();
        }

    }  // namespace

    TEST(MahjongSaveTest, AResumedSessionIsWhereTheRecordedOneWas) {
        for (const uint32_t seed : kSeeds) {
            for (const SeatSetup& seats : kSetups) {
                for (const ComputerLevel level : kLevels) {
                    const Vector<Checkpoint> points = RecordMatch(seed, seats, level);
                    ASSERT_GE(points.size(), 7u);
                    for (const Checkpoint& point : points) {
                        const String where = Label(point, seats, level);
                        Table resumed;
                        const ReplayStatus status = resumed.session.ResumeMatch(WithoutHandsAndEnd(point.full), seats, level);
                        ASSERT_TRUE(status.has_value()) << where << ": stopped at event " << status.error().index << ": " << Name(status.error().problem);
                        ExpectSame(point.seen, Observe(resumed), where);
                        EXPECT_GT(resumed.session.Version(), 0u) << where;
                    }
                }
            }
        }
    }

    TEST(MahjongSaveTest, TheSinkOfAResumedSessionGetsTheWholeLog) {
        for (const uint32_t seed : kSeeds) {
            for (const SeatSetup& seats : {kPCCC, kAllComputers}) {
                const Vector<Checkpoint> points = RecordMatch(seed, seats, ComputerLevel{6});
                for (const Checkpoint& point : points) {
                    const String where = Label(point, seats, ComputerLevel{6});
                    Table resumed;
                    ASSERT_TRUE(resumed.session.ResumeMatch(WithoutHandsAndEnd(point.full), seats, ComputerLevel{6}).has_value()) << where;
                    // Exactly what the live session logged: the Hand and End events the log lacked come from the match.
                    EXPECT_TRUE(resumed.log.Events() == point.full) << where << ": " << resumed.log.Events().size() << " events, " << point.full.size() << " expected";
                    Match replayed;
                    ASSERT_TRUE(ReplayMatchLog(resumed.log.Events(), replayed).has_value()) << where;
                    EXPECT_EQ(replayed.Scores(), resumed.match.Scores()) << where;
                    EXPECT_EQ(replayed.History().size(), resumed.match.History().size()) << where;
                    EXPECT_EQ(Snapshot(replayed.Hand()), Snapshot(resumed.match.Hand())) << where;
                }
            }
        }
    }

    TEST(MahjongSaveTest, AResumedTablePlaysOnToTheEndOfTheMatch) {
        for (const uint32_t seed : kSeeds) {
            for (const SeatSetup& seats : kSetups) {
                const ComputerLevel level = seed % 2 == 0 ? ComputerLevel{6} : ComputerLevel{1};
                const Vector<Checkpoint> points = RecordMatch(seed, seats, level);
                for (const Checkpoint& point : points) {
                    const String where = Label(point, seats, level);
                    Table resumed;
                    ASSERT_TRUE(resumed.session.ResumeMatch(WithoutHandsAndEnd(point.full), seats, level).has_value()) << where;
                    resumed.rng = MahjongRng(seed + 1);
                    // Every action of the computers is listed and accepted (Advance reports a refusal), and the points add up.
                    resumed.PlayOn();
                    EXPECT_EQ(Sum(resumed.match.Scores()), kSeatCount * kExpectedStartingScore) << where;
                    EXPECT_EQ(resumed.match.GetPhase(), MatchPhase::Finished) << where;
                    EXPECT_EQ(Back(resumed.log.Events()).kind, MatchLogKind::End) << where;
                    // The log of the resumed match is a whole log of the match it ended as.
                    Match replayed;
                    ASSERT_TRUE(ReplayMatchLog(resumed.log.Events(), replayed).has_value()) << where;
                    EXPECT_EQ(replayed.Scores(), resumed.match.Scores()) << where;
                }
            }
        }
    }

    TEST(MahjongSaveTest, TheViewerAndTheCoverFollowTheSeatsOfTheResumedTable) {
        for (const uint32_t seed : kSeeds) {
            for (const SeatSetup& seats : kSetups) {
                const Vector<Checkpoint> points = RecordMatch(seed, seats, ComputerLevel{6});
                for (const Checkpoint& point : points) {
                    const String where = Label(point, seats, ComputerLevel{6});
                    Table resumed;
                    ASSERT_TRUE(resumed.session.ResumeMatch(WithoutHandsAndEnd(point.full), seats, ComputerLevel{6}).has_value()) << where;
                    const int persons = resumed.session.PersonCount();
                    if (persons == 1) {
                        Seat only = kNoSeat;
                        for (Seat seat = 0; seat < kSeatCount; ++seat) {
                            only = seats[static_cast<size_t>(seat)] == SeatKind::Person ? seat : only;
                        }
                        EXPECT_EQ(resumed.session.Viewer(), only) << where;
                        EXPECT_FALSE(resumed.session.HandoffPending()) << where;
                    } else {
                        EXPECT_EQ(resumed.session.Viewer(), kNoSeat) << where;
                        // Two people: the cover is up exactly while a person has to act; Reveal takes it away.
                        const bool covered = persons >= 2 && resumed.session.GetPhase() == SessionPhase::Playing && resumed.session.ActorIsPerson();
                        EXPECT_EQ(resumed.session.HandoffPending(), covered) << where;
                        if (covered) {
                            resumed.session.Reveal();
                            EXPECT_FALSE(resumed.session.HandoffPending()) << where;
                            EXPECT_EQ(resumed.session.Viewer(), resumed.session.Actor()) << where;
                        }
                    }
                }
            }
        }
    }

    TEST(MahjongSaveTest, AResumeReplacesAMatchInProgress) {
        Busy busy;
        const Vector<MatchLogEvent> log = WholeLog();
        ASSERT_FALSE(HasFailure()) << "no match to replace, or none to replace it with";
        const Vector<MatchLogEvent> cut(log.begin(), log.begin() + static_cast<ptrdiff_t>(IndexOf(log, MatchLogKind::Settlement)));
        const uint64_t before = busy.table.session.Version();
        const size_t logged = busy.table.log.Events().size();
        ASSERT_TRUE(busy.table.session.ResumeMatch(WithoutHandsAndEnd(cut), kAllComputers, ComputerLevel{6}).has_value());
        EXPECT_GT(busy.table.session.Version(), before);
        EXPECT_EQ(busy.table.session.Seats(), kAllComputers);
        EXPECT_EQ(busy.table.session.Levels(), UniformLevels(ComputerLevel{6}));
        EXPECT_EQ(busy.table.session.Viewer(), kNoSeat);
        EXPECT_EQ(busy.table.session.GetPhase(), SessionPhase::HandOver);
        ASSERT_GT(busy.table.log.Events().size(), logged) << "the resumed log reached the sink, from its Start";
        EXPECT_EQ(busy.table.log.Events()[logged].kind, MatchLogKind::Start);
        busy.table.PlayOn();
        EXPECT_EQ(Sum(busy.table.match.Scores()), kSeatCount * kExpectedStartingScore);
    }

    TEST(MahjongSaveTest, ALogThatIsNotAMatchIsRefusedAndNothingChanges) {
        const Vector<MatchLogEvent> whole = WholeLog();
        ASSERT_GT(whole.size(), 10u);
        const size_t firstAction = IndexOf(whole, MatchLogKind::Action);
        const size_t firstSettlement = IndexOf(whole, MatchLogKind::Settlement);
        ASSERT_LT(firstAction, whole.size());
        ASSERT_LT(firstSettlement, whole.size());

        struct Case {
            String name;
            Vector<MatchLogEvent> events;
            size_t index;
            ReplayProblem problem;
        };
        Vector<Case> cases;

        // An action of the wrong seat.
        Vector<MatchLogEvent> wrongSeat = WithoutHandsAndEnd(whole);
        const size_t savedAction = IndexOf(wrongSeat, MatchLogKind::Action);
        wrongSeat[savedAction].seat = NextSeat(wrongSeat[savedAction].seat);
        cases.push_back({"wrong seat", wrongSeat, savedAction, ReplayProblem::ActionRefused});

        // A tile that the seat does not hold.
        Vector<MatchLogEvent> wrongTile = WithoutHandsAndEnd(whole);
        {
            const Vector<Tile>& held = whole[1].concealed[static_cast<size_t>(wrongTile[savedAction].seat)];
            Tile missing{0};
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (eastl::find(held.begin(), held.end(), Tile{id}) == held.end()) {
                    missing = Tile{id};
                    break;
                }
            }
            wrongTile[savedAction].action = HandAction::MakeDiscard(missing, false);
        }
        cases.push_back({"tile not held", wrongTile, savedAction, ReplayProblem::ActionRefused});

        // A settlement that pays otherwise, late in the log.
        Vector<MatchLogEvent> paid = WithoutHandsAndEnd(whole);
        const size_t savedSettlement = IndexOf(paid, MatchLogKind::Settlement);
        paid[savedSettlement].settlement.deltas[0] += 10;
        cases.push_back({"other deltas", paid, savedSettlement, ReplayProblem::SettlementMismatch});

        // A Hand event that the deal does not make.
        Vector<MatchLogEvent> redealt = whole;
        redealt[1].concealed[0].clear();
        cases.push_back({"other deal", redealt, 1, ReplayProblem::HandMismatch});

        cases.push_back({"empty", {}, 0, ReplayProblem::NoStart});
        cases.push_back({"no start", Vector<MatchLogEvent>(whole.begin() + 1, whole.end()), 0, ReplayProblem::NoStart});
        Vector<MatchLogEvent> bad = WithoutHandsAndEnd(whole);
        bad[0].settings.handsPerMatch = kUnplayableHandsPerMatch;
        cases.push_back({"bad settings", bad, 0, ReplayProblem::BadSettings});

        // A start beyond the bounds of the rules: the text reads (the reader keeps any int), the resume refuses at the start event.
        constexpr int kIntMax = std::numeric_limits<int>::max();
        Vector<MatchLogEvent> hugeScore = WithoutHandsAndEnd(whole);
        hugeScore[0].settings.startingScore = kIntMax;
        cases.push_back({"starting score beyond the bound", hugeScore, 0, ReplayProblem::BadSettings});
        Vector<MatchLogEvent> hugeLimit = WithoutHandsAndEnd(whole);
        hugeLimit[0].settings.limit = kIntMax;
        cases.push_back({"limit beyond the bound", hugeLimit, 0, ReplayProblem::BadSettings});
        Vector<MatchLogEvent> hugePosition = WithoutHandsAndEnd(whole);
        hugePosition[0].state = MakeSamplePosition();
        hugePosition[0].state->scores[1] = kIntMax;
        cases.push_back({"position score beyond the bound", hugePosition, 0, ReplayProblem::BadState});
        for (const Vector<MatchLogEvent>* huge : {&hugeScore, &hugeLimit, &hugePosition}) {
            const auto parsed = ParseMatchSaveText(MatchSaveText(*huge));
            ASSERT_TRUE(parsed.has_value()) << (parsed ? "" : parsed.error().c_str());
            EXPECT_EQ(*parsed, *huge);
        }

        for (const Case& refused : cases) {
            Busy busy;
            ASSERT_FALSE(HasFatalFailure()) << refused.name;
            const String before = busy.State();
            const size_t logged = busy.table.log.Events().size();
            const ReplayStatus status = busy.table.session.ResumeMatch(refused.events, kAllComputers, ComputerLevel{6});
            ASSERT_FALSE(status.has_value()) << refused.name;
            EXPECT_EQ(status.error().index, refused.index) << refused.name;
            EXPECT_EQ(Name(status.error().problem), Name(refused.problem)) << refused.name;
            EXPECT_EQ(busy.State(), before) << refused.name << ": the session changed";
            EXPECT_EQ(busy.table.log.Events().size(), logged) << refused.name << ": the sink got an event";
            // And the table that was refused goes on as it was.
            EXPECT_TRUE(busy.table.Advance()) << refused.name;
        }
    }

    TEST(MahjongSaveTest, TheEchoOfAReplayDoesNotDependOnTheHandAndEndEventsOfTheLog) {
        const Vector<MatchLogEvent> whole = WholeLog();
        Match first;
        MatchLog withHands;
        ASSERT_TRUE(ReplayMatchLog(whole, first, &withHands).has_value());
        Match second;
        MatchLog withoutHands;
        ASSERT_TRUE(ReplayMatchLog(WithoutHandsAndEnd(whole), second, &withoutHands).has_value());
        EXPECT_TRUE(withHands.Events() == whole);
        EXPECT_TRUE(withoutHands.Events() == whole);
        // The settlements echoed are the match's own, with their breakdowns, as a live session logs them.
        const size_t settlement = IndexOf(withoutHands.Events(), MatchLogKind::Settlement);
        ASSERT_LT(settlement, withoutHands.Events().size());
        ASSERT_LT(settlement, whole.size());
        EXPECT_EQ(withoutHands.Events()[settlement].settlement.breakdowns[0].won, whole[settlement].settlement.breakdowns[0].won);
        EXPECT_EQ(withoutHands.Events()[settlement].settlement.breakdowns[0].score, whole[settlement].settlement.breakdowns[0].score);
    }

    TEST(MahjongSaveTest, ReplayingWithAndWithoutAnEchoGivesTheSameMatch) {
        const Vector<MatchLogEvent> whole = WholeLog();
        Match plain;
        Match echoed;
        MatchLog sink;
        ASSERT_TRUE(ReplayMatchLog(whole, plain).has_value());
        ASSERT_TRUE(ReplayMatchLog(whole, echoed, &sink).has_value());
        EXPECT_EQ(plain.Scores(), echoed.Scores());
        EXPECT_EQ(plain.History().size(), echoed.History().size());
    }

    namespace {

        /// A whole match (or its first `steps` steps) of `seats` on `seed`, played through a session with a recorder in front of a log.
        struct Recorded {
            Match match;
            TableSession session{match};
            MatchLog log;
            MatchRecorder recorder;

            Recorded(uint32_t seed, const SeatSetup& seats, ComputerLevel level, int steps) : Recorded(seed, seats, UniformLevels(level), steps) {}

            Recorded(uint32_t seed, const SeatSetup& seats, const SeatLevels& levels, int steps) {
                recorder.SetNext(&log);
                session.SetLogSink(&recorder);
                EXPECT_TRUE(session.StartMatch(ShortMatch(), seed, seats, levels).has_value());
                MahjongRng rng(seed);
                for (int step = 0; step < steps; ++step) {
                    if (session.GetPhase() == SessionPhase::MatchOver) {
                        break;
                    }
                    if (session.GetPhase() == SessionPhase::HandOver) {
                        EXPECT_TRUE(session.NextHand().has_value());
                    } else if (session.ActorIsPerson()) {
                        EXPECT_TRUE(session.PerformPerson(Choose(match.Hand().LegalActions(session.Actor()), Mode::SeekWin, rng)).has_value());
                    } else {
                        EXPECT_TRUE(session.StepComputer().has_value());
                    }
                }
            }
        };

        constexpr int kAllSteps = kStepLimit;

        String Plain(const String& text) {
            return String(text.c_str(), text.size());
        }

        bool Contains(const String& text, const char* part) {
            return Plain(text).find(part) != String::npos;
        }

        /// The levels the choices are read in, as the refusal of a level has to name them.
        String LevelRange() {
            return Format("{}..{}", kMinLevel, kMaxLevel);
        }

        /// The text of the full match log (all five kinds with the breakdowns), for the size to be compared with.
        size_t FullLogSize(const Vector<MatchLogEvent>& events) {
            size_t size = 0;
            for (const MatchLogEvent& event : events) {
                size += EventText(event).size() + 1;
            }
            return size;
        }

        /// The error of a text that does not parse as a saved match.
        String ParseError(const String& text) {
            const auto parsed = ParseMatchSaveText(text);
            EXPECT_FALSE(parsed.has_value());
            return parsed ? String() : Plain(parsed.error());
        }

        bool Has(const String& text, const char* part) {
            return text.find(part) != String::npos;
        }

    }  // namespace

    TEST(MahjongSaveTest, TheTextOfAMatchReadsBackAsItsEvents) {
        struct Played {
            uint32_t seed;
            SeatSetup seats;
            ComputerLevel level;
            int steps;
        };
        for (const Played& played : {Played{3, kAllComputers, ComputerLevel{6}, kAllSteps}, Played{11, kPCCC, ComputerLevel{1}, kAllSteps}, Played{5, kPPCC, ComputerLevel{6}, 400}}) {
            const String where = Format("seed {} {}", played.seed, Plain(SeatsToLetters(played.seats)));
            const Recorded recorded(played.seed, played.seats, played.level, played.steps);
            const Vector<MatchLogEvent>& all = recorded.log.Events();
            const String text = MatchSaveText(all);
            const auto parsed = ParseMatchSaveText(StringView(text.c_str(), text.size()));
            ASSERT_TRUE(parsed.has_value()) << where << ": " << (parsed ? "" : parsed.error().c_str());
            const Vector<MatchLogEvent> want = WithoutHandsAndEnd(all);
            ASSERT_EQ(parsed->size(), want.size()) << where;
            for (size_t index = 0; index < want.size(); ++index) {
                EXPECT_TRUE((*parsed)[index] == want[index]) << where << ": event " << index;
            }
            EXPECT_EQ((*parsed)[0].seats, played.seats) << where;
            EXPECT_EQ((*parsed)[0].levels, UniformLevels(played.level)) << where;
            // The recorder keeps the same events.
            EXPECT_TRUE(recorded.recorder.Events() == want) << where;
            // Only the three kinds, no breakdowns, and smaller than the log file of the match.
            EXPECT_FALSE(Contains(text, "\"event\":\"hand\"")) << where;
            EXPECT_FALSE(Contains(text, "\"event\":\"end\"")) << where;
            EXPECT_FALSE(Contains(text, "breakdown")) << where;
            EXPECT_TRUE(Contains(text, "\"event\":\"settlement\"") == (IndexOf(want, MatchLogKind::Settlement) < want.size())) << where;
            EXPECT_LT(text.size(), FullLogSize(all)) << where;
            // And the text is a match that replays.
            Match replayed;
            ASSERT_TRUE(ReplayMatchLog(*parsed, replayed).has_value()) << where;
            EXPECT_EQ(replayed.Scores(), recorded.match.Scores()) << where;
        }
    }

    TEST(MahjongSaveTest, TheTextOfAMatchWithMixedLevelsReadsBackWithThemAndResumes) {
        // A person's seat keeps its level too (it plays again when the seat becomes a computer)
        const SeatLevels mixed{ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{1}, ComputerLevel{8}};
        for (const SeatSetup& seats : {kAllComputers, kPCCC, kAllPeople}) {
            const String where = Plain(SeatsToLetters(seats));
            const Recorded recorded(5, seats, mixed, 120);
            const String text = MatchSaveText(recorded.log.Events());
            const auto parsed = ParseMatchSaveText(StringView(text.c_str(), text.size()));
            ASSERT_TRUE(parsed.has_value()) << where << ": " << (parsed ? "" : parsed.error().c_str());
            EXPECT_EQ((*parsed)[0].levels, mixed) << where;

            Table resumed;
            ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, seats, (*parsed)[0].levels).has_value()) << where;
            EXPECT_EQ(resumed.session.Levels(), mixed) << where;
            EXPECT_EQ(resumed.session.LevelOf(1), ComputerLevel{6}) << where;
        }
    }

    TEST(MahjongSaveTest, AMatchThatBeganFromAPositionIsSavedWithItAndResumesWhereItWas) {
        const FixedStart state = MakeSamplePosition(1, 5);
        for (const int steps : {0, 15, 60, kAllSteps}) {
            const String where = Format("{} steps", steps).c_str();
            Match match;
            TableSession session{match};
            MatchLog log;
            MatchRecorder recorder;
            recorder.SetNext(&log);
            session.SetLogSink(&recorder);
            ASSERT_TRUE(session.StartMatch(ShortMatch(), 17, kPCCC, UniformLevels(ComputerLevel{6}), state).has_value()) << where;
            MahjongRng rng(17);
            for (int step = 0; step < steps && session.GetPhase() != SessionPhase::MatchOver; ++step) {
                if (session.GetPhase() == SessionPhase::HandOver) {
                    ASSERT_TRUE(session.NextHand().has_value()) << where;
                } else if (session.ActorIsPerson()) {
                    ASSERT_TRUE(session.PerformPerson(Choose(match.Hand().LegalActions(session.Actor()), Mode::SeekWin, rng)).has_value()) << where;
                } else {
                    ASSERT_TRUE(session.StepComputer().has_value()) << where;
                }
            }

            const String text = MatchSaveText(recorder.Events());
            ASSERT_NE(Plain(text).find("\"state\":{\"deal\""), String::npos) << where << ": the save holds the position";
            const auto parsed = ParseMatchSaveText(text);
            ASSERT_TRUE(parsed.has_value()) << where << ": " << (parsed ? "" : parsed.error().c_str());
            ASSERT_TRUE((*parsed)[0].state.has_value()) << where;
            EXPECT_TRUE(*(*parsed)[0].state == state) << where;

            Table resumed;
            ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, kPCCC, (*parsed)[0].levels).has_value()) << where;
            EXPECT_EQ(Snapshot(resumed.match.Hand()), Snapshot(match.Hand())) << where;
            EXPECT_EQ(resumed.match.Scores(), match.Scores()) << where;
            EXPECT_EQ(resumed.match.HandsPlayed(), match.HandsPlayed()) << where;
            EXPECT_EQ(resumed.session.GetPhase(), session.GetPhase()) << where;
        }
    }

    TEST(MahjongSaveTest, AMatchSavedBeforeTheLevelOfEachSeatStillResumes) {
        // The text of a version 3 save: its `start` has one `level` (old 3, which is level 4 now), the rest is as written now
        const Recorded recorded(3, kPCCC, ComputerLevel{4}, 120);
        const String current = Plain(MatchSaveText(recorded.log.Events()));
        const size_t firstBreak = current.find('\n');
        ASSERT_NE(firstBreak, String::npos);
        const String startLine = current.substr(0, firstBreak);
        const String writtenVersion = Format("\"version\":{}", kMatchLogFormatVersion);
        const String oldVersion = Format("\"version\":{}", kMatchLogNumberLevelVersion);
        const String writtenLevels = "\"levels\":[4,4,4,4]";
        const String oldLevel = "\"level\":3";
        ASSERT_NE(startLine.find(writtenVersion), String::npos) << startLine;
        ASSERT_NE(startLine.find(writtenLevels), String::npos) << startLine;
        String old = startLine;
        old.replace(old.find(writtenVersion), writtenVersion.size(), oldVersion);
        old.replace(old.find(writtenLevels), writtenLevels.size(), oldLevel);
        const String oldText = Format("{}{}", old, current.substr(firstBreak));

        const auto parsed = ParseMatchSaveText(oldText);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ((*parsed)[0].levels, UniformLevels(ComputerLevel{4}));
        EXPECT_TRUE(*parsed == WithoutHandsAndEnd(recorded.log.Events()));
        Table resumed;
        ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, kPCCC, (*parsed)[0].levels).has_value());
        EXPECT_EQ(resumed.session.Levels(), UniformLevels(ComputerLevel{4}));
        EXPECT_EQ(resumed.match.Scores(), recorded.match.Scores());
    }

    namespace {

        /// The text of a save of a build before the scale of even steps: its `start` of version 8 with the old numbers in `levels`.
        String SavedBeforeTheScale(const Recorded& recorded, const char* now, const char* before) {
            String old = Plain(MatchSaveText(recorded.log.Events()));
            const String written = Format("\"levels\":[{}]", now);
            const size_t at = old.find(written.c_str());
            EXPECT_NE(at, String::npos) << old.c_str();
            old.replace(at, written.size(), Format("\"levels\":[{}]", before).c_str());
            const String versionNow = Format("\"version\":{}", kMatchLogFormatVersion);
            const size_t versionAt = old.find(versionNow.c_str());
            EXPECT_NE(versionAt, String::npos);
            old.replace(versionAt, versionNow.size(), "\"version\":8");
            return old;
        }

    }  // namespace

    TEST(MahjongSaveTest, AMatchSavedWithARetiredLevelResumesWithLevelEight) {
        const Recorded recorded(3, kPCCC, SeatLevels{ComputerLevel{8}, ComputerLevel{8}, ComputerLevel{1}, ComputerLevel{8}}, 120);
        const String old = SavedBeforeTheScale(recorded, "8,8,1,8", "9,10,1,8");

        const auto parsed = ParseMatchSaveText(old);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ((*parsed)[0].levels, recorded.session.Levels());
        Table resumed;
        ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, kPCCC, (*parsed)[0].levels).has_value());
        EXPECT_EQ(resumed.session.Levels(), recorded.session.Levels());
        EXPECT_EQ(resumed.match.Scores(), recorded.match.Scores());
    }

    TEST(MahjongSaveTest, AMatchSavedBeforeTheScaleWithAMixedTableResumesAtTheConvertedLevelsAndIsWrittenAsTheNewOnes) {
        const SeatLevels converted{ComputerLevel{7}, ComputerLevel{2}, ComputerLevel{4}, ComputerLevel{5}};
        const Recorded recorded(3, kPCCC, converted, 120);
        const String old = SavedBeforeTheScale(recorded, "7,2,4,5", "5,2,3,4");

        const auto parsed = ParseMatchSaveText(old);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ((*parsed)[0].levels, converted);
        Table resumed;
        ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, kPCCC, (*parsed)[0].levels).has_value());
        EXPECT_EQ(resumed.session.Levels(), converted);
        EXPECT_EQ(resumed.match.Scores(), recorded.match.Scores());

        // written again it is a version of the scale, and read back it converts nothing
        const auto again = ParseMatchSaveText(Plain(MatchSaveText(*parsed)));
        ASSERT_TRUE(again.has_value()) << again.error().c_str();
        EXPECT_EQ((*again)[0].levels, converted);
        EXPECT_NE(Plain(MatchSaveText(*parsed)).find(Format("\"version\":{}", kMatchLogFormatVersion).c_str()), String::npos);
    }

    TEST(MahjongSaveTest, AMatchSavedBeforeTheOriginStillResumesAndItsOriginIsUnknown) {
        // The text of a version 4 save: its `start` has no `platform`, `build` and `gameVersion`, and the old number 3 for level 4
        Recorded recorded(3, kPCCC, ComputerLevel{4}, 120);
        const String current = Plain(MatchSaveText(recorded.log.Events()));
        const size_t firstBreak = current.find('\n');
        ASSERT_NE(firstBreak, String::npos);
        String startLine = current.substr(0, firstBreak);
        startLine = JsonWith(StringView(startLine.c_str(), startLine.size()), "/version", "4");
        startLine = JsonWith(StringView(startLine.c_str(), startLine.size()), "/levels", "[3,3,3,3]");
        for (const char* member : {"platform", "build", "gameVersion"}) {
            ASSERT_TRUE(Contains(startLine, Format("\"{}\":", member).c_str())) << member;
            startLine = JsonWithout(StringView(startLine.c_str(), startLine.size()), Format("/{}", member));
        }
        const String oldText = Format("{}{}", startLine, current.substr(firstBreak));

        const auto parsed = ParseMatchSaveText(oldText);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ((*parsed)[0].origin, MatchLogOrigin{});
        EXPECT_TRUE(*parsed == WithoutHandsAndEnd(recorded.log.Events())) << "the recorded match was made with no origin set";
        Table resumed;
        ASSERT_TRUE(resumed.session.ResumeMatch(*parsed, kPCCC, (*parsed)[0].levels).has_value());
        EXPECT_EQ(resumed.match.Scores(), recorded.match.Scores());
    }

    TEST(MahjongSaveTest, TheSavedTextIsCanonicalAndItsSettlementsHaveNoBreakdowns) {
        const Recorded recorded(7, kAllComputers, ComputerLevel{6}, kAllSteps);
        const String text = Plain(MatchSaveText(recorded.log.Events()));
        ExpectCanonical(StringView(text.c_str(), text.size()));

        int settlements = 0;
        StringView rest(text.c_str(), text.size());
        while (!rest.empty()) {
            const size_t end = rest.find('\n');
            const JsonDoc line(rest.substr(0, end));
            ASSERT_TRUE(line.IsParsed());
            if (const Optional<JsonView> event = line.Root().Find("event"); event && event->TextEquals("settlement")) {
                ++settlements;
                EXPECT_FALSE(line.Root().Find("seats").has_value()) << "the breakdowns are left out of a save";
                EXPECT_TRUE(line.Root().Find("winner").has_value()) << "the winner member is always written (null for a draw)";
            }
            rest = end == StringView::npos ? StringView() : rest.substr(end + 1);
        }
        EXPECT_GT(settlements, 0);
    }

    TEST(MahjongSaveTest, ATextThatIsNoSavedMatchIsRefusedWithItsLine) {
        const Recorded recorded(3, kAllComputers, ComputerLevel{6}, 60);
        const String text = Plain(MatchSaveText(recorded.log.Events()));
        const size_t firstBreak = text.find('\n');
        ASSERT_NE(firstBreak, String::npos);

        EXPECT_TRUE(Has(ParseError(""), "empty"));
        EXPECT_TRUE(Has(ParseError("\n \n"), "empty"));
        EXPECT_TRUE(Has(ParseError("not json\n"), "line 1"));
        EXPECT_TRUE(Has(ParseError(Format("{}{{oops\n", text)), "not JSON"));
        // The first line is no start.
        const String withoutStart = text.substr(firstBreak + 1);
        EXPECT_TRUE(Has(ParseError(withoutStart), "line 1")) << ParseError(withoutStart);
        EXPECT_TRUE(Has(ParseError(withoutStart), "start"));
        // A hand line (from the full log) or an end line in the middle.
        const String handLine = EventText(At(recorded.log.Events(), 1));
        const String afterHand = Format("{}{}\n{}", text.substr(0, firstBreak + 1), handLine, text.substr(firstBreak + 1));
        EXPECT_TRUE(Has(ParseError(afterHand), "line 2")) << ParseError(afterHand);
        EXPECT_TRUE(Has(ParseError(afterHand), "Hand event"));
        const String endLine = EventText(MatchLogEvent{.kind = MatchLogKind::End});
        EXPECT_TRUE(Has(ParseError(Format("{}{}\n", text, endLine)), "End event"));
        // A tile that is not one, on the first action (line 2), and a blank line before it is counted: the number is the physical line (3).
        const size_t tile = text.find("\"tile\":\"", firstBreak);
        ASSERT_NE(tile, String::npos);
        String badTile = text;
        badTile.replace(tile + 8, 2, "9z");
        EXPECT_TRUE(Has(ParseError(badTile), "line 2")) << ParseError(badTile);
        String withBlank = badTile;
        withBlank.insert(firstBreak + 1, "\n");
        EXPECT_TRUE(Has(ParseError(withBlank), "line 3")) << ParseError(withBlank);
        // More lines than the cap, and exactly the cap is not that error.
        String many;
        for (size_t line = 0; line <= kMaxSavedEvents; ++line) {
            AppendFormat(many, "x\n");
        }
        EXPECT_TRUE(Has(ParseError(many), "more than"));
        EXPECT_FALSE(Has(ParseError(many.substr(2)), "more than"));
    }

    TEST(MahjongSaveTest, ASavedMatchGoesOnFromAnotherOnlyWhenItBeginsWithAllOfIt) {
        const Vector<MatchLogEvent> whole = WithoutHandsAndEnd(WholeLog());
        const size_t action = IndexOf(whole, MatchLogKind::Action);
        ASSERT_LT(action + 1, whole.size());
        const Vector<MatchLogEvent> front(whole.begin(), whole.begin() + action + 1);

        EXPECT_TRUE(ContinuesSavedMatch(front, front)) << "equal lists";
        EXPECT_TRUE(ContinuesSavedMatch(front, whole));
        EXPECT_FALSE(ContinuesSavedMatch(whole, front)) << "a shorter one goes on from nothing";
        EXPECT_FALSE(ContinuesSavedMatch(front, Vector<MatchLogEvent>()));

        const Vector<MatchLogEvent> otherSeed = WithoutHandsAndEnd(WholeLog(4));
        EXPECT_FALSE(ContinuesSavedMatch(front, otherSeed));

        Vector<MatchLogEvent> changed = whole;
        changed[action].seat = NextSeat(changed[action].seat);
        EXPECT_FALSE(ContinuesSavedMatch(front, changed)) << "an action of the shared part differs";
    }

    TEST(MahjongSaveTest, TheRecorderKeepsTheMatchAndPassesEverythingOn) {
        MatchRecorder recorder;
        MatchLog next;
        recorder.SetNext(&next);
        EXPECT_EQ(recorder.Counter(), 0u);
        EXPECT_FALSE(recorder.Finished());
        EXPECT_FALSE(recorder.IsRecording());

        const Recorded first(3, kAllComputers, ComputerLevel{6}, kAllSteps);
        const Vector<MatchLogEvent>& all = first.log.Events();
        ASSERT_GT(all.size(), 2u);
        for (const MatchLogEvent& event : all) {
            recorder.OnEvent(event);
        }
        // Everything reached the next sink, the Hand and End events too.
        EXPECT_TRUE(next.Events() == all);
        EXPECT_TRUE(recorder.Events() == WithoutHandsAndEnd(all));
        EXPECT_TRUE(recorder.IsRecording());
        EXPECT_TRUE(recorder.Finished());
        // The counter: one per kept event, per Start and per End.
        EXPECT_EQ(recorder.Counter(), recorder.Events().size() + 1);

        // A second Start clears the match, the flag and keeps the counter growing.
        const uint64_t counter = recorder.Counter();
        recorder.OnEvent(all[0]);
        EXPECT_EQ(recorder.Events().size(), 1u);
        EXPECT_FALSE(recorder.Finished());
        EXPECT_GT(recorder.Counter(), counter);

        // The counter grows with an event, not between two.
        recorder.OnEvent(all[2]);
        EXPECT_EQ(recorder.Events().size(), 2u);
        EXPECT_EQ(recorder.Counter(), counter + 2);

        // Not recording: a match that begins keeps nothing, still forwards, and the flag changes nothing for the match in progress.
        recorder.SetRecording(false);
        recorder.OnEvent(all[2]);
        EXPECT_EQ(recorder.Events().size(), 3u) << "the match in progress is still kept";
        EXPECT_TRUE(recorder.IsRecording());
        const size_t forwarded = next.Events().size();
        recorder.OnEvent(all[0]);
        recorder.OnEvent(all[1]);
        recorder.OnEvent(all[2]);
        EXPECT_TRUE(recorder.Events().empty());
        EXPECT_FALSE(recorder.IsRecording());
        EXPECT_EQ(next.Events().size(), forwarded + 3);
        recorder.OnEvent(all.back());
        EXPECT_TRUE(recorder.Finished());
        EXPECT_TRUE(recorder.Events().empty());

        // Back on: the next Start records again.
        recorder.SetRecording(true);
        recorder.OnEvent(all[0]);
        EXPECT_TRUE(recorder.IsRecording());
        EXPECT_EQ(recorder.Events().size(), 1u);

        // No next sink is fine.
        recorder.SetNext(nullptr);
        recorder.OnEvent(all[2]);
        EXPECT_EQ(recorder.Events().size(), 2u);
    }

    TEST(MahjongSaveTest, ThePrefsRoundTripAndAreChecked) {
        for (const SeatSetup& seats : kSetups) {
            for (const ComputerLevel level : kLevels) {
                for (const int hands : {kFullMatchHands, kShortMatchHands}) {
                    const MahjongPrefsSave prefs = MakePrefs("ru", hands == kFullMatchHands, seats, hands, level);
                    const auto read = ReadPrefs(prefs);
                    ASSERT_TRUE(read.has_value()) << (read ? "" : read.error().c_str());
                    EXPECT_EQ(read->language, "ru");
                    EXPECT_EQ(read->hintsMode != HintsMode::Off, hands == kFullMatchHands);
                    EXPECT_EQ(read->seats, seats);
                    EXPECT_EQ(read->handsPerMatch, hands);
                    EXPECT_EQ(read->levels, UniformLevels(level));
                }
            }
        }
        for (const ComputerLevel level : kAllLevels) {
            const MahjongPrefsSave prefs = MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, level);
            EXPECT_EQ(prefs.level, String(LevelText(level).data(), LevelText(level).size()));
            const auto read = ReadPrefs(prefs);
            ASSERT_TRUE(read.has_value()) << ToStd(LevelText(level));
            EXPECT_EQ(read->levels, UniformLevels(level)) << ToStd(LevelText(level));
        }
        // A copy written before the scale holds the old numbers or names: converted by `ConvertPrefsToScale` when the slot is loaded, never by `ReadPrefs`
        for (const auto& [name, level] : {Pair<const char*, ComputerLevel>{"easy", ComputerLevel{1}}, Pair<const char*, ComputerLevel>{"normal", ComputerLevel{7}}, {"9", ComputerLevel{8}}}) {
            MahjongPrefsSave prefs;
            prefs.level = name;
            EXPECT_FALSE(ReadPrefs(prefs).has_value()) << name;
            ConvertPrefsToScale(prefs);
            const auto read = ReadPrefs(prefs);
            ASSERT_TRUE(read.has_value()) << name;
            EXPECT_EQ(read->levels, UniformLevels(level)) << name;
        }
        const MahjongPrefsSave defaults;
        EXPECT_EQ(defaults.level, "3");
        EXPECT_TRUE(ReadPrefs(defaults).has_value());
        EXPECT_TRUE(defaults == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel));
        EXPECT_FALSE(defaults == MakePrefs("ru", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel));

        const auto refused = [&](const char* what, auto change, const char* word) {
            MahjongPrefsSave prefs;
            change(prefs);
            const auto read = ReadPrefs(prefs);
            ASSERT_FALSE(read.has_value()) << what;
            EXPECT_NE(Plain(read.error()).find(word), String::npos) << what << ": " << read.error().c_str();
        };
        refused("seats too short", [](MahjongPrefsSave& prefs) { prefs.seats = "PCC"; }, "seats");
        refused("seats letter", [](MahjongPrefsSave& prefs) { prefs.seats = "PCCX"; }, "seats");
        refused("level hard", [](MahjongPrefsSave& prefs) { prefs.level = "hard"; }, "level");
        refused("level capital", [](MahjongPrefsSave& prefs) { prefs.level = "Easy"; }, "level");
        refused("level 0", [](MahjongPrefsSave& prefs) { prefs.level = "0"; }, "level");
        refused("level 11", [](MahjongPrefsSave& prefs) { prefs.level = "11"; }, "level");
        refused("level 9", [](MahjongPrefsSave& prefs) { prefs.level = "9"; }, "level");
        refused("levels 9", [](MahjongPrefsSave& prefs) { prefs.levels = "9,1,1,1"; }, "levels");
        refused("level 11 range", [](MahjongPrefsSave& prefs) { prefs.level = "11"; }, LevelRange().c_str());
        refused("level 05", [](MahjongPrefsSave& prefs) { prefs.level = "05"; }, "level");
        refused("hands 12", [](MahjongPrefsSave& prefs) { prefs.hands = 12; }, "hands");
        refused("hands 0", [](MahjongPrefsSave& prefs) { prefs.hands = 0; }, "hands");
        refused("language empty", [](MahjongPrefsSave& prefs) { prefs.language.clear(); }, "language");
    }

    TEST(MahjongSaveTest, ThePrefsCarryTheCoachAndAnOldFileReadsItFalse) {
        const MahjongPrefsSave coach = MakePrefs("en", false, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, kDefaultAnimationSpeed, true);
        EXPECT_TRUE(coach.coach);
        EXPECT_TRUE(coach.hintsOn) << "the coach implies the hints";
        ASSERT_TRUE(ReadPrefs(coach).has_value());
        EXPECT_EQ(ReadPrefs(coach)->hintsMode, HintsMode::Coach);
        EXPECT_FALSE(coach == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel));

        const MahjongPrefsSave older;  // a copy written before the mode has no `coach`
        EXPECT_FALSE(older.coach);
        EXPECT_EQ(Require(ReadPrefs(older)).hintsMode, HintsMode::Hints);
        MahjongPrefsSave off;
        off.hintsOn = false;
        EXPECT_EQ(Require(ReadPrefs(off)).hintsMode, HintsMode::Off);
        MahjongPrefsSave coachOnly;
        coachOnly.hintsOn = false;
        coachOnly.coach = true;
        EXPECT_EQ(Require(ReadPrefs(coachOnly)).hintsMode, HintsMode::Coach) << "a hand-made file with the coach and no hints reads as the coach";
    }

    TEST(MahjongSaveTest, ThePrefsCarryTheThemeAndAnOldFileReadsTheDefault) {
        const MahjongPrefsSave navy = MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, kDefaultAnimationSpeed, false, "navy");
        EXPECT_EQ(navy.theme, "navy");
        ASSERT_TRUE(ReadPrefs(navy).has_value());
        EXPECT_EQ(ReadPrefs(navy)->theme, "navy");
        EXPECT_FALSE(navy == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel));

        const MahjongPrefsSave older;  // a copy written before the theme has none
        EXPECT_EQ(older.theme, String(kDefaultTheme));
        EXPECT_EQ(Require(ReadPrefs(older)).theme, String(kDefaultTheme));
        EXPECT_TRUE(older == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel)) << "the default argument is the default theme";

        MahjongPrefsSave unknown;  // an id the table lacks is the game's to judge, not a reason to refuse the slot
        unknown.theme = "nope";
        ASSERT_TRUE(ReadPrefs(unknown).has_value());
        EXPECT_EQ(ReadPrefs(unknown)->theme, "nope");
    }

    TEST(MahjongSaveTest, ThePrefsCarryTheRulesAndAnOldFileReadsTheClassic) {
        const MahjongPrefsSave fan = MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, kDefaultAnimationSpeed, false, kDefaultTheme, "hong-kong");
        EXPECT_EQ(fan.rules, "hong-kong");
        EXPECT_EQ(Require(ReadPrefs(fan)).rules, "hong-kong");
        EXPECT_FALSE(fan == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel));

        const MahjongPrefsSave older;  // a copy written before the rules were a choice has none
        EXPECT_EQ(Require(ReadPrefs(older)).rules, String(kClassicRulesName));
        EXPECT_TRUE(older == MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel)) << "the default argument is the classic";

        MahjongPrefsSave unknown;  // a name no preset has is the game's to judge, not a reason to refuse the slot
        unknown.rules = "nope";
        EXPECT_EQ(Require(ReadPrefs(unknown)).rules, "nope");
    }

    TEST(MahjongSaveTest, ThePrefsKeepALevelPerSeat) {
        const SeatLevels mixed{ComputerLevel{5}, ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{8}};
        const MahjongPrefsSave prefs = MakePrefs("en", true, kPCCC, kFullMatchHands, mixed);
        EXPECT_EQ(prefs.levels, "5,2,6,8");
        EXPECT_EQ(prefs.level, "2") << "level is the lowest computer seat's, for a reader that knows one";
        const auto read = ReadPrefs(prefs);
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->levels, mixed);

        // A person's seat keeps its level in the text, and the lowest computer seat gives `level`
        const MahjongPrefsSave personFirst = MakePrefs("en", true, kPCCC, kFullMatchHands, SeatLevels{ComputerLevel{8}, ComputerLevel{3}, ComputerLevel{4}, ComputerLevel{5}});
        EXPECT_EQ(personFirst.levels, "8,3,4,5");
        EXPECT_EQ(personFirst.level, "3");

        // A table of one level leaves `levels` empty, so an old file and a new one of that table are the same state
        const MahjongPrefsSave uniform = MakePrefs("en", true, kPCCC, kFullMatchHands, UniformLevels(ComputerLevel{3}));
        EXPECT_TRUE(uniform.levels.empty());
        EXPECT_EQ(uniform.level, "3");
        EXPECT_EQ(Require(ReadPrefs(uniform)).levels, UniformLevels(ComputerLevel{3}));
        // Nobody is a computer: `level` still carries the one level
        const MahjongPrefsSave people = MakePrefs("en", true, SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Person, SeatKind::Person}, kFullMatchHands, UniformLevels(ComputerLevel{3}));
        EXPECT_EQ(Require(ReadPrefs(people)).levels, UniformLevels(ComputerLevel{3}));

        // `levels` wins over `level`, even a `level` that would be refused
        MahjongPrefsSave wins;
        wins.level = "hard";
        wins.levels = "1,2,3,4";
        ASSERT_TRUE(ReadPrefs(wins).has_value());
        EXPECT_EQ(ReadPrefs(wins)->levels, (SeatLevels{ComputerLevel{1}, ComputerLevel{2}, ComputerLevel{3}, ComputerLevel{4}}));
        // An older copy has only `level`
        MahjongPrefsSave older;
        older.level = "3";
        EXPECT_EQ(Require(ReadPrefs(older)).levels, UniformLevels(ComputerLevel{3}));

        for (const char* bad : {"5,5,5", "5,5,5,11", "a", "5,5,5,5,5", "5,5,5,", ",5,5,5", "5,5,0,5", "5, 5,5,5", "05,5,5,5", "5;5;5;5", "easy,5,5,5"}) {
            MahjongPrefsSave broken;
            broken.levels = bad;
            const auto refused = ReadPrefs(broken);
            ASSERT_FALSE(refused.has_value()) << bad;
            EXPECT_NE(Plain(refused.error()).find("levels"), String::npos) << bad << ": " << refused.error().c_str();
            EXPECT_TRUE(Contains(refused.error(), LevelRange().c_str())) << bad << ": " << refused.error().c_str();
        }
    }

    TEST(MahjongSaveTest, ThePrefsOfARetiredLevelAreConvertedToLevelEightAndReadAsSuch) {
        MahjongPrefsSave perSeat;
        perSeat.levels = "5,9,10,2";
        EXPECT_FALSE(ReadPrefs(perSeat).has_value()) << "the reader takes levels of the scale only";
        ConvertPrefsToScale(perSeat);
        EXPECT_EQ(perSeat.levels, "7,8,8,2");
        EXPECT_EQ(Require(ReadPrefs(perSeat)).levels, (SeatLevels{ComputerLevel{7}, ComputerLevel{8}, ComputerLevel{8}, ComputerLevel{2}}));
        for (const char* number : {"9", "10"}) {
            MahjongPrefsSave uniform;
            uniform.level = number;
            ConvertPrefsToScale(uniform);
            const auto read = ReadPrefs(uniform);
            ASSERT_TRUE(read.has_value()) << number;
            EXPECT_EQ(read->levels, UniformLevels(ComputerLevel{8})) << number;
        }
    }

    TEST(MahjongSaveTest, AMatchRecordedParsedAndResumedIsTheSameTable) {
        // From the first deal, the middle of a hand and the end of the match.
        for (const int steps : {0, 33, 170, kAllSteps}) {
            for (const SeatSetup& seats : {kPCCC, kPPCC}) {
                const String where = Format("{} steps {}", steps, Plain(SeatsToLetters(seats)));
                const Recorded recorded(13, seats, ComputerLevel{1}, steps);
                const String text = MatchSaveText(recorded.recorder.Events());
                const auto parsed = ParseMatchSaveText(StringView(text.c_str(), text.size()));
                ASSERT_TRUE(parsed.has_value()) << where;
                Table resumed;
                const ReplayStatus status = resumed.session.ResumeMatch(*parsed, (*parsed)[0].seats, (*parsed)[0].levels);
                ASSERT_TRUE(status.has_value()) << where << ": event " << status.error().index << " " << Name(status.error().problem);
                Observation want;
                want.phase = recorded.session.GetPhase();
                want.actor = recorded.session.Actor();
                want.scores = recorded.match.Scores();
                want.history = recorded.match.History().size();
                want.handsPlayed = recorded.match.HandsPlayed();
                want.east = recorded.match.East();
                want.hand = Snapshot(recorded.match.Hand());
                want.levels = recorded.session.Levels();
                want.seats = recorded.session.Seats();
                ExpectSame(want, Observe(resumed), where);
                // And the resumed table's own text is the one it was resumed from.
                EXPECT_TRUE(MatchSaveText(resumed.log.Events()) == text) << where;
            }
        }
    }

    TEST(MahjongSaveTest, ASessionNestedTooDeepIsRefusedAndANormalOneStillReads) {
        RoomSession session;
        session.url = "ws://localhost:8080";
        session.room = "K7M4Q";
        session.token = "00112233445566778899aabbccddeeff";
        const MahjongOnlineSave good = MakeOnlineSave("Ann", session);
        const auto read = ReadOnline(good);
        ASSERT_TRUE(read.has_value()) << read.error().c_str();
        EXPECT_TRUE(read->session.IsValid());

        const size_t deep = 10000;
        MahjongOnlineSave bomb = good;
        bomb.session.assign(deep, '[');
        bomb.session.append(deep, ']');
        const auto refused = ReadOnline(bomb);
        ASSERT_FALSE(refused.has_value());
        EXPECT_NE(refused.error().find("nested"), String::npos) << refused.error().c_str();
    }

}  // namespace BECore::Mahjong::Tests
