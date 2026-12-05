#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/RatingRule.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::ItemAt;
        using BECore::Tests::Require;

        constexpr uint64_t kSeed = 7;
        constexpr int kStepLimit = 20000;
        constexpr int kSeatsOutOfRange[] = {-1, 4, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()};
        constexpr int kProbedSeeds = 3;
        constexpr int kProbeEvery = 25;
        constexpr size_t kFullCompareEvery = 16;
        constexpr int kLowLevel = 1;
        // Rules under which level 8 decides once and the network of the classic rules is not used.
        constexpr const char* kLevelSevenOptions = R"({"hands":8,"level":7,"rules":"no-east-factor"})";
        constexpr const char* kLevelEightOptions = R"({"hands":8,"level":8,"rules":"no-east-factor"})";
        /// In the first hand of a level 8 room of this seed some seats play their plan and some refuse it.
        constexpr uint64_t kDecidingSeed = 11;
        constexpr const char* kPass = R"({"type":"pass"})";
        constexpr const char* kNextHand = R"({"type":"next_hand"})";

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        /// The bytes of the value @p view stands for.
        String Raw(JsonView view) {
            return String(view.Raw());
        }

        /// What a seat is sent as its view, parsed (the test fails when it is not JSON).
        class SeatViewDoc : public ParsedDoc {
        public:
            SeatViewDoc(const ISeatedGame& game, int seat) : ParsedDoc(Viewed(ViewTextOf(game, seat))) {}
        };

        /// What a seat is sent as its actions, parsed.
        class SeatActionsDoc : public ParsedDoc {
        public:
            SeatActionsDoc(const ISeatedGame& game, int seat) : ParsedDoc(Viewed(ActionsTextOf(game, seat))) {}
        };

        /// What the room sends every seat after an action, as the outcome writes itself.
        String OutcomeText(const SeatedOutcome& outcome) {
            return WriteToText([&](JsonWriter& writer) { outcome.WriteJson(writer); });
        }

        std::expected<void, ControlError> StartWith(MahjongSeatedGame& game, uint64_t seed, StringView options) {
            const ParsedDoc document(options);
            return game.Start(seed, document);
        }

        /// Every seat's view and actions as one text: the state a refused call must leave as it was.
        String Everything(const MahjongSeatedGame& game) {
            String text = Format("{}", game.GetStateVersion());
            for (int seat = 0; seat < kSeatCount; ++seat) {
                AppendFormat(text, "{}{}", ViewTextOf(game, seat), ActionsTextOf(game, seat));
            }
            return text;
        }

        bool PhaseIs(const MahjongSeatedGame& game, SessionPhase phase) {
            return PhaseOfMatch(game.GetMatch()) == phase;
        }

        /// The first seat that has a computer's action now, -1 when none.
        int FirstSeatWithAction(const MahjongSeatedGame& game) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                if (ComputerActionText(game, seat).has_value()) {
                    return seat;
                }
            }
            return -1;
        }

        /// Four quiet hands and an empty wall: the hand is drawn before a tile is played, and no hand has a score of its own.
        HandModel DrawnHand() {
            FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m 2s 8s Sw Ww", "");
            spec.liveAfterDeal = 0;
            HandModel model = MakeModel(spec);
            EXPECT_EQ(model.GetPhase(), Phase::Finished);
            return model;
        }

        constexpr const char* kConcealedKongAction = R"({"tile":"Ew","type":"concealed_kong"})";

        /// A game started in a short match with @p model laid as its hand and announced to the clients.
        MahjongSeatedGame GameWith(HandModel model) {
            MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
            game.GetMatch().Hand() = std::move(model);
            game.AnnounceChange();
            return game;
        }

        String ReadyText(const Array<bool, kSeatCount>& ready) {
            String text = "[";
            for (size_t seat = 0; seat < ready.size(); ++seat) {
                AppendFormat(text, "{}{}", seat == 0 ? "" : ",", ready[seat]);
            }
            AppendFormat(text, "]");
            return text;
        }

        String TilesText(const Vector<Tile>& tiles) {
            return WriteToText([&](JsonWriter& writer) { WriteTiles(writer, tiles); });
        }

    }  // namespace

    // ----- start and options -----

    TEST(MahjongSeatedGameStartTest, TheViewBeforeStartIsAnEmptyObjectAndNobodyActs) {
        const MahjongSeatedGame game;
        EXPECT_EQ(game.GetSeatCount(), kSeatCount);
        EXPECT_FALSE(game.IsFinished());
        EXPECT_EQ(game.GetStateVersion(), 0u);
        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(ViewTextOf(game, seat), "{}");
            EXPECT_EQ(ActionsTextOf(game, seat), "[]");
            EXPECT_FALSE(ComputerActionText(game, seat).has_value());
        }
    }

    TEST(MahjongSeatedGameStartTest, TheRegistryInfoNamesTheGameAndItsFourSeats) {
        const SeatedGameInfo info = MahjongSeatedGame::Info();
        EXPECT_EQ(info.name, "mahjong");
        EXPECT_EQ(info.seatCount, kSeatCount);
    }

    TEST(MahjongSeatedGameStartTest, DefaultsAreTheFullMatchAndTheDefaultLevel) {
        MahjongSeatedGame game;
        ASSERT_TRUE(StartWith(game, kSeed, "{}").has_value());
        const SeatViewDoc view(game, 0);
        EXPECT_EQ(IntMember(view, "handsTotal"), kFullMatchHands);
        EXPECT_EQ(Str(Member(view, "phase")), "playing");
        EXPECT_EQ(game.GetStateVersion(), 1u);
        // a request that is no object at all asks for nothing
        MahjongSeatedGame other;
        ASSERT_TRUE(StartWith(other, kSeed, "null").has_value());
        EXPECT_EQ(IntMember(SeatViewDoc(other, 0), "handsTotal"), kFullMatchHands);
    }

    TEST(MahjongSeatedGameStartTest, TheShortMatchIsAskedWithHands) {
        MahjongSeatedGame game;
        ASSERT_TRUE(StartWith(game, kSeed, R"({"hands": 8})").has_value());
        EXPECT_EQ(IntMember(SeatViewDoc(game, 2), "handsTotal"), kShortMatchHands);
    }

    TEST(MahjongSeatedGameStartTest, AMalformedOptionIsInvalidParamsNamingTheKey) {
        for (const char* text : {R"({"hands": 12})", R"({"hands": "8"})", R"({"hands": 8.5})", R"({"hands": null})", R"({"hands": 9223372036854775808})", R"({"level": 0})", R"({"level": 11})",
                                 R"({"level": "3"})", R"({"level": true})", R"({"hands": 8, "level": 99})", R"({"hintsAllowed": 1})", R"({"hintsAllowed": "true"})", R"({"hintsAllowed": null})"}) {
            MahjongSeatedGame game;
            const auto started = StartWith(game, kSeed, text);
            ASSERT_FALSE(started.has_value()) << text;
            EXPECT_EQ(started.error().code, "invalid_params") << text;
            const bool namesAKey =
                started.error().message.find("'hands'") != String::npos || started.error().message.find("'level'") != String::npos || started.error().message.find("'hintsAllowed'") != String::npos;
            EXPECT_TRUE(namesAKey) << text << ": " << started.error().message.c_str();
            EXPECT_EQ(game.GetStateVersion(), 0u) << text;
        }
    }

    TEST(MahjongSeatedGameStartTest, AnUnknownMemberIsIgnored) {
        MahjongSeatedGame plain;
        ASSERT_TRUE(StartWith(plain, kSeed, R"({"hands": 8})").has_value());
        MahjongSeatedGame extra;
        ASSERT_TRUE(StartWith(extra, kSeed, R"({"hands": 8, "flowers": true, "mood": [1, 2]})").has_value());
        EXPECT_EQ(Everything(plain), Everything(extra)) << "the option flowers is ignored: the tile set follows the preset";
    }

    TEST(MahjongSeatedGameStartTest, AFailedStartLeavesThePreviousMatchAlone) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(StepOnce(game));
        const String before = Everything(game);
        EXPECT_FALSE(StartWith(game, kSeed + 1, R"({"hands": 5})").has_value());
        EXPECT_FALSE(StartWith(game, kSeed + 1, R"({"level": 12})").has_value());
        EXPECT_EQ(Everything(game), before);
    }

    // Server and clients are deployed together, so a room option is a level of the scale: a retired number is refused, not converted
    TEST(MahjongSeatedGameStartTest, ALevelAboveTheScaleIsRefusedAndTheScaleIsPlayedAsItStands) {
        for (const char* options : {R"({"hands":8,"level":9})", R"({"hands":8,"level":10})", R"({"hands":8,"level":0})"}) {
            MahjongSeatedGame game;
            EXPECT_FALSE(StartWith(game, kSeed, options).has_value()) << options;
        }
        for (const int level : {1, 6, 8}) {
            MahjongSeatedGame game;
            ASSERT_TRUE(StartWith(game, kSeed, Format(R"({{"hands":8,"level":{}}})", level).c_str()).has_value()) << level;
            ASSERT_TRUE(StepOnce(game)) << level;
            String text;
            JsonWriter writer(text);
            ASSERT_TRUE(game.WriteMatchResult(writer)) << level;
            const Optional<RatingMatchResult> result = ReadRatingMatchResult(text);
            ASSERT_TRUE(result.has_value()) << text.c_str();
            EXPECT_EQ(result->level, level);
        }
    }

    TEST(MahjongSeatedGameStartTest, ASecondStartBeginsANewMatchAndTheVersionKeepsGrowing) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(StepOnce(game));
        const uint64_t before = game.GetStateVersion();
        ASSERT_TRUE(StartWith(game, kSeed + 5, R"({"hands": 16})").has_value());
        EXPECT_GT(game.GetStateVersion(), before);
        const SeatViewDoc view(game, 0);
        EXPECT_EQ(IntMember(view, "handsTotal"), kFullMatchHands);
        EXPECT_EQ(IntMember(view, "handsPlayed"), 0);
        EXPECT_EQ(Raw(Member(view, "discards")), "[]");
    }

    TEST(MahjongSeatedGameStartTest, TheRoomSeedIsFoldedToTheMatchSeedByXorOfItsHalves) {
        constexpr uint64_t kWide = 0xAAAAAAAA55555555ULL;  // low ^ high is 0xFFFFFFFF
        constexpr uint64_t kNarrow = 0xFFFFFFFFULL;
        MahjongSeatedGame wide;
        ASSERT_TRUE(StartWith(wide, kWide, "{}").has_value());
        MahjongSeatedGame narrow;
        ASSERT_TRUE(StartWith(narrow, kNarrow, "{}").has_value());
        EXPECT_EQ(ViewTextOf(wide, 0), ViewTextOf(narrow, 0));
    }

    // ----- seats out of range -----

    TEST(MahjongSeatedGameSeatTest, ASeatOutOfRangeIsInvalidSeatOnEveryMethod) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const String before = Everything(game);
        for (const int seat : kSeatsOutOfRange) {
            EXPECT_EQ(CodeOf(game.GetSeatView(seat)), "invalid_seat") << seat;
            EXPECT_EQ(CodeOf(game.GetSeatActions(seat)), "invalid_seat") << seat;
            EXPECT_EQ(CodeOf(PerformSeatText(game, seat, kPass)), "invalid_seat") << seat;
            EXPECT_FALSE(ComputerActionText(game, seat).has_value()) << seat;
        }
        EXPECT_EQ(Everything(game), before);
        const MahjongSeatedGame fresh;
        for (const int seat : kSeatsOutOfRange) {
            EXPECT_EQ(CodeOf(fresh.GetSeatView(seat)), "invalid_seat") << "before Start, seat " << seat;
        }
    }

    // ----- who may act -----

    TEST(MahjongSeatedGameActionsTest, OnlyTheSeatToDiscardHasActionsAtTheStart) {
        const MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const Seat east = game.GetMatch().Hand().CurrentSeat();
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const SeatActionsDoc actions(game, seat);
            const SeatViewDoc view(game, seat);
            if (seat == east) {
                EXPECT_FALSE(IsEmptyList(actions));
                EXPECT_TRUE(ComputerActionText(game, seat).has_value());
                EXPECT_TRUE(BoolMember(Member(view, "turn"), "yourTurn"));
            } else {
                EXPECT_TRUE(IsEmptyList(actions)) << "seat " << seat;
                EXPECT_FALSE(ComputerActionText(game, seat).has_value()) << "seat " << seat;
                EXPECT_FALSE(BoolMember(Member(view, "turn"), "yourTurn"));
            }
        }
    }

    TEST(MahjongSeatedGameActionsTest, AClaimWindowGivesActionsToTheSeatsThatCanClaimAndToNoOthers) {
        const MahjongSeatedGame game = GameWith(PriorityWindow());
        ASSERT_EQ(game.GetMatch().Hand().GetPhase(), Phase::Claim);

        EXPECT_TRUE(IsListed(SeatActionsDoc(game, 0), R"({"claim":"chow","first":"3p","type":"claim"})"));
        EXPECT_TRUE(IsListed(SeatActionsDoc(game, 1), R"({"claim":"pung","type":"claim"})"));
        EXPECT_TRUE(IsListed(SeatActionsDoc(game, 2), R"({"claim":"mahjong","type":"claim"})"));
        for (int seat = 0; seat < 3; ++seat) {
            EXPECT_TRUE(IsListed(SeatActionsDoc(game, seat), kPass)) << "seat " << seat;
        }
        EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, 3))) << "the discarder cannot claim its own tile";
        EXPECT_FALSE(ComputerActionText(game, 3).has_value());
    }

    TEST(MahjongSeatedGameActionsTest, TheClaimWindowIsPublicToEverySeatButWhoMayClaimIsNot) {
        MahjongSeatedGame game = GameWith(PriorityWindow());
        ASSERT_EQ(game.GetMatch().Hand().GetPhase(), Phase::Claim);
        const SeatViewDoc zero(game, 0);
        const JsonView seatZero = Member(zero, "turn");
        ASSERT_EQ(Str(Member(seatZero, "phase")), "claim");
        ASSERT_TRUE(Member(seatZero, "pendingTile").IsString());

        // seats 0..2 may claim and seat 3 (the discarder) may not, yet every view shows the same window and tile
        EXPECT_TRUE(BoolMember(seatZero, "yourTurn"));
        for (int seat = 1; seat < kSeatCount; ++seat) {
            const SeatViewDoc other(game, seat);
            const JsonView turn = Member(other, "turn");
            EXPECT_EQ(Str(Member(turn, "phase")), "claim") << "seat " << seat;
            EXPECT_EQ(Raw(Member(turn, "pendingTile")), Raw(Member(seatZero, "pendingTile"))) << "seat " << seat;
        }
        EXPECT_FALSE(BoolMember(Member(SeatViewDoc(game, 3), "turn"), "yourTurn"));
        EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, 3)));

        // a seat that passed has no claim left, and its view still shows the window; the answer of its pass names no seat
        const auto passed = PerformSeatText(game, 1, kPass);
        ASSERT_TRUE(passed.has_value());
        const String answer = OutcomeText(**passed);
        EXPECT_FALSE(Member(ParsedDoc(Viewed(answer)), "applied").IsValid()) << answer.c_str();
        const SeatViewDoc after(game, 1);
        const JsonView afterPass = Member(after, "turn");
        EXPECT_EQ(Str(Member(afterPass, "phase")), "claim");
        EXPECT_EQ(Raw(Member(afterPass, "pendingTile")), Raw(Member(seatZero, "pendingTile")));
        EXPECT_FALSE(BoolMember(afterPass, "yourTurn"));
        EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, 1)));
    }

    TEST(MahjongSeatedGameActionsTest, ASeatThatPassedHasNoActionsAndTheOthersStillDecide) {
        MahjongSeatedGame game = GameWith(PriorityWindow());
        const uint64_t before = game.GetStateVersion();
        const auto passed = PerformSeatText(game, 1, kPass);
        ASSERT_TRUE(passed.has_value());
        const String answer = OutcomeText(**passed);
        const ParsedDoc outcome(Viewed(answer));
        EXPECT_FALSE(Member(outcome, "applied").IsValid()) << "a pass would tell every seat that this one could claim";
        EXPECT_EQ(Str(Member(outcome, "phase")), "playing");
        EXPECT_GT(game.GetStateVersion(), before);
        EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, 1)));
        EXPECT_FALSE(IsEmptyList(SeatActionsDoc(game, 0)));
        EXPECT_FALSE(IsEmptyList(SeatActionsDoc(game, 2)));
        EXPECT_EQ(CodeOf(PerformSeatText(game, 1, kPass)), "not_your_turn");
    }

    // ----- the order of the checks and the refusals -----

    TEST(MahjongSeatedGameActionsTest, TheErrorsComeInTheDocumentedOrderAndChangeNothing) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const Seat actor = game.GetMatch().Hand().CurrentSeat();
        const Seat other = (actor + 1) % kSeatCount;
        const String before = Everything(game);

        // invalid_seat before everything, even before a malformed action
        EXPECT_EQ(CodeOf(PerformSeatText(game, 9, "null")), "invalid_seat");
        // invalid_params before not_your_turn
        EXPECT_EQ(CodeOf(PerformSeatText(game, other, "{}")), "invalid_params");
        EXPECT_EQ(CodeOf(PerformSeatText(game, other, "7")), "invalid_params");
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, R"({"type":"discard","tile":"zz"})")), "invalid_params");
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, R"({"type":"dance"})")), "invalid_params");
        // not_your_turn before illegal_action
        EXPECT_EQ(CodeOf(PerformSeatText(game, other, R"({"type":"win"})")), "not_your_turn");
        EXPECT_EQ(CodeOf(PerformSeatText(game, other, kNextHand)), "not_your_turn");
        // illegal_action: well-formed, the seat acts, the action is not among its own
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, kNextHand)), "illegal_action");
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, kPass)), "illegal_action");
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, R"({"type":"claim","claim":"pung"})")), "illegal_action");
        const PlayerHand& own = game.GetMatch().Hand().GetHand(actor);
        // a tile the seat does not hold: some kind that is not in its hand
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const Tile tile{id};
            if (tile.IsBonus() || eastl::find(own.concealed.begin(), own.concealed.end(), tile) != own.concealed.end()) {
                continue;
            }
            const String discard = Format(R"({{"type":"discard","tile":"{}"}})", String(ToString(tile)).c_str());
            EXPECT_EQ(CodeOf(PerformSeatText(game, actor, discard)), "illegal_action") << discard.c_str();
            break;
        }
        EXPECT_EQ(Everything(game), before) << "a refusal changes neither a view nor the version";
    }

    TEST(MahjongSeatedGameActionsTest, TheAnswerToAnActionIsPublic) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const int seat = FirstSeatWithAction(game);
        const String action = Require(ComputerActionText(game, seat));
        const auto answer = PerformSeatText(game, seat, action);
        ASSERT_TRUE(answer.has_value());
        const String text = OutcomeText(**answer);
        ExpectCanonical(Viewed(text));
        const ParsedDoc outcome(Viewed(text));
        EXPECT_EQ(Raw(Member(outcome, "applied")), action);
        EXPECT_EQ(Str(Member(outcome, "phase")), "playing");
        EXPECT_EQ(UIntMember(outcome, "version"), game.GetStateVersion());
        EXPECT_EQ(outcome.Root().Size(), 3u) << text.c_str();
    }

    TEST(MahjongSeatedGameActionsTest, TheAnswerToAConcealedKongNamesNoTile) {
        MahjongSeatedGame game = GameWith(EastKongModel());
        const auto answer = PerformSeatText(game, kSeat0, kConcealedKongAction);
        ASSERT_TRUE(answer.has_value());
        const String text = OutcomeText(**answer);
        ExpectCanonical(Viewed(text));
        const ParsedDoc outcome(Viewed(text));
        EXPECT_EQ(Raw(Member(outcome, "applied")), R"({"type":"concealed_kong"})");
        EXPECT_EQ(text.find("Ew"), String::npos) << text.c_str();
    }

    namespace {

        /// Every action a seat could try (the canonical ones of the hand tests, as texts) and the ready check.
        Vector<String> EveryAttempt() {
            Vector<String> attempts;
            for (const HandAction& action : EveryCanonicalAction()) {
                attempts.push_back(ActionText(action));
            }
            attempts.push_back(NextHandText());
            return attempts;
        }

        /// Accepted iff listed, for every seat in the position of `game`.
        void ExpectAcceptedExactlyWhenListed(const MahjongSeatedGame& game) {
            static const Vector<String> attempts = EveryAttempt();
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const SeatActionsDoc listed(game, seat);
                for (const JsonView action : listed.Root().Items()) {
                    MahjongSeatedGame copy = game;
                    EXPECT_TRUE(PerformSeatText(copy, seat, action.Raw()).has_value()) << "seat " << seat << " " << Raw(action).c_str();
                }
                for (size_t index = 0; index < attempts.size(); ++index) {
                    const String& attempt = attempts[index];
                    if (IsListed(listed, Viewed(attempt))) {
                        continue;
                    }
                    MahjongSeatedGame copy = game;
                    const auto done = PerformSeatText(copy, seat, Viewed(attempt));
                    ASSERT_FALSE(done.has_value()) << "seat " << seat << " " << attempt.c_str() << " is not listed but was accepted";
                    // a chow without its first tile is malformed, not just illegal; the rest is well formed
                    const String expected = !ActionFromJson(ParsedDoc(Viewed(attempt))) ? "invalid_params" : (IsEmptyList(listed) ? "not_your_turn" : "illegal_action");
                    EXPECT_EQ(CodeOf(done), expected) << "seat " << seat << " " << attempt.c_str();
                    EXPECT_EQ(copy.GetStateVersion(), game.GetStateVersion());
                    if (index % kFullCompareEvery == 0) {
                        EXPECT_EQ(Everything(copy), Everything(game));
                    }
                }
            }
        }

    }  // namespace

    TEST(MahjongSeatedGameActionsTest, ActionsAreAcceptedExactlyWhenListedThroughHandsAndTheClaimWindow) {
        for (int round = 0; round < kProbedSeeds; ++round) {
            MahjongSeatedGame game = StartedGame(kSeed + static_cast<uint64_t>(round), kShortMatchOptions);
            int step = 0;
            while (PhaseIs(game, SessionPhase::Playing) && step < kStepLimit) {
                if (step % kProbeEvery == 0) {
                    ASSERT_NO_FATAL_FAILURE(ExpectAcceptedExactlyWhenListed(game));
                }
                ASSERT_TRUE(StepOnce(game));
                ++step;
            }
            ASSERT_TRUE(PhaseIs(game, SessionPhase::HandOver));
            ASSERT_NO_FATAL_FAILURE(ExpectAcceptedExactlyWhenListed(game));
        }
        const MahjongSeatedGame window = GameWith(PriorityWindow());
        ASSERT_NO_FATAL_FAILURE(ExpectAcceptedExactlyWhenListed(window));
    }

    // ----- the ready check -----

    TEST(MahjongSeatedGameReadyTest, AFinishedHandWaitsForAllFourSeatsAndThenDealsTheNextOne) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(PlayToHandOver(game));
        const size_t settled = game.GetMatch().History().size();

        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(ActionsTextOf(game, seat), R"([{"type":"next_hand"}])") << "seat " << seat;
            const SeatViewDoc view(game, seat);
            EXPECT_EQ(Str(Member(view, "phase")), "hand_over");
            EXPECT_TRUE(Member(view, "result").IsObject());
            EXPECT_EQ(Raw(Member(view, "ready")), "[false,false,false,false]");
        }

        uint64_t version = game.GetStateVersion();
        Array<bool, kSeatCount> ready{};
        for (int seat = 0; seat < kSeatCount - 1; ++seat) {
            const auto done = PerformSeatText(game, seat, kNextHand);
            ASSERT_TRUE(done.has_value()) << seat;
            const String answer = OutcomeText(**done);
            const ParsedDoc outcome(Viewed(answer));
            EXPECT_FALSE(Member(outcome, "settlement").IsValid()) << "one seat's next_hand does not settle";
            EXPECT_EQ(Str(Member(outcome, "phase")), "hand_over");
            EXPECT_GT(game.GetStateVersion(), version) << "every flag set bumps the version";
            version = game.GetStateVersion();
            ready[static_cast<size_t>(seat)] = true;
            EXPECT_EQ(Raw(Member(SeatViewDoc(game, (seat + 1) % kSeatCount), "ready")), ReadyText(ready));
            EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, seat)));
            EXPECT_FALSE(ComputerActionText(game, seat).has_value());
            EXPECT_EQ(CodeOf(PerformSeatText(game, seat, kNextHand)), "not_your_turn") << "a second next_hand from the same seat";
            EXPECT_EQ(game.GetStateVersion(), version);
            EXPECT_EQ(game.GetMatch().History().size(), settled);
        }

        const auto last = PerformSeatText(game, kSeatCount - 1, kNextHand);
        ASSERT_TRUE(last.has_value());
        const String answer = OutcomeText(**last);
        ExpectCanonical(Viewed(answer));
        const ParsedDoc outcome(Viewed(answer));
        const JsonView settlement = Member(outcome, "settlement");
        ASSERT_TRUE(settlement.IsObject()) << answer.c_str();
        for (const char* key : {"kind", "winner", "scores", "deltas"}) {
            EXPECT_TRUE(Member(settlement, key).IsValid()) << key;
        }
        EXPECT_EQ(settlement.Size(), 4u);
        EXPECT_GT(game.GetStateVersion(), version);
        EXPECT_EQ(game.GetMatch().History().size(), settled + 1);
        EXPECT_EQ(Str(Member(outcome, "phase")), "playing");
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const SeatViewDoc view(game, seat);
            EXPECT_EQ(Raw(Member(view, "ready")), "[false,false,false,false]");
            EXPECT_FALSE(Member(view, "result").IsValid()) << "the next hand is dealt";
        }
        EXPECT_NE(FirstSeatWithAction(game), -1);
    }

    TEST(MahjongSeatedGameReadyTest, ANextHandWhilePlayingIsRefusedAndTheMatchEndsWithNoActions) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const Seat actor = game.GetMatch().Hand().CurrentSeat();
        EXPECT_EQ(CodeOf(PerformSeatText(game, actor, kNextHand)), "illegal_action");

        for (int step = 0; step < kStepLimit && !game.IsFinished(); ++step) {
            ASSERT_TRUE(StepOnce(game));
        }
        ASSERT_TRUE(game.IsFinished());
        for (int seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_TRUE(IsEmptyList(SeatActionsDoc(game, seat)));
            EXPECT_FALSE(ComputerActionText(game, seat).has_value());
            EXPECT_EQ(CodeOf(PerformSeatText(game, seat, kNextHand)), "not_your_turn");
            const SeatViewDoc view(game, seat);
            EXPECT_EQ(Str(Member(view, "phase")), "match_over");
            EXPECT_TRUE(Member(view, "result").IsValid());
        }
    }

    // ----- the computer seats -----

    TEST(MahjongSeatedGameComputerTest, ComputersPlayAWholeShortMatchWithEveryActionAccepted) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        int steps = 0;
        while (!game.IsFinished()) {
            ASSERT_LT(steps++, kStepLimit);
            const uint64_t before = game.GetStateVersion();
            bool someoneActs = false;
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const Optional<String> action = ComputerActionText(game, seat);
                const SeatActionsDoc actions(game, seat);
                EXPECT_EQ(action.has_value(), !IsEmptyList(actions)) << "seat " << seat;
                if (action) {
                    EXPECT_TRUE(IsListed(actions, Viewed(*action))) << "seat " << seat << " " << action->c_str();
                    someoneActs = true;
                }
            }
            ASSERT_TRUE(someoneActs) << "no seat can act while the match is on";
            ASSERT_TRUE(StepOnce(game));
            ASSERT_GT(game.GetStateVersion(), before);
        }
        EXPECT_EQ(game.GetMatch().GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(game.GetMatch().HandsPlayed(), kShortMatchHands);
        EXPECT_FALSE(ComputerActionText(game, 0).has_value());
    }

    TEST(MahjongSeatedGameComputerTest, AComputerAnswerIsAFunctionOfTheState) {
        for (const auto& [seed, options] : {Pair<uint64_t, const char*>{kSeed, kShortMatchOptions}, {kDecidingSeed, kLevelEightOptions}}) {
            MahjongSeatedGame game = StartedGame(seed, options);
            for (int step = 0; step < 40; ++step) {
                const int seat = FirstSeatWithAction(game);
                ASSERT_GE(seat, 0);
                const String first = Require(ComputerActionText(game, seat));
                EXPECT_EQ(Require(ComputerActionText(game, seat)), first) << "asking again changes nothing: " << options;
                ASSERT_TRUE(PerformSeatText(game, seat, first).has_value());
            }
        }
    }

    namespace {

        Array<PlanDecision::State, kSeatCount> DecisionsOf(const MahjongSeatedGame& game) {
            return {game.PlanDecisionOf(kSeat0), game.PlanDecisionOf(kSeat1), game.PlanDecisionOf(kSeat2), game.PlanDecisionOf(kSeat3)};
        }

        constexpr Array<PlanDecision::State, kSeatCount> kNoDecisions{};

        /// The computers play the first hand; every answer a seat gave stays the same to its end.
        void PlayHandKeepingAnswers(MahjongSeatedGame& game) {
            Array<PlanDecision::State, kSeatCount> answered{};
            const auto look = [&](const MahjongSeatedGame& seen) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlanDecision::State& answer = answered[static_cast<size_t>(seat)];
                    if (answer == PlanDecision::State::Unread) {
                        answer = seen.PlanDecisionOf(seat);
                    } else {
                        EXPECT_EQ(seen.PlanDecisionOf(seat), answer) << "seat " << seat;
                    }
                }
            };
            ASSERT_TRUE(PlayToHandOver(game, look));
            look(game);
        }

        bool EverySeatHasDiscarded(const MahjongSeatedGame& game) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (game.GetMatch().Hand().GetHand(seat).discardCount == 0) {
                    return false;
                }
            }
            return true;
        }

        /// The first seat with a computer's action in `first`, which `second` has to answer alike, performed in both; false when no
        /// seat has one.
        bool StepBothAlike(MahjongSeatedGame& first, MahjongSeatedGame& second) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const Optional<String> action = ComputerActionText(first, seat);
                const Optional<String> other = ComputerActionText(second, seat);
                EXPECT_EQ(action, other) << "seat " << seat;
                if (action && action == other) {
                    return PerformSeatText(first, seat, *action).has_value() && PerformSeatText(second, seat, *action).has_value();
                }
                if (action || other) {
                    return false;
                }
            }
            return false;
        }

    }  // namespace

    TEST(MahjongSeatedGameComputerTest, ALevelEightComputerKeepsItsAnswerAboutThePlanUntilTheHandIsSettled) {
        MahjongSeatedGame game = StartedGame(kDecidingSeed, kLevelEightOptions);
        EXPECT_EQ(DecisionsOf(game), kNoDecisions) << "no computer was asked yet";
        ASSERT_NO_FATAL_FAILURE(PlayHandKeepingAnswers(game));
        const Array<PlanDecision::State, kSeatCount> answered = DecisionsOf(game);
        EXPECT_TRUE(eastl::find(answered.begin(), answered.end(), PlanDecision::State::Plays) != answered.end());
        EXPECT_TRUE(eastl::find(answered.begin(), answered.end(), PlanDecision::State::Refused) != answered.end());
        EXPECT_TRUE(eastl::find(answered.begin(), answered.end(), PlanDecision::State::Late) == answered.end()) << "every seat was a computer from the deal";
        EXPECT_EQ(game.PlanDecisionOf(kNoSeat), PlanDecision::State::Unread);

        for (int seat = 0; seat < kSeatCount - 1; ++seat) {
            ASSERT_TRUE(PerformSeatText(game, seat, kNextHand).has_value());
            EXPECT_EQ(DecisionsOf(game), answered) << "the hand is not settled yet";
        }
        ASSERT_TRUE(PerformSeatText(game, kSeatCount - 1, kNextHand).has_value());
        EXPECT_EQ(DecisionsOf(game), kNoDecisions);
    }

    TEST(MahjongSeatedGameComputerTest, ANewStartForgetsTheComputersAndAFailedOneKeepsThem) {
        MahjongSeatedGame game = StartedGame(kDecidingSeed, kLevelEightOptions);
        ASSERT_NO_FATAL_FAILURE(PlayHandKeepingAnswers(game));
        const Array<PlanDecision::State, kSeatCount> answered = DecisionsOf(game);
        ASSERT_NE(answered, kNoDecisions);
        EXPECT_FALSE(StartWith(game, kDecidingSeed, R"({"level": 12})").has_value());
        EXPECT_EQ(DecisionsOf(game), answered);
        ASSERT_TRUE(StartWith(game, kDecidingSeed, kLevelEightOptions).has_value());
        EXPECT_EQ(DecisionsOf(game), kNoDecisions);
    }

    TEST(MahjongSeatedGameComputerTest, ASeatThatTurnsComputerInTheMiddleOfAHandPlaysTheWeightedProfileToItsEnd) {
        MahjongSeatedGame persons = StartedGame(kDecidingSeed, kLevelSevenOptions);
        MahjongSeatedGame eight = StartedGame(kDecidingSeed, kLevelEightOptions);
        MahjongSeatedGame seven = StartedGame(kDecidingSeed, kLevelEightOptions);
        seven.SetComputerProfile(&kLevel7Profile);
        while (!EverySeatHasDiscarded(persons)) {
            ASSERT_TRUE(PhaseIs(persons, SessionPhase::Playing));
            const int seat = FirstSeatWithAction(persons);
            ASSERT_GE(seat, 0);
            const String action = Require(ComputerActionText(persons, seat));
            for (MahjongSeatedGame* game : {&persons, &eight, &seven}) {
                ASSERT_TRUE(PerformSeatText(*game, seat, action).has_value());
            }
        }
        EXPECT_EQ(DecisionsOf(eight), kNoDecisions) << "the persons moved, no computer of this room";

        for (int step = 0; step < kStepLimit && PhaseIs(seven, SessionPhase::Playing); ++step) {
            ASSERT_TRUE(StepBothAlike(seven, eight));
        }
        EXPECT_TRUE(PhaseIs(eight, SessionPhase::HandOver));
        for (const PlanDecision::State state : DecisionsOf(eight)) {
            EXPECT_TRUE(state == PlanDecision::State::Late || state == PlanDecision::State::Unread) << "an unasked seat reads nothing";
        }
        const Array<PlanDecision::State, kSeatCount> late = DecisionsOf(eight);
        EXPECT_TRUE(eastl::find(late.begin(), late.end(), PlanDecision::State::Late) != late.end());

        // As computers from the deal the two levels part in this hand, so what is equal above says something.
        MahjongSeatedGame fromTheDeal = StartedGame(kDecidingSeed, kLevelEightOptions);
        MahjongSeatedGame fromTheDealBySeven = StartedGame(kDecidingSeed, kLevelEightOptions);
        fromTheDealBySeven.SetComputerProfile(&kLevel7Profile);
        ASSERT_TRUE(PlayToHandOver(fromTheDeal));
        ASSERT_TRUE(PlayToHandOver(fromTheDealBySeven));
        EXPECT_NE(Everything(fromTheDeal), Everything(fromTheDealBySeven));
    }

    TEST(MahjongSeatedGameComputerTest, TheMixedSeedDependsOnTheVersionAndTheMatchSeed) {
        EXPECT_EQ(MixSeed(5, 3), MixSeed(5, 3));
        EXPECT_NE(MixSeed(5, 3), MixSeed(5, 4));
        EXPECT_NE(MixSeed(5, 3), MixSeed(6, 3));
    }

    namespace {

        /// Every view of every seat after every step of a match, as one text.
        String Transcript(uint64_t seed) {
            MahjongSeatedGame game = StartedGame(seed, kShortMatchOptions);
            String text;
            for (int step = 0; step < kStepLimit && !game.IsFinished(); ++step) {
                AppendFormat(text, "{}", Everything(game));
                if (!StepOnce(game)) {
                    break;
                }
            }
            AppendFormat(text, "{}", Everything(game));
            return text;
        }

    }  // namespace

    TEST(MahjongSeatedGameComputerTest, OneSeedAndOptionsGiveOneSequenceOfViewsAndAnotherSeedDoesNot) {
        const String first = Transcript(kSeed);
        EXPECT_EQ(first, Transcript(kSeed));
        EXPECT_NE(first, Transcript(kSeed + 1));
    }

    // ----- what a view holds -----

    namespace {

        Set<String> KeysOf(JsonView object) {
            Set<String> keys;
            for (const JsonMember member : object.Members()) {
                keys.insert(String(member.key.Text().value_or(StringView())));
            }
            return keys;
        }

    }  // namespace

    TEST(MahjongSeatedGameViewTest, AViewHoldsOnlyTheOwnTilesWhileTheHandIsPlayedAndNoKindOrLevel) {
        const Set<String> topKeys = {"phase", "seat",        "seatWind",   "roundWind", "east",  "hand",   "turn",         "seats", "discards",
                                     "wall",  "handsPlayed", "handsTotal", "version",   "ready", "format", "hintsAllowed", "rules"};
        const Set<String> seatKeys = {"wind", "score", "concealedCount", "melds", "concealedKongs", "bonus", "discardCount", "calling"};
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const SeatViewDoc view(game, seat);
                EXPECT_EQ(KeysOf(view), topKeys) << "seat " << seat << " step " << step;
                EXPECT_EQ(IntMember(view, "seat"), seat);
                const JsonView seats = Member(view, "seats");
                EXPECT_EQ(Member(view, "hand").Size(), static_cast<size_t>(IntMember(ItemAt(seats, static_cast<size_t>(seat)), "concealedCount")));
                EXPECT_EQ(Raw(Member(view, "hand")), TilesText(game.GetMatch().Hand().GetHand(seat).concealed)) << "seat " << seat << " step " << step;
                ASSERT_EQ(seats.Size(), static_cast<size_t>(kSeatCount));
                for (const JsonView entry : seats.Items()) {
                    EXPECT_EQ(KeysOf(entry), seatKeys);
                }
                for (const JsonView meld : Member(ItemAt(seats, static_cast<size_t>(seat)), "melds").Items()) {
                    EXPECT_TRUE(Member(meld, "tiles").IsValid());
                }
            }
            ASSERT_TRUE(StepOnce(game));
        }
    }

    // The seat rule field by field: a seat's own `hand` is the truth, of every other seat only the count reaches it, no hidden hand is
    // written under any key, and `result` (all four hands) appears only when the hand is not played any more.
    TEST(MahjongSeatedGameViewTest, TheViewOfASeatHoldsItsOwnHandAndOnlyTheCountsOfTheOthers) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        int checked = 0;
        for (int step = 0; step < kStepLimit; ++step) {
            const bool playing = PhaseIs(game, SessionPhase::Playing);
            const Match& match = game.GetMatch();
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const String text = ViewTextOf(game, seat);
                const ParsedDoc view(Viewed(text));
                EXPECT_EQ(Member(view, "result").IsValid(), !playing) << "seat " << seat << " step " << step;
                EXPECT_EQ(Raw(Member(view, "hand")), TilesText(match.Hand().GetHand(seat).concealed)) << "seat " << seat << " step " << step;
                const JsonView seats = Member(view, "seats");
                for (int owner = 0; owner < kSeatCount; ++owner) {
                    const PlayerHand& truth = match.Hand().GetHand(owner);
                    EXPECT_EQ(static_cast<size_t>(IntMember(ItemAt(seats, static_cast<size_t>(owner)), "concealedCount")), truth.concealed.size()) << "seat " << seat << " of " << owner;
                    if (playing && owner != seat && !truth.concealed.empty()) {
                        EXPECT_EQ(text.find(TilesText(truth.concealed)), String::npos) << "the hand of seat " << owner << " is in the view of seat " << seat;
                        EXPECT_FALSE(Member(ItemAt(seats, static_cast<size_t>(owner)), "hand").IsValid());
                        EXPECT_FALSE(Member(ItemAt(seats, static_cast<size_t>(owner)), "concealed").IsValid());
                    }
                }
                ++checked;
            }
            if (game.IsFinished() || !StepOnce(game)) {
                break;
            }
        }
        EXPECT_GT(checked, kSeatCount * 100) << "a whole match was walked";
    }

    TEST(MahjongSeatedGameViewTest, EveryViewOfAStartedGameCarriesTheFormatNumberAndTheEmptyOneBeforeStartDoesNot) {
        const MahjongSeatedGame fresh;
        EXPECT_FALSE(Member(SeatViewDoc(fresh, 0), "format").IsValid());
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
            ASSERT_TRUE(StepOnce(game));
        }
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const SeatViewDoc view(game, seat);
            ASSERT_TRUE(Member(view, "format").IsValid()) << seat;
            EXPECT_EQ(IntMember(view, "format"), kOnlineViewFormat) << seat;
        }
        EXPECT_EQ(IntMember(SeatViewDoc(StartedGame(kSeed, kShortMatchOptions), 2), "format"), kOnlineViewFormat);
    }

    TEST(MahjongSeatedGameViewTest, TheOtherSeatsConcealedKongsAreOnlyCountedInAView) {
        MahjongSeatedGame game = GameWith(EastKongModel());
        ASSERT_TRUE(IsListed(SeatActionsDoc(game, kSeat0), kConcealedKongAction));
        ASSERT_TRUE(PerformSeatText(game, kSeat0, kConcealedKongAction).has_value());
        ASSERT_EQ(game.GetMatch().Hand().GetHand(kSeat0).melds.size(), 1u);

        // a concealed kong lies face down for the others: only `concealedKongs` of a seat says one exists
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const String text = ViewTextOf(game, seat);
            ExpectCanonical(Viewed(text));
            const ParsedDoc view(Viewed(text));
            const JsonView owner = ItemAt(Member(view, "seats"), 0);
            EXPECT_EQ(IntMember(owner, "concealedKongs"), 1) << "seat " << seat;
            if (seat == kSeat0) {
                EXPECT_EQ(Member(owner, "melds").Size(), 1u) << "the owner sees its own kong";
                // the kong was neither claimed nor taken from a seat: the members are there and `null`
                const JsonView meld = ItemAt(Member(owner, "melds"), 0);
                EXPECT_TRUE(Member(meld, "from").IsNull()) << Raw(meld).c_str();
                EXPECT_TRUE(Member(meld, "claimed").IsNull()) << Raw(meld).c_str();
                continue;
            }
            EXPECT_TRUE(IsEmptyList(Member(owner, "melds"))) << "seat " << seat << " sees the kong of seat 0";
            EXPECT_EQ(text.find("\"Ew\""), String::npos) << "no tile of the kong in the view of seat " << seat;
        }
    }

    TEST(MahjongSeatedGameViewTest, AFinishedHandShowsAllFourHandsInResultAndTheReadyFlags) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_FALSE(Member(SeatViewDoc(game, seat), "result").IsValid()) << "no result while the hand is played";
            }
            ASSERT_TRUE(StepOnce(game));
        }
        ASSERT_TRUE(PhaseIs(game, SessionPhase::HandOver));
        for (int seat = 0; seat < kSeatCount; ++seat) {
            const SeatViewDoc view(game, seat);
            ASSERT_TRUE(Member(view, "result").IsValid());
            ASSERT_TRUE(Member(view, "ready").IsValid());
            const JsonView seats = Member(Member(view, "result"), "seats");
            ASSERT_EQ(seats.Size(), static_cast<size_t>(kSeatCount));
            for (int owner = 0; owner < kSeatCount; ++owner) {
                const PlayerHand& truth = game.GetMatch().Hand().GetHand(owner);
                EXPECT_EQ(Raw(Member(ItemAt(seats, static_cast<size_t>(owner)), "concealed")), TilesText(truth.concealed));
            }
        }
    }

    // What the texts a room sends are, as bytes: canonical (keys in byte order, compact) and with the nulls the client reads with a null
    // check present as `null`, not absent (`ReadOnlineView` refuses a missing member).
    TEST(MahjongSeatedGameViewTest, EveryTextOfAPlayedMatchIsCanonicalAndKeepsItsNulls) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        int claims = 0;
        int nullPending = 0;
        int nullCurrent = 0;
        int handsOver = 0;
        for (int step = 0; step < kStepLimit; ++step) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const String text = ViewTextOf(game, seat);
                const String actions = ActionsTextOf(game, seat);
                ExpectCanonical(Viewed(text));
                ExpectCanonical(Viewed(actions));
                const ParsedDoc view(Viewed(text));
                const JsonView turn = Member(view, "turn");
                const JsonView current = Member(turn, "current");
                const JsonView pending = Member(turn, "pendingTile");
                EXPECT_TRUE(current.IsValid() && pending.IsValid()) << text.c_str();
                EXPECT_EQ(Member(view, "seat").AsInt64().value_or(-1), seat) << "`seat` of a view is a number";
                const String phase = Str(Member(turn, "phase"));
                if (phase == "claim") {
                    ++claims;
                    EXPECT_TRUE(pending.IsString());
                } else if (phase == "discard") {
                    EXPECT_TRUE(pending.IsNull());
                    EXPECT_TRUE(current.IsInteger());
                    nullPending += pending.IsNull() ? 1 : 0;
                } else if (phase == "finished") {
                    EXPECT_TRUE(current.IsNull());
                    nullCurrent += current.IsNull() ? 1 : 0;
                }
                const JsonView result = Member(view, "result");
                if (result.IsValid()) {
                    // the members a client reads with a null check, whether or not the hand was won
                    for (const char* key : {"from", "winner", "winningTile", "source"}) {
                        EXPECT_TRUE(Member(result, key).IsValid()) << key << " " << text.c_str();
                    }
                    for (const JsonView hand : Member(result, "seats").Items()) {
                        EXPECT_TRUE(Member(Member(hand, "breakdown"), "limitHand").IsValid()) << text.c_str();
                    }
                    if (seat == 0) {
                        ++handsOver;
                    }
                }
            }
            if (game.IsFinished()) {
                break;
            }
            const int seat = FirstSeatWithAction(game);
            ASSERT_GE(seat, 0);
            const auto done = PerformSeatText(game, seat, Require(ComputerActionText(game, seat)));
            ASSERT_TRUE(done.has_value());
            ExpectCanonical(Viewed(OutcomeText(**done)));
        }
        EXPECT_GT(claims, 0) << "the walk met a claim window";
        EXPECT_GT(nullPending, 0);
        EXPECT_GT(nullCurrent, 0) << "the walk met a finished hand";
        EXPECT_GT(handsOver, 0);
    }

    TEST(MahjongSeatedGameViewTest, TheSharedBuilderWritesNoKindNorLevelWithoutThemAndTheControlKeepsThem) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const SeatViewDoc view(game, 0);
        EXPECT_FALSE(Member(view, "level").IsValid());
        EXPECT_FALSE(Member(view, "levels").IsValid());
        for (const JsonView entry : Member(view, "seats").Items()) {
            EXPECT_FALSE(Member(entry, "kind").IsValid());
        }

        const Match& match = game.GetMatch();
        const SeatSetup kinds = kDefaultSeatSetup;
        const SeatLevels levels = UniformLevels(ComputerLevel{kLowLevel});
        StateJsonContext context{match};
        context.phase = PhaseOfMatch(match);
        context.version = 3;
        context.viewSeat = 0;
        context.kinds = &kinds;
        context.levels = &levels;
        const String text = WriteToText([&](JsonWriter& writer) { WriteTableState(writer, context, MakeTableView(match.Hand(), 0)); });
        const ParsedDoc full(Viewed(text));
        EXPECT_EQ(Raw(Member(full, "levels")), "[1,1,1,1]");
        EXPECT_EQ(IntMember(full, "level"), 1);
        EXPECT_EQ(Str(Member(ItemAt(Member(full, "seats"), 0), "kind")), "person");
        EXPECT_EQ(Str(Member(ItemAt(Member(full, "seats"), 1), "kind")), "computer");
        EXPECT_EQ(IntMember(full, "version"), 3);
    }

    TEST(MahjongSeatedGameViewTest, ThePhaseOfAMatchFollowsTheRuleOfTheSession) {
        Match match;
        EXPECT_EQ(PhaseOfMatch(match), SessionPhase::MatchOver) << "a match that is not in a hand is over, as TableSession reports it";
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        EXPECT_EQ(PhaseOfMatch(match), SessionPhase::Playing);
    }

    // ----- the bytes of the room -----

    // The literals are the objects the documented format gives for each position (the tiles of each seat in the order of the tile ids, the
    // public table, `ready` all false, `format` 2, the classic `rules`, `hintsAllowed` false), dumped by `python3 -c 'import json; print(json.dumps(obj,
    // sort_keys=True, separators=(",", ":"), ensure_ascii=False))'`: made from the positions' description, not from the writer. A `null`
    // member is written as `null`.

    namespace {

        /// The outcome of @p action of @p seat, as the room writes it to every seat.
        String OutcomeOf(MahjongSeatedGame& game, int seat, StringView action) {
            const auto done = PerformSeatText(game, seat, action);
            EXPECT_TRUE(done.has_value()) << String(action).c_str();
            return done ? OutcomeText(**done) : String();
        }

    }  // namespace

    // Seat 3 has discarded 4p after a lap of Wd, Gd and Nw (seat 2 declared its calling hand with the Nw): 52 tiles dealt, 16 reserved
    // and 4 drawn leave 64 in the wall; the version is the start's and the announcement of the laid position.
    TEST(MahjongSeatedGamePinTest, TheViewsAndTheActionsOfAClaimWindowAreTheseTexts) {
        MahjongSeatedGame game = GameWith(PriorityWindow());
        EXPECT_EQ(ViewTextOf(game, 0),
                  R"({"discards":[{"seat":0,"tile":"Wd"},{"seat":1,"tile":"Gd"},{"seat":2,"tile":"Nw"},{"seat":3,"tile":"4p"}],"east":0,"format":2,)"
                  R"("hand":["3p","5p","1s","2s","4s","7s","8s","1m","4m","7m","Sw","Ww","Gd"],"handsPlayed":0,"handsTotal":8,"hintsAllowed":false,)"
                  R"("phase":"playing","ready":[false,false,false,false],"roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":0,"seatWind":"East","seats":[{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"East"},{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"South"},{"bonus":[],)"
                  R"("calling":true,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"West"},{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"North"}],)"
                  R"("turn":{"current":3,"pendingTile":"4p","phase":"claim","yourTurn":true},"version":2,"wall":64})");
        EXPECT_EQ(ViewTextOf(game, 3),
                  R"({"discards":[{"seat":0,"tile":"Wd"},{"seat":1,"tile":"Gd"},{"seat":2,"tile":"Nw"},{"seat":3,"tile":"4p"}],"east":0,"format":2,)"
                  R"("hand":["2p","5p","8p","2s","5s","8s","9s","2m","5m","8m","Nw","Rd","Wd"],"handsPlayed":0,"handsTotal":8,"hintsAllowed":false,)"
                  R"("phase":"playing","ready":[false,false,false,false],"roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":3,"seatWind":"North","seats":[{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"East"},{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"South"},{"bonus":[],)"
                  R"("calling":true,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"West"},{"bonus":[],)"
                  R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"melds":[],"score":2000,"wind":"North"}],)"
                  R"("turn":{"current":3,"pendingTile":"4p","phase":"claim","yourTurn":false},"version":2,"wall":64})");
        EXPECT_EQ(ActionsTextOf(game, 0), R"([{"claim":"chow","first":"3p","type":"claim"},{"type":"pass"}])");
        EXPECT_EQ(ActionsTextOf(game, 1), R"([{"claim":"pung","type":"claim"},{"type":"pass"}])");
        EXPECT_EQ(ActionsTextOf(game, 3), R"([])");
        EXPECT_EQ(OutcomeOf(game, 1, kPass), R"({"phase":"playing","version":3})");
        EXPECT_EQ(OutcomeOf(game, 0, R"({"claim":"chow","first":"3p","type":"claim"})"), R"({"applied":{"claim":"chow","first":"3p","type":"claim"},"phase":"playing","version":4})");
    }

    TEST(MahjongSeatedGamePinTest, TheActionsAndTheOutcomesOfADiscardAndOfAConcealedKongAreTheseTexts) {
        const MahjongSeatedGame start = GameWith(EastKongModel());
        EXPECT_EQ(ActionsTextOf(start, kSeat0), R"([{"declareCalling":false,"tile":"1p","type":"discard"},{"declareCalling":false,"tile":"4p","type":"discard"},)"
                                                R"({"declareCalling":false,"tile":"7p","type":"discard"},{"declareCalling":false,"tile":"1s","type":"discard"},)"
                                                R"({"declareCalling":false,"tile":"4s","type":"discard"},{"declareCalling":false,"tile":"7s","type":"discard"},)"
                                                R"({"declareCalling":false,"tile":"1m","type":"discard"},{"declareCalling":false,"tile":"4m","type":"discard"},)"
                                                R"({"declareCalling":false,"tile":"7m","type":"discard"},{"declareCalling":false,"tile":"Ew","type":"discard"},)"
                                                R"({"declareCalling":false,"tile":"Gd","type":"discard"},{"tile":"Ew","type":"concealed_kong"}])");
        MahjongSeatedGame discarding = start;
        EXPECT_EQ(OutcomeOf(discarding, kSeat0, R"({"declareCalling":false,"tile":"Gd","type":"discard"})"),
                  R"({"applied":{"declareCalling":false,"tile":"Gd","type":"discard"},"phase":"playing","version":3})");
        MahjongSeatedGame kong = start;
        EXPECT_EQ(OutcomeOf(kong, kSeat0, kConcealedKongAction), R"({"applied":{"type":"concealed_kong"},"phase":"playing","version":3})");
        // the owner's own kong carries its `null` members
        const SeatViewDoc owner(kong, kSeat0);
        EXPECT_EQ(Raw(ItemAt(Member(ItemAt(Member(owner, "seats"), 0), "melds"), 0)),
                  R"({"claimed":null,"concealed":true,"from":null,"fromDiscard":false,"kind":"kong","tiles":["Ew","Ew","Ew","Ew"]})");
    }

    // Four quiet hands and no wall: the hand is drawn at once, so nothing is won, paid or scored; the ready check is all that moves.
    TEST(MahjongSeatedGamePinTest, TheReadyCheckOfADrawnHandIsTheseTexts) {
        MahjongSeatedGame game = GameWith(DrawnHand());
        EXPECT_EQ(
            ViewTextOf(game, 1),
            R"({"discards":[],"east":0,"format":2,"hand":["2p","5p","8p","2s","5s","8s","2m","5m","8m","Ww","Nw","Wd","Gd"],"handsPlayed":0,)"
            R"("handsTotal":8,"hintsAllowed":false,"phase":"hand_over","ready":[false,false,false,false],"result":{"deltas":[0,0,0,0],)"
            R"("from":null,"kind":"drawn","lastLiveTile":false,"loose":false,"scores":[0,0,0,0],"seats":[{"bonus":[],"breakdown":{"doubles":0,)"
            R"("limitHand":null,"lines":[],"points":0,"raw":0,"score":0,"won":false},"concealed":["1p","4p","7p","1s","2s","4s","7s","8s","1m",)"
            R"("4m","7m","Sw","Ww"],"melds":[]},{"bonus":[],"breakdown":{"doubles":0,"limitHand":null,"lines":[],"points":0,"raw":0,"score":0,)"
            R"("won":false},"concealed":["2p","5p","8p","2s","5s","8s","2m","5m","8m","Ww","Nw","Wd","Gd"],"melds":[]},{"bonus":[],)"
            R"("breakdown":{"doubles":0,"limitHand":null,"lines":[],"points":0,"raw":0,"score":0,"won":false},"concealed":["3p","6p","9p","3s",)"
            R"("6s","9s","3m","6m","9m","Sw","Ww","Nw","Wd"],"melds":[]},{"bonus":[],"breakdown":{"doubles":0,"limitHand":null,"lines":[],)"
            R"("points":0,"raw":0,"score":0,"won":false},"concealed":["3p","6p","9p","3s","6s","9s","3m","6m","9m","Sw","Ww","Nw","Gd"],)"
            R"("melds":[]}],"source":null,"winner":null,"winningTile":null},"roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":1,"seatWind":"South","seats":[{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"East"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"South"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"West"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"North"}],)"
            R"("turn":{"current":null,"pendingTile":null,"phase":"finished","yourTurn":false},"version":2,"wall":0})");
        EXPECT_EQ(ActionsTextOf(game, 2), R"([{"type":"next_hand"}])");
        EXPECT_EQ(OutcomeOf(game, 0, kNextHand), R"({"applied":{"type":"next_hand"},"phase":"hand_over","version":3})");
        EXPECT_EQ(
            ViewTextOf(game, 1),
            R"({"discards":[],"east":0,"format":2,"hand":["2p","5p","8p","2s","5s","8s","2m","5m","8m","Ww","Nw","Wd","Gd"],"handsPlayed":0,)"
            R"("handsTotal":8,"hintsAllowed":false,"phase":"hand_over","ready":[true,false,false,false],"result":{"deltas":[0,0,0,0],"from":null,)"
            R"("kind":"drawn","lastLiveTile":false,"loose":false,"scores":[0,0,0,0],"seats":[{"bonus":[],"breakdown":{"doubles":0,)"
            R"("limitHand":null,"lines":[],"points":0,"raw":0,"score":0,"won":false},"concealed":["1p","4p","7p","1s","2s","4s","7s","8s","1m",)"
            R"("4m","7m","Sw","Ww"],"melds":[]},{"bonus":[],"breakdown":{"doubles":0,"limitHand":null,"lines":[],"points":0,"raw":0,"score":0,)"
            R"("won":false},"concealed":["2p","5p","8p","2s","5s","8s","2m","5m","8m","Ww","Nw","Wd","Gd"],"melds":[]},{"bonus":[],)"
            R"("breakdown":{"doubles":0,"limitHand":null,"lines":[],"points":0,"raw":0,"score":0,"won":false},"concealed":["3p","6p","9p","3s",)"
            R"("6s","9s","3m","6m","9m","Sw","Ww","Nw","Wd"],"melds":[]},{"bonus":[],"breakdown":{"doubles":0,"limitHand":null,"lines":[],)"
            R"("points":0,"raw":0,"score":0,"won":false},"concealed":["3p","6p","9p","3s","6s","9s","3m","6m","9m","Sw","Ww","Nw","Gd"],)"
            R"("melds":[]}],"source":null,"winner":null,"winningTile":null},"roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":1,"seatWind":"South","seats":[{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"East"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"South"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"West"},{"bonus":[],)"
            R"("calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":2000,"wind":"North"}],)"
            R"("turn":{"current":null,"pendingTile":null,"phase":"finished","yourTurn":false},"version":3,"wall":0})");
        EXPECT_EQ(OutcomeOf(game, 1, kNextHand), R"({"applied":{"type":"next_hand"},"phase":"hand_over","version":4})");
        EXPECT_EQ(OutcomeOf(game, 2, kNextHand), R"({"applied":{"type":"next_hand"},"phase":"hand_over","version":5})");
        EXPECT_EQ(OutcomeOf(game, 3, kNextHand), R"({"applied":{"type":"next_hand"},"phase":"playing","settlement":{"deltas":[0,0,0,0],"kind":"drawn","scores":[0,0,0,0],)"
                                                 R"("winner":null},"version":6})");
    }

}  // namespace BECore::Mahjong::Tests
