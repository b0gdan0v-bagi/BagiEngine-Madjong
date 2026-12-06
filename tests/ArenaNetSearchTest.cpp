#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaMatrix.h>
#include <Mahjong/Arena/ArenaNetRows.h>
#include <Mahjong/Arena/ArenaNetSearch.h>
#include <Mahjong/Arena/ArenaPlanFailures.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaRuleEffects.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/Arena/ArenaTester.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The player `netsearch:` on the tiny network of `tests/golden/net/`: the budgets are one or two worlds and candidates, so a Debug run
/// stays short.
namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        constexpr int kFewSeeds = 1;
        constexpr int kManyJobs = 8;
        constexpr int kHands = 12;

        String NetSearchSpec(StringView base, StringView rollouts, int worlds, int candidates, int margin) {
            return Format("{}{}:{}:{}:{}:{}:{}", kNetSearchPrefix, base, rollouts, worlds, candidates, margin, GoldenNetPath("tiny.bin"));
        }

        ArenaConfig ConfigOf(Vector<String> focus, int count) {
            ArenaConfig config;
            config.first = kFirstSeed;
            config.count = count;
            for (const String& spec : focus) {
                config.focus.push_back(PlayerOfSpec(spec));
            }
            config.others = PlayerOfSpec("easy");
            return config;
        }

        ArenaResult PlayConfig(const ArenaConfig& config) {
            std::expected<ArenaResult, String> result = RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? eastl::move(*result) : ArenaResult{};
        }

        /// What the next draw of `rng` is, from a copy.
        uint32_t NextDraw(MahjongRng rng) {
            return rng.Below(kSearchBaseSeedRange);
        }

    }  // namespace

    TEST(ArenaNetSearchTest, EachUsefulPairOfBaseAndRolloutsPlaysWholeHandsThatTheRulesAccept) {
        for (const char* pair : {"net:net", "net:normal", "normal:net"}) {
            const String spec = Format("{}{}:1:2:0:{}", kNetSearchPrefix, pair, GoldenNetPath("tiny.bin"));
            const ArenaResult result = PlayConfig(ConfigOf({spec}, 1));
            ASSERT_EQ(result.focus.size(), 1U) << pair;
            EXPECT_EQ(result.focus.front().focus.hands, kSeatCount) << pair;
            EXPECT_GT(result.focus.front().focus.decisions, 0) << pair;
        }
    }

    TEST(ArenaNetSearchTest, TheSameBytesAtAnyJobsAndTheReportOfAPlayerEqualsItself) {
        // Two worlds a decision and one seed, so at 2 and 8 jobs the worlds play on threads.
        const Vector<String> focus = {NetSearchSpec("net", "net", 2, 3, 30), NetSearchSpec("normal", "net", 2, 2, 0)};
        ArenaConfig config = ConfigOf(focus, kFewSeeds);
        const String single = FormatArenaReport(PlayConfig(config));
        EXPECT_EQ(FormatArenaReport(PlayConfig(config)), single) << "the same run twice";
        for (const int jobs : {2, kManyJobs}) {
            config.jobs = jobs;
            EXPECT_EQ(FormatArenaReport(PlayConfig(config)), single) << "jobs " << jobs;
        }
        // As the players of the others' seats too.
        ArenaConfig others = ConfigOf({"normal"}, 1);
        others.others = PlayerOfSpec(NetSearchSpec("normal", "net", 1, 2, 0));
        const String othersSingle = FormatArenaReport(PlayConfig(others));
        others.jobs = kManyJobs;
        EXPECT_EQ(FormatArenaReport(PlayConfig(others)), othersSingle);
    }

    TEST(ArenaNetSearchTest, OtherRulesThanTheClassicAreARefusedHandNamingThePlayer) {
        const String spec = NetSearchSpec("net", "net", 1, 2, 0);
        ArenaConfig config = ConfigOf({spec}, 1);
        EXPECT_TRUE(RunArena(config).has_value());
        config.settings = HongKongSettings();
        const std::expected<ArenaResult, String> refused = RunArena(config);
        ASSERT_FALSE(refused.has_value());
        EXPECT_NE(refused.error().find(spec), String::npos) << refused.error().c_str();
        EXPECT_NE(refused.error().find("classic"), String::npos) << refused.error().c_str();
        EXPECT_NE(refused.error().find("hong-kong"), String::npos) << "the rules it was asked to play are named: " << refused.error().c_str();

        ArenaPlayers players;
        players.fill(PlayerOfSpec("normal"));
        players[kSeat2] = PlayerOfSpec(spec);
        EXPECT_FALSE(PlayArenaHand(kFirstSeed, HongKongSettings(), players).has_value());
        EXPECT_TRUE(PlayArenaHand(kFirstSeed, MahjongSettings{}, players).has_value());
    }

    TEST(ArenaNetSearchTest, AFocusListSplitsIntoThePlayersAndNoneOfThemTakesAnotherOnesPath) {
        const String first = NetSearchSpec("net", "net", 2, 3, 30);
        const String second = NetSearchSpec("net", "normal", 4, 2, 10);
        const String list = Format("--focus=8,{},{}", first, second);
        const Vector<StringView> args = {StringView(list)};
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        ASSERT_EQ(parsed->config.focus.size(), 3U);
        EXPECT_EQ(parsed->config.focus[0].name, "8");
        EXPECT_EQ(parsed->config.focus[1].name, first);
        EXPECT_EQ(parsed->config.focus[2].name, second);
        EXPECT_EQ(parsed->config.focus[2].netSearch->worlds, 4);
        EXPECT_FALSE(parsed->config.focus[2].netSearch->netRollouts);
    }

    TEST(ArenaNetSearchTest, ADecisionWithAWinOrOneLegalActionIsTheNetworksAtOnceAndAnyOtherDrawsOneNumber) {
        const ArenaPlayer player = PlayerOfSpec(NetSearchSpec("net", "net", 1, 2, 0));
        const NetSearch& search = *player.netSearch;
        int atOnce = 0;
        int searched = 0;
        int wins = 0;
        const HandObserver observer = [&](const HandModel& hand, Seat actor) {
            if (!IsSeat(actor)) {
                return;
            }
            const TableView view = MakeTableView(hand, actor);
            MahjongRng rng(kFirstSeed + static_cast<uint32_t>(atOnce + searched));
            const MahjongRng before = rng;
            const HandAction chosen = ChooseNetSearch(view, search, rng, nullptr);
            EXPECT_NE(eastl::find(view.legal.begin(), view.legal.end(), chosen), view.legal.end());
            const bool win = FindAction(view, ActionKind::DeclareWin) != nullptr || FindMahjong(view) != nullptr;
            if (win || view.legal.size() == 1) {
                ++atOnce;
                wins += win ? 1 : 0;
                EXPECT_EQ(chosen, ChooseByNet(view, *search.net));
                EXPECT_EQ(NextDraw(rng), NextDraw(before)) << "nothing is drawn";
            } else {
                ++searched;
                MahjongRng once = before;
                [[maybe_unused]] const uint32_t drawn = once.Below(kSearchBaseSeedRange);
                EXPECT_EQ(NextDraw(rng), NextDraw(once)) << "exactly one number is drawn";
            }
        };
        for (int seed = 0; seed < kHands; ++seed) {
            ASSERT_TRUE(PlayArenaHand(kFirstSeed + static_cast<uint32_t>(seed), MahjongSettings{}, FourNormalPlayers(), false, nullptr, &observer).has_value());
        }
        EXPECT_GT(atOnce, 0);
        EXPECT_GT(wins, 0);
        EXPECT_GT(searched, 0);
    }

    // ----- the modes that read a profile or a player's own view refuse it by name -----

    namespace {

        ::testing::AssertionResult Names(const String& problem, const String& spec) {
            return !problem.empty() && problem.find(spec) != String::npos ? ::testing::AssertionSuccess()
                                                                          : ::testing::AssertionFailure() << "\"" << problem.c_str() << "\" does not name " << spec.c_str();
        }

    }  // namespace

    TEST(ArenaNetSearchTest, TheStudiesTheTesterAndTheRowsRefuseItByName) {
        const String spec = NetSearchSpec("net", "net", 1, 2, 0);
        const ArenaPlayer player = PlayerOfSpec(spec);

        PlanStudyConfig study;
        study.arena = ConfigOf({String("normal"), String("normal:handPlan=1")}, 1);
        EXPECT_TRUE(ValidatePlanStudyConfig(study).empty());
        study.arena.focus.push_back(player);
        EXPECT_TRUE(Names(ValidatePlanStudyConfig(study), spec));

        PlanFailuresConfig failures;
        failures.arena = ConfigOf({String("7")}, 1);
        EXPECT_TRUE(ValidatePlanFailuresConfig(failures).empty());
        failures.arena.focus.front() = player;
        EXPECT_TRUE(Names(ValidatePlanFailuresConfig(failures), spec));
        failures.arena = ConfigOf({String("7")}, 1);
        failures.arena.others = player;
        EXPECT_TRUE(ValidatePlanFailuresConfig(failures).empty()) << "the three other seats may play it";

        EXPECT_TRUE(ValidateTesterBots({PlayerOfSpec("normal")}).empty());
        EXPECT_TRUE(Names(ValidateTesterBots({PlayerOfSpec("normal"), player}), spec));

        NetRowsConfig rows;
        rows.first = kFirstSeed;
        rows.count = 1;
        rows.player = PlayerOfSpec(Format("{}{}", kNetPlayerPrefix, GoldenNetPath("tiny.bin")));
        rows.others = PlayerOfSpec("easy");
        EXPECT_TRUE(ValidateNetRowsConfig(rows).empty());
        NetRowsConfig withOthers = rows;
        withOthers.others = player;
        EXPECT_TRUE(Names(ValidateNetRowsConfig(withOthers), spec));
        NetRowsConfig withTeacher = rows;
        withTeacher.teacher = player;
        EXPECT_TRUE(Names(ValidateNetRowsConfig(withTeacher), spec));
        NetRowsConfig asPlayer = rows;
        asPlayer.player = player;
        EXPECT_TRUE(Names(ValidateNetRowsConfig(asPlayer), spec));
    }

    TEST(ArenaNetSearchTest, EveryModeThatPlaysUnderOtherRulesRefusesItBeforeAHandIsPlayed) {
        const String spec = NetSearchSpec("normal", "net", 1, 2, 0);
        ArenaConfig config = ConfigOf({String("normal"), spec}, 1);
        EXPECT_TRUE(ValidateArenaConfig(config).empty());
        config.settings = HongKongSettings();
        EXPECT_TRUE(Names(ValidateArenaConfig(config), spec)) << "a focus player";
        ArenaConfig others = ConfigOf({String("normal")}, 1);
        others.others = PlayerOfSpec(spec);
        EXPECT_TRUE(ValidateArenaConfig(others).empty());
        others.settings = HongKongSettings();
        EXPECT_TRUE(Names(ValidateArenaConfig(others), spec)) << "the three other seats";

        RuleEffectsConfig effects;
        effects.first = kFirstSeed;
        effects.count = 1;
        effects.player = PlayerOfSpec(spec);
        effects.settingsB = HongKongSettings();
        EXPECT_TRUE(Names(ValidateRuleEffectsConfig(effects), spec));

        MatrixConfig matrix;
        matrix.arena = ConfigOf({String("normal"), spec}, 1);
        matrix.rules = {MahjongSettings{}};
        EXPECT_TRUE(ValidateMatrixConfig(matrix).empty()) << "the classic row alone is a classic run";
        matrix.rules.push_back(HongKongSettings());
        EXPECT_TRUE(Names(ValidateMatrixConfig(matrix), spec));

        // On the command line the refusal is a bad argument, not a refused action of a running hand.
        const String focus = Format("--focus={}", spec);
        const Vector<StringView> args = {StringView(focus), StringView("--rules=hong-kong")};
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        ASSERT_FALSE(parsed.has_value());
        EXPECT_TRUE(Names(parsed.error(), spec));
    }

    TEST(ArenaNetSearchTest, TheUsageNamesTheGrammarOfThePlayer) {
        const String usage = ArenaUsage();
        EXPECT_NE(usage.find("netsearch:"), String::npos);
        EXPECT_NE(usage.find("<base>"), String::npos);
        EXPECT_NE(usage.find("docs/bot-arena.md"), String::npos);
    }

}  // namespace BECore::Mahjong::Arena
