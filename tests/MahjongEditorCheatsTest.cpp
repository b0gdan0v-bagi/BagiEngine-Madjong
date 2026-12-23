#if BE_WITH_EDITOR

#include <Apps/AppEditorTools.h>
#include <BECore/Control/ControlService.h>
#include <BECore/Control/JsonWriter.h>
#include <Common/JsonDoc.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameControlFixture.h>
#include <tests/MahjongHubTransport.h>
#include <tests/SessionTestSupport.h>

/** The cheat commands `mahjong.*` of the editor, invoked on the game of `MahjongGameControlTest` with no scene. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kChosenHand = "1p 1p 1p 2p 3p 4p 5p 6p 7p 8p 9p 9p 9p";
        constexpr const char* kCommands[] = {"deal", "hand", "finish_hand", "next_hand", "finish_match", "seat"};

        /// Arguments each command takes on a match that is being played.
        String GoodArguments(StringView command) {
            if (command == "deal") {
                return Format("{{\"hand\": \"{}\"}}", kChosenHand);
            }
            if (command == "hand") {
                return "{\"number\": 2}";
            }
            if (command == "seat") {
                return "{\"seat\": 1, \"kind\": \"person\"}";
            }
            return "{}";
        }

        /// `deal` of `kChosenHand` with the members of `extra` (", \"seed\": 5").
        String DealArguments(StringView extra = {}) {
            return Format("{{\"hand\": \"{}\"{}}}", kChosenHand, extra);
        }

        /// Every tile the hand holds, in the wall and in front of the seats, sorted: a dealt hand with no discard.
        Vector<int> DealtTileIds(const HandState& state) {
            Vector<Tile> tiles = state.loose;
            tiles.insert(tiles.end(), state.live.begin(), state.live.end());
            tiles.insert(tiles.end(), state.dead.begin(), state.dead.end());
            for (const PlayerHand& hand : state.hands) {
                tiles.insert(tiles.end(), hand.concealed.begin(), hand.concealed.end());
                tiles.insert(tiles.end(), hand.bonus.begin(), hand.bonus.end());
            }
            return SortedTileIds(tiles);
        }

        class MahjongEditorCheatsTest : public MahjongGameControlTest {
        protected:
            void SetUp() override {
                MahjongGameControlTest::SetUp();
                tools.Activate(*game, service);
            }

            void TearDown() override {
                tools.Clear();
                MahjongGameControlTest::TearDown();
            }

            std::expected<void, ControlError> Run(StringView command, StringView arguments = "{}") {
                const JsonDoc document(arguments);
                EXPECT_TRUE(document.IsParsed()) << String(arguments).c_str();
                answer.clear();
                JsonWriter writer(answer);
                return tools.Invoke(Format("mahjong.{}", command), document.Root(), writer);
            }

            /// A command that has to go through.
            void Cheat(StringView command, StringView arguments = "{}") {
                const auto done = Run(command, arguments);
                ASSERT_TRUE(done.has_value()) << String(command).c_str() << ' ' << String(arguments).c_str() << ": " << done.error().code.c_str() << ": " << done.error().message.c_str();
            }

            /// The refusal has `code` and the match, its recording and the screens are as they were.
            void ExpectRefused(StringView command, StringView arguments, StringView code) {
                const uint64_t version = Session().Version();
                const size_t recorded = game->GetRecordedEvents().size();
                const bool setup = game->IsSetupOpen();
                const auto done = Run(command, arguments);
                ASSERT_FALSE(done.has_value()) << String(command).c_str() << ' ' << String(arguments).c_str();
                EXPECT_EQ(done.error().code, code) << String(command).c_str() << ' ' << String(arguments).c_str() << ": " << done.error().message.c_str();
                EXPECT_EQ(Session().Version(), version) << String(command).c_str() << ' ' << String(arguments).c_str();
                EXPECT_EQ(game->GetRecordedEvents().size(), recorded);
                EXPECT_EQ(game->IsSetupOpen(), setup);
            }

            TableSession& Session() {
                return game->GetLocalSession();
            }

            Match& LocalMatch() {
                return game->GetLocalMatch();
            }

            HandState Captured() {
                return LocalMatch().Hand().Capture();
            }

            Array<Vector<Tile>, kSeatCount> Concealed() {
                Array<Vector<Tile>, kSeatCount> hands;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    hands[seat] = LocalMatch().Hand().GetHand(seat).concealed;
                }
                return hands;
            }

            /// The recorded events give the match of the game on a fresh one.
            void ExpectRecordingReplays() {
                Match scratch;
                const ReplayStatus replayed = ReplayMatchLog(game->GetRecordedEvents(), scratch);
                ASSERT_TRUE(replayed.has_value()) << "event " << replayed.error().index;
                EXPECT_EQ(scratch.GetPhase(), LocalMatch().GetPhase());
                EXPECT_EQ(scratch.HandsPlayed(), LocalMatch().HandsPlayed());
                EXPECT_EQ(scratch.Scores(), LocalMatch().Scores());
                EXPECT_EQ(scratch.Hand().GetPhase(), LocalMatch().Hand().GetPhase());
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    EXPECT_EQ(scratch.Hand().GetHand(seat).concealed, LocalMatch().Hand().GetHand(seat).concealed) << seat;
                }
            }

            /// A match of one person that counts in the statistics: begun as `Setup` begins one, which `Reset` of the fixture is not.
            void StartCounted(uint32_t seed = 7) {
                game->SetSeats(PersonAt(kSeat0));
                ASSERT_TRUE(game->StartMatch(seed).has_value());
            }

            /// The hand on the table played to its end at the table, a person's seat too.
            void PlayAtTheTable() {
                ComputerPlayer standIn(Session().Seed());
                ASSERT_NO_FATAL_FAILURE(PlayHandWithStandIn(Session(), LocalMatch(), standIn));
            }

            int64_t CountedHands() const {
                return TotalsOverAll(game->GetStats(), StatsSource::Device).sums.hands;
            }

            ControlService service;
            AppEditorTools tools;
            String answer;
        };

    }  // namespace

    TEST_F(MahjongEditorCheatsTest, TheGameRegistersTheSixCheats) {
        Vector<String> methods;
        for (const IntrusivePtr<AppToolCommandEntry>& entry : tools.GetCommands()) {
            methods.push_back(entry->method);
        }

        Vector<String> expected;
        for (const char* command : kCommands) {
            expected.push_back(Format("mahjong.{}", command));
        }
        EXPECT_EQ(methods, expected);
    }

    TEST_F(MahjongEditorCheatsTest, EveryCheatHasNoModelBeforeAMatch) {
        for (const char* command : kCommands) {
            ExpectRefused(command, GoodArguments(command), "no_active_model");
        }
    }

    TEST_F(MahjongEditorCheatsTest, ASuccessAnswersThePhaseTheSeedAndTheVersion) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC"})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 5")));

        EXPECT_EQ(answer, Format("{{\"phase\":\"playing\",\"seed\":5,\"version\":{}}}", Session().Version()));
    }

    TEST_F(MahjongEditorCheatsTest, ADealGivesTheSeatTheChosenTilesAndTheDraws) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP"})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"draws\": \"Ew 2s 3s\"")));

        const HandState state = Captured();
        EXPECT_EQ(state.east, kSeat0);
        EXPECT_EQ(state.drawnTile, T("Ew"));
        EXPECT_EQ(SortedTileIds(state.hands[kSeat0].concealed), SortedTileIds(Format("{} Ew", kChosenHand)));
        ASSERT_GE(state.live.size(), 2u);
        EXPECT_EQ(state.live[0], T("2s"));
        EXPECT_EQ(state.live[1], T("3s"));
        EXPECT_EQ(DealtTileIds(state), SortedTileIds(BuildTileSet(false)));
    }

    TEST_F(MahjongEditorCheatsTest, TheDealtSeatIsEastAndTheFirstPersonUnlessNamed) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "CCPP"})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));
        EXPECT_EQ(LocalMatch().East(), kSeat2);

        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seat\": 3")));
        EXPECT_EQ(LocalMatch().East(), kSeat3);
        Vector<Tile> east = LocalMatch().Hand().GetHand(kSeat3).concealed;
        ASSERT_EQ(east.size(), static_cast<size_t>(kDealtTiles) + 1);
        east.erase(eastl::find(east.begin(), east.end(), Captured().drawnTile));
        EXPECT_EQ(SortedTileIds(east), SortedTileIds(kChosenHand));
    }

    TEST_F(MahjongEditorCheatsTest, OneSeedIsOneDeal) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP"})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 5")));
        const HandState first = Captured();
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 6")));
        const HandState other = Captured();
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 5")));
        const HandState again = Captured();
        // With no seed it is the seed of the match, which is the one of the deal before
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));
        const HandState unnamed = Captured();

        EXPECT_NE(other.live, first.live);
        for (const HandState* same : {&again, &unnamed}) {
            EXPECT_EQ(same->live, first.live);
            EXPECT_EQ(same->loose, first.loose);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(same->hands[seat].concealed, first.hands[seat].concealed) << seat;
            }
        }
    }

    TEST_F(MahjongEditorCheatsTest, ADealWithFlowersLaysADrawnFlowerOpen) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PPPP", "flowers": true})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"draws\": \"F1\"")));

        const HandState state = Captured();
        const Vector<Tile>& bonus = state.hands[kSeat0].bonus;
        EXPECT_NE(eastl::find(bonus.begin(), bonus.end(), T("F1")), bonus.end());
        Vector<Tile> east = state.hands[kSeat0].concealed;
        ASSERT_EQ(east.size(), static_cast<size_t>(kDealtTiles) + 1);
        east.erase(eastl::find(east.begin(), east.end(), state.drawnTile));
        EXPECT_EQ(SortedTileIds(east), SortedTileIds(kChosenHand));
        EXPECT_EQ(DealtTileIds(state), SortedTileIds(BuildTileSet(true)));
    }

    TEST_F(MahjongEditorCheatsTest, ADealKeepsTheSettingsTheScoresTheHandsAndTheSeats) {
        const FixedStart position = MakeSamplePosition(kSeat1, 3);
        const String request = JsonWith(R"({"seats": "PPPP", "levels": [1, 2, 3, 4], "handsPlayed": 3, "scores": [250, 120, -40, 900], "settings": {"handsPerMatch": 8, "limit": 300}})", "/deal",
                                        FixedDealText(position.deal));
        ASSERT_TRUE(SetStateText(*control, request).has_value());
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));

        EXPECT_EQ(LocalMatch().HandsPlayed(), 3);
        EXPECT_EQ(LocalMatch().HandsTotal(), kShortMatchHands);
        EXPECT_EQ(LocalMatch().GetSettings().limit, 300);
        EXPECT_EQ(LocalMatch().Scores(), kSampleScores);
        EXPECT_EQ(SeatsToLetters(Session().Seats()), "PPPP");
        EXPECT_EQ(Session().Levels(), (SeatLevels{Require(LevelOf(1)), Require(LevelOf(2)), Require(LevelOf(3)), Require(LevelOf(4))}));
    }

    TEST_F(MahjongEditorCheatsTest, ADealOfAFinishedMatchIsItsLastHand) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC", "hands": 8})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_match"));
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));

        EXPECT_EQ(LocalMatch().HandsPlayed(), kShortMatchHands - 1);
        EXPECT_EQ(Session().GetPhase(), SessionPhase::Playing);
    }

    TEST_F(MahjongEditorCheatsTest, AHandNumberSetsTheCountAndTheRoundAndKeepsTheScores) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP"})"));
        const Seat east = LocalMatch().East();
        const SeatScores scores = LocalMatch().Scores();
        ASSERT_NO_FATAL_FAILURE(Cheat("hand", "{\"number\": 5}"));

        EXPECT_EQ(LocalMatch().HandsPlayed(), 4);
        EXPECT_EQ(LocalMatch().RoundWind(), Wind::South);
        EXPECT_EQ(LocalMatch().East(), east);
        EXPECT_EQ(LocalMatch().Scores(), scores);
        EXPECT_EQ(Session().GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(DealtTileIds(Captured()), SortedTileIds(BuildTileSet(false)));

        ASSERT_NO_FATAL_FAILURE(Cheat("hand", "{\"number\": 16, \"seed\": 11}"));
        EXPECT_EQ(LocalMatch().HandsPlayed(), 15);
        EXPECT_EQ(LocalMatch().RoundWind(), Wind::North);
        EXPECT_EQ(Session().Seed(), 11u);
    }

    TEST_F(MahjongEditorCheatsTest, ADealUnderRiichiHasItsSetItsWallAndKeepsHonbaAndStakes) {
        const String deal = FixedDealText(MakeSamplePosition(kSeat0, 0).deal);
        const String request = JsonWith(R"({"seats": "PPPP", "honba": 2, "tableStakes": 1, "settings": {"rules": "riichi"}})", "/deal", deal);
        ASSERT_TRUE(SetStateText(*control, request).has_value());
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", "{\"hand\": \"1p 1p 1p 2p 3p 4p 0p 6p 7p 8p 9p 9p 9p\"}"));

        const HandState state = Captured();
        EXPECT_EQ(state.loose.size(), kDoraWallShape.reserve);
        EXPECT_EQ(state.dead.size(), kDoraWallShape.dead);
        EXPECT_EQ(DealtTileIds(state), SortedTileIds(BuildTileSet(false, true)));
        EXPECT_EQ(LocalMatch().Honba(), 2);
        EXPECT_EQ(LocalMatch().TableStakes(), 1);
        // The indicators are shuffled with the wall, not the last tiles of the set in its order
        const Vector<Tile> firstDead = state.dead;
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 5")));
        EXPECT_NE(Captured().dead, firstDead);
        ExpectRecordingReplays();
    }

    TEST_F(MahjongEditorCheatsTest, AHandOfTheExtraWindIsReachedAndDealtAgain) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP", "rules": "riichi"})"));
        ASSERT_EQ(LocalMatch().HandsTotal(), 8);
        ASSERT_NO_FATAL_FAILURE(Cheat("hand", "{\"number\": 11}"));

        EXPECT_EQ(LocalMatch().HandsPlayed(), 10);
        EXPECT_EQ(LocalMatch().RoundWind(), Wind::West);
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));
        EXPECT_EQ(LocalMatch().HandsPlayed(), 10);
        ExpectRefused("hand", "{\"number\": 13}", "invalid_params");
    }

    TEST_F(MahjongEditorCheatsTest, FinishHandPlaysEverySeatAndTheRecordingReplays) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCPC", "hands": 8})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_hand"));

        EXPECT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        bool personActed = false;
        for (const MatchLogEvent& event : game->GetRecordedEvents()) {
            personActed = personActed || (event.kind == MatchLogKind::Action && event.by == SeatKind::Person);
        }
        EXPECT_TRUE(personActed);
        ExpectRecordingReplays();
        ExpectRefused("finish_hand", "{}", "illegal_action");
    }

    TEST_F(MahjongEditorCheatsTest, NextHandSettlesAHandThatIsOver) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC"})"));
        ExpectRefused("next_hand", "{}", "illegal_action");
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_hand"));
        ASSERT_NO_FATAL_FAILURE(Cheat("next_hand"));

        EXPECT_EQ(LocalMatch().History().size(), 1u);
        EXPECT_EQ(Session().GetPhase(), SessionPhase::Playing);
        EXPECT_TRUE(Session().ActorIsPerson());
        ExpectRecordingReplays();
    }

    TEST_F(MahjongEditorCheatsTest, FinishMatchPlaysToTheEndFromAHandOverToo) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC", "hands": 8})"));
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_hand"));
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_match"));

        EXPECT_EQ(Session().GetPhase(), SessionPhase::MatchOver);
        EXPECT_EQ(LocalMatch().HandsPlayed(), kShortMatchHands);
        ExpectRecordingReplays();
        for (const char* command : {"finish_hand", "next_hand", "finish_match"}) {
            ExpectRefused(command, "{}", "illegal_action");
        }
    }

    TEST_F(MahjongEditorCheatsTest, ASeatSwitchKeepsTheTableWhereNoComputerSteps) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PCCC"));
        const Array<Vector<Tile>, kSeatCount> hands = Concealed();
        const SeatScores scores = LocalMatch().Scores();
        const uint32_t seed = Session().Seed();
        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 1, \"kind\": \"person\"}"));

        EXPECT_EQ(SeatsToLetters(Session().Seats()), "PPCC");
        EXPECT_EQ(SeatsToLetters(game->GetSeats()), "PPCC");
        EXPECT_EQ(Concealed(), hands);
        EXPECT_EQ(LocalMatch().Scores(), scores);
        EXPECT_EQ(Session().Seed(), seed);
        ASSERT_FALSE(game->GetRecordedEvents().empty());
        EXPECT_EQ(SeatsToLetters(game->GetRecordedEvents().front().seats), "PPCC");

        const uint64_t version = Session().Version();
        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 1, \"kind\": \"person\"}"));
        EXPECT_EQ(Session().Version(), version);

        // The seat to act turns computer: it plays up to the next person
        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 0, \"kind\": \"computer\"}"));
        EXPECT_EQ(SeatsToLetters(Session().Seats()), "CPCC");
        EXPECT_NE(Session().Actor(), kSeat0);
        ExpectRecordingReplays();
    }

    TEST_F(MahjongEditorCheatsTest, ASeatSwitchKeepsAClaimWindowAndAComputerAnswersIt) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.hands[0] = "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw";
        spec.hands[1] = "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd";
        spec.hands[2] = "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww";
        spec.hands[3] = "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd";
        spec.live = "1s 9s Nw";
        const String request = JsonWith(R"({"seats": "PPPP"})", "/deal", FixedDealText(MakeFixedDeal(spec)));
        ASSERT_TRUE(SetStateText(*control, request).has_value());
        Perform(ActionText(HandAction::MakeDiscard(T("5p"), false)));
        ASSERT_EQ(LocalMatch().Hand().GetPhase(), Phase::Claim);
        ASSERT_EQ(Session().Actor(), kSeat1);
        const Array<Vector<Tile>, kSeatCount> hands = Concealed();

        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 3, \"kind\": \"computer\"}"));
        EXPECT_EQ(LocalMatch().Hand().GetPhase(), Phase::Claim);
        EXPECT_EQ(Session().Actor(), kSeat1);
        EXPECT_EQ(Concealed(), hands);

        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 1, \"kind\": \"computer\"}"));
        EXPECT_NE(Session().Actor(), kSeat1);
        EXPECT_TRUE(Session().ActorIsPerson());
        ExpectRecordingReplays();
    }

    TEST_F(MahjongEditorCheatsTest, TheSeatsOfAnUnrecordedMatchAreNotSwitched) {
        game->Start();
        ASSERT_TRUE(game->GetRecordedEvents().empty());
        ASSERT_TRUE(game->IsSetupOpen());
        const SeatKind kind = Session().KindOf(kSeat1);
        ASSERT_EQ(kind, SeatKind::Computer);

        ExpectRefused("seat", "{\"seat\": 1, \"kind\": \"person\"}", "illegal_action");

        // A deal begins a recorded match, whose seats can be switched
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments()));
        EXPECT_FALSE(game->IsSetupOpen());
        ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 1, \"kind\": \"person\"}"));
        EXPECT_EQ(Session().KindOf(kSeat1), SeatKind::Person);
        game->Stop();
    }

    TEST_F(MahjongEditorCheatsTest, ACheatClosesTheScreensOverTheTable) {
        game->Start();
        game->OpenRules();
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_hand"));

        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        EXPECT_FALSE(game->IsTablePaused());
        game->Stop();
    }

    TEST_F(MahjongEditorCheatsTest, TheSeedIsTheOneOfTheMatchStartedOrResumedLast) {
        Match match;
        TableSession fresh(match);
        EXPECT_EQ(fresh.Seed(), 0u);

        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        EXPECT_EQ(Session().Seed(), 7u);
        ASSERT_NO_FATAL_FAILURE(Cheat("deal", DealArguments(", \"seed\": 9")));
        EXPECT_EQ(Session().Seed(), 9u);
        ASSERT_TRUE(fresh.ResumeMatch(game->GetRecordedEvents(), Session().Seats(), Session().Levels()).has_value());
        EXPECT_EQ(fresh.Seed(), 9u);
        MahjongSettings unplayable;
        unplayable.handsPerMatch = kUnplayableHandsPerMatch;
        EXPECT_FALSE(fresh.StartMatch(unplayable, 21, kDefaultSeatSetup).has_value());
        EXPECT_EQ(fresh.Seed(), 9u);
    }

    TEST_F(MahjongEditorCheatsTest, ARefusalChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC", "hands": 8})"));
        // One tile more than the live wall holds, none of them one the set lacks
        Vector<Tile> spare = BuildTileSet(false);
        const Vector<Tile> chosen = Require(ParseTiles(kChosenHand));
        for (const Tile tile : chosen) {
            spare.erase(eastl::find(spare.begin(), spare.end(), tile));
        }
        const size_t liveAfterDeal = kTileSetSize - kSeatCount * kDealtTiles - kLooseTiles - kDeadWallTiles;
        String tooMany;
        for (size_t i = 0; i <= liveAfterDeal; ++i) {
            tooMany.append(Format("{}{}", i == 0 ? "" : " ", ToString(spare[i])));
        }

        const String bad[] = {
            "{}",
            "{\"hand\": 5}",
            "{\"hand\": \"1p 2p\"}",
            "{\"hand\": \"1p  2p\"}",
            "{\"hand\": \"1p 1p 1p 2p 3p 4p 5p 6p 7p 8p 9p 9p F1\"}",
            "{\"hand\": \"5p 5p 5p 5p 5p 1p 2p 3p 4p 6p 7p 8p 9p\"}",
            DealArguments(", \"draws\": \"9p 9p\""),
            DealArguments(", \"draws\": \"F1\""),
            DealArguments(", \"draws\": \"??\""),
            DealArguments(", \"draws\": 1"),
            DealArguments(Format(", \"draws\": \"{}\"", tooMany)),
            DealArguments(", \"seat\": 4"),
            DealArguments(", \"seat\": -1"),
            DealArguments(", \"seat\": 4294967296"),
            DealArguments(", \"seed\": -1"),
            DealArguments(", \"seed\": 4294967296"),
        };
        for (const String& arguments : bad) {
            ExpectRefused("deal", arguments, "invalid_params");
        }
        for (const char* arguments : {"{}", "{\"number\": 0}", "{\"number\": 9}", "{\"number\": 4294967297}", "{\"number\": 1, \"seed\": -1}", "{\"number\": \"1\"}"}) {
            ExpectRefused("hand", arguments, "invalid_params");
        }
        for (const char* arguments : {"{}", "{\"seat\": 1}", "{\"kind\": \"person\"}", "{\"seat\": 4, \"kind\": \"person\"}", "{\"seat\": 4294967297, \"kind\": \"person\"}",
                                      "{\"seat\": 1, \"kind\": \"robot\"}", "{\"seat\": 1, \"kind\": 1}"}) {
            ExpectRefused("seat", arguments, "invalid_params");
        }
        ExpectRefused("next_hand", "{}", "illegal_action");
    }

    TEST_F(MahjongEditorCheatsTest, EveryCheatHasNoModelAtARoomsTable) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC"})"));
        // The links come after the world and go before it, the others go before both
        MahjongHubWorld world;
        HubClientLinks links;
        Vector<UniquePtr<HubPlayer>> others;
        ASSERT_TRUE(game->SetOnlineSettings(world.MakeClientSettings(links)));
        OnlineClient& client = game->GetOnline();
        ASSERT_TRUE(client.Host("ws://hub.test", "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        const auto pump = [&](const FunctionRef<bool()> done) {
            for (int count = 0; count < 2000 && !done(); ++count) {
                world.Advance(std::chrono::milliseconds(10));
                for (const UniquePtr<HubPlayer>& other : others) {
                    other->Update();
                }
                client.Update(world.Now());
                game->SyncOnlineTable();
            }
            return done();
        };
        ASSERT_TRUE(pump([&] { return client.Stage() == OnlineStage::Lobby; }));
        for (const char* name : {"Bo", "Cy", "Di"}) {
            others.push_back(MakeUnique<HubPlayer>(world));
            ASSERT_TRUE(others.back()->Client().Join("ws://hub.test", client.Room(), name));
            ASSERT_TRUE(pump([&] { return others.back()->Client().Stage() == OnlineStage::Lobby; }));
        }
        ASSERT_TRUE(pump([&] { return client.Lobby().canStart; }));
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(pump([&] { return game->IsOnlineTable(); }));

        for (const char* command : kCommands) {
            ExpectRefused(command, GoodArguments(command), "no_active_model");
        }
        game.Reset();  // its client goes before the world
    }

    TEST_F(MahjongEditorCheatsTest, AHandACheatFinishesIsNotCounted) {
        ASSERT_NO_FATAL_FAILURE(StartCounted());
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_hand"));
        EXPECT_EQ(CountedHands(), 0);
        ASSERT_NO_FATAL_FAILURE(Cheat("next_hand"));
        if (Session().GetPhase() == SessionPhase::Playing) {
            ASSERT_NO_FATAL_FAILURE(PlayAtTheTable());
        }
        EXPECT_EQ(CountedHands(), 0) << "nor a hand played after it";
    }

    TEST_F(MahjongEditorCheatsTest, NothingIsCountedAfterACheatDealsTheNextHand) {
        ASSERT_NO_FATAL_FAILURE(StartCounted());
        ASSERT_NO_FATAL_FAILURE(PlayAtTheTable());
        ASSERT_EQ(CountedHands(), 1);
        ASSERT_NO_FATAL_FAILURE(Cheat("next_hand"));
        if (Session().GetPhase() == SessionPhase::Playing) {
            ASSERT_NO_FATAL_FAILURE(PlayAtTheTable());
        }
        EXPECT_EQ(CountedHands(), 1);
    }

    TEST_F(MahjongEditorCheatsTest, AMatchACheatFinishesIsNotCounted) {
        ASSERT_NO_FATAL_FAILURE(StartCounted());
        ASSERT_NO_FATAL_FAILURE(Cheat("finish_match"));
        EXPECT_TRUE(game->GetStats().totals.empty());
        EXPECT_TRUE(game->GetStats().recent.empty());
    }

    // `deal`, `hand` and `seat` start the match anew, and a start counts nothing until the game says so
    TEST_F(MahjongEditorCheatsTest, TheCheatsThatStartTheMatchAnewLeaveItUncounted) {
        const Pair<const char*, String> cheats[] = {{"deal", DealArguments()}, {"hand", GoodArguments("hand")}, {"seat", "{\"seat\": 1, \"kind\": \"person\"}"}};
        for (const auto& [command, arguments] : cheats) {
            ASSERT_NO_FATAL_FAILURE(StartCounted());
            ASSERT_NO_FATAL_FAILURE(Cheat(command, arguments));
            if (StringView(command) == "seat") {
                // Back to one person, so that only the cheat keeps the match from counting
                ASSERT_NO_FATAL_FAILURE(Cheat("seat", "{\"seat\": 1, \"kind\": \"computer\"}"));
            }
            if (Session().GetPhase() == SessionPhase::Playing) {
                ASSERT_NO_FATAL_FAILURE(PlayAtTheTable());
            }
            EXPECT_EQ(CountedHands(), 0) << command;
        }
    }

}  // namespace BECore::Mahjong::Tests

#endif  // BE_WITH_EDITOR
