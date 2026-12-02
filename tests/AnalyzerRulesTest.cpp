#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Analyzer/AnalyzerCli.h>
#include <Mahjong/Analyzer/AnalyzerRun.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>

/// The analyzer under a rule preset: a hand-written position with `--rules`, and a log under its own rules.
namespace BECore::Mahjong::Analyzer {

    namespace {

        constexpr const char* kWorlds = "--worlds=4";
        /// For a case that reads which rows and lines there are, not their numbers.
        constexpr const char* kFewWorlds = "--worlds=1";
        constexpr const char* kPositionArg = "--position=table.txt";
        constexpr const char* kLogArg = "--log=match.jsonl";
        constexpr uint32_t kLogSeed = 41;

        /// East's turn with a waiting hand after any of several discards: it wins or loses points in its worlds.
        constexpr const char* kWaitingPosition = "seat 0\n"
                                                 "hand 1p 2p 3p 4p 5p 6p 4s 5s 6s 7m 8m 5p 5p Ww\n";

        /// East holds a complete hand it has just drawn and has declared nothing.
        constexpr const char* kCompletePosition = "seat 0\n"
                                                  "hand 1p 2p 3p 4p 5p 6p 4s 5s 6s 7m 8m 9m 5p 5p\n";

        /// East has drawn the tile that completes three chows and a pair beside an open pung: with the pung of 5p the win is worth 2 fan
        /// (a self-draw and no flower), with the pung of white dragons 3, and `hong-kong` asks 3.
        constexpr const char* kTwoFanPosition = "seat 0\n"
                                                "hand 1s 2s 3s 4m 5m 6m 7s 8s 9s 2p 2p\n"
                                                "meld 0 pung 5p from 1\n";
        constexpr const char* kThreeFanPosition = "seat 0\n"
                                                  "hand 1s 2s 3s 4m 5m 6m 7s 8s 9s 2p 2p\n"
                                                  "meld 0 pung Wd from 1\n";

        struct CliRun {
            int code = 0;
            String out;
            String err;
        };

        /// The program over one file, whatever its name.
        CliRun RunOn(const String& file, std::initializer_list<StringView> args) {
            const FileReader reader = [file](StringView) -> std::expected<String, String> { return file; };
            const Vector<StringView> list(args.begin(), args.end());
            AnalyzerCliOutput output;
            CliRun run;
            run.code = RunAnalyzerCli(Span<const StringView>(list.data(), list.size()), reader, output);
            run.out = std::move(output.out);
            run.err = std::move(output.err);
            return run;
        }

        bool Has(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        String TextLineOf(StringView preset) {
            const RulePreset* found = FindRulePreset(preset);
            EXPECT_NE(found, nullptr);
            return found == nullptr ? String() : Format("\nrules: {} (hash {})\n", preset, RulesHashText(found->hash));
        }

        String JsonMemberOf(StringView preset) {
            const RulePreset* found = FindRulePreset(preset);
            EXPECT_NE(found, nullptr);
            return found == nullptr ? String() : Format(R"("rules":{{"hash":"{}","name":"{}"}},"seat":)", RulesHashText(found->hash), preset);
        }

        Vector<MatchLogEvent> LogUnder(StringView preset) {
            return Mahjong::Tests::PlayLog({.seed = kLogSeed, .stopAfterHands = 1, .preset = preset});
        }

    }  // namespace

