#include <BECore/Control/Json.h>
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

}  // namespace BECore::Mahjong::Tests
