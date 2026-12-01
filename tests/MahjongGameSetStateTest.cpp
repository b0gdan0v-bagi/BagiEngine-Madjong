#include <Common/JsonEdit.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameControlFixture.h>
#include <tests/MatchLogTestSupport.h>

/** `set_state` of `MahjongGameControl`: a match started from a fixed deal or from a match log, and the bytes of the answers at a fixed position. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    // ----- set_state with a fixed deal -----

    namespace {

        constexpr uint32_t kSetStateSeed = 12;
        constexpr int kLastHandIndex = kFullMatchHands - 1;
        constexpr int kDealtHandsOfAFullMatch = kFullMatchHands;
        constexpr const char* kAllPeopleLetters = "PPPP";
        constexpr uint32_t kLogSeed = 41;
        constexpr int kHandsBeforeTheCut = 3;
        constexpr int kActionsIntoTheHand = 7;
        constexpr int kOlderFormatVersion = 5;

        /// A discard as `list_actions` writes it.
        String Discarding(const char* tile, bool declares) {
            return ActionText(HandAction::MakeDiscard(T(tile), declares));
        }

        /// Seat 1 has the pung of 5p from seat 0's discard and draws the fourth 5p; seat 3 waits on 5p (and 2p) and declares with its
        /// discard on the way. Every discard on the way is a tile nobody can claim, and the live tiles are the ones each seat draws.
        FixedDeal RobbingDeal() {
            FixedWallSpec spec;
            spec.hands[0] = "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw";
            spec.hands[1] = "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd";
            spec.hands[2] = "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww";
            spec.hands[3] = "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd";
            spec.live = "1s 9s Nw Gd 5p";
            return MakeFixedDeal(spec);
        }

        /// Seat 0 holds four pungs of honours and waits on Nw, which it draws after one round of discards of the others.
        FixedDeal LimitHandDeal() {
            FixedWallSpec spec;
            spec.hands[0] = "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw";
            spec.hands[1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m";
            spec.hands[2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m";
            spec.hands[3] = "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m";
            spec.live = "Gd Wd 1p 9s Nw";
            return MakeFixedDeal(spec);
        }

        /// The request of `options` (an object) with the `deal`.
        String DealRequest(const FixedDeal& deal, StringView options = "{}") {
            return JsonWith(options, "/deal", FixedDealText(deal));
        }

        class MahjongGameSetStateTest : public MahjongGameControlTest {
        protected:
            /// `set_state` that has to be accepted.
            void Set(StringView request) {
                const auto set = SetStateText(*control, request);
                ASSERT_TRUE(set.has_value()) << ErrorCodeOf(set.error()).c_str() << ": " << set.error().message.c_str() << " for " << String(request).c_str();
            }

            void PerformAll(std::initializer_list<String> actions) {
                for (const String& action : actions) {
                    const ControlReply listed = Actions();
                    ASSERT_TRUE(IsListed(listed.View(), action)) << action.c_str() << " is not listed in " << String(listed.Text()).c_str();
                    Perform(action);
                }
            }

            /// Plays the local match, its people too (the first listed action), to the end of a hand.
            void PlayToHandOver() {
                TableSession& session = game->GetLocalSession();
                for (int step = 0; step < kActionLimitPerMatch && session.GetPhase() != SessionPhase::HandOver; ++step) {
                    session.RunComputers();
                    if (session.GetPhase() == SessionPhase::Playing) {
                        const Vector<HandAction> legal = game->GetLocalMatch().Hand().LegalActions(session.Actor());
                        ASSERT_FALSE(legal.empty());
                        ASSERT_TRUE(session.PerformPerson(legal.front()).has_value());
                    }
                }
                ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
            }

            /// The hand a seat holds as the match has it, for a comparison of two games.
            Vector<Tile> HandOf(const MahjongGame& other, Seat seat) const {
                return other.GetLocalMatch().Hand().GetHand(seat).concealed;
            }
        };

    }  // namespace

    TEST_F(MahjongGameSetStateTest, AFixedDealReachesARobbingWindowByTheActionsOfTheTable) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(RobbingDeal(), R"({"seats": "PPPP"})")));
        EXPECT_EQ(Phase(), "playing");
        EXPECT_EQ(IntMember(State().View(), "seat"), kSeat0);

        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("5p", false)}));
        EXPECT_EQ(TurnPhase(), "claim");
        ASSERT_NO_FATAL_FAILURE(PerformAll({ActionText(HandAction::MakeClaim(ClaimKind::Pung)), Discarding("Gd", false), Discarding("9s", false), Discarding("Nw", true), Discarding("Gd", false)}));
        EXPECT_EQ(IntMember(State().View(), "seat"), kSeat1);
        ASSERT_NO_FATAL_FAILURE(PerformAll({ActionText(HandAction::MakeUpgradeKong(T("5p")))}));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(Required(state, "turn"), "phase")), "rob_kong");
        EXPECT_EQ(IntMember(state, "seat"), kSeat3);
        const String mahjong = ActionText(HandAction::MakeClaim(ClaimKind::Mahjong));
        EXPECT_TRUE(IsListed(Actions().View(), mahjong));

        Perform(mahjong);
        const ControlReply overReply = State();
        const JsonView over = overReply.View();
        EXPECT_EQ(Str(Required(over, "phase")), "hand_over");
        const JsonView result = Required(over, "result");
        EXPECT_EQ(Str(Required(result, "kind")), "win");
        EXPECT_EQ(IntMember(result, "winner"), kSeat3);
        EXPECT_EQ(Str(Required(result, "source")), "robbed_kong");
    }

    TEST_F(MahjongGameSetStateTest, ALimitHandIsScoredAtTheLimitOfTheCall) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), R"({"seats": "PPPP", "settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "hand_over");
        const JsonView breakdown = Required(ItemAt(Required(Required(state, "result"), "seats"), 0), "breakdown");
        EXPECT_EQ(Str(Required(breakdown, "limitHand")), "HonoursOnly");
        EXPECT_EQ(IntMember(breakdown, "score"), 300);
    }

    TEST_F(MahjongGameSetStateTest, TheLastHandOfAMatchEndsTheMatch) {
        const String handsPlayed = Format("{{\"seats\": \"{}\", \"handsPlayed\": {}}}", kAllPeopleLetters, kLastHandIndex);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), handsPlayed)));
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kLastHandIndex);
        EXPECT_EQ(Str(Required(State().View(), "roundWind")), "North");
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));
        EXPECT_EQ(Phase(), "hand_over");

        const ControlReply settled = Perform(NextHandText());
        EXPECT_EQ(Str(Required(settled.View(), "phase")), "match_over");
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kDealtHandsOfAFullMatch);
        EXPECT_TRUE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateTest, ThePositionIsWhatTheStateSays) {
        const FixedStart position = MakeSamplePosition(2, 5);
        const String request =
            JsonWith(DealRequest(position.deal, R"({"seats": "PCCC", "levels": [1, 2, 3, 4], "scores": [250, 120, -40, 900], "handsPlayed": 5})"), "/settings", R"({"flowers": false})");
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const uint64_t version = control->GetStateVersion();
        const uint64_t starts = game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Set(request));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "playing");
        EXPECT_EQ(IntMember(state, "handsPlayed"), 5);
        EXPECT_EQ(Str(Required(state, "roundWind")), "South");
        EXPECT_EQ(IntMember(state, "east"), 2);
        EXPECT_EQ(IntMember(state, "seat"), kSeat0);
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{1, 2, 3, 4}));
        const Vector<int> scores = {250, 120, -40, 900};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(IntMember(ItemAt(Required(state, "seats"), static_cast<size_t>(seat)), "score"), scores[seat]);
        }
        EXPECT_GT(control->GetStateVersion(), version);
        EXPECT_GT(game->GetLocalSession().StartCount(), starts);
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "kept for the next match, as after a reset";
        EXPECT_EQ(LevelNumber(game->GetLevels()[3]), 4);
    }

    TEST_F(MahjongGameSetStateTest, TheComputersRunToThePerson) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition(2).deal, R"({"seats": "PCCC"})")));
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(IntMember(state, "east"), 2);
        EXPECT_EQ(IntMember(state, "seat"), kSeat0);
        EXPECT_TRUE(BoolMember(Required(state, "turn"), "yourTurn"));
        EXPECT_GT(Required(state, "discards").Size(), 0u) << "seats 2 and 3 have played";
        EXPECT_FALSE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateTest, TheFirstSetStateStartsTheMatchAndClosesTheSetup) {
        EXPECT_EQ(CodeOf(StateText(*control)), "no_active_model");
        game->OpenSetup();
        game->OpenRules();
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition().deal, R"({"seats": "PCCC"})")));
        EXPECT_EQ(Phase(), "playing");
        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        const ControlReply actions = Actions();
        ASSERT_FALSE(IsEmptyList(actions.View()));
        Perform(ItemAt(actions.View(), 0).Raw());
    }

    TEST_F(MahjongGameSetStateTest, AnAcceptedSetStateClosesTheReviewOfTheHandBefore) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        ASSERT_NO_FATAL_FAILURE(PlayToHandOver());
        game->OpenReview();
        ASSERT_TRUE(game->IsReviewOpen());

        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition().deal, R"({"seats": "PCCC"})")));

        EXPECT_FALSE(game->IsReviewOpen());
    }

    TEST_F(MahjongGameSetStateTest, WhateverIsWrongChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC", "hands": 8, "level": 2})"));
        const String before = String(State().Text());
        const uint64_t starts = game->GetLocalSession().StartCount();
        const SeatSetup seats = game->GetSeats();
        const SeatLevels levels = game->GetLevels();
        const int handsPerMatch = game->GetSettings().handsPerMatch;

        const String eastNotASeat =
            JsonWith(DealRequest(MakeSamplePosition().deal, R"({"seats": "CCCC", "levels": [9, 9, 9, 9], "settings": {"handsPerMatch": 16, "limit": 100}})"), "/deal/east", "4");
        const String fifthCopy = JsonWith(DealRequest(MakeSamplePosition().deal, R"({"seats": "CCPC"})"), "/deal/live", "\"1p 1p 1p\"");
        const Vector<String> requests = {
            "[]",
            "{}",
            eastNotASeat,
            fifthCopy,
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": -1})"),
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": 8, "settings": {"handsPerMatch": 8}})"),
            DealRequest(MakeSamplePosition().deal, R"({"scores": [1, 2, 3]})"),
            DealRequest(MakeSamplePosition().deal, R"({"level": 3, "levels": [1, 2, 3, 4]})"),
            DealRequest(MakeSamplePosition().deal, R"({"settings": {"handsPerMatch": 10}})"),
            R"({"deal": {"hands": [[], [], [], []]}})",
            R"({"log": "", "deal": {}})",
        };
        for (const String& request : requests) {
            const auto set = SetStateText(*control, request);
            ASSERT_FALSE(set.has_value()) << request.c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params") << request.c_str();
            EXPECT_EQ(String(State().Text()), before) << request.c_str();
        }
        EXPECT_EQ(game->GetLocalSession().StartCount(), starts);
        EXPECT_EQ(game->GetSeats(), seats);
        EXPECT_EQ(game->GetLevels(), levels);
        EXPECT_EQ(game->GetSettings().handsPerMatch, handsPerMatch);
        EXPECT_EQ(game->GetSettings().limit, MahjongSettings().limit);
    }

    TEST_F(MahjongGameSetStateTest, TheSeedIsTheLastResetsUntilTheCallGivesOneAndTheNextHandsFollowIt) {
        const FixedDeal deal = MakeSamplePosition().deal;
        const auto nextHand = [&](MahjongGame& played) {
            played.GetLocalSession().RunComputers();
            EXPECT_EQ(played.GetLocalSession().GetPhase(), SessionPhase::HandOver);
            EXPECT_TRUE(played.GetLocalSession().NextHand().has_value());
        };
        const String given = Format("{{\"seats\": \"CCCC\", \"seed\": {}}}", kSetStateSeed);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, given)));
        nextHand(*game);
        const Vector<Tile> expected = HandOf(*game, kSeat0);

        // the seed the first call named is the next call's default
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, R"({"seats": "CCCC"})")));
        nextHand(*game);
        EXPECT_EQ(HandOf(*game, kSeat0), expected);

        // a `reset` names it too
        IntrusivePtr<MahjongGame> other = New<MahjongGame>();
        const String reset = Format("{{\"seed\": {}, \"seats\": \"CCCC\"}}", kSetStateSeed);
        ASSERT_TRUE(ResetText(*other->AsControllable(), reset).has_value());
        ASSERT_TRUE(SetStateText(*other->AsControllable(), DealRequest(deal)).has_value());
        nextHand(*other);
        EXPECT_EQ(HandOf(*other, kSeat0), expected);

        const String another = Format("{{\"seats\": \"CCCC\", \"seed\": {}}}", kSetStateSeed + 1);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, another)));
        nextHand(*game);
        EXPECT_NE(HandOf(*game, kSeat0), expected);
    }

    // ----- set_state with a match log -----

    namespace {

        /// A match of four computers (level 1, short) played to its end on a game of its own; what its session logged.
        Vector<MatchLogEvent> PlayedLog() {
            IntrusivePtr<MahjongGame> played = New<MahjongGame>();
            MatchLog log;
            played->GetLocalSession().SetLogSink(&log);
            played->SetSeats(SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
            played->SetLevel(ComputerLevel::Easy);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            played->SetSettings(settings);
            EXPECT_TRUE(played->StartMatch(kLogSeed).has_value());
            TableSession& session = played->GetLocalSession();
            EXPECT_TRUE(PlayOutMatch(session));
            played->GetLocalSession().SetLogSink(nullptr);
            return log.Events();
        }

        /// The text of a `.jsonl` file of `events` (the first `count`); a `Start` is written as of `version` (older ones have no
        /// member that this log would lose: it has no nickname and no state).
        String TextOf(const Vector<MatchLogEvent>& events, size_t count, int version = kMatchLogFormatVersion) {
            String text;
            for (size_t index = 0; index < count; ++index) {
                const String line = EventText(events[index]);
                AppendFormat(text, "{}\n", events[index].kind == MatchLogKind::Start ? JsonWith(line, "/version", Format("{}", version)) : line);
            }
            return text;
        }

        /// The match that the first `count` events leave.
        Match Replayed(const Vector<MatchLogEvent>& events, size_t count) {
            Match match;
            const Vector<MatchLogEvent> prefix(events.begin(), events.begin() + static_cast<ptrdiff_t>(count));
            const ReplayStatus replayed = ReplayMatchLog(prefix, match);
            EXPECT_TRUE(replayed.has_value());
            return match;
        }

        /// Gives the first action of `events` to the next seat, so that the log stops replaying there; the index of that event.
        size_t MoveTheFirstActionToTheNextSeat(Vector<MatchLogEvent>& events) {
            size_t at = 0;
            while (at < events.size() && events[at].kind != MatchLogKind::Action) {
                ++at;
            }
            if (at == events.size()) {
                ADD_FAILURE() << "the log has no action";
                return at;
            }
            events[at].seat = (events[at].seat + 1) % kSeatCount;
            return at;
        }

        /// The request of `options` (an object) with the `log`.
        String LogRequest(const String& text, StringView options = "{}") {
            return JsonWith(options, "/log", WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); }));
        }

    }  // namespace

    class MahjongGameSetStateLogTest : public MahjongGameSetStateTest {
    protected:
        void SetUp() override {
            MahjongGameSetStateTest::SetUp();
            events = PlayedLog();
            ASSERT_FALSE(events.empty());
        }

        /// The index just after the `index`th `Hand` event (counted from 1): the table as it was dealt.
        size_t AfterHand(int index) const {
            int seen = 0;
            for (size_t at = 0; at < events.size(); ++at) {
                if (events[at].kind == MatchLogKind::Hand && ++seen == index) {
                    return at + 1;
                }
            }
            ADD_FAILURE() << "the log has no hand " << index;
            return events.size();
        }

        /// The first cut after `from` that leaves a claim window open.
        size_t InAClaimWindow(size_t from) const {
            for (size_t cut = from; cut < events.size(); ++cut) {
                if (events[cut - 1].kind == MatchLogKind::Action && Replayed(events, cut).Hand().GetPhase() == Phase::Claim) {
                    return cut;
                }
            }
            ADD_FAILURE() << "no claim window after event " << from;
            return from;
        }

        /// The state a client sees is the table the first `cut` events leave: the hand, the discards, the wall, the scores, the turn
        /// and the actions of the seat that has to act (everyone is a person here, so nothing runs on).
        void ExpectTheTableAsItWasAt(size_t cut) {
            const Match original = Replayed(events, cut);
            const ControlReply stateReply = State();
            const JsonView state = stateReply.View();
            const Seat seat = static_cast<Seat>(IntMember(state, "seat"));
            const String theme = Str(Required(state, "theme"));

            StateJsonContext context{original};
            context.phase = game->GetLocalSession().GetPhase();
            context.viewSeat = seat;
            context.kinds = &game->GetLocalSession().Seats();
            context.levels = &game->GetLocalSession().Levels();
            context.theme = StringView(theme.c_str(), theme.size());  // the control state names the theme, the table's state has none of its own
            const String expected = WriteToText([&](JsonWriter& writer) { WriteTableState(writer, context, MakeTableView(original.Hand(), seat)); });
            EXPECT_EQ(Stable(stateReply), WithoutVersion(expected)) << "at " << cut;

            const HandState now = game->GetLocalMatch().Hand().Capture();
            const HandState then = original.Hand().Capture();
            EXPECT_EQ(now.live, then.live);
            EXPECT_EQ(now.loose, then.loose);
            EXPECT_EQ(game->GetLocalMatch().Scores(), original.Scores());
            if (game->GetLocalSession().GetPhase() == SessionPhase::Playing) {
                const String legal = WriteToText([&](JsonWriter& writer) {
                    writer.BeginArray();
                    for (const HandAction& action : original.Hand().LegalActions(seat)) {
                        WriteAction(writer, action);
                    }
                    writer.EndArray();
                });
                EXPECT_EQ(String(Actions().Text()), legal) << "at " << cut;
            }
        }

        /// The people play the way that wins a hand (`Mode::SeekWin`), so that the match ends, until it is over.
        void PlayOut() {
            MahjongRng rng(kLogSeed);
            for (int step = 0; step < kActionLimitPerMatch && Phase() != "match_over"; ++step) {
                const ControlReply actions = Actions();
                ASSERT_FALSE(IsEmptyList(actions.View()));
                const JsonView first = ItemAt(actions.View(), 0);
                Perform(Str(Required(first, "type")) == "next_hand" ? String(first.Raw()) : Choose(rng));
            }
            EXPECT_EQ(Phase(), "match_over");
        }

        Vector<MatchLogEvent> events;
    };

    TEST_F(MahjongGameSetStateLogTest, ACutAtTheStartOfAHandLeavesTheTableAsDealt) {
        const size_t cut = AfterHand(kHandsBeforeTheCut);
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
        EXPECT_EQ(Phase(), "playing");
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kHandsBeforeTheCut - 1);
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, ACutInTheMiddleOfAHandAndInAClaimWindowLeavesTheTableAsItWas) {
        const size_t middle = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        ASSERT_LE(middle, events.size());
        ASSERT_EQ(events[middle - 1].kind, MatchLogKind::Action);
        const size_t window = InAClaimWindow(middle);
        for (const size_t cut : {middle, window}) {
            const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
            ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
            EXPECT_EQ(Phase(), "playing");
            ExpectTheTableAsItWasAt(cut);
        }
        EXPECT_EQ(TurnPhase(), "claim");
    }

    TEST_F(MahjongGameSetStateLogTest, TheWholeLogPlaysTheMatchToItsEnd) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), R"({"seats": "PCCC"})")));
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "match_over");
        EXPECT_EQ(IntMember(state, "handsPlayed"), kShortMatchHands);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(IntMember(ItemAt(Required(state, "seats"), static_cast<size_t>(seat)), "score"), events.back().scores[seat]);
        }
        EXPECT_TRUE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateLogTest, ALogOfAnOlderFormatWorks) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size(), kOlderFormatVersion), options)));
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, TheSeatsAndLevelsOfTheCallAreKeptForTheNextMatch) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, AfterHand(2)), R"({"seats": "PPCC", "levels": [2, 3, 4, 5]})")));
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PPCC"));
        EXPECT_EQ(LevelNumber(game->GetLevels()[2]), 4);
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{2, 3, 4, 5}));
        EXPECT_EQ(Str(Required(ItemAt(Required(state, "seats"), 1), "kind")), "person");
        EXPECT_EQ(Str(Required(ItemAt(Required(state, "seats"), 2), "kind")), "computer");
    }

    TEST_F(MahjongGameSetStateLogTest, UntilAndTheLogAreChecked) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        const String before = String(State().Text());
        const String text = TextOf(events, events.size());
        const String garbled = Format("{}not json\n", text);

        Vector<MatchLogEvent> altered = events;
        const size_t actionAt = MoveTheFirstActionToTheNextSeat(altered);
        const String alteredText = TextOf(altered, altered.size());

        const Vector<String> requests = {
            LogRequest(text, R"({"until": 0})"),
            LogRequest(text, Format("{{\"until\": {}}}", events.size() + 1)),
            LogRequest(text, R"({"until": "3"})"),
            LogRequest(String(), "{}"),
            LogRequest(garbled, "{}"),
            LogRequest(alteredText, R"({"seats": "CCCC"})"),
            LogRequest(text, R"({"seed": 3})"),
            LogRequest(text, R"({"scores": [1, 2, 3, 4]})"),
        };
        for (const String& request : requests) {
            const auto set = SetStateText(*control, request);
            ASSERT_FALSE(set.has_value()) << request.c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params");
            EXPECT_EQ(String(State().Text()), before) << request.c_str();
        }
        const auto refused = SetStateText(*control, LogRequest(alteredText, "{}"));
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(String(refused.error().message.c_str()), Format("the log does not replay: event {} (ActionRefused)", actionAt));
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "a refused log keeps the seats";
    }

    TEST_F(MahjongGameSetStateLogTest, ARefusedLogLeavesTheMatchItsRecordingAndTheChoices) {
        FakeUploadSink sink;
        game->GetUpload().SetSink(&sink);
        game->GetUpload().SetConsent(UploadConsent::Granted, false);
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC", "hands": 8, "level": 2})"));
        ASSERT_NO_FATAL_FAILURE(PlayToHandOver());
        ASSERT_TRUE(game->SetTheme("navy"_intern));
        UIThemes& themes = CoreManager::GetUIThemes();
        ASSERT_TRUE(themes.SetTheme("classic"_intern));
        game->OpenSetup();
        const String before = String(State().Text());
        const uint64_t starts = game->GetLocalSession().StartCount();
        const SeatLevels levels = game->GetLevels();
        const Path logFile = game->GetMatchLog().FilePath();
        const String logged = BECore::Tests::ReadFile(logFile);

        Vector<MatchLogEvent> altered = events;
        MoveTheFirstActionToTheNextSeat(altered);
        ASSERT_FALSE(SetStateText(*control, LogRequest(TextOf(altered, altered.size()), R"({"seats": "CCCC", "levels": [9, 9, 9, 9]})")).has_value());

        EXPECT_EQ(String(State().Text()), before);
        EXPECT_EQ(game->GetLocalSession().StartCount(), starts);
        EXPECT_TRUE(game->CanReview()) << "the match is still recorded";
        EXPECT_TRUE(game->GetUpload().IsRecording());
        EXPECT_EQ(game->GetMatchLog().FilePath(), logFile);
        EXPECT_EQ(BECore::Tests::ReadFile(logFile), logged);
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC"));
        EXPECT_EQ(game->GetLevels(), levels);
        EXPECT_EQ(game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_TRUE(game->IsSetupOpen());
        EXPECT_EQ(themes.GetTheme(), "classic"_intern) << "nothing was started, so nothing was applied";
        game->GetUpload().SetSink(nullptr);
    }

    TEST_F(MahjongGameSetStateLogTest, AStartFromAPositionOrFromALogShowsTheThemeOfTheGame) {
        ASSERT_TRUE(game->SetTheme("navy"_intern));
        UIThemes& themes = CoreManager::GetUIThemes();
        for (const String& request : {DealRequest(MakeSamplePosition().deal), LogRequest(TextOf(events, AfterHand(1)))}) {
            ASSERT_TRUE(themes.SetTheme("classic"_intern));
            ASSERT_NO_FATAL_FAILURE(Set(request));
            EXPECT_EQ(themes.GetTheme(), "navy"_intern) << request.c_str();
        }
    }

    TEST_F(MahjongGameSetStateLogTest, TheLogTheGameWritesIsThePrefixAndWhatIsPlayedNext) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
        const Path file = game->GetMatchLog().FilePath();
        ASSERT_FALSE(file.Empty());
        ASSERT_NO_FATAL_FAILURE(PlayOut());

        const String written = BECore::Tests::ReadFile(file);
        const auto read = ParseMatchLog(StringView(written.c_str(), written.size()));
        ASSERT_TRUE(read.has_value()) << read.error().c_str();
        ASSERT_GT(read->size(), cut);
        EXPECT_EQ(SeatsToLetters(read->front().seats), kAllPeopleLetters);
        EXPECT_EQ(read->front().seed, events.front().seed);
        for (size_t at = 1; at < cut; ++at) {
            EXPECT_EQ((*read)[at], events[at]) << "event " << at;
        }
        EXPECT_EQ(read->back().kind, MatchLogKind::End);
        Match replayed;
        EXPECT_TRUE(ReplayMatchLog(*read, replayed).has_value());
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
    }

    // ----- the bytes of the answers -----

    namespace {

        /// @p text, a document written with `"version":0`, with the version the game reports.
        String WithVersion(StringView text, uint64_t version) {
            return JsonWith(text, "/version", Format("{}", version));
        }

        // The texts below are the documented format of the position `RobbingDeal()` with 40 tiles left of the wall after the deal (the
        // dealer's first draw is 1s), made by Python from the object the format gives, never by this writer:
        //   python3 -c 'import json,sys; print(json.dumps(json.loads(sys.stdin.read()), sort_keys=True, separators=(",", ":"), ensure_ascii=False))'
        // A member that is `null` stays `null`. The first state is the dealer's, the other the view of seat 1, who may claim the discard.
        constexpr const char* kDealerState =
            R"json({"discards":[],"east":0,"hand":["5p","7p","8p","9p","1s","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"],"handsPlayed":0,"handsTotal":16,"level":5,"levels":[5,5,5,5],"phase":"playing","roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":0,"seatWind":"East","seats":[{"bonus":[],"calling":false,"concealedCount":14,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"East"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"South"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"West"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"North"}],"theme":"classic","turn":{"current":0,"pendingTile":null,"phase":"discard","yourTurn":true},"version":0,"wall":39})json";
        constexpr const char* kDealerActions =
            R"json([{"declareCalling":false,"tile":"5p","type":"discard"},{"declareCalling":false,"tile":"7p","type":"discard"},{"declareCalling":false,"tile":"8p","type":"discard"},{"declareCalling":false,"tile":"9p","type":"discard"},{"declareCalling":false,"tile":"1s","type":"discard"},{"declareCalling":false,"tile":"4s","type":"discard"},{"declareCalling":false,"tile":"5s","type":"discard"},{"declareCalling":false,"tile":"6s","type":"discard"},{"declareCalling":false,"tile":"7s","type":"discard"},{"declareCalling":false,"tile":"8s","type":"discard"},{"declareCalling":false,"tile":"9s","type":"discard"},{"declareCalling":false,"tile":"Ww","type":"discard"},{"declareCalling":false,"tile":"Nw","type":"discard"}])json";
        constexpr const char* kDiscardOutcome = R"json({"applied":{"declareCalling":false,"tile":"5p","type":"discard"},"phase":"playing","version":0})json";
        constexpr const char* kClaimantState =
            R"json({"discards":[{"seat":0,"tile":"5p"}],"east":0,"hand":["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"],"handsPlayed":0,"handsTotal":16,"level":5,"levels":[5,5,5,5],"phase":"playing","roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":1,"seatWind":"South","seats":[{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"kind":"person","melds":[],"score":2000,"wind":"East"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"South"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"West"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"North"}],"theme":"classic","turn":{"current":0,"pendingTile":"5p","phase":"claim","yourTurn":true},"version":0,"wall":39})json";
        constexpr const char* kClaimantActions = R"json([{"claim":"pung","type":"claim"},{"type":"pass"}])json";

    }  // namespace

    TEST_F(MahjongGameSetStateTest, TheTextsOfAFixedPositionAreTheBytesOfTheDocumentedFormat) {
        FixedDeal deal = RobbingDeal();
        deal.liveAfterDeal = 40;
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, R"({"seats": "PPPP", "seed": 3})")));

        EXPECT_EQ(String(State().Text()), WithVersion(kDealerState, control->GetStateVersion()));
        EXPECT_EQ(String(Actions().Text()), kDealerActions);

        const ControlReply outcome = Perform(Discarding("5p", false));
        EXPECT_EQ(String(outcome.Text()), WithVersion(kDiscardOutcome, control->GetStateVersion()));
        EXPECT_EQ(String(State().Text()), WithVersion(kClaimantState, control->GetStateVersion()));
        EXPECT_EQ(String(Actions().Text()), kClaimantActions);
    }

    TEST_F(MahjongGameSetStateTest, TheOutcomeOfNextHandCarriesTheSettlementOfTheHand) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), R"({"seats": "PPPP", "settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));
        const ControlReply over = State();
        const JsonView result = Required(over.View(), "result");

        const ControlReply outcome = Perform(NextHandText());

        // The points are the rules' (the other tests hold them); what is held here is the shape of the answer: the keys, their order and the dealer's win.
        const String expected = Format("{{\"applied\":{{\"type\":\"next_hand\"}},\"phase\":\"playing\",\"settlement\":{{\"deltas\":{},\"kind\":\"win\",\"scores\":{},\"winner\":0}},\"version\":{}}}",
                                       RawOf(result, "deltas"), RawOf(result, "scores"), control->GetStateVersion());
        EXPECT_EQ(String(outcome.Text()), expected);
    }

}  // namespace BECore::Mahjong::Tests