    TEST(AnalyzerRulesTest, EastsFactorMovesTheValuesOfAPosition) {
        const CliRun classic = RunOn(kWaitingPosition, {kPositionArg, kWorlds, "--json"});
        const CliRun variant = RunOn(kWaitingPosition, {kPositionArg, kWorlds, "--json", "--rules=no-east-factor"});
        ASSERT_EQ(classic.code, kExitOk) << classic.err.c_str();
        ASSERT_EQ(variant.code, kExitOk) << variant.err.c_str();
        EXPECT_FALSE(Has(classic.out, "\"rules\""));
        EXPECT_TRUE(Has(variant.out, JsonMemberOf("no-east-factor"))) << variant.out.c_str();
        // Compared with the rules taken out: what is left differs in the numbers alone
        String stripped = variant.out;
        const String member = JsonMemberOf("no-east-factor");
        const size_t at = stripped.find(member);
        ASSERT_NE(at, String::npos);
        stripped.replace(at, member.size(), "\"seat\":");
        EXPECT_NE(stripped, classic.out);

        const CliRun text = RunOn(kWaitingPosition, {kPositionArg, kFewWorlds, "--rules=no-east-factor"});
        EXPECT_TRUE(Has(text.out, TextLineOf("no-east-factor"))) << text.out.c_str();
    }

    TEST(AnalyzerRulesTest, TheClassicByNameKeepsTheBytesOfARunWithoutTheOption) {
        for (const StringView format : {StringView("--json"), StringView("--seed=1")}) {
            const CliRun without = RunOn(kWaitingPosition, {kPositionArg, kFewWorlds, format});
            const CliRun named = RunOn(kWaitingPosition, {kPositionArg, kFewWorlds, format, "--rules=classic"});
            ASSERT_EQ(without.code, kExitOk) << without.err.c_str();
            EXPECT_EQ(named.out, without.out);
            EXPECT_FALSE(Has(without.out, "rules:"));
        }
    }

    TEST(AnalyzerRulesTest, AnUndeclaredWinIsListedWhereNoDeclarationIsRequired) {
        const CliRun classic = RunOn(kCompletePosition, {kPositionArg, kFewWorlds});
        const CliRun variant = RunOn(kCompletePosition, {kPositionArg, kFewWorlds, "--rules=no-calling"});
        ASSERT_EQ(classic.code, kExitOk) << classic.err.c_str();
        ASSERT_EQ(variant.code, kExitOk) << variant.err.c_str();
        EXPECT_FALSE(Has(classic.out, "\nwin "));
        EXPECT_TRUE(Has(variant.out, "\nwin ")) << variant.out.c_str();
    }

    TEST(AnalyzerRulesTest, AWinIsWorthWhatAPresetsConditionAndPaymentSettle) {
        // A win needs no declaration and the winner alone is paid, five times its score by each seat.
        const BECore::Tests::TestTempFolder folder{"MahjongAnalyzerRules"};
        const Path path(folder.PathOf("winner.xml"));
        BECore::Tests::WriteFile(path, R"x(<rules name="winner-paid" base="classic"><table><payment amount="select(pay.payeeWins, pay.payeeScore * 5, 0)"/><win may="true"/></table></rules>)x");
        const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(path.View());
        ASSERT_TRUE(preset.has_value()) << preset.error().c_str();
        MahjongSettings settings;
        ApplyPreset(settings, *preset);
        const std::expected<TableView, String> view = ParsePosition(kCompletePosition, settings);
        ASSERT_TRUE(view.has_value()) << view.error().c_str();

        MahjongRng rng(kDefaultSeed);
        Optional<HandModel> world = SampleWorld(*view, rng);
        ASSERT_TRUE(world.has_value());
        ASSERT_TRUE(world->DeclareWin(view->seat).has_value());
        const HandSettlement settled = SettleHand(*world);
        const int won = settled.deltas[view->seat];
        ASSERT_EQ(won, settled.scores[view->seat] * 5 * (kSeatCount - 1));

        const std::expected<PositionAnalysis, String> analysis = AnalyzePosition(*view, AnalyzerConfig{.worlds = 1}, Tools::SerialWorldLoop);
        ASSERT_TRUE(analysis.has_value()) << analysis.error().c_str();
        const auto row = eastl::find_if(analysis->rows.begin(), analysis->rows.end(), [](const ActionRow& one) { return one.action == HandAction::MakeDeclareWin(); });
        ASSERT_NE(row, analysis->rows.end());
        EXPECT_EQ(row->ev.mean, static_cast<double>(won));
    }

