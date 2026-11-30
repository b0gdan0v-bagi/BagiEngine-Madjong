#include <Mahjong/Arena/ArenaChartsCli.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>

/// `--rules` of the charts: both kinds play their hands under the preset and name it.
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr uint32_t kSeed = 1;
        constexpr int kSeeds = 2;
        constexpr int kWorlds = 4;

        bool Has(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        MahjongSettings SettingsOf(StringView name) {
            MahjongSettings settings;
            const RulePreset* preset = FindRulePreset(name);
            EXPECT_NE(preset, nullptr);
            if (preset != nullptr) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

        String Output(std::initializer_list<StringView> more) {
            Vector<StringView> args{"--first=1", "--seeds=1", "--worlds=1"};
            args.insert(args.end(), more.begin(), more.end());
            ArenaCliOutput output;
            EXPECT_EQ(RunChartsCli(Span<const StringView>(args.data(), args.size()), output), kExitOk) << output.err.c_str();
            return output.out;
        }

    }  // namespace

    TEST(ArenaChartsRulesTest, TheHandsAreCollectedUnderTheRules) {
        const MahjongSettings settings = SettingsOf("no-calling");
        int windows = 0;
        int turns = 0;
        for (uint32_t seed = kSeed; seed < kSeed + kSeeds; ++seed) {
            const std::expected<ClaimWindows, String> claims = CollectClaimWindows(seed, settings, Tests::FourNormalPlayers());
            ASSERT_TRUE(claims.has_value()) << claims.error().c_str();
            for (const ClaimWindow& window : claims->windows) {
                EXPECT_TRUE(window.view.rules == settings.rules);
                ++windows;
            }
            const std::expected<DiscardTurns, String> discards = CollectDiscardTurns(seed, settings, Tests::FourNormalPlayers());
            ASSERT_TRUE(discards.has_value()) << discards.error().c_str();
            for (const DiscardTurn& turn : discards->turns) {
                EXPECT_TRUE(turn.view.rules == settings.rules);
                ++turns;
            }
        }
        EXPECT_GT(windows, 0);
        EXPECT_GT(turns, 0);
    }

    TEST(ArenaChartsRulesTest, ARunMeasuresUnderTheRulesOfItsConfig) {
        ChartsConfig config;
        config.first = kSeed;
        config.count = kSeeds;
        config.worlds = kWorlds;
        const std::expected<ChartsResult, String> classic = RunCharts(config);
        config.settings = SettingsOf("no-east-factor");
        const std::expected<ChartsResult, String> variant = RunCharts(config);
        ASSERT_TRUE(classic.has_value() && variant.has_value());
        // East's factor moves no decision of Normal, so the windows are the same ones; what their claims gain is not
        ASSERT_EQ(classic->counters.rows, variant->counters.rows);
        ASSERT_GT(classic->counters.rows, 0);
        bool gainsDiffer = false;
        for (size_t seed = 0; seed < classic->seeds.size(); ++seed) {
            ASSERT_EQ(classic->seeds[seed].rows.size(), variant->seeds[seed].rows.size());
            for (size_t row = 0; row < classic->seeds[seed].rows.size(); ++row) {
                gainsDiffer = gainsDiffer || classic->seeds[seed].rows[row].gain != variant->seeds[seed].rows[row].gain;
            }
        }
        EXPECT_TRUE(gainsDiffer);

        config.settings.rules.rounding = 0;
        EXPECT_FALSE(ValidateChartsConfig(config).empty());
    }

    TEST(ArenaChartsRulesTest, BothKindsNameAVariantAndTheClassicReportKeepsItsBytes) {
        const RulePreset* preset = FindRulePreset("no-one-suit");
        ASSERT_NE(preset, nullptr);
        const String line = Format("rules: no-one-suit (hash {})", RulesHashText(preset->hash));
        for (const StringView kind : {StringView("--kind=claims"), StringView("--kind=discards")}) {
            const String plain = Output({kind});
            EXPECT_FALSE(Has(plain, "rules:")) << plain.c_str();
            EXPECT_EQ(Output({kind, "--rules=classic"}), plain);
            const String text = Output({kind, "--rules=no-one-suit"});
            EXPECT_TRUE(Has(text, Format(" per {}\n{}\nhands ", kind == StringView("--kind=claims") ? "window" : "turn", line))) << text.c_str();
            const String markdown = Output({kind, "--rules=no-one-suit", "--markdown"});
            EXPECT_TRUE(Has(markdown, Format("\n\n{}.\n\nhands ", line))) << markdown.c_str();
        }
    }

    TEST(ArenaChartsRulesTest, AWrongValueIsABadArgument) {
        const StringView args[] = {"--rules=nothing"};
        ArenaCliOutput output;
        EXPECT_EQ(RunChartsCli(args, output), kExitBadArguments);
        EXPECT_TRUE(Has(output.err, "--rules: ")) << output.err.c_str();
        EXPECT_TRUE(output.out.empty());
    }

}  // namespace BECore::Mahjong::Arena
