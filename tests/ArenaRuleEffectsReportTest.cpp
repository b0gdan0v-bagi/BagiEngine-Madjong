#include <Common/EngineEnvironment.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaRuleEffectsReport.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/// The text and the document of what a rule changes: the same numbers, no cell for no sample.
namespace BECore::Mahjong::Arena {

    namespace {

        using Tests::Member;
        using Tests::ParsedDoc;

        constexpr int kSeeds = 8;
        constexpr int kDrawnSeeds = 2;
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

        RuleEffectsResult Played(const MahjongSettings& a, const MahjongSettings& b, int count) {
            RuleEffectsConfig config;
            config.count = count;
            config.player = Tests::NormalArenaPlayer();
            config.settingsA = a;
            config.settingsB = b;
            const std::expected<RuleEffectsResult, String> result = RunRuleEffects(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.value_or(RuleEffectsResult{});
        }

        /// The lines of `text`, the empty ones too: a table ends at one.
        Vector<String> LinesOf(const String& text) {
            Vector<String> lines;
            String current;
            for (const char letter : text) {
                if (letter == '\n') {
                    lines.push_back(current);
                    current.clear();
                } else {
                    current.push_back(letter);
                }
            }
            return lines;
        }

        /// The place of the line `title`; the number of lines when there is none.
        size_t PlaceOf(const Vector<String>& lines, StringView title) {
            for (size_t index = 0; index < lines.size(); ++index) {
                if (StringView(lines[index]) == title) {
                    return index;
                }
            }
            ADD_FAILURE() << "no line " << ToStd(title);
            return lines.size();
        }

        /// A table of the text: its header and the row that starts with a label. A cell is what lies under its column's title, which ends
        /// where the cell does.
        class TextTable {
        public:
            TextTable(const Vector<String>& lines, StringView title) {
                const size_t place = PlaceOf(lines, title);
                if (place + 1 < lines.size()) {
                    _header = lines[place + 1];
                }
                for (size_t index = place + 2; index < lines.size() && !lines[index].empty(); ++index) {
                    _rows.push_back(lines[index]);
                }
            }

            [[nodiscard]] size_t Size() const {
                return _rows.size();
            }

            /// The cells of the row of `label` under `titles`, in the order of the header; the last title may be empty: the rest of the line.
            [[nodiscard]] Vector<String> Cells(StringView label, std::initializer_list<StringView> titles) const {
                // A column gap is two spaces, so "winning score" is not taken for "winning score sd".
                const String prefix = Format("{}  ", label);
                for (const String& row : _rows) {
                    if (StringView(row) != label && !StringView(row).starts_with(StringView(prefix))) {
                        continue;
                    }
                    Vector<String> cells;
                    size_t headerAt = 0;
                    size_t from = label.size();
                    for (const StringView title : titles) {
                        size_t end = row.size();
                        if (!title.empty()) {
                            const size_t found = StringView(_header).find(title, headerAt);
                            EXPECT_NE(found, StringView::npos) << ToStd(title) << " in " << _header.c_str();
                            headerAt = found + title.size();
                            end = headerAt;
                        }
                        cells.push_back(Trimmed(row, from, end));
                        from = end;
                    }
                    return cells;
                }
                ADD_FAILURE() << "no row " << ToStd(label);
                return Vector<String>(titles.size());
            }

        private:
            static String Trimmed(const String& row, size_t from, size_t to) {
                to = eastl::min(to, static_cast<size_t>(row.size()));
                while (from < to && row[from] == ' ') {
                    ++from;
                }
                while (to > from && row[to - 1] == ' ') {
                    --to;
                }
                return from < to ? String(row.substr(from, to - from)) : String();
            }

            String _header;
            Vector<String> _rows;
        };

        /// A number of the document as the text writes it; a negative zero is a zero.
        String Written(double value) {
            const String text = Format("{:.2f}", value);
            return text == "-0.00" ? String("0.00") : text;
        }

        String Unsigned(const String& cell) {
            const String bare = !cell.empty() && cell[0] == '+' ? String(cell.substr(1)) : cell;
            return bare == "-0.00" ? String("0.00") : bare;
        }

        /// `null` is a blank cell.
        String NumberCell(JsonView json, StringView key) {
            const JsonView value = Member(json, key);
            return value.IsNull() ? String() : Written(value.AsDouble().value_or(0.0));
        }

        String WholeCell(JsonView json, StringView key) {
            const JsonView value = Member(json, key);
            return value.IsNull() ? String() : Format("{}", value.AsInt64().value_or(0));
        }

        /// The cells "difference" and "significant" against the member `difference` of `row`.
        void ExpectDifference(const String& cell, const String& mark, JsonView row, const String& where) {
            const JsonView difference = Member(row, "difference");
            if (difference.IsNull()) {
                EXPECT_TRUE(cell.empty() && mark.empty()) << where.c_str();
                return;
            }
            const size_t split = StringView(cell).find(" +- ");
            const bool hasInterval = Member(difference, "hasInterval").AsBool().value_or(false);
            ASSERT_EQ(split != StringView::npos, hasInterval) << where.c_str();
            EXPECT_EQ(Unsigned(hasInterval ? String(cell.substr(0, split)) : cell), NumberCell(difference, "mean")) << where.c_str();
            if (hasInterval) {
                EXPECT_EQ(String(cell.substr(split + 4)), NumberCell(difference, "half")) << where.c_str();
            }
            EXPECT_EQ(mark == String(kSignificant), Member(difference, "significant").AsBool().value_or(false)) << where.c_str();
        }

        void ExpectLineCells(const Vector<String>& cells, size_t first, JsonView json, const String& where) {
            EXPECT_EQ(cells[first], NumberCell(json, "percent")) << where.c_str();
            EXPECT_EQ(cells[first + 1], NumberCell(json, "points")) << where.c_str();
            EXPECT_EQ(cells[first + 2], NumberCell(json, "doubles")) << where.c_str();
            const bool limit = !Member(json, "limitScore").IsNull();
            const String added = limit ? Format("- ({})", NumberCell(json, "limitScore")) : NumberCell(json, "addedScore");
            EXPECT_EQ(cells[first + 3], added) << where.c_str();
            if (limit) {
                EXPECT_TRUE(Member(json, "addedScore").IsNull()) << where.c_str();
            }
        }

        constexpr StringView kWinnersTitle = "score lines of the winners";
        constexpr StringView kLosersTitle = "score lines of the seats that did not win a won hand, per seat-hand";

        void ExpectTextAndDocumentAgree(const RuleEffectsResult& result) {
            const String text = FormatRuleEffectsReport(result);
            const ParsedDoc doc(FormatRuleEffectsJson(result));
            const Vector<String> lines = LinesOf(text);
            for (const StringView word : {"nan", "NaN", "inf ", "Infinity"}) {
                EXPECT_EQ(StringView(text).find(word), StringView::npos) << ToStd(word);
            }

            const TextTable hands(lines, "the hands");
            const JsonView metrics = Member(doc, "metrics");
            const Pair<StringView, StringView> compared[] = {{"drawn %", "drawnPercent"},   {"discards per hand", "discards"},        {"declared %", "declaredPercent"},
                                                             {"winning score", "winScore"}, {"points moved per hand", "pointsMoved"}, {"losing seat score", "losingScore"}};
            for (const auto& [label, key] : compared) {
                const Vector<String> cells = hands.Cells(label, {"A", "B", "B - A", ""});
                const JsonView metric = Member(metrics, key);
                EXPECT_EQ(cells[0], NumberCell(metric, "a")) << ToStd(label);
                EXPECT_EQ(cells[1], NumberCell(metric, "b")) << ToStd(label);
                ExpectDifference(cells[2], cells[3], metric, String(key));
            }
            const Pair<StringView, StringView> plain[] = {{"self-draw % of wins", "selfDrawPercentOfWins"}, {"winning score sd", "winScoreSd"}, {"seat points change sd", "pointsSd"}};
            const Pair<StringView, StringView> whole[] = {{"winning score median", "winScoreMedian"}, {"winning score 90 %", "winScoreP90"}, {"winning score max", "winScoreMax"}};
            for (const auto& [label, key] : plain) {
                const Vector<String> cells = hands.Cells(label, {"A", "B"});
                EXPECT_EQ(cells[0], NumberCell(Member(doc, "a"), key)) << ToStd(label);
                EXPECT_EQ(cells[1], NumberCell(Member(doc, "b"), key)) << ToStd(label);
            }
            for (const auto& [label, key] : whole) {
                const Vector<String> cells = hands.Cells(label, {"A", "B"});
                EXPECT_EQ(cells[0], WholeCell(Member(doc, "a"), key)) << ToStd(label);
                EXPECT_EQ(cells[1], WholeCell(Member(doc, "b"), key)) << ToStd(label);
            }

            for (const auto& [title, key] : {Pair<StringView, StringView>{kWinnersTitle, "winnerLines"}, Pair<StringView, StringView>{kLosersTitle, "loserLines"}}) {
                const JsonView rows = Member(doc, key);
                const TextTable table(lines, title);
                const bool winners = title == kWinnersTitle;
                if (rows.Size() == 0) {
                    continue;
                }
                EXPECT_EQ(table.Size(), rows.Size()) << ToStd(key);
                for (const JsonView row : rows.Items()) {
                    String kind;
                    ASSERT_TRUE(Member(row, "kind").ReadText(kind));
                    const Vector<String> cells = winners ? table.Cells(kind, {"A %", "A points", "A doubles", "A added", "B %", "B points", "B doubles", "B added", "B - A per 100 hands", ""})
                                                         : table.Cells(kind, {"A %", "A points", "A doubles", "A added", "B %", "B points", "B doubles", "B added"});
                    ExpectLineCells(cells, 0, Member(row, "a"), Format("{} {} a", key, kind));
                    ExpectLineCells(cells, 4, Member(row, "b"), Format("{} {} b", key, kind));
                    if (winners) {
                        ExpectDifference(cells[8], cells[9], row, kind);
                    } else {
                        EXPECT_FALSE(row.Find("difference").has_value());
                    }
                }
            }
            Tests::ExpectCanonical(FormatRuleEffectsJson(result));
        }

        ArenaCliOutput Cli(std::initializer_list<StringView> args, int expected) {
            const Vector<StringView> list(args.begin(), args.end());
            ArenaCliOutput output;
            EXPECT_EQ(RunArenaCli(Span<const StringView>(list.data(), list.size()), output), expected) << output.err.c_str();
            return output;
        }

        void ExpectContains(const String& text, StringView part) {
            EXPECT_NE(StringView(text).find(part), StringView::npos) << "'" << ToStd(part) << "' in: " << text.c_str();
        }

        class ArenaRuleEffectsReportTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

    }  // namespace

