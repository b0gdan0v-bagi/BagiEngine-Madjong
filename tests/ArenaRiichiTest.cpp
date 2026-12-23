#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The arena under the draft preset `riichi`.
namespace BECore::Mahjong::Arena {

    namespace {

        /// Enough hands for the focus player to win one and for a won hand to hold a red five.
        constexpr int kSeeds = 16;

        /// Two ron on one tile are rare; the case stops at the first such hand, well inside this.
        constexpr int kSeedsToTheSecondWinner = 2000;

    }  // namespace

    TEST(ArenaRiichiTest, TheFileIsAValueOfTheRulesOption) {
        const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(Tests::RiichiPresetPath().View());
        ASSERT_TRUE(preset.has_value()) << preset.error().c_str();
        EXPECT_EQ(preset->hash, Tests::RiichiPreset().hash);
    }

    TEST(ArenaRiichiTest, ComputersPlayHandsOutWithNoRefusal) {
        ArenaConfig config;
        config.count = kSeeds;
        config.focus.push_back(Tests::NormalArenaPlayer());
        config.others = Tests::NormalArenaPlayer();
        config.settings = Tests::RiichiSettings();
        const std::expected<ArenaResult, String> result = RunArena(config);
        ASSERT_TRUE(result.has_value()) << result.error().c_str();
        const ArenaTally& focus = result->focus.front().focus;
        const ArenaTally& others = result->focus.front().others;
        EXPECT_GT(focus.wins, 0) << "no win to check the scoring of";
        const size_t redDora = static_cast<size_t>(ScoreKind::RedDora);
        EXPECT_GT(focus.winsByKind[redDora] + others.winsByKind[redDora], 0) << "no won hand held a red five";
    }

    TEST(ArenaRiichiTest, TheSecondWinnerOfAHandIsAWinnerAndNotALoser) {
        ArenaConfig config;
        config.count = 1;
        config.focus.push_back(Tests::NormalArenaPlayer());
        config.others = Tests::NormalArenaPlayer();
        config.settings = Tests::RiichiSettings();
        // Seats 1 and 2 win on the discard of seat 0, whoever the focus player is; it sits on each seat once.
        const std::expected<ArenaResult, String> result = RunArena(config, [](uint32_t, const ArenaPlayers&, bool, const WorldLoop&) -> std::expected<HandRecord, String> {
            HandRecord record;
            record.kind = ResultKind::Win;
            record.source = WinSource::Discard;
            record.from = 0;
            record.winner = 1;
            record.alsoWon[2] = true;
            record.scores = {0, 3900, 2600, 0};
            record.deltas = {-6500, 3900, 2600, 0};
            record.winKinds = {ScoreKind::Riichi};
            record.alsoWonKinds[2] = {ScoreKind::Pinfu};
            return record;
        });
        ASSERT_TRUE(result.has_value()) << result.error().c_str();
        const FocusResult& played = result->focus.front();
        EXPECT_EQ(played.focus.wins, 2);
        EXPECT_EQ(played.focus.lost, 2);
        EXPECT_EQ(played.focus.gaveWin, 1);
        EXPECT_EQ(played.focus.winScore, 3900 + 2600);
        EXPECT_EQ(played.focus.standingScore, 0);
        EXPECT_EQ(played.focus.winsByKind[static_cast<size_t>(ScoreKind::Riichi)], 1);
        EXPECT_EQ(played.focus.winsByKind[static_cast<size_t>(ScoreKind::Pinfu)], 1);
        EXPECT_EQ(played.others.wins, 6);
        EXPECT_EQ(played.others.lost, 6);
        EXPECT_EQ(played.winsBySeat[2], 1);
        const SeedRow& row = played.rows.front();
        EXPECT_EQ(row.winsOfFocus, 2);
        EXPECT_EQ(row.lostHands, 2);
        EXPECT_EQ(row.winScore, 3900 + 2600);
    }

    TEST(ArenaRiichiTest, APlayedHandWithTwoWinnersRecordsBoth) {
        const MahjongSettings settings = Tests::RiichiSettings();
        const ArenaPlayers players = Tests::FourNormalPlayers();
        for (uint32_t seed = Tests::kStrengthFirstSeed; seed < Tests::kStrengthFirstSeed + kSeedsToTheSecondWinner; ++seed) {
            Array<bool, kSeatCount> alsoWon{};
            const HandObserver observer = [&alsoWon](const HandModel& hand, Seat actor) {
                if (actor == kNoSeat && hand.Result().has_value()) {
                    alsoWon = hand.Result()->alsoWon;
                }
            };
            const std::expected<HandRecord, String> record = PlayArenaHand(seed, settings, players, false, nullptr, &observer);
            ASSERT_TRUE(record.has_value()) << record.error().c_str();
            EXPECT_EQ(record->alsoWon, alsoWon) << "seed " << seed;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(record->alsoWonKinds[seat].empty(), !alsoWon[seat]) << "seed " << seed << " seat " << int{seat};
            }
            if (alsoWon != Array<bool, kSeatCount>{}) {
                return;
            }
        }
        ADD_FAILURE() << "no hand had two winners in " << kSeedsToTheSecondWinner << " seeds";
    }

}  // namespace BECore::Mahjong::Arena
