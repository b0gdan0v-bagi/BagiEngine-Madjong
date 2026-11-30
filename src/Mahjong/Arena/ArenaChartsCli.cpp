#include "ArenaChartsCli.h"

#include <Generated/ArenaChartsFlags.gen.hpp>
#include <Mahjong/Arena/ArenaChartsFlags.h>
#include <Mahjong/ToolsCommon/CliFlags.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr StringView kKindOption = "--kind";
        constexpr StringView kRulesOption = "--rules";
        constexpr StringView kFirstOption = "--first";
        constexpr StringView kSeedsOption = "--seeds";
        constexpr StringView kWorldsOption = "--worlds";
        constexpr StringView kJobsOption = "--jobs";
        constexpr StringView kMarkdownOption = "--markdown";
        constexpr StringView kHelpOption = "--help";

        std::expected<ChartKind, String> ParseKind(StringView value) {
            for (const ChartKind kind : EnumUtils<ChartKind>::Values()) {
                if (value == ChartKindName(kind)) {
                    return kind;
                }
            }
            return std::unexpected(Format("{}: \"{}\" is not a kind, use {} or {}", kKindOption, value, ChartKindName(ChartKind::Claims), ChartKindName(ChartKind::Discards)));
        }

    }  // namespace

    StringView ChartKindName(ChartKind kind) noexcept {
        return kind == ChartKind::Claims ? "claims" : "discards";
    }

    String ChartsUsage() {
        return Format("usage: BagiMahjongCharts [options]\n"
                      "\n"
                      "Plays one hand per seed with four Normal seats and prints, per class, the mean points a choice gains with a 95 percent\n"
                      "interval over the seeds. What is measured is the kind:\n"
                      "  claims    every claim window: a chow, pung or kong of the discard against passing, the same split by whether Normal takes\n"
                      "            the claim (docs/charts-claims.md)\n"
                      "  discards  every own turn where Normal's rule picks a discard and the value reading picks another: the value reading's\n"
                      "            discard against Normal's (docs/charts-discards.md)\n"
                      "\n"
                      "options (a value is written --name=value; the first of a repeated option wins; an argument that is no option is ignored,\n"
                      "and a misspelt one is an error):\n"
                      "  {kind}=KIND     claims or discards; default {kindDefault}\n"
                      "  {rules}=NAME    the rules every hand is played under: a shipped preset ({presets}) or the path of a preset\n"
                      "                  file ending in {extension}; the report names rules other than the classic; default {rulesDefault}\n"
                      "  {first}=N       the first seed; default {firstDefault}\n"
                      "  {seeds}=COUNT   the number of seeds, one hand each (1 to {maxSeeds}); default {seedsDefault}\n"
                      "  {worlds}=N      the worlds (sampled hidden tiles, each with a rollout per action) per window or turn (1 to {maxWorlds}); default {worldsDefault}\n"
                      "  {jobs}=N        N threads in all (1 to {maxJobs}; 0 is one per core), whole seeds each; the report is the same bytes whatever N is;\n"
                      "                  default {jobsDefault}\n"
                      "  {markdown}      print the tables as markdown (the numbers of the doc are pasted from it)\n"
                      "  {help}          this text\n"
                      "\n"
                      "exit code: {ok} done, {refused} an action was refused by the rules or a window or turn could not be measured (a defect; the seed is\n"
                      "printed), {bad} bad arguments.\n",
                      FormatArg("kind", kKindOption), FormatArg("kindDefault", ChartKindName(ChartKind::Claims)), FormatArg("first", kFirstOption), FormatArg("seeds", kSeedsOption),
                      FormatArg("worlds", kWorldsOption), FormatArg("jobs", kJobsOption), FormatArg("markdown", kMarkdownOption), FormatArg("help", kHelpOption),
                      FormatArg("firstDefault", kDefaultFirstSeed), FormatArg("seedsDefault", kDefaultChartSeeds), FormatArg("worldsDefault", kDefaultChartWorlds), FormatArg("maxJobs", kMaxJobs),
                      FormatArg("maxSeeds", kMaxSeeds), FormatArg("maxWorlds", kMaxChartWorlds), FormatArg("jobsDefault", kDefaultJobs), FormatArg("ok", kExitOk),
                      FormatArg("refused", kExitRefusedAction), FormatArg("bad", kExitBadArguments), FormatArg("rules", kRulesOption), FormatArg("presets", ShippedRulePresetNames().c_str()),
                      FormatArg("extension", Tools::kRulesFileExtension), FormatArg("rulesDefault", kClassicRulesName));
    }

    std::expected<ChartsArgs, String> ParseChartsArgs(Span<const StringView> args) {
        ArenaChartsFlags flags;
        const Optional<String> error = Tools::ReadFlags(args, flags);
        ChartsArgs parsed;
        if (flags._help) {
            parsed.help = true;
            return parsed;
        }
        if (error.has_value()) {
            return std::unexpected(*error);
        }
        const std::expected<ChartKind, String> kind = ParseKind(flags._kind);
        if (!kind.has_value()) {
            return std::unexpected(kind.error());
        }
        parsed.kind = *kind;
        parsed.markdown = flags._markdown;
        parsed.config.first = flags._first;
        parsed.config.count = flags._seeds;
        parsed.config.worlds = flags._worlds;
        parsed.config.jobs = Tools::ResolveJobs(flags._jobs);
        if (flags._rules.has_value()) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(*flags._rules);
            if (!preset.has_value()) {
                return std::unexpected(Format("{}: {}", kRulesOption, preset.error().c_str()));
            }
            ApplyPreset(parsed.config.settings, *preset);
        }
        const String problem = ValidateChartsConfig(parsed.config);
        if (!problem.empty()) {
            return std::unexpected(problem);
        }
        return parsed;
    }

    int RunChartsCli(Span<const StringView> args, ArenaCliOutput& output) {
        const std::expected<ChartsArgs, String> parsed = ParseChartsArgs(args);
        if (!parsed.has_value()) {
            output.err = Format("error: {}\n\n{}", parsed.error().c_str(), ChartsUsage().c_str());
            return kExitBadArguments;
        }
        if (parsed->help) {
            output.out = ChartsUsage();
            return kExitOk;
        }
        if (parsed->kind == ChartKind::Discards) {
            const std::expected<DiscardChartsResult, String> result = RunDiscardCharts(parsed->config);
            if (!result.has_value()) {
                output.err = Format("error: {}\n", result.error().c_str());
                return kExitRefusedAction;
            }
            output.out = parsed->markdown ? FormatDiscardChartsMarkdown(*result) : FormatDiscardChartsReport(*result);
            return kExitOk;
        }
        const std::expected<ChartsResult, String> result = RunCharts(parsed->config);
        if (!result.has_value()) {
            output.err = Format("error: {}\n", result.error().c_str());
            return kExitRefusedAction;
        }
        output.out = parsed->markdown ? FormatChartsMarkdown(*result) : FormatChartsReport(*result);
        return kExitOk;
    }

}  // namespace BECore::Mahjong::Arena
