#include <Common/Printers.h>
#include <Mahjong/Online/PointRating.h>
#include <gtest/gtest.h>
#include <tests/ArenaRatedMatchSupport.h>

/// A whole match of computers as a rated room plays it (`ArenaRatedMatchSupport.h`): the live check of what the measurements of the
/// rating by points (`ArenaPointRatingTest`) read of it.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kFirstSeed = 7000000;

        /// The pairs `seat` has taken of its three by final points, an equal pair counting half
        double PairsWon(const SeatScores& scores, Seat seat) {
            double won = 0.0;
            for (Seat other = 0; other < kSeatCount; ++other) {
                if (other == seat) {
                    continue;
                }
                if (scores[seat] == scores[other]) {
                    won += 0.5;
                } else if (scores[seat] > scores[other]) {
                    won += 1.0;
                }
            }
            return won;
        }

    }  // namespace

    TEST(ArenaMatchRatingsTest, ThePairsOfAWholeMatchAreSharedOutAmongTheSeats) {
        const RulePreset* preset = FindRulePreset(kClassicRulesName);
        ASSERT_NE(preset, nullptr);
        SeatScores scores{};
        const String error = PlayRatedMatch(RoomSettings(*preset, kShortMatchHands), kFirstSeed, {ComputerLevel{1}, kPointAnchorLevel, kPointAnchorLevel, kPointAnchorLevel}, scores);
        ASSERT_TRUE(error.empty()) << error;

        double won = 0.0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            won += PairsWon(scores, seat);
        }
        // One for each of the six pairs of four seats
        EXPECT_EQ(won, 6.0);
    }

}  // namespace BECore::Mahjong::Tests