    TEST_F(ArenaRuleEffectsReportTest, EveryNumberOfTheTextIsInTheDocument) {
        const RuleEffectsResult result = Played(MahjongSettings{}, SettingsOf("no-calling"), kSeeds);
        ExpectTextAndDocumentAgree(result);
        const String text = FormatRuleEffectsReport(result);
        EXPECT_NE(StringView(text).find("A rules: classic (hash "), StringView::npos) << text.c_str();
        EXPECT_NE(StringView(text).find("B rules: no-calling (hash "), StringView::npos) << text.c_str();
        EXPECT_NE(StringView(text).find("same walls: paired"), StringView::npos);

        const ParsedDoc doc(FormatRuleEffectsJson(result));
        String format;
        ASSERT_TRUE(Member(doc, "format").ReadText(format));
        EXPECT_EQ(format, "bagi-arena-rule-effects");
        EXPECT_EQ(Member(doc, "version").AsInt64().value_or(0), kRuleEffectsJsonVersion);
        EXPECT_EQ(Member(doc, "seeds").AsInt64().value_or(0), kSeeds);
        EXPECT_EQ(Member(doc, "first").AsInt64().value_or(0), static_cast<int64_t>(kDefaultFirstSeed));
        EXPECT_TRUE(Member(doc, "paired").AsBool().value_or(false));
        String name;
        ASSERT_TRUE(Member(Member(Member(doc, "a"), "rules"), "name").ReadText(name));
        EXPECT_EQ(name, "classic");
        EXPECT_GT(Member(doc, "winnerLines").Size(), 0u);
        EXPECT_GT(Member(doc, "loserLines").Size(), 0u);

        EXPECT_EQ(FormatRuleEffectsReport(result), text);
        EXPECT_EQ(FormatRuleEffectsJson(result), FormatRuleEffectsJson(result));
    }

