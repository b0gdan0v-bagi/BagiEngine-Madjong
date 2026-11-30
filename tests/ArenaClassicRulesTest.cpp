#include <Mahjong/Arena/ArenaReport.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/**
 * The classic rules as the arena measures them: a few seeds for players that reach every reader of the rules (the claims and
 * declarations of both levels, the own-draws value, the sampled worlds of a search). A change that moves a byte of
 * `golden/arena_classic_rules.txt` changes what the computer does or scores in a classic game: fix the change, not the file.
 */
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr int kSeeds = 4;
        /// A search decision costs far more than any other, so its player has a run of its own with one seed.
        constexpr int kSearchSeeds = 1;
        /// The report does not depend on it.
        constexpr int kSearchJobs = 4;

        String ReportOf(std::initializer_list<StringView> focus, int seeds, int jobs) {
            ArenaConfig config;
            config.count = seeds;
            config.jobs = jobs;
            for (const StringView spec : focus) {
                config.focus.push_back(Tests::PlayerOfSpec(spec));
            }
            config.others = Tests::PlayerOfSpec("random");
            const std::expected<ArenaResult, String> result = RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? FormatArenaReport(*result) : String();
        }

    }  // namespace

    TEST(ArenaClassicRulesTest, TheReportKeepsItsBytes) {
        String report = ReportOf({"easy", "normal", "normal:ownDrawsDepth=1,ownDrawsPickWait=1,ownDrawsDiscardWins=1,ownDrawsClaimDepth=1,ownDrawsDeclareDepth=1"}, kSeeds, 1);
        report += "\n";
        report += ReportOf({"normal:searchWorlds=2,searchCandidates=2,searchMargin=0"}, kSearchSeeds, kSearchJobs);
        EXPECT_EQ(report, Tests::GoldenText("arena_classic_rules.txt"));
    }

}  // namespace BECore::Mahjong::Arena