    TEST(AnalyzerRulesTest, AWinUnderAMinimumOfFanIsAnActionOnlyWhereTheHandReachesIt) {
        const RulePreset* preset = FindRulePreset("hong-kong");
        ASSERT_NE(preset, nullptr);
        MahjongSettings settings;
        ApplyPreset(settings, *preset);
        const HandAction win = HandAction::MakeDeclareWin();
        for (const char* position : {kTwoFanPosition, kThreeFanPosition}) {
            const std::expected<TableView, String> view = ParsePosition(position, settings);
            ASSERT_TRUE(view.has_value()) << view.error().c_str();
            const std::expected<PositionAnalysis, String> analysis = AnalyzePosition(*view, AnalyzerConfig{.worlds = 2}, Tools::SerialWorldLoop);
            ASSERT_TRUE(analysis.has_value()) << analysis.error().c_str();
            const auto row = eastl::find_if(analysis->rows.begin(), analysis->rows.end(), [&](const ActionRow& one) { return one.action == win; });
            if (position == kTwoFanPosition) {
                EXPECT_EQ(row, analysis->rows.end());
                continue;
            }
            ASSERT_NE(row, analysis->rows.end());
            // The points of the table, not fan: 3 fan are 8 points from each of the three seats (a discard that waits ties it)
            EXPECT_EQ(row->ev.mean, 24.0);
            for (const ActionRow& other : analysis->rows) {
                EXPECT_LE(other.ev.mean, row->ev.mean);
            }
        }
    }

    TEST(AnalyzerRulesTest, TheTextReportOfAFanTableSaysWhatTheWinNeedsAndTheJsonIsUnchanged) {
        const CliRun text = RunOn(kThreeFanPosition, {kPositionArg, kFewWorlds, "--rules=hong-kong"});
        ASSERT_EQ(text.code, kExitOk) << text.err.c_str();
        EXPECT_TRUE(Has(text.out, TextLineOf("hong-kong") + "fan table: a win needs at least 3 fan; the points are those of the table\nseat 0")) << text.out.c_str();

        const CliRun json = RunOn(kThreeFanPosition, {kPositionArg, kFewWorlds, "--rules=hong-kong", "--json"});
        ASSERT_EQ(json.code, kExitOk) << json.err.c_str();
        EXPECT_TRUE(Has(json.out, JsonMemberOf("hong-kong"))) << json.out.c_str();
        EXPECT_FALSE(Has(json.out, "fan table"));
        EXPECT_TRUE(Has(json.out, "\"points\":\"this hand\"")) << json.out.c_str();

        // No minimum, no line: the classic's table counts points, and so does a preset of points
        const CliRun classic = RunOn(kThreeFanPosition, {kPositionArg, kFewWorlds});
        ASSERT_EQ(classic.code, kExitOk) << classic.err.c_str();
        EXPECT_FALSE(Has(classic.out, "fan table"));
        const CliRun houseRules = RunOn(kThreeFanPosition, {kPositionArg, kFewWorlds, "--rules=no-calling"});
        ASSERT_EQ(houseRules.code, kExitOk) << houseRules.err.c_str();
        EXPECT_FALSE(Has(houseRules.out, "fan table"));
    }

    TEST(AnalyzerRulesTest, APositionTheRulesDoNotAllowIsRefused) {
        const MahjongSettings classic;
        MahjongSettings noChow;
        noChow.rules.play.chowAllowed = false;
        const StringView position = "seat 0\n"
                                    "hand 4p 5p 6p 4s 5s 6s 7m 8m 9m 5p 5p\n"
                                    "discards 3 Ww\n"
                                    "meld 0 chow 1p from 3\n";
        const std::expected<TableView, String> allowed = ParsePosition(position, classic);
        EXPECT_TRUE(allowed.has_value()) << allowed.error().c_str();
        EXPECT_FALSE(ParsePosition(position, noChow).has_value());
    }

