#include <Common/Require.h>
#include <Mahjong/MahjongOptions.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/RiichiTestSupport.h>

/** The readers of the options of `reset`, `set_state` and the room's `Start` (`MahjongOptions.h`), each alone. */
namespace BECore::Mahjong::Tests {

    using BECore::Tests::Require;

    namespace {

        /// The text as a document, which converts to the `JsonView` a reader takes and lives to the end of the call that reads it. A text
        /// that is not JSON fails the test at once.
        ParsedDoc Parse(const char* text) {
            return ParsedDoc(text);
        }

        template <typename T>
        void ExpectRefused(const std::expected<T, ControlError>& result, const char* message) {
            ASSERT_FALSE(result.has_value());
            EXPECT_EQ(result.error().code, ControlErrors::kInvalidParams);
            EXPECT_EQ(result.error().message, message);
        }

        constexpr const char* kSeedText = "'seed' has to be an integer from 0 to 4294967295";
        constexpr const char* kSeatsText = "'seats' has to be four letters, P for a person and C for a computer, such as \"PCCC\"";

    }  // namespace

    TEST(MahjongOptionReadersTest, ASeedIsReadWithinItsRange) {
        EXPECT_EQ(Require(ReadSeedOption(Parse("{}"), 7)), 7U);
        EXPECT_EQ(Require(ReadSeedOption(Parse("{\"seed\":0}"), 7)), 0U);
        EXPECT_EQ(Require(ReadSeedOption(Parse("{\"seed\":4294967295}"), 7)), 4294967295U);
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":4294967296}"), 7), kSeedText);
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":-1}"), 7), kSeedText);
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":\"3\"}"), 7), kSeedText);
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":1.5}"), 7), kSeedText);
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":18446744073709551615}"), 7), kSeedText);
    }

    TEST(MahjongOptionReadersTest, SeatsAreFourLettersOrLeftAlone) {
        SeatSetup seats = kDefaultSeatSetup;
        EXPECT_TRUE(ReadSeatsOption(Parse("{}"), seats));
        EXPECT_EQ(seats, kDefaultSeatSetup);
        EXPECT_TRUE(ReadSeatsOption(Parse("{\"seats\":\"CCCC\"}"), seats));
        EXPECT_EQ(SeatsToLetters(seats), "CCCC");
        const SeatSetup before = seats;
        ExpectRefused(ReadSeatsOption(Parse("{\"seats\":\"CCC\"}"), seats), kSeatsText);
        ExpectRefused(ReadSeatsOption(Parse("{\"seats\":\"PCCX\"}"), seats), kSeatsText);
        ExpectRefused(ReadSeatsOption(Parse("{\"seats\":4}"), seats), kSeatsText);
        EXPECT_EQ(seats, before);
    }

    TEST(MahjongOptionReadersTest, OneLevelIsReadByItsNumber) {
        ComputerLevel level = kDefaultLevel;
        EXPECT_TRUE(ReadLevelOption(Parse("{}"), level));
        EXPECT_EQ(level, kDefaultLevel);
        EXPECT_TRUE(ReadLevelOption(Parse("{\"level\":1}"), level));
        EXPECT_EQ(level, LevelOf(1));
        EXPECT_TRUE(ReadLevelOption(Parse("{\"level\":8}"), level));
        EXPECT_EQ(level, LevelOf(8));
        const String text = Format("'level' has to be {}", LevelRangeText().c_str());
        ExpectRefused(ReadLevelOption(Parse("{\"level\":0}"), level), text.c_str());
        ExpectRefused(ReadLevelOption(Parse("{\"level\":9}"), level), text.c_str());
        ExpectRefused(ReadLevelOption(Parse("{\"level\":10}"), level), text.c_str());
        ExpectRefused(ReadLevelOption(Parse("{\"level\":\"5\"}"), level), text.c_str());
        ExpectRefused(ReadLevelOption(Parse("{\"level\":9223372036854775808}"), level), text.c_str());
        EXPECT_EQ(level, LevelOf(8));
    }

    TEST(MahjongOptionReadersTest, LevelsAreFourNumbersOrOneForEverySeat) {
        SeatLevels levels = UniformLevels(kDefaultLevel);
        EXPECT_TRUE(ReadLevelOptions(Parse("{}"), levels));
        EXPECT_EQ(levels, UniformLevels(kDefaultLevel));
        EXPECT_TRUE(ReadLevelOptions(Parse("{\"levels\":[1,2,3,8]}"), levels));
        EXPECT_EQ(levels[0], LevelOf(1));
        EXPECT_EQ(levels[3], LevelOf(8));
        EXPECT_TRUE(ReadLevelOptions(Parse("{\"level\":4}"), levels));
        EXPECT_EQ(levels, UniformLevels(*LevelOf(4)));
    }

    TEST(MahjongOptionReadersTest, WrongLevelsAreRefusedAndChangeNothing) {
        SeatLevels levels = UniformLevels(*LevelOf(3));
        const String listText = Format("'levels' has to be an array of {} integers, each {}", kSeatCount, LevelRangeText().c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":[1,2,3]}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":[1,2,3,9]}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":[1,2,3,10]}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":[1,2,3,\"4\"]}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":[1,2,3,9223372036854775808]}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":5}"), levels), listText.c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"level\":0}"), levels), Format("'level' has to be {}", LevelRangeText().c_str()).c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"level\":4,\"levels\":[1,2,3,4]}"), levels), "'level' and 'levels' cannot be given together");
        EXPECT_EQ(levels, UniformLevels(*LevelOf(3)));
    }

    TEST(MahjongOptionReadersTest, HandsAreEightOrSixteenUnderTheKeyOfTheCaller) {
        int hands = kFullMatchHands;
        EXPECT_TRUE(ReadHandsOption(Parse("{}"), "hands", "hands", RuleSet{}, hands));
        EXPECT_EQ(hands, kFullMatchHands);
        EXPECT_TRUE(ReadHandsOption(Parse("{\"hands\":8}"), "hands", "hands", RuleSet{}, hands));
        EXPECT_EQ(hands, kShortMatchHands);
        EXPECT_TRUE(ReadHandsOption(Parse("{\"handsPerMatch\":16}"), "handsPerMatch", "settings.handsPerMatch", RuleSet{}, hands));
        EXPECT_EQ(hands, kFullMatchHands);
        ExpectRefused(ReadHandsOption(Parse("{\"hands\":12}"), "hands", "hands", RuleSet{}, hands), "'hands' has to be 8 or 16");
        ExpectRefused(ReadHandsOption(Parse("{\"handsPerMatch\":\"8\"}"), "handsPerMatch", "settings.handsPerMatch", RuleSet{}, hands), "'settings.handsPerMatch' has to be 8 or 16");
        ExpectRefused(ReadHandsOption(Parse("{\"hands\":9223372036854775808}"), "hands", "hands", RuleSet{}, hands), "'hands' has to be 8 or 16");
        EXPECT_EQ(hands, kFullMatchHands);
    }

    TEST(MahjongOptionReadersTest, HandsAreThoseOfTheRules) {
        const RuleSet& riichi = RiichiPreset().rules;
        int hands = kFullMatchHands;
        EXPECT_TRUE(ReadHandsOption(Parse("{\"hands\":4}"), "hands", "hands", riichi, hands));
        EXPECT_EQ(hands, 4);
        ExpectRefused(ReadHandsOption(Parse("{\"hands\":16}"), "hands", "hands", riichi, hands), "'hands' has to be 4 or 8");
        EXPECT_EQ(hands, 4);
    }

    TEST(MahjongOptionReadersTest, ABooleanRuleIsTrueOrFalse) {
        bool flowers = true;
        EXPECT_TRUE(ReadBoolOption(Parse("{}"), "flowers", "flowers", flowers));
        EXPECT_TRUE(flowers);
        EXPECT_TRUE(ReadBoolOption(Parse("{\"flowers\":false}"), "flowers", "flowers", flowers));
        EXPECT_FALSE(flowers);
        EXPECT_TRUE(ReadBoolOption(Parse("{\"replayDrawnHand\":true}"), "replayDrawnHand", "settings.replayDrawnHand", flowers));
        EXPECT_TRUE(flowers);
        ExpectRefused(ReadBoolOption(Parse("{\"flowers\":1}"), "flowers", "flowers", flowers), "'flowers' has to be true or false");
        ExpectRefused(ReadBoolOption(Parse("{\"replayDrawnHand\":\"yes\"}"), "replayDrawnHand", "settings.replayDrawnHand", flowers), "'settings.replayDrawnHand' has to be true or false");
        EXPECT_TRUE(flowers);
    }

    TEST(MahjongOptionReadersTest, ANullIsAWrongValueAndNamesTheMember) {
        uint32_t seedFallback = 7;
        SeatSetup seats = kDefaultSeatSetup;
        ComputerLevel level = kDefaultLevel;
        SeatLevels levels = UniformLevels(kDefaultLevel);
        int hands = kFullMatchHands;
        bool flowers = true;
        ExpectRefused(ReadSeedOption(Parse("{\"seed\":null}"), seedFallback), kSeedText);
        ExpectRefused(ReadSeatsOption(Parse("{\"seats\":null}"), seats), kSeatsText);
        ExpectRefused(ReadLevelOption(Parse("{\"level\":null}"), level), Format("'level' has to be {}", LevelRangeText().c_str()).c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"level\":null}"), levels), Format("'level' has to be {}", LevelRangeText().c_str()).c_str());
        ExpectRefused(ReadLevelOptions(Parse("{\"levels\":null}"), levels), Format("'levels' has to be an array of {} integers, each {}", kSeatCount, LevelRangeText().c_str()).c_str());
        ExpectRefused(ReadHandsOption(Parse("{\"hands\":null}"), "hands", "hands", RuleSet{}, hands), "'hands' has to be 8 or 16");
        ExpectRefused(ReadBoolOption(Parse("{\"flowers\":null}"), "flowers", "flowers", flowers), "'flowers' has to be true or false");
        EXPECT_EQ(seats, kDefaultSeatSetup);
        EXPECT_EQ(levels, UniformLevels(kDefaultLevel));
        EXPECT_EQ(hands, kFullMatchHands);
        EXPECT_TRUE(flowers);
    }

    TEST(MahjongOptionReadersTest, ALevelListIsReadWithTheSameRulesAsTheOption) {
        const Optional<SeatLevels> read = ReadResetLevels(Parse("[1,2,3,8]"));
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ((*read)[3], LevelOf(8));
        EXPECT_FALSE(ReadResetLevels(Parse("[1,2,3,9]")));
        EXPECT_FALSE(ReadResetLevels(Parse("[1,2,3]")));
        EXPECT_FALSE(ReadResetLevels(Parse("[1,2,3,4,5]")));
        EXPECT_FALSE(ReadResetLevels(Parse("[1,2,3,null]")));
        EXPECT_FALSE(ReadResetLevels(Parse("[1,2,3,4.0]")));
        EXPECT_FALSE(ReadResetLevels(Parse("{\"0\":1}")));
    }

}  // namespace BECore::Mahjong::Tests