    /// No seed of these makes a limit hand, so the row is made by hand.
    TEST_F(ArenaRuleEffectsReportTest, ALimitHandShowsItsScoreInsteadOfAnAddedOne) {
        RuleEffectsResult result = Played(MahjongSettings{}, MahjongSettings{}, kSeeds);
        HeldLine limit;
        limit.kind = ScoreKind::AllGreen;
        limit.limitHand = true;
        limit.limitScore = kDefaultLimit;
        AddHeldLine(result.b.winners, limit);
        ExpectTextAndDocumentAgree(result);
        const TextTable table(LinesOf(FormatRuleEffectsReport(result)), kWinnersTitle);
        const Vector<String> cells = table.Cells("AllGreen", {"A %", "A points", "A doubles", "A added", "B %", "B points", "B doubles", "B added"});
        EXPECT_EQ(cells[3], "");
        EXPECT_EQ(cells[7], "- (500.00)");
    }

    TEST_F(ArenaRuleEffectsReportTest, OneSeedHasNoInterval) {
        const RuleEffectsResult result = Played(MahjongSettings{}, SettingsOf("no-east-factor"), 1);
        ExpectTextAndDocumentAgree(result);
        const String text = FormatRuleEffectsReport(result);
        EXPECT_EQ(StringView(text).find(" +- "), StringView::npos) << text.c_str();
        EXPECT_NE(StringView(text).find("1 seed: no interval"), StringView::npos);
        EXPECT_EQ(StringView(text).find(kSignificant), StringView::npos);
    }

