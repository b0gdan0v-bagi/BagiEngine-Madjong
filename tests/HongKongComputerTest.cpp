#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/// Four computer seats under `hong-kong`, whole short matches: they choose from what `LegalActions` lists, so none is refused, and every
/// won hand reaches 3 fan. Debug takes seconds per level (the share of `ToolsTests`, `tests/CLAUDE.md`); the rate of wins is the arena's.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kMinimumFan = 3;
        /// The points of 3 fan, which is the minimum of the preset.
        constexpr int kMinimumScore = 8;

        MahjongSettings SettingsOf() {
            const RulePreset* preset = FindRulePreset("hong-kong");
            EXPECT_NE(preset, nullptr);
            MahjongSettings settings;
            if (preset != nullptr) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

        /// The matches of the computer seats: short ones (a round of hands), the seed per match from `kFirstSeed`.
        constexpr int kMatches = 40;
        constexpr uint32_t kFirstSeed = 4200;

        struct PlayedBatch {
            int won = 0;
        };

        /// `kMatches` matches of four computers of `level` played out: no refusal, and every won hand is a win of the preset.
        PlayedBatch PlayBatch(int level) {
            PlayedBatch batch;
            MahjongSettings settings = SettingsOf();
            settings.handsPerMatch = kRoundsPerMatch;
            for (int index = 0; index < kMatches; ++index) {
                const uint32_t seed = kFirstSeed + static_cast<uint32_t>(index);
                SCOPED_TRACE(::testing::Message() << "level " << level << " seed " << seed);
                Match match;
                EXPECT_TRUE(match.Start(settings, seed).has_value());
                ComputerTable table(seed, LevelOf(level).value());
                const HandStatus played = table.PlayMatch(match);
                EXPECT_TRUE(played.has_value()) << (played.has_value() ? "" : Name(played.error()));
                EXPECT_EQ(match.GetPhase(), MatchPhase::Finished);
                EXPECT_EQ(Sum(match.Scores()), 4 * settings.startingScore);
                for (const HandSettlement& settlement : match.History()) {
                    EXPECT_EQ(Sum(settlement.deltas), 0);
                    if (settlement.kind != ResultKind::Win) {
                        EXPECT_EQ(settlement.deltas, SeatScores{});
                        continue;
                    }
                    ++batch.won;
                    const ScoreBreakdown& win = settlement.breakdowns[settlement.winner];
                    EXPECT_TRUE(win.won);
                    EXPECT_TRUE(win.doubles >= kMinimumFan || win.limitHand.has_value()) << "fan " << win.doubles;
                    EXPECT_GE(win.score, kMinimumScore);
                    EXPECT_GT(settlement.deltas[settlement.winner], 0);
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        if (seat != settlement.winner) {
                            EXPECT_LE(settlement.deltas[seat], 0) << "seat " << seat;
                        }
                    }
                }
            }
            return batch;
        }

    }  // namespace

    TEST(HongKongPlayTest, ComputersOfTheWeakestLevelFinishMatchesWithWinsOfThreeFan) {
        EXPECT_GT(PlayBatch(1).won, 0);
    }

    TEST(HongKongPlayTest, ComputersOfALevelOfFiveFinishMatchesWithWinsOfThreeFan) {
        EXPECT_GT(PlayBatch(5).won, 0);
    }

    TEST(HongKongPlayTest, ComputersOfALevelOfSevenFinishMatchesWithWinsOfThreeFan) {
        EXPECT_GT(PlayBatch(7).won, 0);
    }

}  // namespace BECore::Mahjong::Tests
