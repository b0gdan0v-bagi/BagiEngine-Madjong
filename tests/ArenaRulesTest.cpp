#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/ArenaTestSupport.h>

/// `--rules` of the command-line tools: what it reads and refuses, and the arena under the rules it names.
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr const char* kVariants[] = {"no-one-suit", "no-east-factor", "no-calling"};
        /// Enough hands for East to pay or be paid in some of them.
        constexpr int kSeeds = 4;

        /// A preset of its own: winning is worth more than in the classic.
        constexpr StringView kRichWinFile = R"(<rules name="rich-win" base="classic"><points win="60"/></rules>)";

        /// A preset with formulas of its own: a win needs no declaration, and only the seat that gave the winning tile, or every seat
        /// after a self-draw, pays the winner.
        constexpr StringView kGiverPaysFile =
            R"x(<rules name="giver-pays" base="classic"><table><payment amount="select(pay.payeeWins &amp;&amp; (pay.selfDraw || pay.payerGaveWin), pay.payeeScore, 0)"/><win may="true"/></table></rules>)x";

        /// A folder with preset files written into it.
        struct PresetFolder {
            const BECore::Tests::TestTempFolder folder{"MahjongArenaRules"};

            String Write(const char* file, StringView text) const {
                const Path path(folder.PathOf(file));
                BECore::Tests::WriteFile(path, text);
                return String(path.View());
            }
        };

        void ExpectContains(const String& text, StringView part) {
            EXPECT_NE(StringView(text).find(part), StringView::npos) << "'" << String(part).c_str() << "' in: " << text.c_str();
        }

        String Output(std::initializer_list<StringView> args) {
            const Vector<StringView> list(args.begin(), args.end());
            ArenaCliOutput output;
            EXPECT_EQ(RunArenaCli(Span<const StringView>(list.data(), list.size()), output), kExitOk) << output.err.c_str();
            return output.out;
        }

        ArenaResult PlayUnder(const MahjongSettings& settings) {
            ArenaConfig config;
            config.count = kSeeds;
            config.focus.push_back(Tests::NormalArenaPlayer());
            config.others = Tests::PlayerOfSpec("random");
            config.settings = settings;
            const std::expected<ArenaResult, String> result = RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.value_or(ArenaResult{});
        }

        MahjongSettings SettingsOf(StringView value) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(value);
            EXPECT_TRUE(preset.has_value()) << (preset.has_value() ? "" : preset.error().c_str());
            MahjongSettings settings;
            if (preset.has_value()) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

    }  // namespace

    TEST(ArenaRulesTest, TheValueIsAShippedNameOrAPresetFile) {
        for (const RulePreset& shipped : ShippedRulePresets()) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(shipped.name.ToStringView());
            ASSERT_TRUE(preset.has_value()) << preset.error().c_str();
            EXPECT_EQ(preset->name, shipped.name);
            EXPECT_EQ(preset->hash, shipped.hash);
        }
        const PresetFolder files;
        const std::expected<RulePreset, String> custom = Tools::ResolveRulesOption(files.Write("rich.xml", kRichWinFile));
        ASSERT_TRUE(custom.has_value()) << custom.error().c_str();
        EXPECT_EQ(custom->name.ToStringView(), StringView("rich-win"));
        RuleSet expected;
        expected.points.win = 60;
        EXPECT_TRUE(custom->rules == expected);
        EXPECT_EQ(custom->hash, RulesHash(expected));
    }

    TEST(ArenaRulesTest, AWrongValueIsRefusedNamingItAndTheReason) {
        const PresetFolder files;
        struct Case {
            String value;
            const char* reason;
        };
        const Case cases[] = {
            {"", "no shipped preset (classic, "},
            {"classics", "no shipped preset"},
            {files.Write("rules.txt", kRichWinFile), "ending in .xml"},
            {String(files.folder.PathOf("missing.xml").c_str()), "missing.xml"},
            {files.Write("text.xml", "not a document"), "not an XML document"},
            {files.Write("key.xml", R"(<rules name="a"><points winn="1"/></rules>)"), "points.winn"},
            {files.Write("twice.xml", R"(<rules name="a"><doubles dragonSet="2"/><doubles noPoints="0"/></rules>)"), "doubles: written twice"},
            {files.Write("shipped.xml", R"(<rules name="no-calling" base="classic"/>)"), "already the name of other rules"},
            {files.Write("base.xml", R"(<rules name="a" base="rich-win"/>)"), "unknown preset 'rich-win'"},
        };
        for (const Case& one : cases) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(one.value);
            ASSERT_FALSE(preset.has_value()) << one.value.c_str();
            ExpectContains(preset.error(), one.value);
            ExpectContains(preset.error(), one.reason);

            const String argument = Format("--rules={}", one.value);
            const StringView args[] = {argument};
            ArenaCliOutput output;
            EXPECT_EQ(RunArenaCli(args, output), kExitBadArguments) << one.value.c_str();
            ExpectContains(output.err, "--rules: ");
            ExpectContains(output.err, one.reason);
            EXPECT_TRUE(output.out.empty());
        }
    }

    TEST(ArenaRulesTest, TheOptionGoesWithTheModesThatPlaySeeds) {
        const StringView variant[] = {"--rules=no-calling", "--table-stats"};
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(variant);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        EXPECT_EQ(RulesNameOf(parsed->config.settings), StringView("no-calling"));
        EXPECT_FALSE(parsed->config.settings.rules.play.callingRequired);

        const StringView classic[] = {"--rules=classic"};
        const std::expected<ArenaArgs, String> plain = ParseArenaArgs(classic);
        ASSERT_TRUE(plain.has_value()) << plain.error().c_str();
        EXPECT_TRUE(plain->config.settings.rulesName.Empty());
        EXPECT_TRUE(plain->config.settings.rules == RuleSet{});

        const StringView logs[] = {"--logs=somewhere", "--rules=classic"};
        const std::expected<ArenaArgs, String> refused = ParseArenaArgs(logs);
        ASSERT_FALSE(refused.has_value());
        ExpectContains(refused.error(), "--rules cannot be used with --logs");
    }

    TEST(ArenaRulesTest, ThePresetWithFlowersBringsItsTileSetToItsSideOnly) {
        const StringView compare[] = {"--compare-rules=classic-flowers"};
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(compare);
        ASSERT_TRUE(parsed.has_value()) << parsed.error().c_str();
        ASSERT_TRUE(parsed->compareSettings.has_value());
        EXPECT_FALSE(parsed->config.settings.flowers);
        EXPECT_TRUE(parsed->compareSettings->flowers);
        EXPECT_EQ(RulesNameOf(*parsed->compareSettings), StringView("classic-flowers"));

        const String seeds = Format("--seeds={}", kSeeds);
        // `Output` expects the exit code of a run in which the rules refused no action
        const String line = "\nrules: classic-flowers (hash ";
        ExpectContains(Output({"--rules=classic-flowers", seeds}), line);
        ExpectContains(Output({"--rules=classic-flowers", seeds, "--table-stats"}), line);
    }

    TEST(ArenaRulesTest, SettingsNoMatchCanStartWithAreRefused) {
        ArenaConfig config;
        config.focus.push_back(Tests::NormalArenaPlayer());
        config.others = Tests::PlayerOfSpec("random");
        config.settings.rules.rounding = 0;
        EXPECT_NE(ValidateArenaConfig(config).find("settings"), String::npos);
        EXPECT_FALSE(RunArena(config).has_value());
        TableStatsConfig table;
        table.player = Tests::NormalArenaPlayer();
        table.settings = config.settings;
        EXPECT_FALSE(RunTableStats(table).has_value());
    }

    TEST(ArenaRulesTest, EastsFactorKeepsTheWinsAndChangesThePointsOnTheSameSeeds) {
        const ArenaResult classic = PlayUnder(MahjongSettings{});
        const ArenaResult variant = PlayUnder(SettingsOf("no-east-factor"));
        ASSERT_EQ(classic.focus.size(), size_t{1});
        ASSERT_EQ(variant.focus.size(), size_t{1});
        ASSERT_EQ(classic.focus[0].rows.size(), variant.focus[0].rows.size());
        bool pointsDiffer = false;
        for (size_t index = 0; index < classic.focus[0].rows.size(); ++index) {
            const SeedRow& one = classic.focus[0].rows[index];
            const SeedRow& other = variant.focus[0].rows[index];
            EXPECT_EQ(one.winsOfFocus, other.winsOfFocus) << one.seed;
            EXPECT_EQ(one.drawn, other.drawn) << one.seed;
            EXPECT_EQ(one.winScore, other.winScore) << one.seed;
            pointsDiffer = pointsDiffer || one.pointsOfFocus != other.pointsOfFocus;
        }
        EXPECT_TRUE(pointsDiffer);
    }

    TEST(ArenaRulesTest, APresetsFormulasMoveThePointsAndNotTheBytesOfTheThreadCount) {
        const PresetFolder files;
        const String path = files.Write("giver.xml", kGiverPaysFile);
        const ArenaResult classic = PlayUnder(MahjongSettings{});
        const ArenaResult variant = PlayUnder(SettingsOf(path));
        ASSERT_EQ(classic.focus.size(), size_t{1});
        ASSERT_EQ(variant.focus.size(), size_t{1});
        ASSERT_EQ(classic.focus[0].rows.size(), variant.focus[0].rows.size());
        bool pointsDiffer = false;
        for (size_t index = 0; index < classic.focus[0].rows.size(); ++index) {
            pointsDiffer = pointsDiffer || classic.focus[0].rows[index].pointsOfFocus != variant.focus[0].rows[index].pointsOfFocus;
        }
        EXPECT_TRUE(pointsDiffer);

        const String rules = Format("--rules={}", path);
        const String seeds = Format("--seeds={}", kSeeds);
        const String one = Output({rules, seeds, "--json", "--jobs=1"});
        EXPECT_EQ(Output({rules, seeds, "--json", "--jobs=3"}), one);
        ExpectContains(one, "giver-pays");
    }

    TEST(ArenaRulesTest, TheTableStatisticsPlayUnderTheRules) {
        TableStatsConfig config;
        config.count = kSeeds;
        config.player = Tests::NormalArenaPlayer();
        const std::expected<TableStats, String> classic = RunTableStats(config);
        const PresetFolder files;
        config.settings = SettingsOf(files.Write("rich.xml", kRichWinFile));
        const std::expected<TableStats, String> rich = RunTableStats(config);
        ASSERT_TRUE(classic.has_value() && rich.has_value());
        EXPECT_NE(classic->winnerScore[0].sum + classic->winnerScore[1].sum, rich->winnerScore[0].sum + rich->winnerScore[1].sum);
        ExpectContains(FormatTableStats(*rich), "\nrules: rich-win (hash ");
    }

    TEST(ArenaRulesTest, AReportNamesAVariantAndTheClassicOneKeepsItsBytes) {
        const String text = Output({"--seeds=1"});
        const String json = Output({"--seeds=1", "--json"});
        const String table = Output({"--seeds=1", "--table-stats"});
        for (const String* report : {&text, &json, &table}) {
            EXPECT_EQ(report->find("rules:"), String::npos) << report->c_str();
            EXPECT_EQ(report->find("\"rules\""), String::npos) << report->c_str();
        }
        EXPECT_EQ(Output({"--seeds=1", "--rules=classic"}), text);
        EXPECT_EQ(Output({"--seeds=1", "--rules=classic", "--json"}), json);
        EXPECT_EQ(Output({"--seeds=1", "--rules=classic", "--table-stats"}), table);

        for (const char* name : kVariants) {
            const RulePreset* preset = FindRulePreset(name);
            ASSERT_NE(preset, nullptr) << name;
            const String option = Format("--rules={}", name);
            const String line = Format("\nrules: {} (hash {})\n", name, RulesHashText(preset->hash));
            ExpectContains(Output({"--seeds=1", option}), line);
            ExpectContains(Output({"--seeds=1", option, "--table-stats"}), line);
            // The keys of the document stay in byte order
            ExpectContains(Output({"--seeds=1", option, "--json"}), Format(R"("others":"random","rules":{{"hash":"{}","name":"{}"}},"seeds":1)", RulesHashText(preset->hash), name));
        }
    }

}  // namespace BECore::Mahjong::Arena
