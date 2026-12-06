#include <Common/EngineEnvironment.h>
#include <Common/Printers.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaReportJson.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/// The table "rating" of the arena report (`docs/bot-arena.md`): only for the classic rules and three level-8 others. A few seconds in
/// Debug: level 8 plays through the network.
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        /// Enough for level 1 to lose to three level-8 seats on these seeds.
        constexpr int kSeeds = 6;
        constexpr double kLevel8Rating = 2000.0;
        /// The level-8 table is one game for the four rotations, so its four seats' points cancel to the last bit of a double.
        constexpr double kExactly = 1e-9;
        constexpr const char* kRatingTable = "\nrating of the points a hand";

        ArenaConfig ConfigOf(StringView focus, StringView others) {
            ArenaConfig config;
            config.first = kFirstSeed;
            config.count = kSeeds;
            config.focus.push_back(Tests::PlayerOfSpec(focus));
            config.others = Tests::PlayerOfSpec(others);
            return config;
        }

        ArenaResult Play(const ArenaConfig& config) {
            std::expected<ArenaResult, String> result = RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? eastl::move(*result) : ArenaResult{};
        }

        double RatingMeanOf(const ArenaResult& result) {
            const Tests::ParsedDoc document(FormatArenaReportJson(result));
            for (const JsonView focus : Tests::Member(document, "focus").Items()) {
                const Optional<double> mean = Tests::Member(Tests::Member(focus, "rating"), "mean").AsDouble();
                EXPECT_TRUE(mean.has_value());
                return mean.value_or(0.0);
            }
            ADD_FAILURE() << "no focus player in the document";
            return 0.0;
        }

        class ArenaReportRatingTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

    }  // namespace

    TEST_F(ArenaReportRatingTest, LevelEightAmongLevelEightsIsTheAnchor) {
        const ArenaResult result = Play(ConfigOf("8", "8"));
        ASSERT_TRUE(ArenaRatingUnit(result).has_value());
        EXPECT_NEAR(RatingMeanOf(result), kLevel8Rating, kExactly);
        EXPECT_NE(FormatArenaReport(result).find(kRatingTable), String::npos);
    }

    TEST_F(ArenaReportRatingTest, AWeakerLevelIsBelowTheAnchorAndTheTableSaysSo) {
        const ArenaResult result = Play(ConfigOf("1", "8"));
        EXPECT_LT(RatingMeanOf(result), kLevel8Rating);
        const String text = FormatArenaReport(result);
        EXPECT_NE(text.find(kRatingTable), String::npos);
        EXPECT_NE(text.find("hands dealt"), String::npos);
    }

    TEST_F(ArenaReportRatingTest, TheRatingIsTheMainTablesPointsOnTheScaleOfTheUnit) {
        const ArenaResult result = Play(ConfigOf("1", "8"));
        const Tools::MeanInterval points = MetricInterval(result.focus.front(), SeedMetric::PointsPerHand);
        const double unit = ArenaRatingUnit(result).value_or(0.0);
        ASSERT_GT(unit, 0.0);
        const Tools::MeanInterval rating = RatingOfPoints(points, unit);
        EXPECT_NEAR(rating.mean, kLevel8Rating + 100.0 * points.mean / unit, kExactly);
        EXPECT_NEAR(rating.half, 100.0 * points.half / unit, kExactly);
        EXPECT_EQ(rating.hasInterval, points.hasInterval);
    }

    TEST_F(ArenaReportRatingTest, AnyOtherOthersHaveNoTableAndNoMember) {
        for (const StringView others : {"normal", "random", "8:classicNet=0", "old5"}) {
            const ArenaResult result = Play(ConfigOf("normal", others));
            EXPECT_FALSE(ArenaRatingUnit(result).has_value()) << ToStd(others);
            EXPECT_EQ(FormatArenaReport(result).find(kRatingTable), String::npos) << ToStd(others);
            EXPECT_EQ(FormatArenaReportJson(result).find("\"rating\""), String::npos) << ToStd(others);
        }
    }

    TEST_F(ArenaReportRatingTest, OtherRulesHaveNoTable) {
        ArenaConfig config = ConfigOf("normal", "8");
        const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption("no-calling");
        ASSERT_TRUE(preset.has_value());
        ApplyPreset(config.settings, *preset);
        const ArenaResult result = Play(config);
        EXPECT_FALSE(ArenaRatingUnit(result).has_value());
        EXPECT_EQ(FormatArenaReport(result).find(kRatingTable), String::npos);
    }

}  // namespace BECore::Mahjong::Arena
