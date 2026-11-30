#include <Common/EngineEnvironment.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaMatrixReport.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <atomic>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/// The matrix rules x player: its rows are the arena's own runs, and its text and its document say the same.
namespace BECore::Mahjong::Arena {

    namespace {

        using Tests::Member;
        using Tests::ParsedDoc;

        /// Enough for a random seat to fall clearly behind Normal, so a difference is marked.
        constexpr int kSeeds = 4;
        constexpr StringView kSignificant = "significant";

        MahjongSettings SettingsOf(StringView rules) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(rules);
            EXPECT_TRUE(preset.has_value()) << (preset.has_value() ? "" : preset.error().c_str());
            MahjongSettings settings;
            if (preset.has_value()) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

        MatrixConfig Config() {
            MatrixConfig config;
            config.arena.count = kSeeds;
            config.arena.focus = {Tests::NormalArenaPlayer(), Tests::PlayerOfSpec("random"), Tests::PlayerOfSpec("easy")};
            config.arena.others = Tests::NormalArenaPlayer();
            config.rules = {MahjongSettings{}, SettingsOf("no-calling")};
            return config;
        }

        MatrixResult Played(const MatrixConfig& config) {
            const std::expected<MatrixResult, String> result = RunMatrix(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.value_or(MatrixResult{});
        }

        void ExpectContains(const String& text, StringView part) {
            EXPECT_NE(StringView(text).find(part), StringView::npos) << "'" << ToStd(part) << "' in: " << text.c_str();
        }

        /// The cells of a line: what two or more spaces keep apart.
        Vector<String> CellsOf(StringView line) {
            Vector<String> cells;
            size_t begin = 0;
            while (begin < line.size()) {
                const size_t gap = line.find("  ", begin);
                const size_t end = gap == StringView::npos ? line.size() : gap;
                if (end > begin) {
                    cells.emplace_back(line.substr(begin, end - begin));
                }
                begin = end;
                while (begin < line.size() && line[begin] == ' ') {
                    ++begin;
                }
            }
            return cells;
        }

        /// The cells of the row of `rules` in the table that starts with the line `title`.
        Vector<String> RowCells(const String& text, StringView title, StringView rules) {
            const StringView all(text);
            const size_t table = all.find(Format("\n{}", title));
            if (table == StringView::npos) {
                ADD_FAILURE() << "no table " << ToStd(title);
                return {};
            }
            const StringView body = all.substr(table + 1);
            const StringView lines = body.substr(0, body.find("\n\n"));
            const size_t row = lines.find(Format("\n{}  ", rules));
            if (row == StringView::npos) {
                ADD_FAILURE() << "no row " << ToStd(rules) << " in " << ToStd(title);
                return {};
            }
            const StringView rest = lines.substr(row + 1);
            return CellsOf(rest.substr(0, rest.find('\n')));
        }

        String IntervalCell(JsonView interval, bool signedMean) {
            const double mean = Member(interval, "mean").AsDouble().value_or(0.0);
            const String written = signedMean ? Format("{:+.2f}", mean) : Format("{:.2f}", mean);
            return Format("{} +- {:.2f}", written, Member(interval, "half").AsDouble().value_or(0.0));
        }

        ArenaCliOutput Cli(std::initializer_list<StringView> args, int expected) {
            const Vector<StringView> list(args.begin(), args.end());
            ArenaCliOutput output;
            EXPECT_EQ(RunArenaCli(Span<const StringView>(list.data(), list.size()), output), expected) << output.err.c_str();
            return output;
        }

        class ArenaMatrixTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

    }  // namespace

    TEST_F(ArenaMatrixTest, ARowIsTheArenaUnderItsRules) {
        const MatrixConfig config = Config();
        const MatrixResult result = Played(config);
        ASSERT_EQ(result.rows.size(), config.rules.size());
        const String document = FormatMatrixJson(result);
        for (size_t index = 0; index < config.rules.size(); ++index) {
            ArenaConfig alone = config.arena;
            alone.settings = config.rules[index];
            const std::expected<ArenaResult, String> expected = RunArena(alone);
            ASSERT_TRUE(expected.has_value()) << expected.error().c_str();
            EXPECT_EQ(FormatArenaReport(result.rows[index]), FormatArenaReport(*expected));
            ExpectContains(document, Format("\"report\":{},\"rules\":{{", FormatArenaReportJson(*expected)));
        }
        Tests::ExpectCanonical(document);
    }

