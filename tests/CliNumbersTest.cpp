#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    TEST(CliNumbersTest, AWholeNumberIsTheWholeTextAndNothingElse) {
        EXPECT_EQ(Tools::ParseWhole<int>("5"), 5);
        EXPECT_EQ(Tools::ParseWhole<int>("0"), 0);
        EXPECT_EQ(Tools::ParseWhole<uint32_t>("4294967295"), 4294967295U);
        for (const StringView text : {"", "+5", "5x", " 5", "5 ", "x5", "1.5", "-", "+", "0x10"}) {
            EXPECT_FALSE(Tools::ParseWhole<int>(text).has_value()) << "\"" << String(text.data(), text.size()).c_str() << "\"";
            EXPECT_FALSE(Tools::ParseWhole<uint32_t>(text).has_value()) << "\"" << String(text.data(), text.size()).c_str() << "\"";
        }
    }

    TEST(CliNumbersTest, AMinusParsesOnlyForASignedType) {
        EXPECT_EQ(Tools::ParseWhole<int>("-5"), -5);
        EXPECT_FALSE(Tools::ParseWhole<uint32_t>("-5").has_value());
        EXPECT_FALSE(Tools::ParseWhole<uint32_t>("-0").has_value());
    }

    TEST(CliNumbersTest, AValuePastTheTypeIsRefused) {
        EXPECT_EQ(Tools::ParseWhole<int>("2147483647"), std::numeric_limits<int>::max());
        EXPECT_FALSE(Tools::ParseWhole<int>("2147483648").has_value());
        EXPECT_EQ(Tools::ParseWhole<int>("-2147483648"), std::numeric_limits<int>::min());
        EXPECT_FALSE(Tools::ParseWhole<int>("-2147483649").has_value());
        EXPECT_FALSE(Tools::ParseWhole<uint32_t>("4294967296").has_value());
    }

    TEST(CliNumbersTest, ZeroJobsIsTheHardwareConcurrencyInsideTheBounds) {
        const int jobs = Tools::ResolveJobs(0);
        EXPECT_GE(jobs, 1);
        EXPECT_LE(jobs, Tools::kMaxJobs);
        const uint32_t cores = Thread::HardwareConcurrency();
        if (cores >= 1 && cores <= static_cast<uint32_t>(Tools::kMaxJobs)) {
            EXPECT_EQ(jobs, static_cast<int>(cores));
        }
    }

    TEST(CliNumbersTest, JobsOtherThanZeroAreNotChanged) {
        for (const int jobs : {1, 7, Tools::kMaxJobs, Tools::kMaxJobs + 1, -1}) {
            EXPECT_EQ(Tools::ResolveJobs(jobs), jobs);
        }
    }

}  // namespace BECore::Mahjong::Tests
