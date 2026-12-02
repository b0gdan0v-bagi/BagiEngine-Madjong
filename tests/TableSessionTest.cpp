#include <BECore/Assert/AssertEvent.h>
#include <Common/AssertBridge.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/SessionTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 31;
        /// Far more actions than a hand of people and computers takes; a loop fails fast.
        constexpr int kActionLimitPerMatch = 20000;
        constexpr int kSeedsToSearch = 80;
        /// Actions of a loop that looks for a claim window of two seats, and of one that stops where a person must act.
        constexpr int kActionLimitSearch = 400;
        constexpr int kActionLimitPerHandStop = 60;
        /// Counted hands of a short match played by computers; a loop fails fast.
        constexpr int kHandLimitPerMatch = 200;

        constexpr SeatSetup kTwoPeople{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};

        /// The calls that change a session, each of which makes a begun computer step stale.
        CORE_ENUM(Change, uint8_t, StartMatch, ResumeMatch, NextHand, PerformPerson, StepComputer, RunComputers)

        /// The seat the draw of East gives a match started with `seed`; the East draw does not depend on the settings.
        Seat EastOf(uint32_t seed) {
            Match scratch;
            EXPECT_TRUE(scratch.Start(ShortMatch(), seed).has_value());
            return scratch.East();
        }

        /// The first of a seat's legal actions; an empty list (the draw of East moved the seat off the move) is a failure with a sentence, not a read of nothing.
        HandAction FirstLegal(const Vector<HandAction>& legal) {
            if (legal.empty()) {
                ADD_FAILURE() << "the seat has no legal action: it is not the seat on the move, so the draw of East may have changed";
                return HandAction::MakePass();
            }
            return legal.front();
        }

        /// A search at the cheapest setting, so that the cases that play it stay short in a Debug build.
        LevelProfile SearchProfile() {
            LevelProfile profile = kNormalProfile;
            profile.searchWorlds = 1;
            profile.searchCandidates = 2;
            return profile;
        }

        struct Table {
            Match match;
            TableSession session{match};

            void Start(const SeatSetup& seats, uint32_t seed = kSeed, const MahjongSettings& settings = MahjongSettings{}) {
                ASSERT_TRUE(session.StartMatch(settings, seed, seats).has_value());
            }

            void StartSearch(const SeatSetup& seats, uint32_t seed = kSeed) {
                ASSERT_TRUE(session.StartMatch(ShortMatch(), seed, seats, SearchProfile()).has_value());
            }

            void StartAt(ComputerLevel level, uint32_t seed = kSeed, const MahjongSettings& settings = ShortMatch()) {
                ASSERT_TRUE(session.StartMatch(settings, seed, kAllComputers, level).has_value());
            }
        };

        /// The settlement the session's match applied last, nullptr before any.
        const HandSettlement* LastSettlement(const Table& table) {
            const Vector<HandSettlement>& history = table.match.History();
            return history.empty() ? nullptr : &history.back();
        }

        /// What a refused call must leave as it was: the hand, the scores, the count, the version, the viewer and the phase.
        String State(const Table& table) {
            String text = Format("{} | scores", Snapshot(table.match.Hand()));
            for (const int score : table.match.Scores()) {
                AppendFormat(text, " {}", score);
            }
            AppendFormat(text, " | hands {} version {}", table.match.HandsPlayed(), table.session.Version());
            AppendFormat(text, " viewer {} phase {}", table.session.Viewer(), Name(table.session.GetPhase()));
            for (const ComputerLevel level : table.session.Levels()) {
                AppendFormat(text, " level {}", Name(level));
            }
            return text;
        }

        /// A person takes the action of `mode` from the legal ones of the actor.
        HandStatus PersonActs(TableSession& session, const HandModel& hand, Mode mode, MahjongRng& rng) {
            const Vector<HandAction> legal = hand.LegalActions(session.Actor());
            EXPECT_FALSE(legal.empty());
            return session.PerformPerson(Choose(legal, mode, rng));
        }

        Tile TileNotHeldBy(const PlayerHand& hand) {
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (eastl::find(hand.concealed.begin(), hand.concealed.end(), Tile{id}) == hand.concealed.end()) {
                    return Tile{id};
                }
            }
            return Tile{};
        }

        /// Plays a whole match: the computers step, the people act with `mode`, a finished hand is settled. `beforePerson(actor)` runs
        /// before each action of a person. Checks that every call moves the version and that the points of the table add up.
        template <class Before>
        void PlayWholeMatch(Table& table, Mode mode, MahjongRng& rng, Before beforePerson) {
            TableSession& session = table.session;
            uint64_t version = session.Version();
            for (int actions = 0; session.GetPhase() != SessionPhase::MatchOver; ++actions) {
                ASSERT_LT(actions, kActionLimitPerMatch) << "the match does not end";
                if (session.GetPhase() == SessionPhase::HandOver) {
                    ASSERT_TRUE(session.NextHand().has_value());
                    EXPECT_EQ(Sum(table.match.Scores()), kTableTotal);
                } else if (session.ActorIsPerson()) {
                    ASSERT_NO_FATAL_FAILURE(beforePerson(session.Actor()));
                    ASSERT_TRUE(PersonActs(session, table.match.Hand(), mode, rng).has_value());
                } else {
                    ASSERT_TRUE(session.StepComputer().has_value());
                }
                ASSERT_GT(session.Version(), version);
                version = session.Version();
            }
        }

    }  // namespace

    TEST(TableSessionTest, TheSeatLettersRoundTripForEverySetup) {
        for (int bits = 0; bits < (1 << kSeatCount); ++bits) {
            SeatSetup seats = kAllComputers;
            for (size_t seat = 0; seat < kSeatCount; ++seat) {
                seats[seat] = ((bits >> seat) & 1) != 0 ? SeatKind::Person : SeatKind::Computer;
            }
            const String letters = SeatsToLetters(seats);
            EXPECT_EQ(letters.size(), kSeatCount);
            const Optional<SeatSetup> back = ReadSeats(letters);
            ASSERT_TRUE(back.has_value());
            EXPECT_EQ(*back, seats);
        }
        EXPECT_EQ(SeatsToLetters(kDefaultSeatSetup), "PCCC");
    }

    TEST(TableSessionTest, TheSeatLettersRefuseALengthAndALetterThatAreNotASetup) {
        EXPECT_FALSE(ReadSeats("").has_value());
        EXPECT_FALSE(ReadSeats("PCC").has_value());
        EXPECT_FALSE(ReadSeats("PCCCC").has_value());
        EXPECT_FALSE(ReadSeats("PCCZ").has_value());
        EXPECT_FALSE(ReadSeats("pccc").has_value());
    }

    TEST(TableSessionTest, ANewSessionIsOverAndStepsNothing) {
        Table table;
        EXPECT_EQ(table.session.GetPhase(), SessionPhase::MatchOver);
        EXPECT_EQ(table.session.Actor(), kNoSeat);
        EXPECT_FALSE(table.session.ActorIsPerson());
        EXPECT_EQ(table.session.Version(), 0u);
        EXPECT_EQ(table.session.Viewer(), kNoSeat);
        EXPECT_FALSE(table.session.HandoffPending());
        const StepResult step = table.session.StepComputer();
        ASSERT_FALSE(step.has_value());
        EXPECT_EQ(step.error(), HandError::WrongPhase);
        EXPECT_EQ(Error(table.session.PerformPerson(HandAction::MakePass())), HandError::WrongPhase);
        const auto next = table.session.NextHand();
        ASSERT_FALSE(next.has_value());
        EXPECT_EQ(next.error(), MatchError::NotInHand);
        EXPECT_EQ(table.session.RunComputers(), 0);
        EXPECT_EQ(LastSettlement(table), nullptr);
        EXPECT_EQ(table.session.Version(), 0u);
    }

    TEST(TableSessionTest, TheStartBeginsAMatchInPlayAndMovesTheVersion) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup));
        EXPECT_EQ(table.session.GetPhase(), SessionPhase::Playing);
        EXPECT_GT(table.session.Version(), 0u);
        EXPECT_EQ(table.session.Seats(), kDefaultSeatSetup);
        EXPECT_EQ(table.session.KindOf(0), SeatKind::Person);
        EXPECT_EQ(table.session.KindOf(3), SeatKind::Computer);
        EXPECT_EQ(table.session.KindOf(kNoSeat), SeatKind::Computer);
        EXPECT_EQ(table.session.KindOf(kSeatCount), SeatKind::Computer);
        EXPECT_EQ(table.session.PersonCount(), 1);
        EXPECT_EQ(table.session.Actor(), table.match.East());
        EXPECT_EQ(table.match.GetPhase(), MatchPhase::InHand);
    }

    TEST(TableSessionTest, ABadHandsPerMatchIsRefusedAndNothingChanges) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup));
        const String before = State(table);
        MahjongSettings bad;
        bad.handsPerMatch = kUnplayableHandsPerMatch;
        const MatchStatus refused = table.session.StartMatch(bad, kSeed + 1, kAllComputers);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::BadSettings);
        EXPECT_EQ(State(table), before);
        EXPECT_EQ(table.session.Seats(), kDefaultSeatSetup);
    }

    TEST(TableSessionTest, EveryAcceptedStartCountsAndARefusedOneDoesNot) {
        Table table;
        EXPECT_EQ(table.session.StartCount(), 0u);
        ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup));
        EXPECT_EQ(table.session.StartCount(), 1u);
        table.session.RunComputers();
        EXPECT_EQ(table.session.StartCount(), 1u) << "playing is no start";
        ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup));
        EXPECT_EQ(table.session.StartCount(), 2u);
        MahjongSettings bad;
        bad.handsPerMatch = kUnplayableHandsPerMatch;
        ASSERT_FALSE(table.session.StartMatch(bad, kSeed + 1, kAllComputers).has_value());
        EXPECT_EQ(table.session.StartCount(), 2u);
    }

    TEST(TableSessionTest, AStartFromAPositionBeginsThereWithTheSeatsAndLevelsGiven) {
        FixedStart state;
        state.deal = MakeFixedDeal(MakeSampleHandsSpec(), 2);
        state.handsPlayed = 3;
        state.scores = {1, 2, 3, 4};
        const SeatLevels levels{ComputerLevel{2}, ComputerLevel{4}, ComputerLevel{6}, ComputerLevel{8}};

        Table table;
        MatchLog log;
        table.session.SetLogSink(&log);
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, PersonAt(0), levels, state).has_value());

        EXPECT_EQ(table.session.GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(table.session.Seats(), PersonAt(0));
        EXPECT_EQ(table.session.Levels(), levels);
        EXPECT_EQ(table.session.Viewer(), 0);
        EXPECT_GT(table.session.Version(), 0u);
        EXPECT_EQ(table.session.StartCount(), 1u);
        EXPECT_EQ(table.match.East(), 2);
        EXPECT_EQ(table.match.HandsPlayed(), 3);
        EXPECT_EQ(table.match.Scores(), (SeatScores{1, 2, 3, 4}));
        EXPECT_EQ(table.session.Actor(), 2) << "East acts first";

        ASSERT_EQ(log.Events().size(), 2u);
        EXPECT_EQ(log.Events()[0].kind, MatchLogKind::Start);
        EXPECT_EQ(log.Events()[0].seed, kSeed);
        EXPECT_EQ(log.Events()[0].seats, PersonAt(0));
        EXPECT_EQ(log.Events()[0].levels, levels);
        ASSERT_TRUE(log.Events()[0].state.has_value());
        EXPECT_TRUE(*log.Events()[0].state == state) << "the Start event carries the position";
        EXPECT_EQ(log.Events()[1], MakeHandEvent(table.match));

        // East and the seat after it are computers: they play up to the person at seat 0.
        EXPECT_EQ(table.session.RunComputers(), 2);
        EXPECT_EQ(table.session.Actor(), 0);
    }

    TEST(TableSessionTest, AStartFromAPositionTheMatchRefusesChangesNothing) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.StartAt(ComputerLevel::Easy));
        const String before = State(table);
        const uint64_t starts = table.session.StartCount();
        MatchLog log;
        table.session.SetLogSink(&log);

        const FixedStart state;  // a deal without hands: the wall refuses it
        const MatchStatus refused = table.session.StartMatch(ShortMatch(), kSeed + 1, kDefaultSeatSetup, UniformLevels(ComputerLevel{9}), state);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::BadDeal);
        EXPECT_EQ(State(table), before);
        EXPECT_EQ(table.session.StartCount(), starts);
        EXPECT_EQ(table.session.Seats(), kAllComputers);
        EXPECT_TRUE(log.Events().empty());
    }

    TEST(TableSessionTest, TheLevelIsNormalByDefaultAndAStartKeepsTheOneItGets) {
        Table table;
        EXPECT_EQ(table.session.Levels(), UniformLevels(ComputerLevel::Normal)) << "before the first start";
        ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup));
        EXPECT_EQ(table.session.Levels(), UniformLevels(kDefaultLevel)) << "a start with no level";
        for (const ComputerLevel level : kAllLevels) {
            ASSERT_NO_FATAL_FAILURE(table.StartAt(level));
            EXPECT_EQ(table.session.Levels(), UniformLevels(level)) << Name(level);
        }
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        EXPECT_EQ(table.session.Levels(), UniformLevels(kDefaultLevel)) << "the level is not kept from the match before";
    }

    TEST(TableSessionTest, ARefusedStartKeepsTheOldLevelAndTheMatch) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.StartAt(ComputerLevel::Easy));
        const String before = State(table);
        MahjongSettings bad;
        bad.handsPerMatch = kUnplayableHandsPerMatch;
        const MatchStatus refused = table.session.StartMatch(bad, kSeed + 1, kAllComputers, ComputerLevel::Normal);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::BadSettings);
        EXPECT_EQ(table.session.Levels(), UniformLevels(ComputerLevel::Easy));
        EXPECT_EQ(State(table), before);
    }

    TEST(TableSessionTest, EachSeatKeepsTheLevelItWasStartedWithPersonSeatsToo) {
        Table table;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(table.session.LevelOf(seat), kDefaultLevel) << "before the first start";
        }
        const SeatLevels levels{ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{6}, ComputerLevel{10}};
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kDefaultSeatSetup, levels).has_value());
        EXPECT_EQ(table.session.Levels(), levels) << "seat 0 is a person: its level is kept";
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(table.session.LevelOf(seat), levels[static_cast<size_t>(seat)]) << "seat " << seat;
        }
        EXPECT_EQ(table.session.LevelOf(kNoSeat), kDefaultLevel);
        EXPECT_EQ(table.session.LevelOf(kSeatCount), kDefaultLevel);
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, PersonAt(2), levels).has_value());
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllPeople, levels).has_value());
        EXPECT_EQ(table.session.Levels(), levels);

        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, ComputerLevel{4}).has_value());
        EXPECT_EQ(table.session.Levels(), UniformLevels(ComputerLevel{4})) << "the one-level start is UniformLevels";
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers).has_value());
        EXPECT_EQ(table.session.Levels(), UniformLevels(kDefaultLevel)) << "a start with no level";
    }

    TEST(TableSessionTest, ARefusedStartOfSeatLevelsChangesNothing) {
        Table table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, SeatLevels{ComputerLevel{2}, ComputerLevel{4}, ComputerLevel{6}, ComputerLevel{8}}).has_value());
        const String before = State(table);
        MahjongSettings bad;
        bad.handsPerMatch = kUnplayableHandsPerMatch;
        const MatchStatus refused = table.session.StartMatch(bad, kSeed + 1, kDefaultSeatSetup, UniformLevels(ComputerLevel::Easy));
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::BadSettings);
        EXPECT_EQ(table.session.Levels(), (SeatLevels{ComputerLevel{2}, ComputerLevel{4}, ComputerLevel{6}, ComputerLevel{8}}));
        EXPECT_EQ(State(table), before);
    }

    TEST(TableSessionTest, ASeatPlaysAtItsOwnLevelWhateverTheOthersPlay) {
        // A table whose seat 0 is Easy and the rest Normal plays like the session of that table: step by step, the session's actions
        // are those of a `ComputerTable` made with the same seed and levels.
        const SeatLevels levels{ComputerLevel::Easy, ComputerLevel::Normal, ComputerLevel::Normal, ComputerLevel::Normal};
        Table table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, levels).has_value());
        Match reference;
        ASSERT_TRUE(reference.Start(ShortMatch(), kSeed).has_value());
        ComputerTable players(kSeed, levels);
        for (int actions = 0; table.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch);
            if (table.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(table.session.NextHand().has_value());
                ASSERT_TRUE(reference.EndHand().has_value());
            } else {
                const StepResult own = table.session.StepComputer();
                const StepResult expected = players.Step(reference.Hand());
                ASSERT_TRUE(own.has_value());
                ASSERT_TRUE(expected.has_value());
                ASSERT_EQ(*own, *expected) << "action " << actions;
            }
        }
    }

    TEST(TableSessionTest, ResumeMatchSetsTheLevelsAndARefusedOneChangesNothing) {
        MatchLog log;
        {
            Table recorded;
            recorded.session.SetLogSink(&log);
            ASSERT_TRUE(recorded.session.StartMatch(ShortMatch(), kSeed, kAllComputers, ComputerLevel::Normal).has_value());
            constexpr int kRecordedSteps = 20;  // far fewer than a hand takes
            for (int actions = 0; actions < kRecordedSteps; ++actions) {
                ASSERT_TRUE(recorded.session.StepComputer().has_value());
            }
        }
        const SeatLevels levels{ComputerLevel{10}, ComputerLevel{2}, ComputerLevel{5}, ComputerLevel{1}};
        Table table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed + 5, kAllComputers, ComputerLevel::Easy).has_value());
        const String before = State(table);
        Vector<MatchLogEvent> broken = log.Events();
        broken[0].settings.handsPerMatch = kUnplayableHandsPerMatch;
        const ReplayStatus refused = table.session.ResumeMatch(broken, kAllComputers, levels);
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(table.session.Levels(), UniformLevels(ComputerLevel::Easy));
        EXPECT_EQ(State(table), before);

        ASSERT_TRUE(table.session.ResumeMatch(log.Events(), kDefaultSeatSetup, levels).has_value());
        EXPECT_EQ(table.session.Levels(), levels) << "the person seat's level too";
        ASSERT_TRUE(table.session.ResumeMatch(log.Events(), kAllComputers, ComputerLevel{7}).has_value());
        EXPECT_EQ(table.session.Levels(), UniformLevels(ComputerLevel{7}));
    }

    TEST(TableSessionTest, AResumedMatchIsAStartAndARefusedResumeIsNot) {
        MatchLog log;
        {
            Table recorded;
            recorded.session.SetLogSink(&log);
            ASSERT_TRUE(recorded.session.StartMatch(ShortMatch(), kSeed, kAllComputers, ComputerLevel::Normal).has_value());
        }
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.StartAt(ComputerLevel::Easy));
        const uint64_t starts = table.session.StartCount();

        Vector<MatchLogEvent> broken = log.Events();
        broken[0].settings.handsPerMatch = kUnplayableHandsPerMatch;
        ASSERT_FALSE(table.session.ResumeMatch(broken, kAllComputers, ComputerLevel::Easy).has_value());
        EXPECT_EQ(table.session.StartCount(), starts);

        // The same hands played and the same history, yet another table: a front end keyed on StartCount() must see it.
        const int handsPlayed = table.match.HandsPlayed();
        const size_t history = table.match.History().size();
        ASSERT_TRUE(table.session.ResumeMatch(log.Events(), kAllComputers, ComputerLevel::Easy).has_value());
        EXPECT_EQ(table.match.HandsPlayed(), handsPlayed);
        EXPECT_EQ(table.match.History().size(), history);
        EXPECT_EQ(table.session.StartCount(), starts + 1);
    }

    TEST(TableSessionTest, TheExplicitNormalLevelPlaysLikeTheDefaultActionByAction) {
        Table byDefault;
        Table explicitNormal;
        ASSERT_NO_FATAL_FAILURE(byDefault.Start(kAllComputers, kSeed, ShortMatch()));
        ASSERT_NO_FATAL_FAILURE(explicitNormal.StartAt(ComputerLevel::Normal));
        for (int actions = 0; byDefault.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch);
            ASSERT_EQ(State(byDefault), State(explicitNormal)) << "action " << actions;
            if (byDefault.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(byDefault.session.NextHand().has_value());
                ASSERT_TRUE(explicitNormal.session.NextHand().has_value());
            } else {
                const StepResult a = byDefault.session.StepComputer();
                const StepResult b = explicitNormal.session.StepComputer();
                ASSERT_TRUE(a.has_value());
                ASSERT_TRUE(b.has_value());
                ASSERT_EQ(*a, *b) << "action " << actions;
            }
        }
        EXPECT_EQ(State(byDefault), State(explicitNormal));
    }

    TEST(TableSessionTest, EveryLevelPlaysAWholeMatchLegallyAndTheLogSaysTheLevelAndReplays) {
        // How the levels differ is the business of the computer player's tests; here the match is legal at each, the points add up, the
        // `Start` of the log carries the level and the log replays to the same match.
        for (const ComputerLevel level : kAllLevels) {
            Table table;
            MatchLog log;
            table.session.SetLogSink(&log);
            ASSERT_NO_FATAL_FAILURE(table.StartAt(level));
            EXPECT_EQ(table.session.Levels(), UniformLevels(level)) << Name(level);
            for (int actions = 0; table.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
                ASSERT_LT(actions, kActionLimitPerMatch) << Name(level);
                if (table.session.GetPhase() == SessionPhase::HandOver) {
                    ASSERT_TRUE(table.session.NextHand().has_value()) << Name(level);
                } else {
                    ASSERT_TRUE(table.session.StepComputer().has_value()) << Name(level) << " action " << actions;
                }
            }
            EXPECT_EQ(table.match.HandsPlayed(), table.match.HandsTotal()) << Name(level);
            EXPECT_EQ(Sum(table.match.Scores()), kTableTotal) << Name(level);

            ASSERT_FALSE(log.Events().empty()) << Name(level);
            EXPECT_EQ(log.Events().front().kind, MatchLogKind::Start) << Name(level);
            EXPECT_EQ(log.Events().front().levels, UniformLevels(level)) << Name(level);
            EXPECT_EQ(log.Events().back().kind, MatchLogKind::End) << Name(level);
            Match replayed;
            const ReplayStatus status = ReplayMatchLog(log.Events(), replayed);
            ASSERT_TRUE(status.has_value()) << Name(level) << ": stopped at event " << status.error().index << ": " << Name(status.error().problem);
            EXPECT_EQ(replayed.Scores(), table.match.Scores()) << Name(level);
            EXPECT_EQ(replayed.History().size(), table.match.History().size()) << Name(level);
        }
    }

    TEST(TableSessionTest, TheActorIsTheDiscarderInATurnAndThePendingSeatsInAClaimWindow) {
        bool sawWindowOfTwo = false;
        for (uint32_t seed = 1; seed <= kSeedsToSearch && !sawWindowOfTwo; ++seed) {
            Table table;
            ASSERT_NO_FATAL_FAILURE(table.Start(kAllPeople, seed));
            MahjongRng rng(seed);
            for (int actions = 0; actions < kActionLimitSearch && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
                const HandModel& hand = table.match.Hand();
                if (hand.GetPhase() == Phase::Discard) {
                    ASSERT_EQ(table.session.Actor(), hand.CurrentSeat());
                } else if (hand.PendingClaimSeats().size() >= 2) {
                    const Vector<Seat> pending = hand.PendingClaimSeats();
                    ASSERT_EQ(table.session.Actor(), pending.front());
                    const Seat first = pending.front();
                    ASSERT_TRUE(table.session.PerformPerson(HandAction::MakePass()).has_value());
                    // The seat that passed is done; the next pending seat is asked.
                    if (hand.GetPhase() != Phase::Claim) {
                        continue;
                    }
                    EXPECT_NE(table.session.Actor(), first);
                    EXPECT_EQ(table.session.Actor(), hand.PendingClaimSeats().front());
                    EXPECT_TRUE(table.session.ActorIsPerson());
                    sawWindowOfTwo = true;
                    break;
                }
                ASSERT_TRUE(PersonActs(table.session, hand, Mode::NeverWin, rng).has_value());
            }
        }
        EXPECT_TRUE(sawWindowOfTwo) << "no claim window with two pending seats found";
    }

    TEST(TableSessionTest, AComputerIsSteppedAndAPersonIsNot) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const Seat east = table.match.East();
        ASSERT_NO_FATAL_FAILURE(table.Start(PersonAt(east)));
        const String before = State(table);
        const StepResult refused = table.session.StepComputer();
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), HandError::NotYourTurn);
        EXPECT_EQ(State(table), before);

        ASSERT_NO_FATAL_FAILURE(table.Start(PersonAt(NextSeat(east))));
        const Seat actor = table.session.Actor();
        const Vector<HandAction> legal = table.match.Hand().LegalActions(actor);
        const uint64_t version = table.session.Version();
        const StepResult step = table.session.StepComputer();
        ASSERT_TRUE(step.has_value());
        EXPECT_TRUE(Has(legal, *step));
        EXPECT_EQ(table.session.Version(), version + 1);
        EXPECT_NE(table.session.Actor(), kNoSeat);
    }

    TEST(TableSessionTest, RunComputersStopsWhereAPersonMustAct) {
        for (const SeatSetup& seats : {kDefaultSeatSetup, kTwoPeople, PersonAt(2)}) {
            Table table;
            ASSERT_NO_FATAL_FAILURE(table.Start(seats));
            MahjongRng rng(kSeed);
            for (int actions = 0; actions < kActionLimitPerHandStop && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
                const uint64_t version = table.session.Version();
                const int steps = table.session.RunComputers();
                EXPECT_EQ(table.session.Version(), version + static_cast<uint64_t>(steps));
                if (table.session.GetPhase() != SessionPhase::Playing) {
                    break;
                }
                EXPECT_TRUE(table.session.ActorIsPerson());
                EXPECT_EQ(table.session.KindOf(table.session.Actor()), SeatKind::Person);
                EXPECT_EQ(table.session.RunComputers(), 0) << "it must not move again where a person has to act";
                ASSERT_TRUE(PersonActs(table.session, table.match.Hand(), Mode::NeverWin, rng).has_value());
            }
        }
    }

    TEST(TableSessionTest, WithNoPersonRunComputersEndsTheHand) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const int steps = table.session.RunComputers();
        EXPECT_GT(steps, 0);
        EXPECT_LT(steps, kMaxComputerSteps);
        EXPECT_EQ(table.session.GetPhase(), SessionPhase::HandOver);
        EXPECT_EQ(table.match.Hand().GetPhase(), Phase::Finished);
        EXPECT_EQ(table.session.Actor(), kNoSeat);
        EXPECT_EQ(table.session.RunComputers(), 0);
        EXPECT_EQ(table.session.Viewer(), kNoSeat);
        EXPECT_FALSE(table.session.HandoffPending());
    }

    TEST(TableSessionTest, APersonActsOnlyForItsOwnSeatAndARefusedActionChangesNothing) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const Seat east = table.match.East();
        ASSERT_NO_FATAL_FAILURE(table.Start(PersonAt(NextSeat(east))));
        String before = State(table);
        const Vector<HandAction> legal = table.match.Hand().LegalActions(east);
        ASSERT_FALSE(legal.empty());
        EXPECT_EQ(Error(table.session.PerformPerson(legal.front())), HandError::NotYourTurn);
        EXPECT_EQ(State(table), before);

        ASSERT_NO_FATAL_FAILURE(table.Start(PersonAt(east)));
        before = State(table);
        const Tile missing = TileNotHeldBy(table.match.Hand().GetHand(east));
        EXPECT_EQ(Error(table.session.PerformPerson(HandAction::MakeDiscard(missing))), HandError::TileNotInHand);
        EXPECT_EQ(Error(table.session.PerformPerson(HandAction::MakePass())), HandError::WrongPhase);
        EXPECT_EQ(State(table), before);

        const uint64_t version = table.session.Version();
        const Vector<HandAction> listed = table.match.Hand().LegalActions(east);
        ASSERT_TRUE(table.session.PerformPerson(FirstLegal(listed)).has_value());
        EXPECT_EQ(table.session.Version(), version + 1);
    }

    TEST(TableSessionTest, NextHandNeedsAFinishedHandAndSettlesIt) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const String before = State(table);
        const auto early = table.session.NextHand();
        ASSERT_FALSE(early.has_value());
        EXPECT_EQ(early.error(), MatchError::HandNotFinished);
        EXPECT_EQ(State(table), before);

        table.session.RunComputers();
        ASSERT_EQ(table.session.GetPhase(), SessionPhase::HandOver);
        const HandSettlement expected = SettleHand(table.match.Hand());
        const uint64_t version = table.session.Version();
        const auto settled = table.session.NextHand();
        ASSERT_TRUE(settled.has_value());
        EXPECT_EQ(settled->kind, expected.kind);
        EXPECT_EQ(settled->deltas, expected.deltas);
        EXPECT_EQ(table.session.Version(), version + 1);
        EXPECT_EQ(table.session.GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(Sum(table.match.Scores()), kSeatCount * kExpectedStartingScore);
        ASSERT_NE(LastSettlement(table), nullptr);
        EXPECT_EQ(LastSettlement(table)->deltas, expected.deltas);
        EXPECT_EQ(table.match.History().size(), 1u);
    }

    TEST(TableSessionTest, TheMatchEndsAfterHandsPerMatchCountedHands) {
        const MahjongSettings settings = ShortMatch();
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers, kSeed, settings));
        uint64_t version = table.session.Version();
        for (int hands = 0; table.session.GetPhase() != SessionPhase::MatchOver; ++hands) {
            ASSERT_LT(hands, kHandLimitPerMatch) << "the match does not end";
            table.session.RunComputers();
            ASSERT_EQ(table.session.GetPhase(), SessionPhase::HandOver);
            ASSERT_TRUE(table.session.NextHand().has_value());
            EXPECT_GT(table.session.Version(), version);
            version = table.session.Version();
            EXPECT_EQ(Sum(table.match.Scores()), kTableTotal);
        }
        EXPECT_EQ(table.match.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(table.match.HandsPlayed(), settings.handsPerMatch);
        EXPECT_EQ(table.session.Actor(), kNoSeat);
        const String before = State(table);
        const auto refused = table.session.NextHand();
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), MatchError::NotInHand);
        EXPECT_EQ(Error(table.session.PerformPerson(HandAction::MakePass())), HandError::WrongPhase);
        EXPECT_EQ(State(table), before);
    }

    TEST(TableSessionTest, OnePersonIsAlwaysTheViewerAndNoPersonHasNone) {
        struct Case {
            SeatSetup seats;
            Seat viewer;
        };
        for (const Case& test : {Case{PersonAt(0), 0}, Case{PersonAt(3), 3}, Case{kAllComputers, kNoSeat}}) {
            Table table;
            ASSERT_NO_FATAL_FAILURE(table.Start(test.seats, kSeed, ShortMatch()));
            MahjongRng rng(kSeed);
            ASSERT_NO_FATAL_FAILURE(PlayWholeMatch(table, Mode::SeekWin, rng, [&](Seat) {
                EXPECT_EQ(table.session.Viewer(), test.viewer);
                EXPECT_FALSE(table.session.HandoffPending());
            }));
            EXPECT_EQ(table.session.Viewer(), test.viewer);
            EXPECT_FALSE(table.session.HandoffPending());
        }
    }

    TEST(TableSessionTest, TwoPeopleShareTheScreenBehindACover) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kTwoPeople, kSeed, ShortMatch()));
        MahjongRng rng(kSeed);
        Seat lastPerson = kNoSeat;
        int covers = 0;
        int sameTwice = 0;
        for (int actions = 0; table.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch) << "the match does not end";
            if (table.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(table.session.NextHand().has_value());
                continue;
            }
            if (!table.session.ActorIsPerson()) {
                ASSERT_TRUE(table.session.StepComputer().has_value());
                continue;
            }
            const Seat actor = table.session.Actor();
            // The cover is up exactly when this is not the person who acted last.
            ASSERT_EQ(table.session.HandoffPending(), actor != lastPerson) << "actor " << actor << " last " << lastPerson;
            if (table.session.HandoffPending()) {
                ++covers;
                EXPECT_EQ(table.session.Viewer(), kNoSeat);
                const uint64_t version = table.session.Version();
                table.session.Reveal();
                EXPECT_EQ(table.session.Version(), version + 1);
                table.session.Reveal();
                EXPECT_EQ(table.session.Version(), version + 1) << "revealing twice changes nothing more";
            } else {
                ++sameTwice;
            }
            EXPECT_EQ(table.session.Viewer(), actor);
            EXPECT_FALSE(table.session.HandoffPending());
            ASSERT_TRUE(PersonActs(table.session, table.match.Hand(), Mode::NeverWin, rng).has_value());
            lastPerson = actor;
        }
        EXPECT_GT(covers, 1) << "the screen was never handed over";
        EXPECT_GT(sameTwice, 0) << "the same person never acted twice in a row";
    }

    TEST(TableSessionTest, RevealDoesNothingWhereNoPersonActs) {
        Table table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const uint64_t version = table.session.Version();
        table.session.Reveal();
        EXPECT_EQ(table.session.Version(), version);
        EXPECT_EQ(table.session.Viewer(), kNoSeat);
    }

    TEST(TableSessionTest, OneSeedAndSetupGiveTheSameMatchActionByAction) {
        Table first;
        Table second;
        ASSERT_NO_FATAL_FAILURE(first.Start(kDefaultSeatSetup, kSeed, ShortMatch()));
        ASSERT_NO_FATAL_FAILURE(second.Start(kDefaultSeatSetup, kSeed, ShortMatch()));
        MahjongRng firstRng(kSeed);
        MahjongRng secondRng(kSeed);
        for (int actions = 0; first.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch);
            ASSERT_EQ(State(first), State(second)) << "action " << actions;
            if (first.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(first.session.NextHand().has_value());
                ASSERT_TRUE(second.session.NextHand().has_value());
            } else if (first.session.ActorIsPerson()) {
                ASSERT_TRUE(PersonActs(first.session, first.match.Hand(), Mode::SeekWin, firstRng).has_value());
                ASSERT_TRUE(PersonActs(second.session, second.match.Hand(), Mode::SeekWin, secondRng).has_value());
            } else {
                ASSERT_TRUE(first.session.StepComputer().has_value());
                ASSERT_TRUE(second.session.StepComputer().has_value());
            }
        }
        EXPECT_EQ(State(first), State(second));
    }

    TEST(TableSessionTest, APersonWhoSeeksTheWinPlaysAWholeMatchAgainstThreeComputers) {
        for (const uint32_t seed : {kSeed, kSeed + 1}) {
            Table table;
            ASSERT_NO_FATAL_FAILURE(table.Start(kDefaultSeatSetup, seed));
            MahjongRng rng(seed);
            ASSERT_NO_FATAL_FAILURE(PlayWholeMatch(table, Mode::SeekWin, rng, [](Seat) {}));
            EXPECT_EQ(table.session.GetPhase(), SessionPhase::MatchOver);
            EXPECT_EQ(table.match.HandsPlayed(), table.match.HandsTotal());
            EXPECT_EQ(Sum(table.match.Scores()), kTableTotal);
            EXPECT_GE(table.match.History().size(), static_cast<size_t>(table.match.HandsTotal()));
        }
    }

    // The two halves of a computer's step (`BeginComputerStep` / `FinishComputerStep`).
    namespace {

        /// A table of computers that plays by the search profile, with its log.
        struct SearchTable {
            Table table;
            MatchLog log;

            void Start(const SeatSetup& seats = kAllComputers, uint32_t seed = kSeed) {
                table.session.SetLogSink(&log);
                ASSERT_NO_FATAL_FAILURE(table.StartSearch(seats, seed));
            }
        };

        /// One person, on the seat after East of `seed`: computers play first.
        SeatSetup PersonAfterEast(uint32_t seed) {
            return PersonAt(NextSeat(EastOf(seed)));
        }

        /// The events of two logs are the same, in the same order.
        void ExpectSameLog(const MatchLog& left, const MatchLog& right) {
            ASSERT_EQ(left.Events().size(), right.Events().size());
            for (size_t index = 0; index < left.Events().size(); ++index) {
                EXPECT_TRUE(left.Events()[index] == right.Events()[index]) << "event " << index;
            }
        }

    }  // namespace

    TEST(TableSessionTest, ADefaultComputerStepJobIsEmptyAndRunReturnsAtOnce) {
        ComputerStepJob job;
        EXPECT_TRUE(job.Empty());
        EXPECT_FALSE(job.Done()) << "an empty job is not an answer";
        EXPECT_FALSE(job.Ready());
        job.Step();
        job.Run();
        EXPECT_TRUE(job.Empty());
    }

    TEST(TableSessionTest, ABegunComputerStepJobIsNotEmptyAndAMovedFromOneIs) {
        SearchTable searching;
        ASSERT_NO_FATAL_FAILURE(searching.Start());
        Optional<ComputerStepJob> job = searching.table.session.BeginComputerStep();
        ASSERT_TRUE(job.has_value());
        EXPECT_FALSE(job->Empty());
        ComputerStepJob taken = std::move(*job);
        EXPECT_FALSE(taken.Empty());
        EXPECT_TRUE(job->Empty()) << "a job handed on leaves nothing to run behind";
        job->Run();
    }

    TEST(TableSessionTest, TheActionOfAnEmptyComputerStepJobAssertsAndIsADefaultAction) {
        int asserts = 0;
        HandAction action = HandAction::MakeDeclareWin();
        {
            BECore::Tests::AssertBridge::Capture capture([&asserts](const AssertEvent&) { ++asserts; });
            action = ComputerStepJob{}.Action();
        }
        EXPECT_TRUE(action == HandAction{});
#if ENGINE_ENABLE_ASSERTS
        EXPECT_EQ(asserts, 1);
#else
        EXPECT_EQ(asserts, 0);
#endif
    }

    namespace {

        LevelProfile LevelSevenWithMemory() {
            LevelProfile profile = kLevel7Profile;
            profile.planMemory = true;
            return profile;
        }

    }  // namespace

    TEST(TableSessionTest, NextHandMakesTheComputersReadTheNextDealAsPlayMatchDoes) {
        Table table;
        ASSERT_TRUE(table.session.StartMatch(ShortMatch(), kSeed, kAllComputers, LevelSevenWithMemory()).has_value());
        for (int actions = 0; table.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch);
            if (table.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(table.session.NextHand().has_value());
            } else {
                ASSERT_TRUE(table.session.StepComputer().has_value());
            }
        }

        Match reference;
        ASSERT_TRUE(reference.Start(ShortMatch(), kSeed).has_value());
        ComputerTable computers(kSeed, LevelSevenWithMemory());
        ASSERT_TRUE(computers.PlayMatch(reference).has_value());
        EXPECT_EQ(table.match.Scores(), reference.Scores());
        EXPECT_EQ(table.match.HandsPlayed(), reference.HandsPlayed());
    }

    TEST(TableSessionTest, TheBeginAndFinishWayPlaysTheMatchOfTheMemoryAsStepComputerDoes) {
        Table whole;
        Table halves;
        ASSERT_TRUE(whole.session.StartMatch(ShortMatch(), kSeed, kAllComputers, LevelSevenWithMemory()).has_value());
        ASSERT_TRUE(halves.session.StartMatch(ShortMatch(), kSeed, kAllComputers, LevelSevenWithMemory()).has_value());
        for (int actions = 0; whole.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
            ASSERT_LT(actions, kActionLimitPerMatch);
            if (whole.session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(whole.session.NextHand().has_value());
                ASSERT_TRUE(halves.session.NextHand().has_value());
                continue;
            }
            const StepResult expected = whole.session.StepComputer();
            ASSERT_TRUE(expected.has_value());
            Optional<ComputerStepJob> job = halves.session.BeginComputerStep();
            ASSERT_TRUE(job.has_value());
            job->Run();
            const Optional<StepResult> finished = halves.session.FinishComputerStep(*job);
            ASSERT_TRUE(finished.has_value() && finished->has_value());
            ASSERT_TRUE(**finished == *expected) << "action " << actions;
        }
        EXPECT_EQ(State(whole), State(halves));
    }

    TEST(TableSessionTest, ABeginAndAFinishGiveWhatStepComputerGivesActionByAction) {
        SearchTable whole;
        SearchTable halves;
        ASSERT_NO_FATAL_FAILURE(whole.Start());
        ASSERT_NO_FATAL_FAILURE(halves.Start());
        int searched = 0;
        for (int step = 0; whole.table.session.GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_LT(step, kActionLimitPerMatch);
            ASSERT_EQ(State(whole.table), State(halves.table)) << "step " << step;
            const StepResult expected = whole.table.session.StepComputer();
            ASSERT_TRUE(expected.has_value());

            Optional<ComputerStepJob> job = halves.table.session.BeginComputerStep();
            ASSERT_TRUE(job.has_value());
            EXPECT_EQ(job->Version(), halves.table.session.Version());
            EXPECT_EQ(job->StartCount(), halves.table.session.StartCount());
            EXPECT_EQ(halves.table.session.Version(), whole.table.session.Version() - 1) << "a begun step changes nothing";
            searched += job->Ready() ? 0 : 1;
            // A run is stepped one rollout at a time, as a background task steps it.
            while (!job->Done()) {
                job->Step();
            }
            const Optional<StepResult> finished = halves.table.session.FinishComputerStep(*job);
            ASSERT_TRUE(finished.has_value());
            ASSERT_TRUE(finished->has_value());
            EXPECT_TRUE(**finished == *expected) << "step " << step;
        }
        EXPECT_GT(searched, 0) << "no step of the hand was a search";
        EXPECT_EQ(State(whole.table), State(halves.table));
        ExpectSameLog(whole.log, halves.log);
    }

    TEST(TableSessionTest, RunComputersWithASearchProfileEqualsSteppingByHand) {
        SearchTable run;
        SearchTable stepped;
        ASSERT_NO_FATAL_FAILURE(run.Start(PersonAfterEast(kSeed)));
        ASSERT_NO_FATAL_FAILURE(stepped.Start(PersonAfterEast(kSeed)));
        const int steps = run.table.session.RunComputers();
        ASSERT_GT(steps, 0);
        for (int step = 0; step < steps; ++step) {
            ASSERT_TRUE(stepped.table.session.StepComputer().has_value());
        }
        EXPECT_TRUE(stepped.table.session.ActorIsPerson() || stepped.table.session.GetPhase() != SessionPhase::Playing);
        EXPECT_EQ(State(run.table), State(stepped.table));
        ExpectSameLog(run.log, stepped.log);
    }

    TEST(TableSessionTest, ABeginIsRefusedWhereNoComputerActs) {
        Table table;
        EXPECT_FALSE(table.session.BeginComputerStep().has_value()) << "before the first start";
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllPeople));
        EXPECT_FALSE(table.session.BeginComputerStep().has_value()) << "a person acts";

        SearchTable computers;
        ASSERT_NO_FATAL_FAILURE(computers.Start());
        ASSERT_GT(computers.table.session.RunComputers(), 0);
        ASSERT_EQ(computers.table.session.GetPhase(), SessionPhase::HandOver);
        EXPECT_FALSE(computers.table.session.BeginComputerStep().has_value()) << "the hand is over";
    }

    TEST(TableSessionTest, ARefusedBeginDrawsNothingFromThePlayers) {
        SearchTable asked;
        SearchTable quiet;
        ASSERT_NO_FATAL_FAILURE(asked.Start(PersonAfterEast(kSeed)));
        ASSERT_NO_FATAL_FAILURE(quiet.Start(PersonAfterEast(kSeed)));
        ASSERT_GT(asked.table.session.RunComputers(), 0);
        ASSERT_GT(quiet.table.session.RunComputers(), 0);
        ASSERT_TRUE(asked.table.session.ActorIsPerson());
        EXPECT_FALSE(asked.table.session.BeginComputerStep().has_value());
        EXPECT_FALSE(asked.table.session.BeginComputerStep().has_value());
        MahjongRng rng(kSeed);
        MahjongRng other(kSeed);
        ASSERT_TRUE(PersonActs(asked.table.session, asked.table.match.Hand(), Mode::NeverWin, rng).has_value());
        ASSERT_TRUE(PersonActs(quiet.table.session, quiet.table.match.Hand(), Mode::NeverWin, other).has_value());
        asked.table.session.RunComputers();
        quiet.table.session.RunComputers();
        EXPECT_EQ(State(asked.table), State(quiet.table));
    }

    TEST(TableSessionTest, AJobIsStaleAfterAnyChangeAndNothingIsAppliedOrLogged) {
        for (const Change change : {Change::StartMatch, Change::ResumeMatch, Change::NextHand, Change::PerformPerson, Change::StepComputer, Change::RunComputers}) {
            SCOPED_TRACE(Name(change));
            SearchTable stale;
            ASSERT_NO_FATAL_FAILURE(stale.Start(PersonAfterEast(kSeed)));
            ASSERT_GT(stale.table.session.RunComputers(), 0);
            MahjongRng rng(kSeed);
            ASSERT_TRUE(PersonActs(stale.table.session, stale.table.match.Hand(), Mode::NeverWin, rng).has_value());
            Optional<ComputerStepJob> job = stale.table.session.BeginComputerStep();
            ASSERT_TRUE(job.has_value());
            job->Run();

            switch (change) {
                case Change::StartMatch:
                    ASSERT_TRUE(stale.table.session.StartMatch(ShortMatch(), kSeed, PersonAfterEast(kSeed), SearchProfile()).has_value());
                    break;
                case Change::ResumeMatch: {
                    const Vector<MatchLogEvent> events = stale.log.Events();
                    ASSERT_TRUE(stale.table.session.ResumeMatch(events, PersonAfterEast(kSeed), kDefaultLevel).has_value());
                    break;
                }
                case Change::NextHand:
                    for (int actions = 0; stale.table.session.GetPhase() == SessionPhase::Playing; ++actions) {
                        ASSERT_LT(actions, kActionLimitPerMatch);
                        stale.table.session.RunComputers();
                        if (stale.table.session.GetPhase() == SessionPhase::Playing) {
                            ASSERT_TRUE(PersonActs(stale.table.session, stale.table.match.Hand(), Mode::NeverWin, rng).has_value());
                        }
                    }
                    ASSERT_EQ(stale.table.session.GetPhase(), SessionPhase::HandOver);
                    ASSERT_TRUE(stale.table.session.NextHand().has_value());
                    break;
                case Change::PerformPerson:
                    stale.table.session.RunComputers();
                    ASSERT_TRUE(stale.table.session.ActorIsPerson());
                    ASSERT_TRUE(PersonActs(stale.table.session, stale.table.match.Hand(), Mode::NeverWin, rng).has_value());
                    break;
                case Change::StepComputer:
                    ASSERT_TRUE(stale.table.session.StepComputer().has_value());
                    break;
                case Change::RunComputers:
                    ASSERT_GT(stale.table.session.RunComputers(), 0);
                    break;
            }

            const String before = State(stale.table);
            const size_t events = stale.log.Events().size();
            EXPECT_FALSE(stale.table.session.FinishComputerStep(*job).has_value());
            EXPECT_EQ(State(stale.table), before);
            EXPECT_EQ(stale.log.Events().size(), events) << "a refused finish logs nothing";
        }
    }

    TEST(TableSessionTest, AJobThatIsRunOnAnotherThreadGivesTheSameAction) {
        SearchTable local;
        SearchTable remote;
        ASSERT_NO_FATAL_FAILURE(local.Start());
        ASSERT_NO_FATAL_FAILURE(remote.Start());
        int searched = 0;
        for (int step = 0; local.table.session.GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_LT(step, kActionLimitPerMatch);
            Optional<ComputerStepJob> job = remote.table.session.BeginComputerStep();
            ASSERT_TRUE(job.has_value());
            searched += job->Ready() ? 0 : 1;
            if (!job->Ready()) {
                ComputerStepJob copy = *job;
                Thread worker("Step worker", [&copy] { copy.Run(); });
                worker.join();
                job = copy;
            }
            const StepResult expected = local.table.session.StepComputer();
            ASSERT_TRUE(expected.has_value());
            const Optional<StepResult> finished = remote.table.session.FinishComputerStep(*job);
            ASSERT_TRUE(finished.has_value());
            ASSERT_TRUE(finished->has_value());
            ASSERT_TRUE(**finished == *expected) << "step " << step;
        }
        EXPECT_GT(searched, 0);
        EXPECT_EQ(State(local.table), State(remote.table));
    }

    TEST(TableSessionTest, AProfileStartReportsTheDefaultLevel) {
        SearchTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        for (const ComputerLevel level : table.table.session.Levels()) {
            EXPECT_EQ(level, kDefaultLevel);
        }
        ASSERT_FALSE(table.log.Events().empty());
        EXPECT_EQ(table.log.Events().front().kind, MatchLogKind::Start);
        EXPECT_EQ(table.log.Events().front().levels, UniformLevels(kDefaultLevel));
        MahjongSettings bad;
        bad.handsPerMatch = 3;
        const uint64_t version = table.table.session.Version();
        EXPECT_FALSE(table.table.session.StartMatch(bad, kSeed, kAllComputers, SearchProfile()).has_value());
        EXPECT_EQ(table.table.session.Version(), version);
    }

    // ----- the move observer -----

    namespace {

        /// Keeps what the session reports of the people's actions, with the version and the number of log events when it was told.
        class RecordingObserver final : public IPersonMoveObserver {
        public:
            struct Record {
                TableView before;
                HandAction action;
                MoveContext context;
                uint64_t version = 0;
                size_t logged = 0;
            };

            RecordingObserver(const TableSession& session, const MatchLog& log) : _session(session), _log(log) {}

            void OnPersonMove(const TableView& before, const HandAction& action, const MoveContext& context) override {
                records.push_back({before, action, context, _session.Version(), _log.Events().size()});
            }

            Vector<Record> records;

        private:
            const TableSession& _session;
            const MatchLog& _log;
        };

        /// A table with a log, an observer and one person at `seat`.
        struct ObservedTable {
            Table table;
            MatchLog log;
            RecordingObserver observer{table.session, log};

            void Start(const SeatSetup& seats, uint32_t seed = kSeed) {
                table.session.SetLogSink(&log);
                table.session.SetMoveObserver(&observer);
                ASSERT_NO_FATAL_FAILURE(table.Start(seats, seed));
            }
        };

    }  // namespace

    TEST(TableSessionTest, TheObserverGetsTheViewOfTheActorAsItWasBeforeAnAcceptedPersonAction) {
        ObservedTable observed;
        const Seat east = EastOf(kSeed);
        ASSERT_NO_FATAL_FAILURE(observed.Start(PersonAt(east)));
        Table& table = observed.table;
        const TableView expected = MakeTableView(table.match.Hand(), east);
        const HandAction action = FirstLegal(expected.legal);
        ASSERT_EQ(action.kind, ActionKind::Discard);
        const size_t concealed = expected.own.concealed.size();

        ASSERT_TRUE(table.session.PerformPerson(action).has_value());

        ASSERT_EQ(observed.observer.records.size(), 1u);
        const RecordingObserver::Record& record = observed.observer.records.front();
        EXPECT_EQ(record.action, action);
        EXPECT_EQ(record.before.seat, east);
        EXPECT_TRUE(Has(record.before.legal, action));
        EXPECT_EQ(record.before.own.concealed.size(), concealed);
        EXPECT_EQ(record.before.own.concealed, expected.own.concealed);
        EXPECT_LT(table.match.Hand().GetHand(east).concealed.size(), concealed);
        EXPECT_EQ(record.context.startCount, table.session.StartCount());
        EXPECT_EQ(record.context.handsPlayed, table.match.HandsPlayed());
        EXPECT_EQ(record.context.historySize, table.match.History().size());
        EXPECT_EQ(record.context.personCount, 1);
        // Told after the version moved and the log line went out.
        EXPECT_EQ(record.version, table.session.Version());
        ASSERT_EQ(record.logged, observed.log.Events().size());
        EXPECT_EQ(observed.log.Events().back().kind, MatchLogKind::Action);
        EXPECT_EQ(observed.log.Events().back().action, action);
    }

    TEST(TableSessionTest, TheObserverIsToldOfNothingBesidesAnAcceptedPersonAction) {
        ObservedTable observed;
        const Seat east = EastOf(kSeed);
        ASSERT_NO_FATAL_FAILURE(observed.Start(PersonAt(NextSeat(east))));
        Table& table = observed.table;
        RecordingObserver& observer = observed.observer;

        ASSERT_TRUE(table.session.StepComputer().has_value());
        table.session.RunComputers();
        ASSERT_TRUE(table.session.ActorIsPerson());
        EXPECT_FALSE(table.session.PerformPerson(HandAction::MakePass()).has_value());
        const Tile missing = TileNotHeldBy(table.match.Hand().GetHand(table.session.Actor()));
        EXPECT_FALSE(table.session.PerformPerson(HandAction::MakeDiscard(missing)).has_value());
        table.session.Reveal();
        EXPECT_TRUE(observer.records.empty());

        ObservedTable computers;
        ASSERT_NO_FATAL_FAILURE(computers.Start(kAllComputers));
        computers.table.session.RunComputers();
        ASSERT_TRUE(computers.table.session.NextHand().has_value());
        EXPECT_TRUE(computers.observer.records.empty());
        ObservedTable resumed;
        resumed.table.session.SetMoveObserver(&resumed.observer);
        ASSERT_TRUE(resumed.table.session.ResumeMatch(computers.log.Events(), kAllComputers, kDefaultLevel).has_value());
        EXPECT_TRUE(resumed.observer.records.empty());

        const HandAction action = FirstLegal(MakeTableView(table.match.Hand(), table.session.Actor()).legal);
        ASSERT_TRUE(table.session.PerformPerson(action).has_value());
        EXPECT_EQ(observer.records.size(), 1u);
    }

    TEST(TableSessionTest, ASessionWithNoObserverHasTheVersionAndTheLogItHadBefore) {
        ObservedTable with;
        ObservedTable without;
        without.table.session.SetLogSink(&without.log);
        const Seat east = EastOf(kSeed);
        ASSERT_NO_FATAL_FAILURE(with.Start(PersonAt(east)));
        ASSERT_NO_FATAL_FAILURE(without.table.Start(PersonAt(east)));
        const HandAction action = FirstLegal(MakeTableView(with.table.match.Hand(), east).legal);

        ASSERT_TRUE(with.table.session.PerformPerson(action).has_value());
        ASSERT_TRUE(without.table.session.PerformPerson(action).has_value());

        EXPECT_EQ(with.table.session.Version(), without.table.session.Version());
        EXPECT_EQ(State(with.table), State(without.table));
        EXPECT_EQ(with.log.Events().size(), without.log.Events().size());
        with.table.session.SetMoveObserver(nullptr);
        with.table.session.RunComputers();
        ASSERT_TRUE(with.table.session.ActorIsPerson()) << "the computers stop where the person must act";
        const HandAction next = FirstLegal(MakeTableView(with.table.match.Hand(), with.table.session.Actor()).legal);
        ASSERT_TRUE(with.table.session.PerformPerson(next).has_value());
        EXPECT_EQ(with.observer.records.size(), 1u);
    }

    // ----- remote mode: a table that is shown, not played -----

    namespace {

        /// A session in remote mode over the display copy of a started match, seat `viewer` face up and `actor` waited for.
        struct RemoteTable {
            Table source;
            Match match;
            TableSession session{match};
            SeatNames names;

            void Show(Seat viewer, Seat actor, bool newTable, const SeatSetup& seats = kAllPeople) {
                match.ShowRemote(source.match.GetSettings(), MatchPhase::InHand, source.match.HandsPlayed(), source.match.East(), source.match.Scores(),
                                 HandModel::ForDisplay(source.match.Hand().Capture()));
                names = {String("Ann"), String("Bob"), String("Cy"), String("Di")};
                session.ShowRemote(seats, UniformLevels(ComputerLevel::Easy), names, viewer, actor, newTable);
            }
        };

    }  // namespace

    TEST(TableSessionTest, ShowRemoteSetsWhatAClientKnowsAndBumpsTheVersion) {
        RemoteTable remote;
        ASSERT_NO_FATAL_FAILURE(remote.source.Start(kAllComputers));
        const Seat waited = remote.source.match.Hand().CurrentSeat();
        const uint64_t version = remote.session.Version();

        remote.Show(kSeat2, waited, true);

        EXPECT_TRUE(remote.session.IsRemote());
        EXPECT_GT(remote.session.Version(), version);
        EXPECT_EQ(remote.session.StartCount(), 1U);
        EXPECT_EQ(remote.session.Viewer(), kSeat2);
        EXPECT_EQ(remote.session.Seats(), kAllPeople);
        EXPECT_EQ(remote.session.LevelOf(kSeat1), ComputerLevel::Easy);
        EXPECT_EQ(remote.session.NameOf(kSeat1), "Bob");
        EXPECT_TRUE(remote.session.NameOf(kNoSeat).empty());
        EXPECT_EQ(remote.session.GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(remote.session.Actor(), waited);
        EXPECT_TRUE(remote.session.ActorIsPerson());
        EXPECT_FALSE(remote.session.HandoffPending());

        // Another view of the same table: the version moves, the start count does not.
        const uint64_t shown = remote.session.Version();
        remote.Show(kSeat2, waited, false);
        EXPECT_GT(remote.session.Version(), shown);
        EXPECT_EQ(remote.session.StartCount(), 1U);
        remote.Show(kSeat2, waited, true);
        EXPECT_EQ(remote.session.StartCount(), 2U);
    }

    TEST(TableSessionTest, ARemoteSessionPlaysNothingAndReportsNothing) {
        RemoteTable remote;
        ASSERT_NO_FATAL_FAILURE(remote.source.Start(kAllComputers));
        const Seat waited = remote.source.match.Hand().CurrentSeat();
        MatchLog log;
        remote.session.SetLogSink(&log);
        remote.Show(kSeat2, waited, true, kTwoPeople);
        const uint64_t version = remote.session.Version();
        const uint64_t starts = remote.session.StartCount();
        const String hand = Snapshot(remote.match.Hand());
        // A job begun before the mode: stale.
        Table other;
        ASSERT_NO_FATAL_FAILURE(other.Start(kAllComputers));
        const Optional<ComputerStepJob> job = other.session.BeginComputerStep();
        ASSERT_TRUE(job.has_value());

        const StepResult step = remote.session.StepComputer();
        ASSERT_FALSE(step.has_value());
        EXPECT_EQ(step.error(), HandError::WrongPhase);
        EXPECT_FALSE(remote.session.BeginComputerStep().has_value());
        EXPECT_FALSE(remote.session.FinishComputerStep(*job).has_value());
        EXPECT_EQ(remote.session.RunComputers(), 0);
        const HandStatus acted = remote.session.PerformPerson(HandAction::MakePass());
        ASSERT_FALSE(acted.has_value());
        EXPECT_EQ(acted.error(), HandError::NotYourTurn);
        const auto next = remote.session.NextHand();
        ASSERT_FALSE(next.has_value());
        EXPECT_EQ(next.error(), MatchError::NotInHand);
        remote.session.Reveal();

        EXPECT_EQ(remote.session.Version(), version);
        EXPECT_EQ(remote.session.StartCount(), starts);
        EXPECT_EQ(remote.session.Viewer(), kSeat2);
        EXPECT_EQ(Snapshot(remote.match.Hand()), hand);
        EXPECT_TRUE(log.Events().empty());
        EXPECT_FALSE(remote.session.HandoffPending());
        EXPECT_EQ(remote.session.GetPhase(), SessionPhase::Playing);
    }

    TEST(TableSessionTest, ARemoteSessionFollowsTheMatchPhaseAndAnActorOnlyWhilePlaying) {
        RemoteTable remote;
        ASSERT_NO_FATAL_FAILURE(remote.source.Start(kAllComputers));
        MahjongRng rng(kSeed);
        for (int step = 0; remote.source.match.Hand().GetPhase() != Phase::Finished; ++step) {
            ASSERT_LT(step, kActionLimitPerMatch) << "the hand does not end";
            const Seat actor = NextActor(remote.source.match.Hand(), rng);
            ASSERT_TRUE(remote.source.match.Hand().Apply(actor, Choose(remote.source.match.Hand().LegalActions(actor), Mode::SeekWin, rng)).has_value());
        }

        remote.Show(kSeat0, kSeat1, true);

        EXPECT_EQ(remote.session.GetPhase(), SessionPhase::HandOver);
        EXPECT_EQ(remote.session.Actor(), kNoSeat);
        EXPECT_FALSE(remote.session.ActorIsPerson());
        const HandStatus acted = remote.session.PerformPerson(HandAction::MakePass());
        ASSERT_FALSE(acted.has_value());
        EXPECT_EQ(acted.error(), HandError::WrongPhase);
    }

    TEST(TableSessionTest, AStartLeavesRemoteMode) {
        RemoteTable remote;
        ASSERT_NO_FATAL_FAILURE(remote.source.Start(kAllComputers));
        remote.Show(kSeat2, kSeat0, true);
        const uint64_t version = remote.session.Version();
        const Seat east = EastOf(kSeed);

        MahjongSettings bad;
        bad.handsPerMatch = 3;
        EXPECT_FALSE(remote.session.StartMatch(bad, kSeed, PersonAt(east)).has_value());
        EXPECT_TRUE(remote.session.IsRemote());
        EXPECT_EQ(remote.session.Version(), version);

        ASSERT_TRUE(remote.session.StartMatch(MahjongSettings{}, kSeed, PersonAt(east)).has_value());

        EXPECT_FALSE(remote.session.IsRemote());
        EXPECT_FALSE(remote.match.IsRemote());
        EXPECT_GT(remote.session.Version(), version);
        EXPECT_TRUE(remote.session.NameOf(kSeat1).empty());
        EXPECT_EQ(remote.session.Viewer(), east);
        EXPECT_EQ(remote.session.Actor(), remote.match.Hand().CurrentSeat());
        EXPECT_EQ(remote.session.RunComputers(), 0);
        EXPECT_TRUE(remote.session.PerformPerson(FirstLegal(MakeTableView(remote.match.Hand(), east).legal)).has_value());
    }

}  // namespace BECore::Mahjong::Tests