    TEST_F(ArenaMatrixTest, TheTextSaysWhatTheDocumentSays) {
        const MatrixResult result = Played(Config());
        const String text = FormatMatrixReport(result);
        const ParsedDoc doc(FormatMatrixJson(result));

        String format;
        ASSERT_TRUE(Member(doc, "format").ReadText(format));
        EXPECT_EQ(format, "bagi-arena-matrix");
        EXPECT_EQ(Member(doc, "version").AsInt64().value_or(0), kMatrixJsonVersion);
        for (const StringView legend : {"\n  [1] normal\n", "\n  [2] random\n", "\n  [3] easy\n", "\nothers: normal\n"}) {
            ExpectContains(text, legend);
        }

        const JsonView rows = Member(doc, "rows");
        ASSERT_EQ(rows.Size(), 2u);
        size_t marked = 0;
        for (const JsonView row : rows.Items()) {
            String rules;
            String hash;
            ASSERT_TRUE(Member(Member(row, "rules"), "name").ReadText(rules));
            ASSERT_TRUE(Member(Member(row, "rules"), "hash").ReadText(hash));
            ExpectContains(text, Format("\nrules: {} (hash {})\n", rules, hash));

            const JsonView focus = Member(Member(row, "report"), "focus");
            ASSERT_EQ(focus.Size(), 3u);
            Vector<JsonView> players;
            for (const JsonView player : focus.Items()) {
                players.push_back(player);
            }
            const Vector<String> baseline = {rules, IntervalCell(Member(players[0], "pointsPerHand"), false), IntervalCell(Member(players[0], "winPercent"), false)};
            EXPECT_EQ(RowCells(text, "[1] under each rules", rules), baseline);

            for (const auto& [title, key] : {Pair<StringView, StringView>{"points/hand, paired", "pointsPerHand"}, Pair<StringView, StringView>{"wins %, paired", "winPercent"}}) {
                Vector<String> expected = {rules};
                for (size_t index = 1; index < players.size(); ++index) {
                    const JsonView difference = Member(Member(players[index], "paired"), key);
                    expected.push_back(IntervalCell(difference, true));
                    if (Member(difference, "significant").AsBool().value_or(false)) {
                        expected.emplace_back(kSignificant);
                        ++marked;
                    }
                }
                EXPECT_EQ(RowCells(text, title, rules), expected) << ToStd(title);
            }
        }
        EXPECT_GT(marked, 0u) << text.c_str();
    }

    TEST_F(ArenaMatrixTest, TheThreadsDoNotChangeTheBytes) {
        MatrixConfig config = Config();
        const MatrixResult one = Played(config);
        config.arena.jobs = 3;
        const MatrixResult three = Played(config);
        EXPECT_EQ(FormatMatrixReport(one), FormatMatrixReport(three));
        EXPECT_EQ(FormatMatrixJson(one), FormatMatrixJson(three));
    }

    TEST_F(ArenaMatrixTest, ABadConfigIsRefusedBeforeAnyHand) {
        const auto refused = [](const MatrixConfig& config, StringView why) {
            std::atomic<int> hands{0};
            const std::expected<MatrixResult, String> result =
                RunMatrix(config, [&hands](const MahjongSettings&, uint32_t, const ArenaPlayers&, bool, const WorldLoop&) -> std::expected<HandRecord, String> {
                    ++hands;
                    return HandRecord{};
                });
            ASSERT_FALSE(result.has_value()) << ToStd(why);
            ExpectContains(result.error(), why);
            ExpectContains(ValidateMatrixConfig(config), why);
            EXPECT_EQ(hands.load(), 0) << ToStd(why);
        };

        MatrixConfig config = Config();
        config.rules.clear();
        refused(config, "no rules");

        config = Config();
        config.rules.push_back(MahjongSettings{});
        refused(config, "the rules 'classic' are named twice");

        config = Config();
        config.arena.focus.resize(1);
        refused(config, "at least 2, not 1");

        config = Config();
        config.rules[1].limit = kMaxLimit + 1;
        refused(config, "'no-calling'");

        config = Config();
        config.arena.count = 0;
        refused(config, "the number of seeds is 0");

        // Each run alone is within the bound; the rows together are not.
        config = Config();
        config.arena.count = kMaxSeeds / static_cast<int>(config.arena.focus.size());
        refused(config, "the rules times the seeds times the focus players");
    }

