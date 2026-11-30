#include "AnalyzerCli.h"

#include <Generated/AnalyzerFlags.gen.hpp>
#include <Mahjong/Analyzer/AnalyzerFlags.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/ToolsCommon/CliFlags.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Analyzer {

    namespace {

        constexpr StringView kLogOption = "--log";
        constexpr StringView kHandOption = "--hand";
        constexpr StringView kActionOption = "--action";
        constexpr StringView kSeatOption = "--seat";
        constexpr StringView kPositionOption = "--position";
        constexpr StringView kRulesOption = "--rules";
        constexpr StringView kWorldsOption = "--worlds";
        constexpr StringView kSeedOption = "--seed";
        constexpr StringView kJobsOption = "--jobs";
        constexpr StringView kJsonOption = "--json";
        constexpr StringView kHelpOption = "--help";

        constexpr StringView kSkippedReason = "single legal action";

        /// The problem with the combination of options, or an empty text.
        String CheckCombination(const AnalyzerArgs& args, bool hasRules) {
            const bool fromLog = !args.logFile.empty();
            const bool fromText = !args.positionFile.empty();
            if (fromLog && fromText) {
                return Format("{} and {} cannot be combined: a position comes from one source", kLogOption, kPositionOption);
            }
            if (!fromLog && !fromText) {
                return Format("give the position: {}=FILE with {}=K and {}=I or {}=S, or {}=FILE", kLogOption, kHandOption, kActionOption, kSeatOption, kPositionOption);
            }
            if (fromText) {
                for (const auto& [set, name] : {Pair<bool, StringView>{args.hand != 0, kHandOption}, Pair<bool, StringView>{args.action.has_value(), kActionOption},
                                                Pair<bool, StringView>{args.seat.has_value(), kSeatOption}}) {
                    if (set) {
                        return Format("{} is for {}, not for {}", name, kLogOption, kPositionOption);
                    }
                }
                return {};
            }
            if (hasRules) {
                return Format("{} is for {}, not for {}: a log carries its own rules", kRulesOption, kPositionOption, kLogOption);
            }
            if (args.hand == 0) {
                return Format("{} needs {} (the number of the hand, counted from 1)", kLogOption, kHandOption);
            }
            if (args.action.has_value() && args.seat.has_value()) {
                return Format("{} and {} cannot be combined: one decision or every decision of a seat", kActionOption, kSeatOption);
            }
            if (!args.action.has_value() && !args.seat.has_value()) {
                return Format("{} needs {}=I (one decision) or {}=S (every decision of a seat)", kLogOption, kActionOption, kSeatOption);
            }
            return {};
        }

        /// The one-line answer for a decision with nothing to compare.
        String SkippedText(const LogPosition& position) {
            return Format("skipped: hand {} action {} seat {}: {} ({})", position.hand, position.actionIndex, position.seat, kSkippedReason, ActionNotation(position.view.legal.front()).c_str());
        }

        /// Appends reports to the output, in the order they are asked.
        class Reporter {
        public:
            Reporter(const AnalyzerConfig& config, WorldLoop loop, bool json, String& out) : _config(config), _loop(std::move(loop)), _json(json), _out(out) {}

            [[nodiscard]] bool IsJson() const noexcept {
                return _json;
            }

            /// Analyzes `view` and appends its report; the error text when the analysis fails.
            Optional<String> Report(const TableView& view, const PositionLabel& label) {
                const std::expected<PositionAnalysis, String> analysis = AnalyzePosition(view, _config, _loop);
                if (!analysis.has_value()) {
                    return analysis.error();
                }
                if (_json) {
                    _out.append(FormatAnalysisJson(view, *analysis, label));
                    _out.push_back('\n');
                } else {
                    Separate();
                    _out.append(FormatAnalysisReport(view, *analysis, label));
                }
                return std::nullopt;
            }

            /// A line (no newline in `text`) for a decision that was not analyzed.
            void Skip(const String& text) {
                if (!_json) {
                    Separate();
                }
                _out.append(text);
                _out.push_back('\n');
            }

        private:
            void Separate() {
                if (!_out.empty()) {
                    _out.push_back('\n');
                }
            }

            const AnalyzerConfig& _config;
            WorldLoop _loop;
            bool _json;
            String& _out;
        };

        /// The decisions asked of the log, analyzed one after another; the error text of the first that fails.
        Optional<String> ReportLog(const AnalyzerArgs& args, const FileReader& readFile, Reporter& reporter) {
            const StringView file(args.logFile.data(), args.logFile.size());
            const std::expected<String, String> text = readFile(file);
            if (!text.has_value()) {
                return text.error();
            }
            const std::expected<Vector<MatchLogEvent>, String> events = ParseMatchLog(StringView(text->data(), text->size()));
            if (!events.has_value()) {
                return Format("{}: {}", file, events.error().c_str());
            }
            if (args.action.has_value()) {
                const std::expected<LogPosition, String> position = PositionFromLog(*events, args.hand, *args.action);
                if (!position.has_value()) {
                    return Format("{}: {}", file, position.error().c_str());
                }
                return reporter.Report(position->view, LabelOfLogPosition(args.logFile, *position));
            }
            const std::expected<Vector<LogPosition>, String> positions = PositionsOfSeat(*events, args.hand, *args.seat);
            if (!positions.has_value()) {
                return Format("{}: {}", file, positions.error().c_str());
            }
            for (const LogPosition& position : *positions) {
                if (position.view.legal.size() < 2) {
                    reporter.Skip(reporter.IsJson() ? FormatSkippedJson(file, position) : SkippedText(position));
                    continue;
                }
                if (const Optional<String> error = reporter.Report(position.view, LabelOfLogPosition(args.logFile, position))) {
                    return Format("{}: hand {} action {}: {}", file, position.hand, position.actionIndex, error->c_str());
                }
            }
            return std::nullopt;
        }

        Optional<String> ReportPosition(const AnalyzerArgs& args, const FileReader& readFile, Reporter& reporter) {
            const StringView file(args.positionFile.data(), args.positionFile.size());
            const std::expected<String, String> text = readFile(file);
            if (!text.has_value()) {
                return text.error();
            }
            const std::expected<TableView, String> view = ParsePosition(StringView(text->data(), text->size()), args.settings);
            if (!view.has_value()) {
                return Format("{}: {}", file, view.error().c_str());
            }
            PositionLabel label;
            label.source = args.positionFile;
            label.rulesName = args.settings.rulesName;
            return reporter.Report(*view, label);
        }

    }  // namespace

    String FormatSkippedJson(StringView source, const LogPosition& position) {
        String text;
        JsonWriter writer(text);
        writer.BeginObject();
        writer.Key("action");
        WriteAction(writer, position.view.legal.front());
        writer.Member("actionIndex", position.actionIndex);
        writer.Member("hand", position.hand);
        if (const MahjongSettings rules = ReportedRules(position.view, position.rulesName); Tools::ReportsRules(rules)) {
            writer.Key("rules");
            WriteRules(writer, rules);
        }
        writer.Member("seat", position.seat);
        writer.Member("skipped", kSkippedReason);
        writer.Member("source", source);
        writer.Member("version", kAnalysisJsonVersion);
        writer.EndObject();
        return text;
    }

    String AnalyzerUsage() {
        return Format("usage: BagiMahjongAnalyzer --log=FILE --hand=K (--action=I | --seat=S) [options]\n"
                      "       BagiMahjongAnalyzer --position=FILE [options]\n"
                      "\n"
                      "Takes one position of one seat and prints, for every legal action, the expected points at the end of the hand with a 95 percent\n"
                      "interval, and the paired difference to the best action and to the action of a Normal player (same worlds, same rollouts).\n"
                      "The opponents and the seat's own later plays are Normal players; the hidden tiles are sampled uniformly. The numbers are against\n"
                      "Normal bots, not an equilibrium. docs/ev-analyzer.md explains how to read them.\n"
                      "\n"
                      "A value is written --name=value; the first of a repeated option wins; an argument that is no option is ignored, and a\n"
                      "misspelt one is an error.\n"
                      "\n"
                      "positions:\n"
                      "  {log}=FILE        a match log (logs/matches/*.jsonl); with {hand} and {action} or {seat}\n"
                      "  {hand}=K          the hand, counted from 1 (hand K is what happens after K-1 settlements)\n"
                      "  {action}=I        the decision: the action of that hand counted from 0, passes of a claim window included\n"
                      "  {seat}=S          every decision of seat S (0..3) in that hand, one report after another; one with a single legal action is one line\n"
                      "  {position}=FILE   a hand-written position in the tile notation (docs/ev-analyzer.md); {position}={stdin} reads the standard input\n"
                      "\n"
                      "options:\n"
                      "  {rules}=NAME      with {position}: the rules the hand is played under, a shipped preset ({presets}) or the path of a\n"
                      "                    preset file ending in {extension}; default {rulesDefault}; a log is analyzed under its own rules; the report names rules\n"
                      "                    other than the classic\n"
                      "  {worlds}=N        the sampled worlds, {minWorlds} to {maxWorlds}; default {worldsDefault}\n"
                      "  {seed}=N          the seed of the worlds and their rollouts; default {seedDefault}\n"
                      "  {jobs}=N          N threads for the worlds (1 to {maxJobs}; 0 is one per core); the output is the same bytes whatever N is; default {jobsDefault}\n"
                      "  {json}            one JSON object per position on its own line, instead of the text\n"
                      "  {help}            this text\n"
                      "\n"
                      "exit code: {ok} done, {failed} a position could not be read or analyzed (the error is printed), {bad} bad arguments.\n",
                      FormatArg("log", kLogOption), FormatArg("hand", kHandOption), FormatArg("action", kActionOption), FormatArg("seat", kSeatOption), FormatArg("position", kPositionOption),
                      FormatArg("stdin", kStandardInputName), FormatArg("worlds", kWorldsOption), FormatArg("minWorlds", kMinWorlds), FormatArg("maxWorlds", kMaxWorlds),
                      FormatArg("worldsDefault", kDefaultWorlds), FormatArg("seed", kSeedOption), FormatArg("seedDefault", kDefaultSeed), FormatArg("jobs", kJobsOption),
                      FormatArg("maxJobs", kMaxJobs), FormatArg("jobsDefault", kDefaultJobs), FormatArg("json", kJsonOption), FormatArg("help", kHelpOption), FormatArg("ok", kExitOk),
                      FormatArg("failed", kExitAnalysisFailed), FormatArg("bad", kExitBadArguments), FormatArg("rules", kRulesOption), FormatArg("presets", ShippedRulePresetNames().c_str()),
                      FormatArg("extension", Tools::kRulesFileExtension), FormatArg("rulesDefault", kClassicRulesName));
    }

    std::expected<AnalyzerArgs, String> ParseAnalyzerArgs(Span<const StringView> args) {
        AnalyzerFlags flags;
        const Optional<String> error = Tools::ReadFlags(args, flags);
        AnalyzerArgs parsed;
        if (flags._help) {
            parsed.help = true;
            return parsed;
        }
        if (error.has_value()) {
            return std::unexpected(*error);
        }
        parsed.logFile = std::move(flags._log);
        parsed.hand = flags._hand.value_or(parsed.hand);
        parsed.action = flags._action;
        parsed.seat = flags._seat;
        parsed.positionFile = std::move(flags._position);
        parsed.config.worlds = flags._worlds;
        parsed.config.seed = flags._seed;
        parsed.jobs = Tools::ResolveJobs(flags._jobs);
        parsed.json = flags._json;
        const String problem = CheckCombination(parsed, flags._rules.has_value());
        if (!problem.empty()) {
            return std::unexpected(problem);
        }
        if (flags._rules.has_value()) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(*flags._rules);
            if (!preset.has_value()) {
                return std::unexpected(Format("{}: {}", kRulesOption, preset.error().c_str()));
            }
            ApplyPreset(parsed.settings, *preset);
        }
        return parsed;
    }

    int RunAnalyzerCli(Span<const StringView> args, const FileReader& readFile, AnalyzerCliOutput& output) {
        const std::expected<AnalyzerArgs, String> parsed = ParseAnalyzerArgs(args);
        if (!parsed.has_value()) {
            output.err = Format("error: {}\n\n{}", parsed.error().c_str(), AnalyzerUsage().c_str());
            return kExitBadArguments;
        }
        if (parsed->help) {
            output.out = AnalyzerUsage();
            return kExitOk;
        }
        Tools::WorldThreads threads(parsed->jobs);
        Reporter reporter(parsed->config, threads.AsLoop(), parsed->json, output.out);
        const Optional<String> error = parsed->logFile.empty() ? ReportPosition(*parsed, readFile, reporter) : ReportLog(*parsed, readFile, reporter);
        if (error.has_value()) {
            output.err = Format("error: {}\n", error->c_str());
            return kExitAnalysisFailed;
        }
        return kExitOk;
    }

}  // namespace BECore::Mahjong::Analyzer