    /// A minimum score of the whole limit leaves only limit hands to win with.
    TEST_F(ArenaRuleEffectsReportTest, NoWonHandLeavesBlankCells) {
        MahjongSettings never;
        never.rules.play.minimumScore = never.limit;
        const RuleEffectsResult result = Played(never, never, kDrawnSeeds);
        ASSERT_EQ(result.a.won, 0);
        ExpectTextAndDocumentAgree(result);
        const String text = FormatRuleEffectsReport(result);
        EXPECT_NE(StringView(text).find("no won hand"), StringView::npos) << text.c_str();
        const TextTable hands(LinesOf(text), "the hands");
        for (const StringView label : {"winning score", "losing seat score"}) {
            for (const String& cell : hands.Cells(label, {"A", "B", "B - A", ""})) {
                EXPECT_TRUE(cell.empty()) << ToStd(label) << ": " << cell.c_str();
            }
        }
        const ParsedDoc doc(FormatRuleEffectsJson(result));
        EXPECT_TRUE(Member(Member(Member(doc, "metrics"), "winScore"), "difference").IsNull());
        EXPECT_TRUE(Member(Member(doc, "a"), "winScoreMax").IsNull());
        EXPECT_EQ(Member(doc, "winnerLines").Size(), 0u);
    }

    TEST_F(ArenaRuleEffectsReportTest, TheCommandPrintsWhatTheLibraryGives) {
        const RuleEffectsResult result = Played(MahjongSettings{}, SettingsOf("no-calling"), kSeeds);
        const String seeds = Format("--seeds={}", kSeeds);
        EXPECT_EQ(Cli({"--compare-rules=no-calling", seeds}, kExitOk).out, FormatRuleEffectsReport(result));
        EXPECT_EQ(Cli({"--compare-rules=no-calling", seeds, "--json", "--jobs=3"}, kExitOk).out, Format("{}\n", FormatRuleEffectsJson(result)));

        const RuleEffectsResult other = Played(SettingsOf("no-one-suit"), SettingsOf("no-east-factor"), 1);
        EXPECT_EQ(Cli({"--rules=no-one-suit", "--compare-rules=no-east-factor", "--focus=normal", "--first=4000", "--seeds=1"}, kExitOk).out, FormatRuleEffectsReport(other));
    }

    TEST_F(ArenaRuleEffectsReportTest, APresetFileIsComparedToo) {
        const BECore::Tests::TestTempFolder folder{"MahjongRuleEffects"};
        const Path file(folder.PathOf("rich.xml"));
        BECore::Tests::WriteFile(file, R"(<rules name="rich-win" base="classic"><points win="60"/></rules>)");
        const String option = Format("--compare-rules={}", file.View());
        const ArenaCliOutput output = Cli({option, "--seeds=1"}, kExitOk);
        ExpectContains(output.out, "A rules: classic (hash ");
        ExpectContains(output.out, "B rules: rich-win (hash ");
    }

    TEST_F(ArenaRuleEffectsReportTest, WhatDoesNotGoWithTheComparisonIsRefused) {
        for (const StringView option : {"--others=normal", "--time", "--logs=somewhere", "--check", "--differences=3", "--table-stats"}) {
            const ArenaCliOutput output = Cli({"--compare-rules=no-calling", option}, kExitBadArguments);
            const StringView name = option.substr(0, option.find('='));
            ExpectContains(output.err, Format("error: --compare-rules cannot be used with {}: ", name));
            EXPECT_TRUE(output.out.empty()) << ToStd(option);
        }
        ExpectContains(Cli({"--compare-rules=no-calling", "--focus=normal,easy"}, kExitBadArguments).err, "--compare-rules takes one player in --focus");
        ExpectContains(Cli({"--compare-rules=nothing"}, kExitBadArguments).err, "error: --compare-rules: 'nothing' is no shipped preset");
        ExpectContains(Cli({"--compare-rules="}, kExitBadArguments).err, "error: --compare-rules: ");
        ExpectContains(Cli({"--compare-rules=no-calling", "--seeds=0"}, kExitBadArguments).err, "the number of seeds is 0");
        ExpectContains(Cli({"--help"}, kExitOk).out, "--compare-rules=NAME");
    }

}  // namespace BECore::Mahjong::Arena