    TEST_F(ArenaMatrixTest, AFailedHandNamesItsRules) {
        const MatrixConfig config = Config();
        const std::expected<MatrixResult, String> result =
            RunMatrix(config, [](const MahjongSettings& rules, uint32_t seed, const ArenaPlayers& players, bool timing, const WorldLoop& worlds) -> std::expected<HandRecord, String> {
                if (RulesNameOf(rules) == "no-calling") {
                    return std::unexpected(Format("seed {} broke", seed));
                }
                return PlayArenaHand(seed, rules, players, timing, &worlds);
            });
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error(), Format("rules no-calling: focus normal: seed {} broke", kDefaultFirstSeed));
    }

    TEST_F(ArenaMatrixTest, TheCommandPrintsWhatTheLibraryGives) {
        const MatrixResult result = Played(Config());
        const String seeds = Format("--seeds={}", kSeeds);
        const StringView matrix = "--matrix=classic,no-calling";
        const StringView focus = "--focus=normal,random,easy";
        EXPECT_EQ(Cli({matrix, focus, "--others=normal", seeds}, kExitOk).out, FormatMatrixReport(result));
        EXPECT_EQ(Cli({matrix, focus, "--others=normal", seeds, "--json", "--jobs=3"}, kExitOk).out, Format("{}\n", FormatMatrixJson(result)));
    }

    TEST_F(ArenaMatrixTest, APresetFileIsARowToo) {
        const BECore::Tests::TestTempFolder folder{"MahjongArenaMatrix"};
        const Path file(folder.PathOf("rich.xml"));
        BECore::Tests::WriteFile(file, R"(<rules name="rich-win" base="classic"><points win="60"/></rules>)");
        const String option = Format("--matrix={},classic", file.View());
        const ArenaCliOutput output = Cli({option, "--focus=normal,random", "--seeds=1"}, kExitOk);
        ExpectContains(output.out, "\nothers: random\n");
        const size_t rich = StringView(output.out).find("rules: rich-win (hash ");
        const size_t classic = StringView(output.out).find("rules: classic (hash ");
        ASSERT_NE(classic, StringView::npos) << output.out.c_str();
        EXPECT_LT(rich, classic) << output.out.c_str();
    }

    TEST_F(ArenaMatrixTest, WhatDoesNotGoWithTheMatrixIsRefused) {
        const StringView matrix = "--matrix=classic,no-calling";
        const StringView focus = "--focus=normal,easy";
        for (const StringView option : {"--rules=classic", "--compare-rules=no-calling", "--time", "--logs=somewhere", "--check", "--differences=3", "--table-stats"}) {
            const ArenaCliOutput output = Cli({matrix, focus, option}, kExitBadArguments);
            const StringView name = option.substr(0, option.find('='));
            ExpectContains(output.err, Format("error: --matrix cannot be used with {}: ", name));
            EXPECT_TRUE(output.out.empty()) << ToStd(option);
        }
        ExpectContains(Cli({matrix}, kExitBadArguments).err, "--matrix compares the players of --focus with the first one, so it takes at least 2, not 1");
        for (const StringView list : {"--matrix=", "--matrix=classic,", "--matrix=classic,nothing"}) {
            ExpectContains(Cli({list, focus}, kExitBadArguments).err, "error: --matrix: '");
        }
        ExpectContains(Cli({"--matrix=classic,classic", focus}, kExitBadArguments).err, "the rules 'classic' are named twice");
        ExpectContains(Cli({"--help"}, kExitOk).out, "--matrix=LIST");
    }

}  // namespace BECore::Mahjong::Arena
