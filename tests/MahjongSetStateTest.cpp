#include <Common/JsonEdit.h>
#include <Common/Require.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongGameControl.h>
#include <Mahjong/MahjongSetState.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/MahjongControlTestSupport.h>

/** The reader of the `set_state` params (`MahjongSetState.h`): a pure function of the JSON and the game's defaults. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kDefaultSeed = 5;
        constexpr uint32_t kLogSeed = 41;
        constexpr uint32_t kGivenSeed = 4000000000;
        constexpr int kSecondHandPlayed = 5;
        constexpr int kLastHandOfAShortMatch = kShortMatchHands - 1;
        constexpr const char* kInvalidParams = "invalid_params";

        /// The log of the first hand of a match of four computers (the `Start`, the hand, the actions, its settlement and the next hand
        /// dealt), as the text of a `.jsonl` file.
        String LogText(Vector<MatchLogEvent>* events = nullptr) {
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            const SeatSetup computers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
            EXPECT_TRUE(session.StartMatch(MahjongSettings{}, kLogSeed, computers, ComputerLevel{1}).has_value());
            session.RunComputers();
            EXPECT_TRUE(session.NextHand().has_value());
            String text;
            for (const MatchLogEvent& event : log.Events()) {
                AppendEventLine(text, event);
            }
            if (events != nullptr) {
                *events = log.Events();
            }
            return text;
        }

        String TextOf(const Vector<MatchLogEvent>& events) {
            String text;
            for (const MatchLogEvent& event : events) {
                AppendEventLine(text, event);
            }
            return text;
        }

        /// @p text as a JSON string: what a request holds for its `log`.
        String Quoted(const String& text) {
            return WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); });
        }

        /// @p state with the value at @p pointer replaced (or added) by @p raw, a JSON text.
        String With(const String& state, StringView pointer, const char* raw) {
            return JsonWith(StringView(state.c_str(), state.size()), pointer, raw);
        }

        String With(const String& state, StringView pointer, const String& raw) {
            return With(state, pointer, raw.c_str());
        }

        String Without(const String& state, StringView pointer) {
            return JsonWithout(StringView(state.c_str(), state.size()), pointer);
        }

        /// A request that has only a log.
        String LogRequest(const String& text) {
            return With("{}", "/log", Quoted(text));
        }

        class MahjongSetStateTest : public ::testing::Test {
        protected:
            static SetStateDefaults Defaults() {
                SetStateDefaults defaults;
                defaults.seats = {SeatKind::Computer, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};
                defaults.levels = UniformLevels(ComputerLevel{1});
                defaults.settings.limit = 300;
                defaults.seed = kDefaultSeed;
                return defaults;
            }

            /// A state with the sample position's deal only.
            static String Base() {
                return With("{}", "/deal", FixedDealText(MakeSamplePosition().deal));
            }

            static std::expected<SetStateRequest, ControlError> Parse(const String& state) {
                return ParseSetState(ParsedDoc(StringView(state.c_str(), state.size())), Defaults());
            }

            /// The deal of a state that has one (a failure, and an empty deal, when it is the other form).
            static std::expected<SetStateDeal, ControlError> Read(const String& state) {
                auto request = Parse(state);
                if (!request) {
                    return std::unexpected(request.error());
                }
                const SetStateDeal* deal = std::get_if<SetStateDeal>(&*request);
                EXPECT_NE(deal, nullptr);
                return deal ? *deal : SetStateDeal{};
            }

            /// `state` is refused as `invalid_params` and the message holds `fragment`.
            static void ExpectRefused(const String& state, const char* fragment) {
                const auto read = Parse(state);
                ASSERT_FALSE(read.has_value()) << state.c_str();
                EXPECT_EQ(ErrorCodeOf(read.error()), kInvalidParams) << state.c_str();
                EXPECT_NE(String(read.error().message.c_str(), read.error().message.size()).find(fragment), String::npos)
                    << "\"" << read.error().message.c_str() << "\" lacks \"" << fragment << "\" for " << state.c_str();
            }
        };

    }  // namespace

    TEST_F(MahjongSetStateTest, ADealAloneTakesTheGamesChoices) {
        const auto read = Read(Base());
        ASSERT_TRUE(read.has_value());
        const SetStateDefaults defaults = Defaults();
        EXPECT_EQ(read->start.deal, MakeSamplePosition().deal);
        EXPECT_EQ(read->start.handsPlayed, 0);
        EXPECT_EQ(read->seed, kDefaultSeed);
        EXPECT_EQ(read->seats, defaults.seats);
        EXPECT_EQ(read->levels, defaults.levels);
        EXPECT_EQ(read->settings.limit, defaults.settings.limit);
        for (const int score : read->start.scores) {
            EXPECT_EQ(score, defaults.settings.startingScore);
        }
    }

    TEST_F(MahjongSetStateTest, EveryKeyIsRead) {
        String state = Base();
        state = With(state, "/seed", "4000000000");
        state = With(state, "/seats", "\"PPCC\"");
        state = With(state, "/levels", "[1,4,7,8]");
        state = With(state, "/settings", R"({"handsPerMatch": 8, "flowers": true, "replayDrawnHand": false, "limit": 1000, "startingScore": 1500})");
        state = With(state, "/scores", "[10,-20,30,40]");
        state = With(state, "/handsPlayed", "5");

        const auto read = Read(state);
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->seed, kGivenSeed);
        EXPECT_EQ(SeatsToLetters(read->seats), "PPCC");
        EXPECT_EQ(LevelNumber(read->levels[1]), 4);
        EXPECT_EQ(LevelNumber(read->levels[3]), 8);
        EXPECT_EQ(read->settings.handsPerMatch, kShortMatchHands);
        EXPECT_TRUE(read->settings.flowers);
        EXPECT_FALSE(read->settings.replayDrawnHand);
        EXPECT_EQ(read->settings.limit, 1000);
        EXPECT_EQ(read->settings.startingScore, 1500);
        EXPECT_EQ(read->start.scores, (SeatScores{10, -20, 30, 40}));
        EXPECT_EQ(read->start.handsPlayed, kSecondHandPlayed);
    }

    TEST_F(MahjongSetStateTest, SettingsLeftOutKeepTheGames) {
        const auto read = Read(With(Base(), "/settings", R"({"flowers": true})"));
        ASSERT_TRUE(read.has_value());
        EXPECT_TRUE(read->settings.flowers);
        EXPECT_EQ(read->settings.limit, Defaults().settings.limit);
        EXPECT_EQ(read->settings.handsPerMatch, Defaults().settings.handsPerMatch);
    }

    TEST_F(MahjongSetStateTest, OneLevelIsForEverySeat) {
        const auto read = Read(With(Base(), "/level", "7"));
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->levels, UniformLevels(*LevelOf(7)));
    }

    TEST_F(MahjongSetStateTest, ATileListIsAnArrayOrOneText) {
        String state = With(Base(), "/deal/live", R"(["Gd", "Gd", "9m"])");
        state = With(state, "/deal/loose", "\"4s 5s\"");
        const auto read = Read(state);
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->start.deal, MakeSamplePosition().deal);
    }

    TEST_F(MahjongSetStateTest, AStateOfAMatchLogIsAValidSetState) {
        const FixedStart position = MakeSamplePosition(2, kSecondHandPlayed);
        const String state = WriteToText([&](JsonWriter& writer) {
            writer.BeginObject();
            writer.Key("deal");
            WriteFixedDeal(writer, position.deal);
            writer.Key("handsPlayed");
            writer.Value(position.handsPlayed);
            writer.Key("scores");
            WriteSeatScores(writer, position.scores);
            writer.EndObject();
        });
        const auto read = Read(state);
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->start, position);
    }

    TEST_F(MahjongSetStateTest, TheLastHandOfAShortMatchIsPlayable) {
        String state = With(Base(), "/settings", R"({"handsPerMatch": 8})");
        state = With(state, "/handsPlayed", Format("{}", kLastHandOfAShortMatch).c_str());
        const auto read = Read(state);
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->start.handsPlayed, kLastHandOfAShortMatch);
    }

    TEST_F(MahjongSetStateTest, WhatIsNotAnObjectIsRefused) {
        ExpectRefused("[]", "object");
        ExpectRefused("3", "object");
        ExpectRefused("null", "object");
    }

    TEST_F(MahjongSetStateTest, TheFormIsOneOfTwo) {
        ExpectRefused("{}", "'deal'");
        ExpectRefused(With(Base(), "/log", "\"\""), "together");
    }

    TEST_F(MahjongSetStateTest, ABadDealIsRefusedWithTheMemberNamed) {
        ExpectRefused(With(Base(), "/deal", "5"), "deal");
        ExpectRefused(With(Base(), "/deal/hands/2", "\"1p 2p 3p 4p 5p 6p 7p 8p 9p Rd Wd Gd\""), "hands[2]");
        ExpectRefused(With(Base(), "/deal/hands/1", "\"1m 2m 3m 4m 5m 6m 7m 8m 9m Ew Sw Ww 9z\""), "hands[1]");
        ExpectRefused(Without(Base(), "/deal/hands/3"), "hands");
        ExpectRefused(With(Base(), "/deal/east", "4"), "east");
        ExpectRefused(With(Base(), "/deal/live", R"(["1p", 5])"), "live");
    }

    TEST_F(MahjongSetStateTest, AFifthCopyAndABonusTileWithoutFlowersAreRefusedByTheWall) {
        ExpectRefused(With(Base(), "/deal/live", "\"1p 1p 1p\""), "1p");  // hands 0 and 2 hold two copies already

        String state = With(Base(), "/deal/live", "\"F1\"");
        ExpectRefused(state, "F1");

        state = With(state, "/settings", R"({"flowers": true})");
        EXPECT_TRUE(Read(state).has_value());
    }

    TEST_F(MahjongSetStateTest, ALiveWallThatIsTooShortIsRefused) {
        ExpectRefused(With(Base(), "/deal/liveAfterDeal", "-3"), "liveAfterDeal");
    }

    TEST_F(MahjongSetStateTest, HandsPlayedIsInsideTheMatch) {
        String state = With(Base(), "/handsPlayed", "-1");
        ExpectRefused(state, "handsPlayed");
        state = With(state, "/handsPlayed", Format("{}", kFullMatchHands).c_str());
        ExpectRefused(state, "handsPlayed");
        state = With(state, "/handsPlayed", "1.5");
        ExpectRefused(state, "handsPlayed");
        state = With(state, "/handsPlayed", "\"3\"");
        ExpectRefused(state, "handsPlayed");
        state = With(state, "/settings", R"({"handsPerMatch": 8})");
        state = With(state, "/handsPlayed", Format("{}", kShortMatchHands).c_str());
        ExpectRefused(state, "handsPlayed");
    }

    TEST_F(MahjongSetStateTest, ScoresAreFourIntegers) {
        for (const char* scores : {"[1,2,3]", "[1,2,3,4,5]", "[1,2,3,1.5]", "[1,2,3,\"4\"]", "100"}) {
            ExpectRefused(With(Base(), "/scores", scores), "scores");
        }
        ExpectRefused(With(Base(), "/scores", Format("[1,2,3,{}]", kMaxScore + 1).c_str()), "scores");
    }

    TEST_F(MahjongSetStateTest, TheSeatsAndLevelsAreChecked) {
        for (const char* seats : {"\"PCC\"", "\"PCCX\"", "4"}) {
            ExpectRefused(With(Base(), "/seats", seats), "seats");
        }
        for (const char* level : {"0", "9", "10"}) {
            ExpectRefused(With(Base(), "/level", level), "'level'");
        }
        for (const char* levels : {"[1,2,3]", "[1,2,3,9]", "[1,2,3,10]"}) {
            ExpectRefused(With(Base(), "/levels", levels), "'levels'");
        }
        ExpectRefused(With(With(Base(), "/level", "3"), "/levels", "[1,2,3,4]"), "together");
    }

    TEST_F(MahjongSetStateTest, TheSeedIsAnUnsigned32BitInteger) {
        for (const char* seed : {"-1", "4294967296", "\"7\""}) {
            ExpectRefused(With(Base(), "/seed", seed), "'seed'");
        }
    }

    TEST_F(MahjongSetStateTest, TheSettingsAreChecked) {
        ExpectRefused(With(Base(), "/settings", "8"), "'settings'");
        const auto settings = [](const char* object, const char* fragment) { ExpectRefused(With(Base(), "/settings", object), fragment); };
        settings(R"({"handsPerMatch": 10})", "handsPerMatch");
        settings(R"({"handsPerMatch": "8"})", "handsPerMatch");
        settings(R"({"rules": "riichi", "handsPerMatch": 16})", "4 or 8");
        const auto riichi = Read(With(Base(), "/settings", R"({"rules": "riichi", "handsPerMatch": 4})"));
        ASSERT_TRUE(riichi.has_value()) << riichi.error().message.c_str();
        EXPECT_EQ(riichi->settings.handsPerMatch, 4);
        settings(R"({"flowers": 1})", "flowers");
        settings(R"({"replayDrawnHand": "yes"})", "replayDrawnHand");
        settings(R"({"limit": -1})", "limit");
        settings(R"({"limit": 100000000000})", "limit");
        settings(R"({"startingScore": 0.5})", "startingScore");
    }

    // ----- the form with a log -----

    TEST_F(MahjongSetStateTest, ALogTakesTheSeatsAndLevelsOfTheCall) {
        Vector<MatchLogEvent> played;
        const String text = LogText(&played);
        String state = With(With(LogRequest(text), "/seats", "\"PPCC\""), "/levels", "[3,4,5,6]");

        const auto request = Parse(state);
        ASSERT_TRUE(request.has_value());
        const SetStateLog* log = std::get_if<SetStateLog>(&*request);
        ASSERT_NE(log, nullptr);
        ASSERT_EQ(log->events.size(), played.size());
        ASSERT_FALSE(played.empty());
        EXPECT_EQ(SeatsToLetters(log->events.front().seats), "PPCC");
        EXPECT_EQ(LevelNumber(log->events.front().levels[2]), 5);
        EXPECT_EQ(log->events.front().seed, played.front().seed);
        EXPECT_EQ(log->events.back(), played.back());

        const auto defaulted = Parse(LogRequest(text));
        ASSERT_TRUE(defaulted.has_value());
        const SetStateLog* defaultLog = std::get_if<SetStateLog>(&*defaulted);
        ASSERT_NE(defaultLog, nullptr);
        ASSERT_FALSE(defaultLog->events.empty());
        EXPECT_EQ(defaultLog->events.front().seats, Defaults().seats);
        EXPECT_EQ(defaultLog->events.front().levels, Defaults().levels);

        ExpectRefused(With(LogRequest(text), "/levels", "[3,4,5,9]"), "'levels'");
        ExpectRefused(With(LogRequest(text), "/level", "10"), "'level'");
    }

    TEST_F(MahjongSetStateTest, UntilKeepsTheFirstEvents) {
        Vector<MatchLogEvent> played;
        const String log = LogRequest(LogText(&played));

        const auto kept = [&](const String& until) {
            const auto request = Parse(With(log, "/until", until));
            return Require(request ? std::get_if<SetStateLog>(&*request) : nullptr).events.size();
        };
        EXPECT_EQ(kept("1"), 1u);
        EXPECT_EQ(kept(Format("{}", played.size() - 1).c_str()), played.size() - 1);
        EXPECT_EQ(kept(Format("{}", played.size()).c_str()), played.size());

        for (const String& bad : {String("0"), String("-1"), Format("{}", played.size() + 1), String("1.5"), String("\"2\""), String("null")}) {
            ExpectRefused(With(log, "/until", bad), "until");
        }
    }

    TEST_F(MahjongSetStateTest, ABadLogIsRefusedWithTheLineNamed) {
        ExpectRefused(With("{}", "/log", "5"), "'log'");
        ExpectRefused(LogRequest(""), "no events");
        ExpectRefused(LogRequest("\n  \n"), "no events");
        ExpectRefused(LogRequest("not json"), "line 1");
        ExpectRefused(LogRequest(Format("{}{{\"event\": \"nothing\"}}\n", LogText())), "line ");
    }

    TEST_F(MahjongSetStateTest, ALogHasNoKeyOfTheDealForm) {
        const String log = LogRequest(LogText());
        for (const char* key : {"seed", "settings", "scores", "handsPlayed"}) {
            ExpectRefused(With(log, Format("/{}", key).c_str(), "{}"), key);
        }
        ExpectRefused(With(Base(), "/log", Quoted(LogText())), "together");
        ExpectRefused(With(Base(), "/until", "3"), "until");
        ExpectRefused(With(With(log, "/level", "3"), "/levels", "[1,2,3,4]"), "together");
    }

    // ----- the bounds of the rules reach every form -----

    TEST_F(MahjongSetStateTest, TheDealFormRefusesTheValuesBeyondTheBoundsAndTakesThoseAtThem) {
        String state = With(Base(), "/settings", R"({"limit": 1000000, "startingScore": -100000000})");
        EXPECT_TRUE(Parse(state).has_value());
        state = With(state, "/settings", R"({"limit": 1000001})");
        ExpectRefused(state, "settings.limit");
        state = With(state, "/settings", R"({"limit": 2147483647})");
        ExpectRefused(state, "settings.limit");
        state = With(state, "/settings", R"({"startingScore": 100000001})");
        ExpectRefused(state, "settings.startingScore");
        state = With(state, "/settings", R"({"startingScore": -2147483648})");
        ExpectRefused(state, "settings.startingScore");
        state = With(state, "/settings", "{}");
        state = With(state, "/scores", "[100000000,-100000000,0,1]");
        EXPECT_TRUE(Parse(state).has_value());
        state = With(state, "/scores", "[2147483647,0,0,0]");
        ExpectRefused(state, "scores");
    }

    TEST_F(MahjongSetStateTest, ALogWithAValueBeyondTheBoundsIsRefusedAndTheGameKeepsItsMatch) {
        IntrusivePtr<MahjongGame> game = New<MahjongGame>();
        IControllableApp& control = *game->AsControllable();
        ASSERT_TRUE(ResetText(control, R"({"seed": 3, "seats": "PCCC"})").has_value());
        const String before = Require(StateText(control));
        const uint64_t version = control.GetStateVersion();
        const uint64_t starts = game->GetLocalSession().StartCount();
        const MahjongSettings settings = game->GetSettings();

        Vector<MatchLogEvent> played;
        LogText(&played);
        ASSERT_FALSE(played.empty());
        constexpr int kIntMax = std::numeric_limits<int>::max();
        const auto changed = [&played](auto change) {
            Vector<MatchLogEvent> events = played;
            change(events.front());
            return LogRequest(TextOf(events));
        };
        const Vector<String> requests = {
            changed([](MatchLogEvent& start) { start.settings.startingScore = kIntMax; }),
            changed([](MatchLogEvent& start) { start.settings.startingScore = std::numeric_limits<int>::min(); }),
            changed([](MatchLogEvent& start) { start.settings.limit = kIntMax; }),
            changed([](MatchLogEvent& start) { start.settings.limit = kMaxLimit + 1; }),
            changed([](MatchLogEvent& start) { start.settings.limit = -1; }),
            changed([](MatchLogEvent& start) {
                start.state = MakeSamplePosition();
                start.state->scores[2] = kIntMax;
            }),
        };
        for (const String& request : requests) {
            const auto set = SetStateText(control, StringView(request.c_str(), request.size()));
            ASSERT_FALSE(set.has_value()) << request.c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), kInvalidParams);
            EXPECT_EQ(Require(StateText(control)), before);
            EXPECT_EQ(control.GetStateVersion(), version);
            EXPECT_EQ(game->GetLocalSession().StartCount(), starts);
            EXPECT_EQ(game->GetSettings().limit, settings.limit);
            EXPECT_EQ(game->GetSettings().startingScore, settings.startingScore);
        }
    }

}  // namespace BECore::Mahjong::Tests
