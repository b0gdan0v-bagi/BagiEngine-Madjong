#include "ArenaCli.h"

#include <BECore/Profiler/ScopedTrace.h>
#include <Generated/ArenaFlags.gen.hpp>
#include <Mahjong/Arena/ArenaFlags.h>
#include <Mahjong/Arena/ArenaLogsReport.h>
#include <Mahjong/Arena/ArenaMatrixReport.h>
#include <Mahjong/Arena/ArenaPlanFailuresReport.h>
#include <Mahjong/Arena/ArenaPlanStudyReport.h>
#include <Mahjong/Arena/ArenaRuleEffectsReport.h>
#include <Mahjong/Arena/ArenaTester.h>
#include <Mahjong/ToolsCommon/CliFlags.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr StringView kFocusOption = "--focus";
        constexpr StringView kOthersOption = "--others";
        constexpr StringView kRulesOption = "--rules";
        constexpr StringView kCompareRulesOption = "--compare-rules";
        constexpr StringView kMatrixOption = "--matrix";
        constexpr StringView kFirstOption = "--first";
        constexpr StringView kSeedsOption = "--seeds";
        constexpr StringView kJobsOption = "--jobs";
        constexpr StringView kTimeOption = "--time";
        constexpr StringView kLogsOption = "--logs";
        constexpr StringView kCheckOption = "--check";
        constexpr StringView kDifferencesOption = "--differences";
        constexpr StringView kTableStatsOption = "--table-stats";
        constexpr StringView kPlanStudyOption = "--plan-study";
        constexpr StringView kPlanFailuresOption = "--plan-failures";
        constexpr StringView kClassesAtOption = "--classes-at";
        constexpr StringView kJsonOption = "--json";
        constexpr StringView kTraceOption = "--trace";
        constexpr StringView kHelpOption = "--help";

        constexpr char kListSeparator = ',';
        constexpr char kKnobMarker = '=';
        constexpr char kLevelMarker = ':';

        /// The parts of a list between its commas, the empty ones too.
        Vector<StringView> SplitList(StringView list) {
            Vector<StringView> parts;
            size_t begin = 0;
            while (begin <= list.size()) {
                const size_t comma = list.find(kListSeparator, begin);
                const size_t end = comma == StringView::npos ? list.size() : comma;
                parts.push_back(list.substr(begin, end - begin));
                begin = end + 1;
            }
            return parts;
        }

        /// A part that sets a knob (`name=value`, no colon) continues the spec before it, so `easy:a=1,b=2,normal` is two players.
        /// A part with the marker of a profile file is a player of its own whatever its path holds.
        std::expected<Vector<ArenaPlayer>, String> ParseFocusList(StringView list) {
            Vector<String> specs;
            for (const StringView part : SplitList(list)) {
                const bool continuesKnobs =
                    !specs.empty() && part.find(kKnobMarker) != StringView::npos && part.find(kLevelMarker) == StringView::npos && part.find(kProfileFileMarker) == StringView::npos;
                if (continuesKnobs) {
                    specs.back().push_back(kListSeparator);
                    specs.back().append(part.data(), part.size());
                } else {
                    specs.emplace_back(part.data(), part.size());
                }
            }
            Vector<ArenaPlayer> players;
            for (const String& spec : specs) {
                std::expected<ArenaPlayer, String> player = ParseArenaPlayer(spec);
                if (!player.has_value()) {
                    return std::unexpected(Format("{}: {}", kFocusOption, player.error().c_str()));
                }
                players.push_back(*player);
            }
            return players;
        }

        String NotWithLogs(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", option, kLogsOption, why);
        }

        String NotWithJson(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", kJsonOption, option, why);
        }

        String NotWithCompareRules(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", kCompareRulesOption, option, why);
        }

        /// Why the arguments do not go with `--compare-rules`; empty when they do.
        String CompareRulesProblem(const ArenaFlags& flags, size_t focusCount) {
            if (flags._others.has_value()) {
                return NotWithCompareRules(kOthersOption, "the player of --focus sits on all four seats");
            }
            if (flags._time) {
                return NotWithCompareRules(kTimeOption, "it measures the hands, not the decisions");
            }
            if (flags._logs.has_value()) {
                return NotWithCompareRules(kLogsOption, "a log carries its own rules");
            }
            if (flags._check) {
                return NotWithCompareRules(kCheckOption, "it prints one line per log file");
            }
            if (flags._differences.has_value()) {
                return NotWithCompareRules(kDifferencesOption, "it lists the differences of the log mode");
            }
            if (flags._tableStats) {
                return NotWithCompareRules(kTableStatsOption, "each is a report of its own");
            }
            if (focusCount != 1) {
                return Format("{} takes one player in {}, who sits on all four seats, not {}", kCompareRulesOption, kFocusOption, focusCount);
            }
            return {};
        }

        String NotWithMatrix(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", kMatrixOption, option, why);
        }

        /// Why the arguments do not go with `--matrix`; empty when they do.
        String MatrixProblem(const ArenaFlags& flags, size_t focusCount) {
            if (flags._rules.has_value()) {
                return NotWithMatrix(kRulesOption, "the rules of the rows are in its list");
            }
            if (flags._compareRules.has_value()) {
                return NotWithMatrix(kCompareRulesOption, "each is a report of its own");
            }
            if (flags._time) {
                return NotWithMatrix(kTimeOption, "it compares the results of the players, not their time");
            }
            if (flags._logs.has_value()) {
                return NotWithMatrix(kLogsOption, "a log carries its own rules");
            }
            if (flags._check) {
                return NotWithMatrix(kCheckOption, "it prints one line per log file");
            }
            if (flags._differences.has_value()) {
                return NotWithMatrix(kDifferencesOption, "it lists the differences of the log mode");
            }
            if (flags._tableStats) {
                return NotWithMatrix(kTableStatsOption, "each is a report of its own");
            }
            if (focusCount < kMinMatrixPlayers) {
                return Format("{} compares the players of {} with the first one, so it takes at least {}, not {}", kMatrixOption, kFocusOption, kMinMatrixPlayers, focusCount);
            }
            return {};
        }

        String NotWithPlanStudy(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", kPlanStudyOption, option, why);
        }

        /// Why the arguments do not go with `--plan-study`; empty when they do.
        String PlanStudyProblem(const ArenaFlags& flags) {
            if (flags._time) {
                return NotWithPlanStudy(kTimeOption, "it compares the results of the players, not their time");
            }
            if (flags._json) {
                return NotWithPlanStudy(kJsonOption, "the study is text only");
            }
            if (flags._logs.has_value()) {
                return NotWithPlanStudy(kLogsOption, "it plays seeds, and the logs are already played");
            }
            if (flags._check) {
                return NotWithPlanStudy(kCheckOption, "it prints one line per log file");
            }
            if (flags._differences.has_value()) {
                return NotWithPlanStudy(kDifferencesOption, "it lists the differences of the log mode");
            }
            if (flags._tableStats) {
                return NotWithPlanStudy(kTableStatsOption, "each is a report of its own");
            }
            if (flags._compareRules.has_value()) {
                return NotWithPlanStudy(kCompareRulesOption, "each is a report of its own");
            }
            if (flags._matrix.has_value()) {
                return NotWithPlanStudy(kMatrixOption, "each is a report of its own");
            }
            return {};
        }

        String NotWithPlanFailures(StringView option, StringView why) {
            return Format("{} cannot be used with {}: {}", kPlanFailuresOption, option, why);
        }

        /// Why the arguments do not go with `--plan-failures`; empty when they do.
        String PlanFailuresProblem(const ArenaFlags& flags) {
            if (flags._time) {
                return NotWithPlanFailures(kTimeOption, "it compares the results of the plan run and its comparator, not their time");
            }
            if (flags._json) {
                return NotWithPlanFailures(kJsonOption, "the report is text only");
            }
            if (flags._logs.has_value()) {
                return NotWithPlanFailures(kLogsOption, "it plays seeds, and the logs are already played");
            }
            if (flags._check) {
                return NotWithPlanFailures(kCheckOption, "it prints one line per log file");
            }
            if (flags._differences.has_value()) {
                return NotWithPlanFailures(kDifferencesOption, "it lists the differences of the log mode");
            }
            if (flags._tableStats) {
                return NotWithPlanFailures(kTableStatsOption, "each is a report of its own");
            }
            if (flags._compareRules.has_value()) {
                return NotWithPlanFailures(kCompareRulesOption, "each is a report of its own");
            }
            if (flags._matrix.has_value()) {
                return NotWithPlanFailures(kMatrixOption, "each is a report of its own");
            }
            if (flags._planStudy) {
                return NotWithPlanFailures(kPlanStudyOption, "each is a report of its own");
            }
            if (flags._classesAt.has_value()) {
                return NotWithPlanFailures(kClassesAtOption, "the classes are those of the report");
            }
            return {};
        }

        PlanFailuresConfig PlanFailuresConfigOf(const ArenaArgs& parsed) {
            PlanFailuresConfig config;
            config.arena = parsed.config;
            return config;
        }

        PlanStudyConfig PlanStudyConfigOf(const ArenaArgs& parsed) {
            PlanStudyConfig config;
            config.arena = parsed.config;
            config.classesAt = parsed.classesAt;
            return config;
        }

        MatrixConfig MatrixConfigOf(const ArenaArgs& parsed) {
            MatrixConfig config;
            config.arena = parsed.config;
            config.rules = parsed.matrixRules;
            return config;
        }

        RuleEffectsConfig RuleEffectsConfigOf(const ArenaArgs& parsed) {
            RuleEffectsConfig config;
            config.first = parsed.config.first;
            config.count = parsed.config.count;
            config.player = parsed.config.focus.front();
            config.settingsA = parsed.config.settings;
            config.settingsB = *parsed.compareSettings;
            config.jobs = parsed.config.jobs;
            return config;
        }

        std::expected<MahjongSettings, String> SettingsOfRules(StringView option, StringView value, MahjongSettings settings) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(value);
            if (!preset.has_value()) {
                return std::unexpected(Format("{}: {}", option, preset.error().c_str()));
            }
            ApplyPreset(settings, *preset);
            return settings;
        }

        /// Why the config of the mode that plays the seeds cannot be played; empty when it can.
        String PlayedConfigProblem(const ArenaArgs& parsed) {
            if (parsed.planFailures) {
                return ValidatePlanFailuresConfig(PlanFailuresConfigOf(parsed));
            }
            if (parsed.planStudy) {
                return ValidatePlanStudyConfig(PlanStudyConfigOf(parsed));
            }
            if (!parsed.matrixRules.empty()) {
                return ValidateMatrixConfig(MatrixConfigOf(parsed));
            }
            if (parsed.compareSettings.has_value()) {
                return ValidateRuleEffectsConfig(RuleEffectsConfigOf(parsed));
            }
            return ValidateArenaConfig(parsed.config);
        }

        /// What a run that has a text and a document prints: the one that was asked for, or its error.
        template <typename Result>
        int PrintRun(const std::expected<Result, String>& result, bool json, String (*formatJson)(const Result&), String (*formatText)(const Result&), ArenaCliOutput& output) {
            if (!result.has_value()) {
                output.err = Format("error: {}\n", result.error().c_str());
                return kExitRefusedAction;
            }
            if (json) {
                output.out = formatJson(*result);
                output.out.push_back('\n');
            } else {
                output.out = formatText(*result);
            }
            return kExitOk;
        }

        String ArenaText(const ArenaResult& result) {
            return FormatArenaReport(result);
        }

        /// The work the arguments ask for, `--help` apart.
        int RunParsed(const ArenaArgs& parsed, const LogSource& source, ArenaCliOutput& output) {
            if (parsed.tableStats) {
                TableStatsConfig tableConfig;
                tableConfig.first = parsed.config.first;
                tableConfig.count = parsed.config.count;
                tableConfig.jobs = parsed.config.jobs;
                tableConfig.settings = parsed.config.settings;
                const std::expected<TableStats, String> stats = RunTableStats(tableConfig);
                if (!stats.has_value()) {
                    output.err = Format("error: {}\n", stats.error().c_str());
                    return kExitRefusedAction;
                }
                output.out = FormatTableStats(*stats);
                return kExitOk;
            }
            if (parsed.logMode) {
                const std::expected<Vector<CheckedLog>, String> logs = ReadLogs(source, parsed.logsPath);
                if (!logs.has_value()) {
                    output.err = Format("error: {}\n", logs.error().c_str());
                    return kExitCannotRead;
                }
                if (parsed.check) {
                    output.out = FormatCheckLines(*logs);
                    return kExitOk;
                }
                output.out = FormatCorpusSummary(SummariseLogs(*logs));
                output.out.append(FormatLogAnalysis(AnalyseLogs(*logs, parsed.config.focus, parsed.config.jobs), parsed.differences));
                return kExitOk;
            }
            if (parsed.planFailures) {
                const std::expected<PlanFailuresResult, String> failures = RunPlanFailures(PlanFailuresConfigOf(parsed));
                if (!failures.has_value()) {
                    output.err = Format("error: {}\n", failures.error().c_str());
                    return kExitRefusedAction;
                }
                output.out = FormatPlanFailuresReport(*failures);
                return kExitOk;
            }
            if (parsed.planStudy) {
                const std::expected<PlanStudyResult, String> study = RunPlanStudy(PlanStudyConfigOf(parsed));
                if (!study.has_value()) {
                    output.err = Format("error: {}\n", study.error().c_str());
                    return kExitRefusedAction;
                }
                output.out = FormatPlanStudyReport(*study);
                return kExitOk;
            }
            if (parsed.compareSettings.has_value()) {
                return PrintRun(RunRuleEffects(RuleEffectsConfigOf(parsed)), parsed.json, &FormatRuleEffectsJson, &FormatRuleEffectsReport, output);
            }
            if (!parsed.matrixRules.empty()) {
                return PrintRun(RunMatrix(MatrixConfigOf(parsed)), parsed.json, &FormatMatrixJson, &FormatMatrixReport, output);
            }
            return PrintRun(RunArena(parsed.config), parsed.json, &FormatArenaReportJson, &ArenaText, output);
        }

        int RunTraced(const ArenaArgs& parsed, StringView path, const LogSource& source, ArenaCliOutput& output) {
            ScopedTrace trace(path);
            const int code = RunParsed(parsed, source, output);
            // Written here to learn whether it can be: the destructor writes again and only logs a failure
            if (!trace.Write()) {
                output.err.append(Format("error: {}\n", trace.GetError().c_str()));
                return code == kExitOk ? kExitCannotWrite : code;
            }
#if !BE_PROFILER
            output.err.append("note: this build has no profiler zones, so the trace holds none; build the preset macos-profile\n");
#endif
            return code;
        }

    }  // namespace

    String ArenaUsage() {
        return Format("usage: BagiMahjongArena [options]\n"
                      "\n"
                      "Plays the computer players with no window. For each focus player and each seat in turn the focus player plays the hand of a\n"
                      "seed against three others; the same seeds are played for every focus player. Prints a table with 95 percent intervals.\n"
                      "\n"
                      "options ({flagForm}):\n"
                      "  {focus}=LIST    the focus players, separated by commas: random, a level ({levels}), or a level with knobs\n"
                      "                  (easy:skipClaimPercent=20,skipDeclarationPercent=10), or an oracle that cheats and exists only here (oracle-acceptance,\n"
                      "                  oracle-hands, oracle-whole, oracle-defence; knobs the same way: oracle-hands:searchWorlds=8), or a level with a bot\n"
                      "                  profile file over it (normal@config/bots/MahjongBotNormal.xml: knobs and discard orders written as data,\n"
                      "                  docs/bot-arena.md; the path ends the player, knobs go into the file), or net:FILE, a trained network\n"
                      "                  (docs/bot-net.md). Level 8 has the knob classicNet on and takes it only as it stands: other knobs or a file over it\n"
                      "                  need classicNet=0; or netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>, the search of the game whose\n"
                      "                  rollouts a trained network plays (<base> net or normal proposes the candidates, <rollouts> net or normal plays the hands out, not\n"
                      "                  normal:normal; classic rules only; the path runs to the end of the spec, so no comma after it; docs/bot-arena.md); default {focusDefault}\n"
                      "  {others}=SPEC   the player on the three other seats; default {othersDefault}\n"
                      "  {rules}=NAME    the rules every hand is played under: a shipped preset ({presets}) or the path of a preset\n"
                      "                  file ending in {extension}; the report names rules other than the classic; default {rulesDefault}; not with {logs} or\n"
                      "                  {matrix}\n"
                      "  {compareRules}=NAME\n"
                      "                  instead of the table of players: what a rule changes. The one player of {focus} sits on all four seats and plays every\n"
                      "                  seed once under the rules of {rules} (A) and once under these (B, the same values); not with {others}, {time}, {logs},\n"
                      "                  {check}, {differences} or {tableStats}\n"
                      "  {matrix}=LIST   instead of the table of players: rules x player. The players of {focus} (at least two) play the same seeds against\n"
                      "                  {others} under each rules of the list (the values of {rules}, separated by commas, a name once); each cell is a\n"
                      "                  player's paired difference against the first one; not with {rules}, {compareRules}, {time}, {logs}, {check},\n"
                      "                  {differences} or {tableStats}\n"
                      "  {first}=N       the first seed; default {firstDefault}\n"
                      "  {seeds}=COUNT   the number of seeds (at most {maxSeeds}; seeds times focus players too), four hands per focus player per seed;\n"
                      "                  default {seedsDefault}\n"
                      "  {jobs}=N        N threads in all (1 to {maxJobs}; 0 is one per core): the seeds first; when there are fewer seeds than threads, the\n"
                      "                  rest play the worlds of a search decision; the report is the same bytes whatever N is; default {jobsDefault}\n"
                      "  {time}          also print the time per decision (wall clock: the one number that differs between runs)\n"
                      "  {logs}=PATH     read the match logs (*.jsonl) of a folder, or one file, instead of playing: replays each, prints a summary of the\n"
                      "                  ones that replay, the agreement of the people with the bots ({focus}), the logged results by the level of the computers met and the\n"
                      "                  differences; {jobs} plays whole matches in threads, the same bytes whatever N is; {first}, {seeds}, {others} and {time} are not used with it; {focus} then "
                      "names the bots the people are\n"
                      "                  compared with (no random, no oracle, no player that remembers the hand: planMemory, planDecideGap, planDecideFrom)\n"
                      "  {differences}=N list the first N differences between the people and the first bot of {focus}; default {differencesDefault}, 0 lists none\n"
                      "                  (the count of all is always printed)\n"
                      "  {check}         with {logs}: only one line per file, ok<TAB>name or bad<TAB>name<TAB>reason (exit {ok} even when files are bad)\n"
                      "  {tableStats}    instead of the table of players: plays the seeds once with four normal seats and prints the table statistics\n"
                      "                  (the chance that another seat wins in a round, the mean scores, how hands are won); with {first}, {seeds}, {jobs}; not with\n"
                      "                  {focus}, {others}, {time} or {logs}\n"
                      "  {planStudy}    instead of the table of players: the study of the whole-hand plans (docs/bot-search.md). The players of {focus} (at\n"
                      "                  least two, no random or oracle) play the seeds on every seat against {others}; per class of the seat's hand, each\n"
                      "                  player's paired difference against the first one, the interval clustered by seed; with {first}, {seeds}, {rules}\n"
                      "                  and {jobs} (whole seeds); not with {time}, {json}, {logs}, {check}, {differences}, {tableStats}, {compareRules} or\n"
                      "                  {matrix}\n"
                      "  {classesAt}=K  with {planStudy}: the hand the classes read: 0 the dealt hand, else the seat's hand after its discard K (up to\n"
                      "                  {maxClassesAt}); above 0 every focus player is the first one apart from handPlan and planFromDiscard, and a plan\n"
                      "                  starts at K or later; default 0\n"
                      "  {planFailures} instead of the table of players: where the plan hands of one plan player end (docs/bot-search.md, \"Where the plan\n"
                      "                  hands end\"). {focus} is one player with a one-suit plan (a level, e.g. 7 or 6); it plays the seeds on every seat against\n"
                      "                  {others}, once as it is and once as its comparator (the same weights, no plan) on the same wall; prints how the plan hands\n"
                      "                  end, the state when the plan turns on, the course and the ceilings, in points a hand with intervals clustered by seed; with\n"
                      "                  {first}, {seeds}, {rules} and {jobs} (whole seeds); not with {time}, {json}, {logs}, {check}, {differences},\n"
                      "                  {tableStats}, {compareRules}, {matrix}, {planStudy} or {classesAt}\n"
                      "  {json}          print the report as one JSON document (the numbers of the text, more digits; the schema is in ArenaReportJson.h,\n"
                      "                  with {compareRules} in ArenaRuleEffectsReport.h, with {matrix} in ArenaMatrixReport.h) instead of the text; not with\n"
                      "                  {logs}, {check}, {differences}, {tableStats} or {time}\n"
                      "  {trace}=FILE    also write a Chrome trace of the whole run, in every mode (the report is the same); its zones need a profiler build\n"
                      "                  (macos-profile), any other build writes a file without them and says so\n"
                      "  {help}          this text\n"
                      "\n"
                      "exit code: {ok} done, {refused} an action was refused by the rules (a defect; the seed and the seat are printed), the path of {logs} cannot be read or\n"
                      "the file of {trace} cannot be written, {bad} bad arguments.\n"
                      "\n"
                      "interval: the four rotations of a seed share one wall, so the seed is the sample; a number is the mean over the seeds and\n"
                      "+- is 1.96 standard errors (normal approximation, fine from about 100 seeds). Read the paired rows for a difference.\n",
                      FormatArg("levels", Format("1..{} (the scale of even steps), normal (Normal, no level of it), easy and old1..old{} (the levels before it)", kMaxLevel, kOldProfileCount).c_str()),
                      FormatArg("focus", kFocusOption), FormatArg("flagForm", Tools::kFlagFormNote), FormatArg("others", kOthersOption), FormatArg("rules", kRulesOption),
                      FormatArg("compareRules", kCompareRulesOption), FormatArg("matrix", kMatrixOption), FormatArg("presets", ShippedRulePresetNames().c_str()),
                      FormatArg("extension", Tools::kRulesFileExtension), FormatArg("rulesDefault", kClassicRulesName), FormatArg("first", kFirstOption), FormatArg("seeds", kSeedsOption),
                      FormatArg("jobs", kJobsOption), FormatArg("maxJobs", kMaxJobs), FormatArg("jobsDefault", kDefaultJobs), FormatArg("time", kTimeOption), FormatArg("logs", kLogsOption),
                      FormatArg("check", kCheckOption), FormatArg("differences", kDifferencesOption), FormatArg("differencesDefault", kDefaultDifferences), FormatArg("tableStats", kTableStatsOption),
                      FormatArg("json", kJsonOption), FormatArg("trace", kTraceOption), FormatArg("planStudy", kPlanStudyOption), FormatArg("planFailures", kPlanFailuresOption),
                      FormatArg("classesAt", kClassesAtOption), FormatArg("maxClassesAt", kPlanFromDiscardMax), FormatArg("help", kHelpOption), FormatArg("focusDefault", kDefaultFocusSpec),
                      FormatArg("othersDefault", kDefaultOthersSpec), FormatArg("firstDefault", kDefaultFirstSeed), FormatArg("seedsDefault", kDefaultSeedCount), FormatArg("maxSeeds", kMaxSeeds),
                      FormatArg("ok", kExitOk), FormatArg("refused", kExitRefusedAction), FormatArg("bad", kExitBadArguments));
    }

    std::expected<ArenaArgs, String> ParseArenaArgs(Span<const StringView> args) {
        ArenaFlags flags;
        const Optional<String> error = Tools::ReadFlags(args, flags);
        ArenaArgs parsed;
        if (flags._help) {
            parsed.help = true;
            return parsed;
        }
        if (error.has_value()) {
            return std::unexpected(*error);
        }
        if (flags._trace.has_value() && flags._trace->empty()) {
            return std::unexpected(Format("{} needs the path of the file: {}=<file>", kTraceOption, kTraceOption));
        }
        const StringView focusList = flags._focus.has_value() ? StringView(*flags._focus) : kDefaultFocusSpec;
        std::expected<Vector<ArenaPlayer>, String> focus = ParseFocusList(focusList);
        if (!focus.has_value()) {
            return std::unexpected(focus.error());
        }
        parsed.config.focus = std::move(*focus);
        const StringView othersSpec = flags._others.has_value() ? StringView(*flags._others) : kDefaultOthersSpec;
        std::expected<ArenaPlayer, String> others = ParseArenaPlayer(othersSpec);
        if (!others.has_value()) {
            return std::unexpected(Format("{}: {}", kOthersOption, others.error().c_str()));
        }
        parsed.config.others = std::move(*others);
        parsed.config.first = flags._first.value_or(parsed.config.first);
        parsed.config.count = flags._seeds.value_or(parsed.config.count);
        parsed.config.jobs = Tools::ResolveJobs(flags._jobs);
        parsed.config.timing = flags._time;
        parsed.logMode = flags._logs.has_value();
        if (flags._logs.has_value()) {
            parsed.logsPath = std::move(*flags._logs);
        }
        parsed.check = flags._check;
        parsed.differences = flags._differences.value_or(parsed.differences);
        parsed.tableStats = flags._tableStats;
        parsed.json = flags._json;
        parsed.trace = std::move(flags._trace);
        parsed.planStudy = flags._planStudy;
        parsed.planFailures = flags._planFailures;
        parsed.classesAt = flags._classesAt.value_or(parsed.classesAt);
        if (parsed.planFailures) {
            if (const String problem = PlanFailuresProblem(flags); !problem.empty()) {
                return std::unexpected(problem);
            }
        }
        if (flags._classesAt.has_value() && !parsed.planStudy) {
            return std::unexpected(Format("{} needs {}", kClassesAtOption, kPlanStudyOption));
        }
        if (parsed.planStudy) {
            if (const String problem = PlanStudyProblem(flags); !problem.empty()) {
                return std::unexpected(problem);
            }
        }
        if (parsed.json) {
            if (parsed.logMode) {
                return std::unexpected(NotWithJson(kLogsOption, "the logs are summarised as text"));
            }
            if (parsed.check) {
                return std::unexpected(NotWithJson(kCheckOption, "it prints one line per log file"));
            }
            if (flags._differences.has_value()) {
                return std::unexpected(NotWithJson(kDifferencesOption, "it lists the differences of the log mode"));
            }
            if (parsed.tableStats) {
                return std::unexpected(NotWithJson(kTableStatsOption, "its statistics are text only"));
            }
            if (flags._time) {
                return std::unexpected(NotWithJson(kTimeOption, "the time of a decision is not deterministic and not in the document"));
            }
        }
        if (flags._matrix.has_value()) {
            if (const String problem = MatrixProblem(flags, parsed.config.focus.size()); !problem.empty()) {
                return std::unexpected(problem);
            }
        }
        if (flags._compareRules.has_value()) {
            if (const String problem = CompareRulesProblem(flags, parsed.config.focus.size()); !problem.empty()) {
                return std::unexpected(problem);
            }
        }
        if (parsed.tableStats && (flags._focus.has_value() || flags._others.has_value() || flags._time)) {
            return std::unexpected(Format("{} plays four normal seats on its own and does not go with {}, {} or {}", kTableStatsOption, kFocusOption, kOthersOption, kTimeOption));
        }
        if (parsed.tableStats && parsed.logMode) {
            return std::unexpected(NotWithLogs(kTableStatsOption, "it plays seeds on its own, and the logs are already played"));
        }
        if (parsed.check && !parsed.logMode) {
            return std::unexpected(Format("{} needs {}", kCheckOption, kLogsOption));
        }
        if (flags._differences.has_value() && !parsed.logMode) {
            return std::unexpected(Format("{} needs {}", kDifferencesOption, kLogsOption));
        }
        if (parsed.logMode) {
            const StringView why = "it plays seeds, and the logs are already played";
            if (flags._first.has_value()) {
                return std::unexpected(NotWithLogs(kFirstOption, why));
            }
            if (flags._seeds.has_value()) {
                return std::unexpected(NotWithLogs(kSeedsOption, why));
            }
            if (flags._others.has_value()) {
                return std::unexpected(NotWithLogs(kOthersOption, why));
            }
            if (flags._rules.has_value()) {
                return std::unexpected(NotWithLogs(kRulesOption, "a log carries its own rules"));
            }
            if (parsed.config.timing) {
                return std::unexpected(NotWithLogs(kTimeOption, "there is nothing to time"));
            }
            if (const String problem = ValidateTesterBots(parsed.config.focus); !problem.empty()) {
                return std::unexpected(Format("{}: {}", kFocusOption, problem.c_str()));
            }
        }
        if (flags._rules.has_value()) {
            const std::expected<MahjongSettings, String> settings = SettingsOfRules(kRulesOption, *flags._rules, parsed.config.settings);
            if (!settings.has_value()) {
                return std::unexpected(settings.error());
            }
            parsed.config.settings = *settings;
        }
        if (flags._compareRules.has_value()) {
            const std::expected<MahjongSettings, String> settings = SettingsOfRules(kCompareRulesOption, *flags._compareRules, MahjongSettings{});
            if (!settings.has_value()) {
                return std::unexpected(settings.error());
            }
            parsed.compareSettings = *settings;
        }
        if (flags._matrix.has_value()) {
            for (const StringView rules : SplitList(*flags._matrix)) {
                const std::expected<MahjongSettings, String> settings = SettingsOfRules(kMatrixOption, rules, MahjongSettings{});
                if (!settings.has_value()) {
                    return std::unexpected(settings.error());
                }
                parsed.matrixRules.push_back(*settings);
            }
        }
        if (const String problem = PlayedConfigProblem(parsed); !problem.empty()) {
            return std::unexpected(problem);
        }
        return parsed;
    }

    int RunArenaCli(Span<const StringView> args, ArenaCliOutput& output) {
        const LogSource noFiles = [](StringView) -> std::expected<Vector<LogFile>, String> { return std::unexpected(String("this program cannot read files")); };
        return RunArenaCli(args, noFiles, output);
    }

    int RunArenaCli(Span<const StringView> args, const LogSource& source, ArenaCliOutput& output) {
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(args);
        if (!parsed.has_value()) {
            output.err = Format("error: {}\n\n{}", parsed.error().c_str(), ArenaUsage().c_str());
            return kExitBadArguments;
        }
        if (parsed->help) {
            output.out = ArenaUsage();
            return kExitOk;
        }
        if (parsed->trace.has_value()) {
            return RunTraced(*parsed, *parsed->trace, source, output);
        }
        return RunParsed(*parsed, source, output);
    }

}  // namespace BECore::Mahjong::Arena