    TEST(AnalyzerRulesTest, APositionUnderRulesWithFlowersHasTheirTileSetWithNoBonusLine) {
        const RulePreset* preset = FindRulePreset("classic-flowers");
        ASSERT_NE(preset, nullptr);
        MahjongSettings flowers;
        ApplyPreset(flowers, *preset);
        const std::expected<TableView, String> plain = ParsePosition(kWaitingPosition, MahjongSettings{});
        const std::expected<TableView, String> with = ParsePosition(kWaitingPosition, flowers);
        ASSERT_TRUE(plain.has_value()) << plain.error().c_str();
        ASSERT_TRUE(with.has_value()) << with.error().c_str();
        // No tile of the set is named as laid open, so the eight more are all in the wall
        EXPECT_EQ(with->liveCount, plain->liveCount + static_cast<int>(kBonusCount));

        const CliRun run = RunOn(kWaitingPosition, {kPositionArg, kFewWorlds, "--rules=classic-flowers"});
        ASSERT_EQ(run.code, kExitOk) << run.err.c_str();
        EXPECT_TRUE(Has(run.out, TextLineOf("classic-flowers"))) << run.out.c_str();
    }

    TEST(AnalyzerRulesTest, ALogIsAnalyzedUnderItsOwnRulesWhichTheReportNames) {
        const Vector<MatchLogEvent> events = LogUnder("no-calling");
        const std::expected<LogPosition, String> first = PositionFromLog(events, 1, 0);
        ASSERT_TRUE(first.has_value()) << first.error().c_str();
        EXPECT_EQ(first->rulesName.ToStringView(), StringView("no-calling"));
        EXPECT_FALSE(first->view.rules.play.callingRequired);

        const String log = Mahjong::Tests::LogText(events);
        const CliRun text = RunOn(log, {kLogArg, "--hand=1", "--action=0", kFewWorlds});
        ASSERT_EQ(text.code, kExitOk) << text.err.c_str();
        EXPECT_TRUE(Has(text.out, TextLineOf("no-calling"))) << text.out.c_str();

        // The line of a decision with one legal action names them too, and so does every decision of a seat
        LogPosition forced = *first;
        forced.view.legal.resize(1);
        const String line = FormatSkippedJson(kLogArg, forced);
        EXPECT_TRUE(Has(line, JsonMemberOf("no-calling"))) << line.c_str();
        const std::expected<Vector<LogPosition>, String> decisions = PositionsOfSeat(events, 1, first->seat);
        ASSERT_TRUE(decisions.has_value()) << decisions.error().c_str();
        for (const LogPosition& decision : *decisions) {
            EXPECT_EQ(decision.rulesName, first->rulesName);
        }

        const std::expected<LogPosition, String> classic = PositionFromLog(LogUnder(""), 1, 0);
        ASSERT_TRUE(classic.has_value()) << classic.error().c_str();
        EXPECT_TRUE(classic->rulesName.Empty());
        EXPECT_FALSE(Has(FormatSkippedJson(kLogArg, *classic), "\"rules\""));
    }

    TEST(AnalyzerRulesTest, TheOptionGoesWithAPositionOnlyAndAWrongValueIsABadArgument) {
        const CliRun withLog = RunOn(String(), {kLogArg, "--hand=1", "--action=0", "--rules=classic"});
        EXPECT_EQ(withLog.code, kExitBadArguments);
        EXPECT_TRUE(Has(withLog.err, "--rules is for --position, not for --log")) << withLog.err.c_str();

        for (const StringView option : {StringView("--rules=classics"), StringView("--rules=")}) {
            const CliRun wrong = RunOn(kWaitingPosition, {kPositionArg, option});
            EXPECT_EQ(wrong.code, kExitBadArguments);
            EXPECT_TRUE(Has(wrong.err, "--rules: ")) << wrong.err.c_str();
            EXPECT_TRUE(wrong.out.empty());
        }
    }

}  // namespace BECore::Mahjong::Analyzer
