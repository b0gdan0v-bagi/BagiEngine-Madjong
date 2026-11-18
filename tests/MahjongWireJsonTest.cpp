#include <BECore/Control/Json.h>
#include <Common/Printers.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <gtest/gtest.h>

/** The JSON helpers shared by the control API, the match log, the tools and the room (`MahjongWireJson.h`). */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int64_t kInt64Max = std::numeric_limits<int64_t>::max();
        constexpr uint64_t kAboveInt64Max = static_cast<uint64_t>(kInt64Max) + 1;

        Optional<int64_t> Read(const char* text) {
            const std::expected<Json, ControlError> parsed = ParseJson(text);
            EXPECT_TRUE(parsed.has_value()) << text;
            return parsed ? ReadJsonIntItem(*parsed) : std::nullopt;
        }

        /// The wire names of `table` in the order of the enum, as one text.
        template <typename TEnum, size_t N>
        String NamesOf(const NamedValue<TEnum> (&table)[N]) {
            String names;
            for (const TEnum value : EnumUtils<TEnum>::Values()) {
                const StringView name = NameOf(table, value, "?");
                names += names.empty() ? "" : " ";
                names.append(name.data(), name.size());
            }
            return names;
        }

        /// Every enumerator has exactly one row and a name reads back as its value.
        template <typename TEnum, size_t N>
        void ExpectOneRowPerEnumerator(const NamedValue<TEnum> (&table)[N]) {
            EXPECT_EQ(N, EnumUtils<TEnum>::Values().size());
            for (const TEnum value : EnumUtils<TEnum>::Values()) {
                size_t rows = 0;
                for (const NamedValue<TEnum>& row : table) {
                    rows += row.value == value ? 1 : 0;
                }
                EXPECT_EQ(rows, 1U) << static_cast<int>(value);
                const StringView name = NameOf(table, value, "?");
                EXPECT_NE(name, "?");
                EXPECT_EQ(ValueOf(table, name), value);
            }
            EXPECT_FALSE(ValueOf(table, "no such name"));
            EXPECT_FALSE(ValueOf(table, ""));
        }

    }  // namespace

    TEST(MahjongWireJsonTest, AnIntegerItemIsRead) {
        EXPECT_EQ(Read("0"), 0);
        EXPECT_EQ(Read("7"), 7);
        EXPECT_EQ(Read("-3"), -3);
        EXPECT_EQ(Read("-9223372036854775808"), std::numeric_limits<int64_t>::min());
    }

    TEST(MahjongWireJsonTest, TheLargestInt64IsReadAndOneMoreIsRefused) {
        EXPECT_EQ(Read("9223372036854775807"), kInt64Max);
        EXPECT_EQ(ReadJsonIntItem(Json(static_cast<uint64_t>(kInt64Max))), kInt64Max);
        EXPECT_FALSE(ReadJsonIntItem(Json(kAboveInt64Max)));
        EXPECT_FALSE(ReadJsonIntItem(Json(std::numeric_limits<uint64_t>::max())));
        EXPECT_FALSE(Read("9223372036854775808"));
        EXPECT_FALSE(Read("18446744073709551615"));
    }

    TEST(MahjongWireJsonTest, AnythingButAnIntegerIsRefused) {
        EXPECT_FALSE(Read("1.5"));
        EXPECT_FALSE(Read("2.0"));
        EXPECT_FALSE(Read("\"3\""));
        EXPECT_FALSE(Read("null"));
        EXPECT_FALSE(Read("true"));
        EXPECT_FALSE(Read("[1]"));
        EXPECT_FALSE(Read("{}"));
    }

    TEST(MahjongWireJsonTest, TheWireNamesAreTheOnesTheClientsKnow) {
        EXPECT_EQ(NamesOf(kTurnPhaseNames), "discard claim rob_kong finished");
        EXPECT_EQ(NamesOf(kMeldKindNames), "chow pung kong");
        EXPECT_EQ(NamesOf(kResultKindNames), "win drawn");
        EXPECT_EQ(NamesOf(kWinSourceNames), "discard self_draw robbed_kong");
        EXPECT_EQ(NamesOf(kSessionPhaseNames), "playing hand_over match_over");
    }

    TEST(MahjongWireJsonTest, EveryEnumeratorHasOneNameAndReadsBack) {
        ExpectOneRowPerEnumerator(kTurnPhaseNames);
        ExpectOneRowPerEnumerator(kMeldKindNames);
        ExpectOneRowPerEnumerator(kResultKindNames);
        ExpectOneRowPerEnumerator(kWinSourceNames);
        ExpectOneRowPerEnumerator(kSessionPhaseNames);
    }

    TEST(MahjongWireJsonTest, AValueTheTableLacksGetsTheFallback) {
        EXPECT_EQ(NameOf(kMeldKindNames, static_cast<MeldKind>(99), "pung"), "pung");
        EXPECT_EQ(PhaseName(static_cast<SessionPhase>(99)), "playing");
    }

}  // namespace BECore::Mahjong::Tests
