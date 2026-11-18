#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Table/HandReview.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/OldLogSupport.h>

/** The review of a hand (`Table/HandReview.h`) over logs made by a session. Pure logic: no engine services. */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 41;
        constexpr SeatSetup kTwoPeople{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};
        /// Seeds a search for a match with a pass in a claim window and a kong tries before it gives up.
        constexpr uint32_t kSeedsToTry = 40;
        /// The hands settled before a log of three hands stops (the third is left at its end).
        constexpr int kSettledBeforeThirdHand = 2;
        constexpr int kSettledBeforeFourthHand = 3;
        constexpr int kLiveTilesOfADrawnHand = 6;
        /// Every `kSeekEvery`th decision of the person builds sets, the others are random: a match holds claims, passes and kongs.
        constexpr int kSeekEvery = 3;
        constexpr int kNoStop = -1;
        constexpr size_t kQuietHandTiles = 13;
        constexpr const char* kEastTwin = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Wd";

        /// Everything of a view as text, so two views are equal exactly when their texts are.
        String Describe(const TableView& view) {
            String text = Format("seat {} phase {} current {} pending {} winds {}/{} live {}", view.seat, static_cast<int>(view.phase), view.currentSeat, static_cast<int>(view.pendingTile.Id()),
                                 static_cast<int>(view.seatWind), static_cast<int>(view.roundWind), view.liveCount);
            const auto addHand = [&text](const PlayerHand& hand) {
                text += " [";
                for (const Tile tile : hand.concealed) {
                    AppendFormat(text, " {}", static_cast<int>(tile.Id()));
                }
                text += " ] melds";
                for (const Meld& meld : hand.melds) {
                    AppendFormat(text, " {}/{}/{}/{}/{}/{}", static_cast<int>(meld.kind), meld.concealed, static_cast<int>(meld.first.Id()), meld.from, meld.fromDiscard,
                                 static_cast<int>(meld.claimed.Id()));
                }
                AppendFormat(text, " bonus {} calling {}/{}/{}", hand.bonus.size(), hand.callingDeclared, hand.callingAtDiscardCount, hand.discardCount);
            };
            text += " own";
            addHand(view.own);
            for (const PublicSeat& seat : view.seats) {
                text += " | open";
                for (const Meld& meld : seat.openMelds) {
                    AppendFormat(text, " {}/{}/{}/{}", static_cast<int>(meld.kind), static_cast<int>(meld.first.Id()), meld.from, static_cast<int>(meld.claimed.Id()));
                }
                AppendFormat(text, " cK {} bonus {}/{} discards {} calling {} kinds", seat.concealedKongs, seat.bonus.size(), seat.bonusCount, seat.discardCount, seat.callingDeclared);
                for (size_t kind = 0; kind < seat.discardedKinds.size(); ++kind) {
                    AppendFormat(text, " {}:{}", seat.discardedKinds[kind], seat.passedKinds[kind]);
                }
            }
            text += " visible";
            for (const int count : view.visible) {
                AppendFormat(text, " {}", count);
            }
            text += " legal";
            for (const HandAction& action : view.legal) {
                AppendFormat(text, " {}/{}/{}/{}/{}", static_cast<int>(action.kind), static_cast<int>(action.tile.Id()), action.declareCalling, static_cast<int>(action.claim),
                             static_cast<int>(action.chowFirst.Id()));
            }
            return text;
        }

        /// The move observer of a live session: keeps what the people were told and feeds a ledger like the game's.
        class Witness final : public IPersonMoveObserver {
        public:
            struct Record {
                TableView before;
                HandAction action;
            };

            Witness() {
                ledger.SetEnabled(true);
            }

            void OnPersonMove(const TableView& before, const HandAction& action, const MoveContext& context) override {
                records.push_back({before, action});
                ledger.OnPersonMove(before, action, context);
            }

            Vector<Record> records;
            CoachLedger ledger;
        };

        struct PlaySpec {
            uint32_t seed = kSeed;
            SeatSetup seats = kLogPersonFirst;
            /// Hands settled by `NextHand` before the log stops at the end of the next one (`kNoStop`: the match is played out).
            int settle = kNoStop;
            Optional<FixedStart> state;
        };

        struct Played {
            Vector<MatchLogEvent> events;
            Witness witness;
            SessionPhase phase = SessionPhase::Playing;
        };

        bool IsKong(const HandAction& action) {
            return action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Kong);
        }

        /// The people choose by the rule of the test: a kong when one is listed, now and then another set, else anything legal. A match
        /// of it holds the passes and kongs the advice has a view on.
        HandAction PersonChooses(const TableView& view, MahjongRng& rng, int& count) {
            for (const HandAction& action : view.legal) {
                if (IsKong(action)) {
                    return action;
                }
            }
            return ++count % kSeekEvery == 0 ? Choose(view.legal, Mode::SeekWin, rng) : PickRandom(view.legal, rng);
        }

        void Play(const PlaySpec& spec, Played& played) {
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            session.SetMoveObserver(&played.witness);
            ASSERT_TRUE((spec.state ? session.StartMatch(settings, spec.seed, spec.seats, UniformLevels(kDefaultLevel), *spec.state)
                                    : session.StartMatch(settings, spec.seed, spec.seats, UniformLevels(kDefaultLevel)))
                            .has_value());
            MahjongRng rng(spec.seed);
            int count = 0;
            int settled = 0;
            for (int steps = 0; session.GetPhase() != SessionPhase::MatchOver && steps < kLogStepLimit; ++steps) {
                if (session.GetPhase() == SessionPhase::HandOver) {
                    if (spec.settle != kNoStop && settled >= spec.settle) {
                        break;
                    }
                    ASSERT_TRUE(session.NextHand().has_value());
                    ++settled;
                    continue;
                }
                session.RunComputers();
                if (session.GetPhase() == SessionPhase::Playing && session.ActorIsPerson()) {
                    ASSERT_TRUE(session.PerformPerson(PersonChooses(MakeTableView(match.Hand(), session.Actor()), rng, count)).has_value());
                }
            }
            played.events = log.Events();
            played.phase = session.GetPhase();
        }

        std::expected<HandReview, ReplayError> Review(const Vector<MatchLogEvent>& events, Optional<int> ordinal = std::nullopt) {
            return BuildHandReview(events, ordinal);
        }

        /// The indexes of the actions of the people in `events`.
        Vector<size_t> PersonActions(const Vector<MatchLogEvent>& events) {
            Vector<size_t> indexes;
            for (size_t index = 0; index < events.size(); ++index) {
                if (events[index].kind == MatchLogKind::Action && events[index].by == SeatKind::Person) {
                    indexes.push_back(index);
                }
            }
            return indexes;
        }

        Vector<size_t> SettlementsOf(const Vector<MatchLogEvent>& events) {
            Vector<size_t> indexes;
            for (size_t index = 0; index < events.size(); ++index) {
                if (events[index].kind == MatchLogKind::Settlement) {
                    indexes.push_back(index);
                }
            }
            return indexes;
        }

        /// The decisions of `review` as `seat taken` texts, for a comparison that does not depend on event indexes.
        String Summary(const HandReview& review) {
            String text;
            for (const ReviewedDecision& decision : review.decisions) {
                AppendFormat(text, "{}:{}/{}/{} {}|", decision.seat, static_cast<int>(decision.taken.kind), static_cast<int>(decision.taken.tile.Id()), decision.taken.declareCalling,
                             Describe(decision.before));
            }
            return text;
        }

    }  // namespace

    namespace {

        /// What the decisions of a match went through.
        struct Seen {
            bool pass = false;
            bool kong = false;
        };

        /// The review of every hand of `played` against the log's own actions and against what the live observer was told: the same
        /// decisions in order, on the same views, with the advice of those views; its tallies add up to the ledger's.
        void ExpectReviewsAreWhatTheTableShowed(const Played& played, Seen& seen) {
            const Vector<MatchLogEvent>& events = played.events;
            const Vector<size_t> expected = PersonActions(events);
            ASSERT_EQ(expected.size(), played.witness.records.size());
            const int hands = static_cast<int>(SettlementsOf(events).size()) + (played.phase == SessionPhase::HandOver ? 1 : 0);
            size_t at = 0;
            CoachTally tally;
            for (int hand = 0; hand < hands; ++hand) {
                const std::expected<HandReview, ReplayError> review = Review(events, hand);
                ASSERT_TRUE(review.has_value()) << "hand " << hand << ": event " << review.error().index;
                EXPECT_EQ(review->handOrdinal, hand);
                for (const ReviewedDecision& decision : review->decisions) {
                    ASSERT_LT(at, expected.size());
                    const MatchLogEvent& event = events[expected[at]];
                    const Witness::Record& live = played.witness.records[at];
                    EXPECT_EQ(decision.eventIndex, expected[at]);
                    EXPECT_EQ(decision.seat, event.seat);
                    EXPECT_EQ(decision.taken, event.action);
                    EXPECT_EQ(decision.taken, live.action);
                    EXPECT_EQ(Describe(decision.before), Describe(live.before)) << "decision " << at;
                    ASSERT_TRUE(decision.explained.has_value());
                    EXPECT_EQ(decision.explained->Action(), AdviceFor(decision.before));
                    EXPECT_EQ(decision.note, JudgeMove(live.before, live.action));
                    seen.pass = seen.pass || (decision.before.phase == Phase::Claim && decision.taken.kind == ActionKind::Pass);
                    seen.kong = seen.kong || IsKong(decision.taken);
                    ++at;
                }
                tally.agreed += review->tally.agreed;
                tally.moves += review->tally.moves;
            }
            EXPECT_EQ(at, expected.size()) << "every decision is in the review of some hand";
            EXPECT_EQ(tally, played.witness.ledger.MatchTally()) << "the tally counts as the coach's ledger does";
            EXPECT_GT(tally.moves, 0);
        }

    }  // namespace

    TEST(HandReviewTest, TheDecisionsAreTheActionsOfThePeopleOfTheHandAndEachHasTheViewAndTheAdviceOfTheLiveTable) {
        Seen seen;
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToTry && !seen.pass; ++seed) {
            Played played;
            PlaySpec spec;
            spec.seed = seed;
            spec.settle = kSettledBeforeFourthHand;
            ASSERT_NO_FATAL_FAILURE(Play(spec, played));
            ASSERT_NO_FATAL_FAILURE(ExpectReviewsAreWhatTheTableShowed(played, seen)) << "seed " << seed;
        }
        EXPECT_TRUE(seen.pass) << "no match had a pass in a claim window";
    }

    TEST(HandReviewTest, AKongOfThePersonIsReviewedOnTheViewThatOfferedIt) {
        FixedWallSpec fixed;
        fixed.hands[kSeat0] = "1p 1p 1p 1p 4p 7p 1s 4s 7s 1m 4m 7m Sw";
        fixed.hands[kSeat1] = kQuiet1;
        fixed.hands[kSeat2] = kQuiet2;
        fixed.hands[kSeat3] = kQuiet3;
        FixedStart position;
        position.deal = MakeFixedDeal(fixed);
        PlaySpec spec;
        spec.settle = 0;
        spec.state = position;
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play(spec, played));
        ASSERT_EQ(played.phase, SessionPhase::HandOver);
        Seen seen;
        ASSERT_NO_FATAL_FAILURE(ExpectReviewsAreWhatTheTableShowed(played, seen));
        EXPECT_TRUE(seen.kong);
    }

    TEST(HandReviewTest, ANoteIsMadeExactlyForAMoveThatDiffersFromTheAdvice) {
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play({}, played));
        const std::expected<HandReview, ReplayError> review = Review(played.events, 0);
        ASSERT_TRUE(review.has_value());
        ASSERT_FALSE(review->decisions.empty());
        int differing = 0;
        for (const ReviewedDecision& decision : review->decisions) {
            const bool judged = CanJudge(decision.before, decision.taken);
            EXPECT_TRUE(judged) << "a move the session accepted is listed";
            differing += decision.note.has_value() ? 1 : 0;
            if (decision.note.has_value()) {
                EXPECT_NE(decision.note->advised, decision.taken);
                EXPECT_EQ(decision.note->advised, decision.explained->Action());
            }
        }
        EXPECT_EQ(review->tally.moves, static_cast<int>(review->decisions.size()));
        EXPECT_EQ(review->tally.agreed, review->tally.moves - differing);
    }

    TEST(HandReviewTest, TheLastHandIsReviewedWhenNoOrdinalIsGivenFinishedOrNot) {
        PlaySpec spec;
        spec.settle = kSettledBeforeThirdHand;
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play(spec, played));
        ASSERT_EQ(played.phase, SessionPhase::HandOver) << "the third hand is over and not settled yet";
        const Vector<size_t> settlements = SettlementsOf(played.events);
        ASSERT_EQ(settlements.size(), static_cast<size_t>(kSettledBeforeThirdHand));

        const std::expected<HandReview, ReplayError> last = Review(played.events);
        ASSERT_TRUE(last.has_value());
        EXPECT_EQ(last->handOrdinal, kSettledBeforeThirdHand);
        ASSERT_FALSE(last->decisions.empty());
        EXPECT_GT(last->decisions.front().eventIndex, settlements.back());
    }

    TEST(HandReviewTest, ThePlayedOutMatchGivesItsLastSettledHandWhenNoOrdinalIsGiven) {
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play({}, played));
        ASSERT_EQ(played.events.back().kind, MatchLogKind::End);
        const int hands = static_cast<int>(SettlementsOf(played.events).size());
        const std::expected<HandReview, ReplayError> last = Review(played.events);
        const std::expected<HandReview, ReplayError> named = Review(played.events, hands - 1);
        ASSERT_TRUE(last.has_value());
        ASSERT_TRUE(named.has_value());
        EXPECT_EQ(last->handOrdinal, hands - 1);
        EXPECT_EQ(Summary(*last), Summary(*named));
    }

    TEST(HandReviewTest, TheOrdinalPicksTheHandAndOnlyItsDecisions) {
        PlaySpec spec;
        spec.settle = kSettledBeforeThirdHand;
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play(spec, played));
        const Vector<size_t> settlements = SettlementsOf(played.events);
        ASSERT_EQ(settlements.size(), static_cast<size_t>(kSettledBeforeThirdHand));
        const Vector<size_t> bounds{0, settlements[0], settlements[1], played.events.size()};

        size_t total = 0;
        for (int hand = 0; hand <= kSettledBeforeThirdHand; ++hand) {
            const std::expected<HandReview, ReplayError> review = Review(played.events, hand);
            ASSERT_TRUE(review.has_value());
            EXPECT_EQ(review->handOrdinal, hand);
            EXPECT_FALSE(review->decisions.empty()) << "hand " << hand;
            for (const ReviewedDecision& decision : review->decisions) {
                EXPECT_GT(decision.eventIndex, bounds[static_cast<size_t>(hand)]) << "hand " << hand;
                EXPECT_LT(decision.eventIndex, bounds[static_cast<size_t>(hand) + 1]) << "hand " << hand;
            }
            total += review->decisions.size();
        }
        EXPECT_EQ(total, PersonActions(played.events).size());

        const std::expected<HandReview, ReplayError> beyond = Review(played.events, kSettledBeforeThirdHand + 1);
        ASSERT_TRUE(beyond.has_value());
        EXPECT_TRUE(beyond->decisions.empty()) << "a hand the log does not hold has nothing to review";
        const std::expected<HandReview, ReplayError> before = Review(played.events, -1);
        ASSERT_TRUE(before.has_value());
        EXPECT_TRUE(before->decisions.empty());
    }

    TEST(HandReviewTest, ADrawnHandIsReviewedLikeAnyOther) {
        FixedWallSpec fixed;
        fixed.hands[kSeat0] = kEastTwin;
        fixed.hands[kSeat1] = kQuiet1;
        fixed.hands[kSeat2] = kQuiet2;
        fixed.hands[kSeat3] = kQuiet3;
        fixed.liveAfterDeal = kLiveTilesOfADrawnHand;
        FixedStart position;
        position.deal = MakeFixedDeal(fixed);
        PlaySpec spec;
        spec.settle = 1;
        spec.state = position;
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play(spec, played));
        const Vector<size_t> settlements = SettlementsOf(played.events);
        ASSERT_FALSE(settlements.empty());
        ASSERT_EQ(played.events[settlements.front()].settlement.kind, ResultKind::Drawn) << "the position cannot be won in so few draws";

        const std::expected<HandReview, ReplayError> review = Review(played.events, 0);
        ASSERT_TRUE(review.has_value());
        EXPECT_FALSE(review->decisions.empty());
        for (const ReviewedDecision& decision : review->decisions) {
            EXPECT_LT(decision.eventIndex, settlements.front());
        }
        const std::expected<HandReview, ReplayError> replayed = Review(played.events, 1);
        ASSERT_TRUE(replayed.has_value());
        EXPECT_FALSE(replayed->decisions.empty()) << "the replayed drawn hand is a hand of its own";
        for (const ReviewedDecision& decision : replayed->decisions) {
            EXPECT_GT(decision.eventIndex, settlements.front());
        }
    }

    TEST(HandReviewTest, ADecisionOfASettledWindowInAnOldLogIsSkipped) {
        for (uint32_t seed = kSeed; seed < kSeed + kSeedsToTry; ++seed) {
            PlaySpec spec;
            spec.seed = seed;
            spec.settle = kSettledBeforeThirdHand;
            Played played;
            ASSERT_NO_FATAL_FAILURE(Play(spec, played));
            Vector<MatchLogEvent> old;
            if (WithOldWindowDecisions(played.events, old, SeatKind::Person) == 0) {
                continue;
            }
            ASSERT_GT(old.size(), played.events.size());
            for (int hand = 0; hand <= kSettledBeforeThirdHand; ++hand) {
                const std::expected<HandReview, ReplayError> now = Review(played.events, hand);
                const std::expected<HandReview, ReplayError> then = Review(old, hand);
                ASSERT_TRUE(now.has_value());
                ASSERT_TRUE(then.has_value()) << "event " << then.error().index;
                EXPECT_EQ(Summary(*then), Summary(*now)) << "seed " << seed << " hand " << hand;
                EXPECT_EQ(then->tally, now->tally);
            }
            return;
        }
        FAIL() << "no match of " << kSeedsToTry << " seeds had a window settled early";
    }

    namespace {

        /// A hand on a position: East is a person, seat 2 is a person, seats 1 and 3 are computers that discard what they draw. Five
        /// actions; the hidden hands of seats 1 and 3 and the tail of the wall are the parameters.
        Vector<MatchLogEvent> TwoPeopleLog(const char* seat1, const char* seat3) {
            FixedWallSpec fixed;
            fixed.hands[kSeat0] = kEastTwin;
            fixed.hands[kSeat1] = seat1;
            fixed.hands[kSeat2] = kQuiet2;
            fixed.hands[kSeat3] = seat3;
            fixed.live = "Rd Rd Rd Rd 9m";
            MatchLogEvent start;
            start.kind = MatchLogKind::Start;
            start.seed = kSeed;
            start.seats = kTwoPeople;
            FixedStart position;
            position.deal = MakeFixedDeal(fixed);
            start.state = position;
            Vector<MatchLogEvent> events{start};
            const auto act = [&events](Seat seat, SeatKind by, const char* tile) {
                MatchLogEvent action;
                action.kind = MatchLogKind::Action;
                action.seat = seat;
                action.by = by;
                action.action = HandAction::MakeDiscard(T(tile));
                events.push_back(action);
            };
            act(kSeat0, SeatKind::Person, "Rd");
            act(kSeat1, SeatKind::Computer, "Rd");
            act(kSeat2, SeatKind::Person, "Rd");
            act(kSeat3, SeatKind::Computer, "Rd");
            act(kSeat0, SeatKind::Person, "9m");
            return events;
        }

    }  // namespace

    TEST(HandReviewTest, WithTwoPeopleEachSeatsDecisionsAreOnItsOwnViewAndHiddenTilesChangeNothing) {
        const Vector<MatchLogEvent> twin = TwoPeopleLog(kQuiet1, kQuiet3);
        const Vector<MatchLogEvent> other = TwoPeopleLog(kQuiet3, kQuiet1);
        ASSERT_FALSE(twin.front().state->deal.hands[kSeat1] == other.front().state->deal.hands[kSeat1]) << "the twins differ in hidden hands";

        const std::expected<HandReview, ReplayError> first = Review(twin);
        const std::expected<HandReview, ReplayError> second = Review(other);
        ASSERT_TRUE(first.has_value()) << "event " << first.error().index << " " << Name(first.error().problem);
        ASSERT_TRUE(second.has_value()) << "event " << second.error().index << " " << Name(second.error().problem);
        ASSERT_EQ(first->decisions.size(), 3u) << "seat 0, seat 2, seat 0 again; no computer's action";
        const Array<Seat, 3> seats{kSeat0, kSeat2, kSeat0};
        for (size_t at = 0; at < first->decisions.size(); ++at) {
            const ReviewedDecision& decision = first->decisions[at];
            EXPECT_EQ(decision.seat, seats[at]);
            EXPECT_EQ(decision.before.seat, seats[at]) << "the view is the actor's own";
            EXPECT_EQ(Describe(decision.before), Describe(second->decisions[at].before)) << "decision " << at << ": no peeking at the hidden hands";
            EXPECT_EQ(decision.taken, second->decisions[at].taken);
        }
        const Vector<Tile>& drawn = first->decisions[1].before.own.concealed;
        EXPECT_EQ(drawn.size(), kQuietHandTiles + 1) << "seat 2 holds its tiles and the one it drew";
        const Vector<Tile> quiet = *ParseTiles(kQuiet2);
        for (const Tile tile : quiet) {
            EXPECT_NE(eastl::find(drawn.begin(), drawn.end(), tile), drawn.end()) << static_cast<int>(tile.Id());
        }
    }

    TEST(HandReviewTest, AMatchWatchedByComputersHasAnEmptyReviewAndLogsWithoutHandAndEndEventsReviewAlike) {
        PlaySpec watched;
        watched.seats = kLogAllComputers;
        Played computers;
        ASSERT_NO_FATAL_FAILURE(Play(watched, computers));
        const std::expected<HandReview, ReplayError> empty = Review(computers.events);
        ASSERT_TRUE(empty.has_value());
        EXPECT_TRUE(empty->decisions.empty());
        EXPECT_EQ(empty->tally, (CoachTally{}));

        Played played;
        ASSERT_NO_FATAL_FAILURE(Play({}, played));
        Vector<MatchLogEvent> bare;
        for (const MatchLogEvent& event : played.events) {
            if (event.kind != MatchLogKind::Hand && event.kind != MatchLogKind::End) {
                bare.push_back(event);
            }
        }
        ASSERT_LT(bare.size(), played.events.size());
        for (int hand = 0; hand < static_cast<int>(SettlementsOf(played.events).size()); ++hand) {
            const std::expected<HandReview, ReplayError> with = Review(played.events, hand);
            const std::expected<HandReview, ReplayError> without = Review(bare, hand);
            ASSERT_TRUE(with.has_value());
            ASSERT_TRUE(without.has_value());
            EXPECT_EQ(Summary(*without), Summary(*with)) << "hand " << hand;
        }
        const Vector<MatchLogEvent> justStarted{played.events.front()};
        const std::expected<HandReview, ReplayError> none = Review(justStarted);
        ASSERT_TRUE(none.has_value());
        EXPECT_TRUE(none->decisions.empty());
    }

    TEST(HandReviewTest, ALogThatDoesNotReplayReturnsItsError) {
        Played played;
        ASSERT_NO_FATAL_FAILURE(Play({}, played));

        Vector<MatchLogEvent> swapped = played.events;
        size_t action = 0;
        while (action < swapped.size() && swapped[action].kind != MatchLogKind::Action) {
            ++action;
        }
        ASSERT_LT(action, swapped.size());
        swapped[action].action = HandAction::MakeDeclareWin();
        std::expected<HandReview, ReplayError> review = Review(swapped);
        ASSERT_FALSE(review.has_value());
        EXPECT_EQ(review.error().index, action);
        EXPECT_EQ(review.error().problem, ReplayProblem::ActionRefused);

        Vector<MatchLogEvent> reseeded = played.events;
        reseeded.front().seed += 1;
        review = Review(reseeded, 0);
        ASSERT_FALSE(review.has_value());
        EXPECT_EQ(review.error().problem, ReplayProblem::HandMismatch);

        review = Review({});
        ASSERT_FALSE(review.has_value());
        EXPECT_EQ(review.error().problem, ReplayProblem::NoStart);
    }

}  // namespace BECore::Mahjong::Tests
