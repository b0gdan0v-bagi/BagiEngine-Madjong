#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr StringView kOption = "--number";

        String ErrorOf(const std::expected<int, String>& result) {
            return result.has_value() ? String() : result.error();
        }

    }  // namespace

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

    TEST(CliNumbersTest, ARangeIncludesBothEnds) {
        EXPECT_EQ(Tools::ParseRanged<int>(kOption, "2", 2, 7), 2);
        EXPECT_EQ(Tools::ParseRanged<int>(kOption, "7", 2, 7), 7);
        EXPECT_EQ(Tools::ParseRanged<int>(kOption, "4", 2, 7), 4);
        EXPECT_FALSE(Tools::ParseRanged<int>(kOption, "1", 2, 7).has_value());
        EXPECT_FALSE(Tools::ParseRanged<int>(kOption, "8", 2, 7).has_value());
        EXPECT_EQ(Tools::ParseRanged<uint32_t>(kOption, "0", 0, 3), 0U);
        EXPECT_FALSE(Tools::ParseRanged<uint32_t>(kOption, "4", 0, 3).has_value());
    }

    TEST(CliNumbersTest, ARefusedNumberNamesTheOptionTheTextAndTheRange) {
        const std::expected<int, String> low = Tools::ParseRanged<int>(kOption, "1", 2, 7);
        ASSERT_FALSE(low.has_value());
        EXPECT_EQ(low.error(), "--number: \"1\" is not a whole number from 2 to 7");
        EXPECT_EQ(ErrorOf(Tools::ParseRanged<int>(kOption, "many", 2, 7)), "--number: \"many\" is not a whole number from 2 to 7");
        EXPECT_EQ(ErrorOf(Tools::ParseRanged<int>(kOption, "", 2, 7)), "--number: \"\" is not a whole number from 2 to 7");
        EXPECT_EQ(ErrorOf(Tools::ParseRanged<int>(kOption, "+5", 2, 7)), "--number: \"+5\" is not a whole number from 2 to 7");
        EXPECT_EQ(ErrorOf(Tools::ParseRanged<int>(kOption, "-5", -3, 7)), "--number: \"-5\" is not a whole number from -3 to 7");
        EXPECT_EQ(Tools::NotWholeNumber<uint32_t>(kOption, "-1", 0, 4294967295U), "--number: \"-1\" is not a whole number from 0 to 4294967295");
    }

    TEST(CliNumbersTest, ZeroJobsIsTheHardwareConcurrencyInsideTheBounds) {
        const int jobs = Tools::ResolveJobs(0);
        EXPECT_GE(jobs, 1);
        EXPECT_LE(jobs, Tools::kMaxJobs);
        const uint32_t cores = Thread::HardwareConcurrency();
        if (cores >= 1 && cores <= static_cast<uint32_t>(Tools::kMaxJobs)) {
            EXPECT_EQ(jobs, static_cast<int>(cores));
        }
        EXPECT_EQ(Tools::ParseJobs("--jobs", "0"), jobs);
    }

    TEST(CliNumbersTest, JobsOtherThanZeroAreNotChanged) {
        for (const int jobs : {1, 7, Tools::kMaxJobs, Tools::kMaxJobs + 1, -1}) {
            EXPECT_EQ(Tools::ResolveJobs(jobs), jobs);
        }
    }

    TEST(CliNumbersTest, JobsFromOneToTheMaximumPassAndTheRestIsRefused) {
        EXPECT_EQ(Tools::ParseJobs("--jobs", "1"), 1);
        EXPECT_EQ(Tools::ParseJobs("--jobs", "7"), 7);
        EXPECT_EQ(Tools::ParseJobs("--jobs", Format("{}", Tools::kMaxJobs)), Tools::kMaxJobs);
        const String past = Format("{}", Tools::kMaxJobs + 1);
        const String expected = Format("--jobs: \"{}\" is not a whole number from 0 to {}", past, Tools::kMaxJobs);
        EXPECT_EQ(ErrorOf(Tools::ParseJobs("--jobs", past)), expected);
        EXPECT_EQ(ErrorOf(Tools::ParseJobs("--jobs", "-1")), Format("--jobs: \"-1\" is not a whole number from 0 to {}", Tools::kMaxJobs));
        EXPECT_EQ(ErrorOf(Tools::ParseJobs("--jobs", "many")), Format("--jobs: \"many\" is not a whole number from 0 to {}", Tools::kMaxJobs));
        EXPECT_EQ(ErrorOf(Tools::ParseJobs("--jobs", "99999999999")), Format("--jobs: \"99999999999\" is not a whole number from 0 to {}", Tools::kMaxJobs));
    }

}  // namespace BECore::Mahjong::Tests
