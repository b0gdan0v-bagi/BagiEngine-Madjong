#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The arena under the draft preset `riichi`.
namespace BECore::Mahjong::Arena {

    namespace {

        /// Enough hands that some are won: computers that do not know the yaku win few.
        constexpr int kSeeds = 16;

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

}  // namespace BECore::Mahjong::Arena
