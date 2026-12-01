#include <Mahjong/Arena/ArenaMatrix.h>
#include <Mahjong/Arena/ArenaMatrixReport.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaRuleEffects.h>
#include <Mahjong/Arena/ArenaRuleEffectsReport.h>
#include <tests/ArenaTestSupport.h>
#include <tests/RulesGoldenSupport.h>

// The record of the arena's reports under the rule sets that play otherwise than the classic: `golden/rules/arena/`, with
// `golden/arena_classic_rules.txt` (`ArenaClassicRulesTest`, the same players) for the classic. Unlike the other records these follow
// the computer player: a change that moves them changes what the computer does or scores. The bytes are the same at any number of jobs.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kRecord = "arena reports";
        constexpr int kSeeds = 4;
        /// A search decision costs far more than any other, so its player has a run of its own with one seed.
        constexpr int kSearchSeeds = 1;
        /// One player on one side of the rules costs little, so the comparisons have more seeds.
        constexpr int kEffectSeeds = 20;
        constexpr Array<int, 2> kJobCounts = {1, 4};

        constexpr const char* kOwnDraws = "normal:ownDrawsDepth=1,ownDrawsPickWait=1,ownDrawsDiscardWins=1,ownDrawsClaimDepth=1,ownDrawsDeclareDepth=1";

        [[nodiscard]] Arena::ArenaConfig ConfigOf(const char* set, std::initializer_list<StringView> focus, int seeds, int jobs) {
            Arena::ArenaConfig config;
            config.count = seeds;
            config.jobs = jobs;
            config.settings = GoldenSettings(GoldenPreset(set));
            for (const StringView spec : focus) {
                config.focus.push_back(PlayerOfSpec(spec));
            }
            config.others = PlayerOfSpec("random");
            return config;
        }

        [[nodiscard]] String RunText(const Arena::ArenaConfig& config) {
            const std::expected<Arena::ArenaResult, String> result = Arena::RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result ? "" : result.error().c_str());
            return result ? Arena::FormatArenaReport(*result) : String();
        }

        [[nodiscard]] String PlayersReport(const char* set, int jobs) {
            String report = RunText(ConfigOf(set, {"easy", "normal", kOwnDraws}, kSeeds, jobs));
            report += "\n";
            report += RunText(ConfigOf(set, {"normal:searchWorlds=2,searchCandidates=2,searchMargin=0"}, kSearchSeeds, jobs));
            return report;
        }

        /// The shipped presets and a minimum score, easy against normal.
        [[nodiscard]] String MatrixReport(int jobs) {
            Arena::MatrixConfig config;
            config.arena = ConfigOf("classic", {"easy", "normal"}, kSeeds, jobs);
            for (const char* const set : {"classic", "classic-flowers", "no-calling", "no-east-factor", "no-one-suit", "min-60"}) {
                config.rules.push_back(GoldenSettings(GoldenPreset(set)));
            }
            const std::expected<Arena::MatrixResult, String> result = Arena::RunMatrix(config);
            EXPECT_TRUE(result.has_value()) << (result ? "" : result.error().c_str());
            return result ? Format("{}\n{}\n", Arena::FormatMatrixReport(*result), Arena::FormatMatrixJson(*result)) : String();
        }

        /// The classic against `other`, paired exactly when both have the same tiles.
        [[nodiscard]] String EffectsReport(const char* other, bool paired, int jobs) {
            Arena::RuleEffectsConfig config;
            config.count = kEffectSeeds;
            config.jobs = jobs;
            config.player = PlayerOfSpec("normal");
            config.settingsA = GoldenSettings(GoldenPreset("classic"));
            config.settingsB = GoldenSettings(GoldenPreset(other));
            const std::expected<Arena::RuleEffectsResult, String> result = Arena::RunRuleEffects(config);
            EXPECT_TRUE(result.has_value()) << (result ? "" : result.error().c_str());
            EXPECT_TRUE(!result || result->paired == paired) << other;
            return result ? Format("{}\n{}\n", Arena::FormatRuleEffectsReport(*result), Arena::FormatRuleEffectsJson(*result)) : String();
        }

        [[nodiscard]] String PairedReport(int jobs) {
            return EffectsReport("no-calling", true, jobs);
        }

        [[nodiscard]] String UnpairedReport(int jobs) {
            return EffectsReport("classic-flowers", false, jobs);
        }

        [[nodiscard]] String ArenaFile(StringView name) {
            return Format("arena/{}.txt", name);
        }

        template <typename TReport>
        void ExpectStoredAtAnyJobs(const char* name, const char* set, TReport&& report) {
            const String stored = ReadGoldenRules(ArenaFile(name));
            for (const int jobs : kJobCounts) {
                EXPECT_TRUE(SameGoldenText(kRecord, set, stored, report(jobs))) << name << " with " << jobs << " jobs";
            }
        }

        constexpr Array<const char*, 5> kPlayerSets = {"classic-flowers", "no-calling", "no-east-factor", "no-one-suit", "min-60"};

        class ArenaRulesGoldenPlayers : public ::testing::TestWithParam<const char*> {};

    }  // namespace

    TEST_P(ArenaRulesGoldenPlayers, TheReportKeepsItsBytes) {
        const char* const set = GetParam();
        ExpectStoredAtAnyJobs(set, set, [set](int jobs) { return PlayersReport(set, jobs); });
    }

    INSTANTIATE_TEST_SUITE_P(ArenaRulesGoldenSets, ArenaRulesGoldenPlayers, ::testing::ValuesIn(kPlayerSets), GoldenSetTestName);

    TEST(ArenaRulesGoldenTest, TheMatrixKeepsItsBytes) {
        ExpectStoredAtAnyJobs("matrix", "every", &MatrixReport);
    }

    TEST(ArenaRulesGoldenTest, ThePairedComparisonKeepsItsBytes) {
        ExpectStoredAtAnyJobs("compare-paired", "no-calling", &PairedReport);
    }

    TEST(ArenaRulesGoldenTest, TheUnpairedComparisonKeepsItsBytes) {
        ExpectStoredAtAnyJobs("compare-unpaired", "classic-flowers", &UnpairedReport);
    }

    TEST(ArenaRulesGoldenTest, DISABLED_WriteArenaReports) {
        for (const char* const set : kPlayerSets) {
            WriteGoldenRules(ArenaFile(set), PlayersReport(set, 1));
        }
        WriteGoldenRules(ArenaFile("matrix"), MatrixReport(1));
        WriteGoldenRules(ArenaFile("compare-paired"), PairedReport(1));
        WriteGoldenRules(ArenaFile("compare-unpaired"), UnpairedReport(1));
    }

}  // namespace BECore::Mahjong::Tests
