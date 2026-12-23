#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    TEST(MahjongRatingTest, ALevelIsWorthTheAnchorLessOneHundredPerLevelBelowItUnderEveryPreset) {
        constexpr int kRatings[] = {1300, 1400, 1500, 1600, 1700, 1800, 1900, 2000};
        static_assert(std::size(kRatings) == kLevelCount);
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(ComputerRatingOf(level), kRatings[LevelNumber(level) - kMinLevel]) << "level " << LevelNumber(level);
        }
        EXPECT_EQ(ComputerRatingOf(ComputerLevel{kMaxLevel}), kPointAnchorRating);
        // The level a new account is expected to be near
        EXPECT_EQ(ComputerRatingOf(kDefaultLevel), kStartRating);
    }

    TEST(MahjongRatingTest, TheComputersStayWithinTheBoundsOfARating) {
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_GE(*ComputerRatingOf(level), kMinRating);
            EXPECT_LE(*ComputerRatingOf(level), kMaxRating);
        }
    }

    TEST(MahjongRatingTest, WhatIsNoLevelHasNoRating) {
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel{0}).has_value());
        EXPECT_FALSE(ComputerRatingOf(ComputerLevel{kMaxLevel + 1}).has_value());
    }

    TEST(MahjongRatingTest, EveryPresetOfARoomHasAnUnitAboveZeroAndTheClassicsIsTheNamedOne) {
        for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
            const Optional<double> unit = RatingUnitOf(code);
            ASSERT_EQ(unit.has_value(), IsPlayedInRooms(kRulesByCode[code])) << "code " << code;
            if (unit) {
                EXPECT_GT(*unit, 0.0) << ToStd(kRulesByCode[code]);
            }
        }
        EXPECT_EQ(RatingUnitOf(*RulesCodeOf(kClassicRulesName)), kClassicRatingUnit);
    }

    TEST(MahjongRatingTest, ACodeThatIsNoPresetHasNoUnit) {
        EXPECT_FALSE(RatingUnitOf(-1).has_value());
        EXPECT_FALSE(RatingUnitOf(static_cast<int>(std::size(kRulesByCode))).has_value());
    }

}  // namespace BECore::Mahjong::Tests
