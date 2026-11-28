#include <Common/Require.h>
#include <Mahjong/Game/MatchLog.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/OldLogSupport.h>

/** The recorder of a match (`Game/MatchLog.h`) and its hook in `TableSession`. Pure logic: no engine services, an in-memory `MatchLog`. */
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        constexpr uint32_t kSeed = 41;
        /// The most hands a loop plays before it gives up (a match is 8 or 16 counted hands, a replayed draw adds some).
        constexpr int kHandLimitPerMatch = 200;
        /// The tiles on the table at the deal: East 14, the others 13.
        constexpr size_t kEastTiles = 14;
        constexpr size_t kOtherTiles = 13;

        /// Steps a loop that looks for a claim window takes before it gives up.
        constexpr int kStepLimit = 5000;

        constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};

        MahjongSettings ShortMatch() {
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            return settings;
        }

        /// A match, its session and a log on it.
        struct LoggedTable {
            Match match;
            TableSession session{match};
            MatchLog log;

            LoggedTable() {
                session.SetLogSink(&log);
            }

            void Start(const SeatSetup& seats, uint32_t seed = kSeed, const MahjongSettings& settings = ShortMatch(), ComputerLevel level = kDefaultLevel) {
                ASSERT_TRUE(session.StartMatch(settings, seed, seats, level).has_value());
            }

            /// The computers play every hand to the end; returns the steps taken.
            int PlayMatch() {
                int steps = 0;
                for (int hands = 0; session.GetPhase() != SessionPhase::MatchOver; ++hands) {
                    EXPECT_LT(hands, kHandLimitPerMatch) << "the match does not end";
                    if (hands >= kHandLimitPerMatch) {
                        break;
                    }
                    steps += session.RunComputers();
                    if (session.GetPhase() == SessionPhase::HandOver) {
                        EXPECT_TRUE(session.NextHand().has_value());
                    }
                }
                return steps;
            }
        };

        /// A match played to its end by four computers on `seed`, and its log.
        struct PlayedMatch {
            Match match;
            Vector<MatchLogEvent> events;
            int steps = 0;
        };

        PlayedMatch Play(uint32_t seed, ComputerLevel level = kDefaultLevel) {
            LoggedTable table;
            table.Start(kAllComputers, seed, ShortMatch(), level);
            if (::testing::Test::HasFatalFailure()) {
                return {};
            }
            PlayedMatch played;
            played.steps = table.PlayMatch();
            played.events = table.log.Events();
            played.match = table.match;
            return played;
        }

        /// The first event of `kind` at or after `from`.
        size_t IndexOf(const Vector<MatchLogEvent>& events, MatchLogKind kind, size_t from = 0) {
            for (size_t index = from; index < events.size(); ++index) {
                if (events[index].kind == kind) {
                    return index;
                }
            }
            return events.size();
        }

        /// What `Snapshot` says of the hand after the first `count` events of `events` replayed on a fresh match.
        String SnapshotAfter(const Vector<MatchLogEvent>& events, size_t count) {
            const Vector<MatchLogEvent> prefix(events.begin(), events.begin() + static_cast<ptrdiff_t>(count));
            Match match;
            const ReplayStatus status = ReplayMatchLog(prefix, match);
            EXPECT_TRUE(status.has_value()) << "the first " << count << " events do not replay";
            return Snapshot(match.Hand());
        }

        /// Keeps what a watcher is told.
        class RecordingWatcher final : public IReplayWatcher {
        public:
            struct Seen {
                size_t index = 0;
                MatchLogEvent event;
                String snapshot;
                MatchPhase phase = MatchPhase::InHand;
            };

            void BeforeAction(size_t index, const MatchLogEvent& event, const Match& match) override {
                seen.push_back({index, event, Snapshot(match.Hand()), match.GetPhase()});
            }

            Vector<Seen> seen;
        };

    }  // namespace

    TEST(MatchLogTest, AMatchOfComputersIsLoggedInOrder) {
        const PlayedMatch played = Play(kSeed);
        const Vector<MatchLogEvent>& events = played.events;
        ASSERT_GT(events.size(), 3u);
        EXPECT_EQ(events.front().kind, MatchLogKind::Start);
        EXPECT_EQ(events.back().kind, MatchLogKind::End);
        EXPECT_EQ(events.front().seed, kSeed);
        EXPECT_EQ(events.front().settings.handsPerMatch, kShortMatchHands);
        EXPECT_EQ(events.front().seats, kAllComputers);

        // Start, then per hand: Hand, Action..., Settlement; End last. Hand numbers follow the counted hands.
        MatchProgress progress{0, events[1].east};
        const MahjongSettings settings = ShortMatch();
        size_t hands = 0;
        size_t index = 1;
        while (index + 1 < events.size()) {
            const MatchLogEvent& hand = events[index];
            ASSERT_EQ(hand.kind, MatchLogKind::Hand) << "event " << index;
            EXPECT_EQ(hand.number, progress.handsPlayed) << "event " << index;
            EXPECT_EQ(hand.east, progress.east) << "event " << index;
            EXPECT_EQ(hand.roundWind, RoundWindOf(progress.handsPlayed, settings)) << "event " << index;
            EXPECT_EQ(hand.winds, MakeSeatWinds(progress.east)) << "event " << index;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(hand.concealed[static_cast<size_t>(seat)].size(), seat == hand.east ? kEastTiles : kOtherTiles) << "event " << index << " seat " << seat;
            }
            ++index;
            while (index < events.size() && events[index].kind == MatchLogKind::Action) {
                EXPECT_EQ(events[index].by, SeatKind::Computer) << "event " << index;
                EXPECT_TRUE(IsSeat(events[index].seat)) << "event " << index;
                ++index;
            }
            ASSERT_LT(index, events.size());
            ASSERT_EQ(events[index].kind, MatchLogKind::Settlement) << "event " << index;
            progress = NextProgress(progress, events[index].settlement.kind, events[index].settlement.winner, settings);
            ++hands;
            ++index;
        }
        EXPECT_EQ(index, events.size() - 1) << "the End is the last event, after the last Settlement";
        EXPECT_EQ(hands, played.match.History().size());
        EXPECT_GE(hands, static_cast<size_t>(kShortMatchHands));
        EXPECT_EQ(events.back().scores, played.match.Scores());
        EXPECT_EQ(events.back().standings, played.match.Standings());
        EXPECT_EQ(Sum(events.back().scores), kSeatCount * kExpectedStartingScore);
    }

    TEST(MatchLogTest, TheActionsLoggedAreTheStepsOfTheComputers) {
        const PlayedMatch played = Play(kSeed);
        int actions = 0;
        for (const MatchLogEvent& event : played.events) {
            actions += event.kind == MatchLogKind::Action ? 1 : 0;
        }
        EXPECT_GT(played.steps, 0);
        EXPECT_EQ(actions, played.steps);
    }

    TEST(MatchLogTest, TheReplayGivesTheSameMatch) {
        const PlayedMatch played = Play(kSeed);
        Match replayed;
        const ReplayStatus status = ReplayMatchLog(played.events, replayed);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index << ": " << Name(status.error().problem);
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(replayed.Scores(), played.match.Scores());
        ASSERT_EQ(replayed.History().size(), played.match.History().size());
        for (size_t hand = 0; hand < replayed.History().size(); ++hand) {
            const HandSettlement& got = replayed.History()[hand];
            const HandSettlement& want = played.match.History()[hand];
            EXPECT_EQ(got.kind, want.kind) << "hand " << hand;
            EXPECT_EQ(got.winner, want.winner) << "hand " << hand;
            EXPECT_EQ(got.scores, want.scores) << "hand " << hand;
            EXPECT_EQ(got.deltas, want.deltas) << "hand " << hand;
        }
    }

    TEST(MatchLogTest, TheStartEventHoldsTheLevelOfTheSession) {
        EXPECT_EQ(At(Play(kSeed).events, 0).levels, UniformLevels(kDefaultLevel));
        for (const ComputerLevel level : kAllLevels) {
            const PlayedMatch played = Play(kSeed, level);
            ASSERT_FALSE(played.events.empty());
            EXPECT_EQ(played.events.front().kind, MatchLogKind::Start);
            EXPECT_EQ(played.events.front().levels, UniformLevels(level)) << Name(level);
        }
    }

    TEST(MatchLogTest, TheStartEventCarriesTheOriginTheSessionWasGiven) {
        const MatchLogOrigin origin{MatchPlatform::Web, "a1b2c3d", "0.1.0"};
        LoggedTable table;
        EXPECT_EQ(table.session.LogOrigin(), MatchLogOrigin{}) << "unknown, empty, empty until told";
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        EXPECT_EQ(At(table.log.Events(), 0).origin, MatchLogOrigin{});

        table.session.SetLogOrigin(origin);
        table.log.Clear();
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        EXPECT_EQ(At(table.log.Events(), 0).origin, origin);
        table.PlayMatch();

        // A later match is stamped as well, and the origin follows a change.
        const MatchLogOrigin changed{MatchPlatform::Desktop, "ffff000", "0.2.0"};
        table.session.SetLogOrigin(changed);
        table.log.Clear();
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers, kSeed + 1));
        EXPECT_EQ(At(table.log.Events(), 0).origin, changed);
    }

    TEST(MatchLogTest, TheNicknameOfTheOriginIsStampedAndCompared) {
        const MatchLogOrigin origin{MatchPlatform::Web, "a1b2c3d", "0.1.0", "Anna"};
        LoggedTable table;
        table.session.SetLogOrigin(origin);
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        EXPECT_EQ(At(table.log.Events(), 0).origin, origin);
        EXPECT_EQ(At(table.log.Events(), 0).origin.nickname, "Anna");
        EXPECT_FALSE(origin == (MatchLogOrigin{MatchPlatform::Web, "a1b2c3d", "0.1.0", ""}));
        EXPECT_FALSE(origin == (MatchLogOrigin{MatchPlatform::Web, "a1b2c3d", "0.1.0", "Boris"}));
    }

    TEST(MatchLogTest, AResumedMatchEchoesTheOriginOfItsLogNotTheSessions) {
        const MatchLogOrigin began{MatchPlatform::Web, "a1b2c3d", "0.1.0"};
        LoggedTable recorded;
        recorded.session.SetLogOrigin(began);
        ASSERT_NO_FATAL_FAILURE(recorded.Start(kAllComputers));
        recorded.PlayMatch();

        LoggedTable resumed;
        resumed.session.SetLogOrigin({MatchPlatform::Desktop, "other", "9.9.9"});
        ASSERT_TRUE(resumed.session.ResumeMatch(recorded.log.Events(), kAllComputers, kDefaultLevel).has_value());
        ASSERT_FALSE(resumed.log.Events().empty());
        EXPECT_EQ(resumed.log.Events().front().origin, began) << "a save keeps the origin of the build that began the match";
        EXPECT_EQ(resumed.log.Events(), recorded.log.Events());
    }

    TEST(MatchLogTest, TheStartsOfTwoLevelsAreUnequal) {
        const MatchLogEvent normal = At(Play(kSeed, ComputerLevel::Normal).events, 0);
        const MatchLogEvent easy = At(Play(kSeed, ComputerLevel::Easy).events, 0);
        EXPECT_FALSE(normal == easy);
        MatchLogEvent same = normal;
        EXPECT_TRUE(normal == same);
        same.levels = UniformLevels(ComputerLevel::Easy);
        EXPECT_FALSE(normal == same);
        // One seat of four is enough to differ
        same = normal;
        same.levels[2] = ComputerLevel::Easy;
        EXPECT_FALSE(normal == same);
    }

    TEST(MatchLogTest, ALogMadeAtEveryLevelReplaysFromItsActions) {
        // The replay needs no computer player and so no level: the actions are in the log.
        for (const ComputerLevel level : kAllLevels) {
            const PlayedMatch played = Play(kSeed, level);
            Match replayed;
            const ReplayStatus status = ReplayMatchLog(played.events, replayed);
            ASSERT_TRUE(status.has_value()) << Name(level) << ": stopped at event " << status.error().index << ": " << Name(status.error().problem);
            EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished) << Name(level);
            EXPECT_EQ(replayed.Scores(), played.match.Scores()) << Name(level);
        }
    }

    TEST(MatchLogTest, AChangedLogIsReportedAtTheFirstEventThatDisagrees) {
        const PlayedMatch played = Play(kSeed);

        // An action the hand cannot take: East has declared nothing, so no win.
        Vector<MatchLogEvent> swapped = played.events;
        const size_t action = IndexOf(swapped, MatchLogKind::Action);
        ASSERT_LT(action, swapped.size());
        swapped[action].action = HandAction::MakeDeclareWin();
        Match first;
        ReplayStatus status = ReplayMatchLog(swapped, first);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, action);
        EXPECT_EQ(status.error().problem, ReplayProblem::ActionRefused);

        Vector<MatchLogEvent> reseeded = played.events;
        reseeded[0].seed += 1;
        Match second;
        status = ReplayMatchLog(reseeded, second);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, 1u);
        EXPECT_EQ(status.error().problem, ReplayProblem::HandMismatch);

        Vector<MatchLogEvent> paid = played.events;
        const size_t settlement = IndexOf(paid, MatchLogKind::Settlement);
        ASSERT_LT(settlement, paid.size());
        paid[settlement].settlement.deltas[0] += 10;
        Match third;
        status = ReplayMatchLog(paid, third);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, settlement);
        EXPECT_EQ(status.error().problem, ReplayProblem::SettlementMismatch);

        Vector<MatchLogEvent> ended = played.events;
        ended.back().scores[1] += 10;
        Match fourth;
        status = ReplayMatchLog(ended, fourth);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, ended.size() - 1);
        EXPECT_EQ(status.error().problem, ReplayProblem::EndMismatch);
    }

    TEST(MatchLogTest, ALogFromBeforeWindowsSettledEarlyReplaysAndAStrayDecisionIsStillRefused) {
        // A log written before a window settled early holds the decisions of the seats asked after the one that settles it now: a
        // pass of each such seat is put back after that decision, as the old rule logged it.
        constexpr uint32_t kSeedsToTry = 20;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToTry; ++seed) {
            const PlayedMatch played = Play(seed);
            Vector<MatchLogEvent> old;
            const int added = WithOldWindowDecisions(played.events, old);
            if (added == 0) {
                continue;  // every window of this match waited for all its seats
            }
            Match replayed;
            const ReplayStatus status = ReplayMatchLog(old, replayed);
            ASSERT_TRUE(status.has_value()) << "seed " << seed << ", stopped at event " << status.error().index << ": " << Name(status.error().problem);
            EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
            EXPECT_EQ(replayed.Scores(), played.match.Scores());

            // A pass that does not follow the decision that settled a window is refused: here before the first action.
            Vector<MatchLogEvent> stray = played.events;
            const size_t action = IndexOf(stray, MatchLogKind::Action);
            ASSERT_LT(action, stray.size());
            MatchLogEvent pass = stray[action];
            pass.seat = NextSeat(pass.seat);
            pass.action = HandAction::MakePass();
            stray.insert(stray.begin() + static_cast<ptrdiff_t>(action), pass);
            Match refused;
            const ReplayStatus strayStatus = ReplayMatchLog(stray, refused);
            ASSERT_FALSE(strayStatus.has_value());
            EXPECT_EQ(strayStatus.error().index, action);
            EXPECT_EQ(strayStatus.error().problem, ReplayProblem::ActionRefused);
            return;
        }
        FAIL() << "no match of " << kSeedsToTry << " seeds had a window settled early";
    }

    TEST(MatchLogTest, AWatcherIsToldBeforeEachAppliedActionWithTheMatchAsItWas) {
        const PlayedMatch played = Play(kSeed);
        RecordingWatcher watcher;
        Match replayed;
        const ReplayStatus status = ReplayMatchLog(played.events, replayed, nullptr, &watcher);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index;

        size_t actions = 0;
        for (const MatchLogEvent& event : played.events) {
            actions += event.kind == MatchLogKind::Action ? 1 : 0;
        }
        ASSERT_EQ(watcher.seen.size(), actions);
        size_t last = 0;
        for (size_t at = 0; at < watcher.seen.size(); ++at) {
            const RecordingWatcher::Seen& seen = watcher.seen[at];
            ASSERT_LT(seen.index, played.events.size());
            EXPECT_EQ(played.events[seen.index].kind, MatchLogKind::Action);
            EXPECT_TRUE(played.events[seen.index] == seen.event) << "event " << seen.index;
            EXPECT_TRUE(at == 0 || seen.index > last) << "in order";
            last = seen.index;
            EXPECT_EQ(seen.phase, MatchPhase::InHand);
            EXPECT_EQ(seen.snapshot, SnapshotAfter(played.events, seen.index)) << "the hand before event " << seen.index;
        }
    }

    TEST(MatchLogTest, AWatcherIsNotToldOfTheDecisionsOfASettledWindow) {
        constexpr uint32_t kSeedsToTry = 20;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToTry; ++seed) {
            const PlayedMatch played = Play(seed);
            Vector<MatchLogEvent> old;
            if (WithOldWindowDecisions(played.events, old) == 0) {
                continue;
            }
            RecordingWatcher watcher;
            Match replayed;
            ASSERT_TRUE(ReplayMatchLog(old, replayed, nullptr, &watcher).has_value());
            Vector<MatchLogEvent> actions;
            for (const MatchLogEvent& event : played.events) {
                if (event.kind == MatchLogKind::Action) {
                    actions.push_back(event);
                }
            }
            ASSERT_EQ(watcher.seen.size(), actions.size()) << "the added passes were reported";
            for (size_t at = 0; at < actions.size(); ++at) {
                EXPECT_TRUE(watcher.seen[at].event == actions[at]) << "action " << at;
            }
            return;
        }
        FAIL() << "no match of " << kSeedsToTry << " seeds had a window settled early";
    }

    TEST(MatchLogTest, AWatcherSeesAnActionThatIsRefusedAndTheReplayStopsThere) {
        const PlayedMatch played = Play(kSeed);
        Vector<MatchLogEvent> swapped = played.events;
        const size_t action = IndexOf(swapped, MatchLogKind::Action);
        ASSERT_LT(action, swapped.size());
        swapped[action].action = HandAction::MakeDeclareWin();
        RecordingWatcher watcher;
        Match match;
        const ReplayStatus status = ReplayMatchLog(swapped, match, nullptr, &watcher);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, action);
        ASSERT_EQ(watcher.seen.size(), 1u);
        EXPECT_EQ(watcher.seen.front().index, action);
    }

    TEST(MatchLogTest, AMatchFromAPositionIsLoggedWithItAndReplaysEqual) {
        const FixedStart state = MakeSamplePosition(1, 5);
        LoggedTable table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, UniformLevels(kDefaultLevel), state).has_value());
        table.PlayMatch();
        const Vector<MatchLogEvent>& events = table.log.Events();
        ASSERT_GT(events.size(), 3u);
        ASSERT_TRUE(events.front().state.has_value());
        EXPECT_TRUE(*events.front().state == state);
        EXPECT_EQ(events[1].number, state.handsPlayed);
        for (size_t index = 1; index < events.size(); ++index) {
            EXPECT_FALSE(events[index].state.has_value()) << "only the Start carries it, event " << index;
        }

        Match replayed;
        MatchLog echo;
        const ReplayStatus status = ReplayMatchLog(events, replayed, &echo);
        ASSERT_TRUE(status.has_value()) << "stopped at event " << status.error().index << ": " << Name(status.error().problem);
        EXPECT_EQ(echo.Events(), events) << "a replay emits what the live session did, the position included";
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(replayed.Scores(), table.match.Scores());
        EXPECT_EQ(replayed.Standings(), table.match.Standings());
        EXPECT_EQ(replayed.History().size(), table.match.History().size());
    }

    TEST(MatchLogTest, ADifferentPositionMakesTheStartsUnequal) {
        MatchLogEvent a;
        a.state = MakeSamplePosition(0);
        MatchLogEvent b = a;
        EXPECT_TRUE(a == b);
        b.state->scores[2] += 10;
        EXPECT_FALSE(a == b);
        b = a;
        b.state->deal.hands[3][0] = T("9s");
        EXPECT_FALSE(a == b);
        b = a;
        b.state.reset();
        EXPECT_FALSE(a == b) << "with and without a position";
    }

    TEST(MatchLogTest, APositionTheLogWasChangedInStopsAtTheHandOrTheStart) {
        LoggedTable table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, UniformLevels(kDefaultLevel), MakeSamplePosition(2)).has_value());
        table.PlayMatch();
        ASSERT_FALSE(table.log.Events().empty());
        ASSERT_TRUE(table.log.Events().front().state.has_value());

        // Two tiles swapped between seats: still a deal the wall takes, but not the hand the log's Hand event holds.
        Vector<MatchLogEvent> swapped = table.log.Events();
        eastl::swap(swapped[0].state->deal.hands[0][0], swapped[0].state->deal.hands[1][0]);
        Match first;
        ReplayStatus status = ReplayMatchLog(swapped, first);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, 1u);
        EXPECT_EQ(status.error().problem, ReplayProblem::HandMismatch);

        // A deal the wall refuses, and hands counted outside the match, are the Start's own problem.
        Vector<MatchLogEvent> refused = table.log.Events();
        refused[0].state->deal.hands[3].pop_back();
        Match second;
        status = ReplayMatchLog(refused, second);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, 0u);
        EXPECT_EQ(status.error().problem, ReplayProblem::BadState);

        Vector<MatchLogEvent> counted = table.log.Events();
        counted[0].state->handsPlayed = kShortMatchHands;
        status = ReplayMatchLog(counted, second);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().problem, ReplayProblem::BadState);
    }

    TEST(MatchLogTest, AMatchResumedFromAPositionLogIsWhereTheLogLeftItEvenInAClaimWindow) {
        LoggedTable live;
        ASSERT_TRUE(live.session.StartMatch(ShortMatch(), kSeed, kAllComputers, UniformLevels(kDefaultLevel), MakeSamplePosition(0, 4)).has_value());
        bool inWindow = false;
        for (int steps = 0; steps < kStepLimit && !inWindow; ++steps) {
            if (live.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(live.session.NextHand().has_value());
            } else if (live.session.GetPhase() == SessionPhase::MatchOver) {
                break;
            } else {
                ASSERT_TRUE(live.session.StepComputer().has_value());
            }
            inWindow = live.session.GetPhase() == SessionPhase::Playing && live.match.Hand().GetPhase() == Phase::Claim;
        }
        ASSERT_TRUE(inWindow) << "the match had no claim window";

        LoggedTable resumed;
        ASSERT_TRUE(resumed.session.ResumeMatch(live.log.Events(), kAllComputers, kDefaultLevel).has_value());
        EXPECT_EQ(resumed.log.Events(), live.log.Events());
        EXPECT_EQ(resumed.match.Hand().GetPhase(), Phase::Claim);
        EXPECT_EQ(Snapshot(resumed.match.Hand()), Snapshot(live.match.Hand()));
        EXPECT_EQ(resumed.match.Scores(), live.match.Scores());
        EXPECT_EQ(resumed.match.HandsPlayed(), live.match.HandsPlayed());
        EXPECT_EQ(resumed.session.Actor(), live.session.Actor());
        EXPECT_EQ(resumed.session.StartCount(), 1u);
    }

    TEST(MatchLogTest, ALogWithoutAStartOrWithBadSettingsDoesNotReplay) {
        Match match;
        ReplayStatus status = ReplayMatchLog({}, match);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, 0u);
        EXPECT_EQ(status.error().problem, ReplayProblem::NoStart);

        const PlayedMatch played = Play(kSeed);
        ASSERT_FALSE(played.events.empty());
        Vector<MatchLogEvent> headless(played.events.begin() + 1, played.events.end());
        status = ReplayMatchLog(headless, match);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().problem, ReplayProblem::NoStart);

        Vector<MatchLogEvent> bad = played.events;
        bad[0].settings.handsPerMatch = kUnplayableHandsPerMatch;
        status = ReplayMatchLog(bad, match);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().index, 0u);
        EXPECT_EQ(status.error().problem, ReplayProblem::BadSettings);
    }

    TEST(MatchLogTest, AStartBeyondTheBoundsIsRefusedAtTheStartEventAndOneAtTheBoundsIsNot) {
        const PlayedMatch played = Play(kSeed);
        ASSERT_FALSE(played.events.empty());
        constexpr int kIntMax = std::numeric_limits<int>::max();
        constexpr int kIntMin = std::numeric_limits<int>::min();
        const auto refusedAtStart = [&played](auto change, ReplayProblem expected) {
            Vector<MatchLogEvent> log = played.events;
            change(log[0]);
            Match match;
            const ReplayStatus status = ReplayMatchLog(log, match);
            ASSERT_FALSE(status.has_value());
            EXPECT_EQ(status.error().index, 0u);
            EXPECT_EQ(status.error().problem, expected);
            EXPECT_EQ(match.GetPhase(), MatchPhase::NotStarted);
        };

        for (const int value : {kIntMax, kIntMin, kMaxScore + 1, -kMaxScore - 1}) {
            refusedAtStart([value](MatchLogEvent& start) { start.settings.startingScore = value; }, ReplayProblem::BadSettings);
        }
        for (const int value : {kIntMax, kMaxLimit + 1, -1}) {
            refusedAtStart([value](MatchLogEvent& start) { start.settings.limit = value; }, ReplayProblem::BadSettings);
        }
        for (const int value : {kIntMax, kIntMin, kMaxScore + 1, -kMaxScore - 1}) {
            refusedAtStart(
                [value](MatchLogEvent& start) {
                    start.state = MakeSamplePosition();
                    start.state->scores[3] = value;
                },
                ReplayProblem::BadState);
        }

        // At the bounds the start is taken; this log was played at other settings, so the replay stops later, at an event that disagrees.
        Vector<MatchLogEvent> atTheBounds = played.events;
        atTheBounds[0].settings.startingScore = kMaxScore;
        atTheBounds[0].settings.limit = kMaxLimit;
        Match match;
        const ReplayStatus status = ReplayMatchLog(atTheBounds, match);
        ASSERT_FALSE(status.has_value());
        EXPECT_GT(status.error().index, 0u);
    }

    TEST(MatchLogTest, ADifferentSeedGivesADifferentLog) {
        const PlayedMatch a = Play(kSeed);
        const PlayedMatch b = Play(kSeed + 1);
        EXPECT_FALSE(a.events == b.events);
        EXPECT_EQ(Play(kSeed).events, a.events) << "the same seed gives the same log";
    }

    TEST(MatchLogTest, APersonsAcceptedActionIsLoggedWithBy) {
        LoggedTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(SeatSetup{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}));
        table.session.RunComputers();
        const size_t before = table.log.Events().size();
        // Seat 0 is a person; whoever is East, the computers play on until seat 0 is asked.
        ASSERT_TRUE(table.session.ActorIsPerson());
        const Seat actor = table.session.Actor();
        const HandAction action = At(table.match.Hand().LegalActions(actor), 0);
        ASSERT_TRUE(table.session.PerformPerson(action).has_value());
        ASSERT_EQ(table.log.Events().size(), before + 1);
        const MatchLogEvent& event = table.log.Events().back();
        EXPECT_EQ(event.kind, MatchLogKind::Action);
        EXPECT_EQ(event.by, SeatKind::Person);
        EXPECT_EQ(event.seat, actor);
        EXPECT_EQ(event.action, action);
    }

    TEST(MatchLogTest, RefusedAndSilentCallsLogNothing) {
        LoggedTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer}));
        ASSERT_EQ(table.log.Events().size(), 2u) << "a start logs the Start and the first Hand";
        table.session.RunComputers();
        const size_t logged = table.log.Events().size();

        // A bad start: refused, and not logged (nor the old match disturbed).
        MahjongSettings bad;
        bad.handsPerMatch = kUnplayableHandsPerMatch;
        EXPECT_FALSE(table.session.StartMatch(bad, kSeed, kAllComputers).has_value());
        ASSERT_TRUE(table.session.ActorIsPerson());
        EXPECT_FALSE(table.session.PerformPerson(HandAction::MakeDeclareWin()).has_value());
        EXPECT_FALSE(table.session.StepComputer().has_value());
        EXPECT_FALSE(table.session.NextHand().has_value());
        // A cover that goes: nothing happens at the table.
        table.session.Reveal();
        EXPECT_EQ(table.log.Events().size(), logged);
    }

    TEST(MatchLogTest, ASinkCanBeReplacedOrRemovedInTheMiddleOfAMatch) {
        LoggedTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        ASSERT_TRUE(table.session.StepComputer().has_value());
        const size_t first = table.log.Events().size();
        ASSERT_EQ(first, 3u);

        table.session.SetLogSink(nullptr);
        EXPECT_EQ(table.session.GetLogSink(), nullptr);
        ASSERT_TRUE(table.session.StepComputer().has_value());
        EXPECT_EQ(table.log.Events().size(), first) << "no sink, no event";

        MatchLog other;
        table.session.SetLogSink(&other);
        ASSERT_TRUE(table.session.StepComputer().has_value());
        EXPECT_EQ(table.log.Events().size(), first);
        ASSERT_EQ(other.Events().size(), 1u);
        EXPECT_EQ(other.Events().front().kind, MatchLogKind::Action);

        // The hand goes on to its end and the next one without a sink in the way.
        table.session.SetLogSink(nullptr);
        EXPECT_NO_FATAL_FAILURE(table.PlayMatch());
        EXPECT_EQ(table.session.GetPhase(), SessionPhase::MatchOver);
    }

    TEST(MatchLogTest, ASessionWithoutASinkPlaysAsBefore) {
        Match match;
        TableSession session(match);
        ASSERT_TRUE(session.StartMatch(ShortMatch(), kSeed, kAllComputers).has_value());
        EXPECT_GT(session.RunComputers(), 0);
        EXPECT_EQ(session.GetLogSink(), nullptr);
    }

    namespace {

        /// `events` with, after each decision that settles a claim window, a pass of every seat that was still to be asked (the old rule's log).
        Vector<MatchLogEvent> WithPassesOfSettledWindows(const Vector<MatchLogEvent>& events, Vector<size_t>& added) {
            Vector<MatchLogEvent> old;
            Match scratch;
            for (const MatchLogEvent& event : events) {
                old.push_back(event);
                if (event.kind == MatchLogKind::Start) {
                    EXPECT_TRUE(scratch.Start(event.settings, event.seed).has_value());
                } else if (event.kind == MatchLogKind::Settlement) {
                    EXPECT_TRUE(scratch.EndHand().has_value());
                } else if (event.kind == MatchLogKind::Action) {
                    const Vector<Seat> waiting = scratch.Hand().PendingClaimSeats();
                    EXPECT_TRUE(scratch.Hand().Apply(event.seat, event.action).has_value());
                    if (waiting.empty() || !IsDecisionOfASettledWindow(scratch, HandAction::MakePass())) {
                        continue;
                    }
                    for (const Seat seat : waiting) {
                        if (seat != event.seat) {
                            MatchLogEvent pass = event;
                            pass.seat = seat;
                            pass.action = HandAction::MakePass();
                            added.push_back(old.size());
                            old.push_back(pass);
                        }
                    }
                }
            }
            return old;
        }

    }  // namespace

    TEST(MatchLogTest, AWatcherIsShownTheHandEachActionIsLegalIn) {
        const PlayedMatch played = Play(kSeed);
        RecordingWatcher watcher;
        Match replayed;
        ASSERT_TRUE(ReplayMatchLog(played.events, replayed, nullptr, &watcher).has_value());
        ASSERT_FALSE(watcher.seen.empty());

        constexpr size_t kChecked = 40;
        for (size_t i = 0; i < eastl::min(kChecked, watcher.seen.size()); ++i) {
            const RecordingWatcher::Seen& seen = watcher.seen[i];
            // The state the action is decided in is the one a replay of the events before it ends in.
            Match before;
            ASSERT_TRUE(ReplayMatchLog(Span<const MatchLogEvent>(played.events.data(), seen.index), before).has_value());
            EXPECT_EQ(seen.snapshot, Snapshot(before.Hand())) << "action " << i;
            EXPECT_TRUE(Has(before.Hand().LegalActions(seen.event.seat), seen.event.action)) << "action " << i;
        }
    }

    TEST(MatchLogTest, AWatcherChangesNeitherTheMatchNorTheEcho) {
        const PlayedMatch played = Play(kSeed);
        ASSERT_FALSE(played.events.empty());
        Vector<size_t> added;
        const Vector<MatchLogEvent> log = WithPassesOfSettledWindows(played.events, added);

        Match plain;
        MatchLog plainEcho;
        ASSERT_TRUE(ReplayMatchLog(log, plain, &plainEcho).has_value());

        RecordingWatcher watcher;
        Match watched;
        MatchLog watchedEcho;
        ASSERT_TRUE(ReplayMatchLog(log, watched, &watchedEcho, &watcher).has_value());

        EXPECT_FALSE(watcher.seen.empty());
        EXPECT_EQ(watchedEcho.Events(), plainEcho.Events());
        EXPECT_EQ(watched.Scores(), plain.Scores());
        EXPECT_EQ(watched.Standings(), plain.Standings());
        EXPECT_EQ(watched.History().size(), plain.History().size());

        // A log that stops at an event stops there with or without the watcher.
        Vector<MatchLogEvent> bad = played.events;
        bad[0].settings.handsPerMatch = kUnplayableHandsPerMatch;
        Match refused;
        const ReplayStatus status = ReplayMatchLog(bad, refused, nullptr, &watcher);
        ASSERT_FALSE(status.has_value());
        EXPECT_EQ(status.error().problem, ReplayProblem::BadSettings);
    }

    TEST(MatchLogTest, ASpanOverAPartOfTheLogReplaysLikeTheCopiedPart) {
        const PlayedMatch played = Play(kSeed);
        const size_t end = IndexOf(played.events, MatchLogKind::Settlement);
        ASSERT_LT(end, played.events.size());
        const Vector<MatchLogEvent> copied(played.events.begin(), played.events.begin() + static_cast<ptrdiff_t>(end));

        Match fromCopy;
        MatchLog copyEcho;
        ASSERT_TRUE(ReplayMatchLog(copied, fromCopy, &copyEcho).has_value());
        Match fromSpan;
        MatchLog spanEcho;
        ASSERT_TRUE(ReplayMatchLog(Span<const MatchLogEvent>(played.events.data(), end), fromSpan, &spanEcho).has_value());
        EXPECT_EQ(Snapshot(fromSpan.Hand()), Snapshot(fromCopy.Hand()));
        EXPECT_EQ(spanEcho.Events(), copyEcho.Events());
        EXPECT_EQ(spanEcho.Events().size(), end) << "the log's own Hand event is checked and the match's is echoed in its place";
    }

}  // namespace BECore::Mahjong::Tests
