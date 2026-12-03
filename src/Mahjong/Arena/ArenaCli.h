#pragma once

#include <Mahjong/Arena/ArenaLogs.h>
#include <Mahjong/Arena/ArenaLogsReport.h>
#include <Mahjong/Arena/ArenaMatrix.h>
#include <Mahjong/Arena/ArenaPlanFailures.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaReportJson.h>
#include <Mahjong/Arena/ArenaRuleEffects.h>
#include <Mahjong/Arena/ArenaTable.h>

namespace BECore::Mahjong::Arena {

    /// The exit codes of `BagiMahjongArena`.
    inline constexpr int kExitOk = 0;
    /// The model refused an action of a player: a defect of the rules or of a player.
    inline constexpr int kExitRefusedAction = 1;
    /// The path of `--logs` cannot be read. The same number as a refused action: both are "the work could not be done".
    inline constexpr int kExitCannotRead = 1;
    /// The file of `--trace` cannot be written, after a run that was otherwise done.
    inline constexpr int kExitCannotWrite = 1;
    inline constexpr int kExitBadArguments = 2;

    /// The players when `--focus` / `--others` are left out.
    inline constexpr StringView kDefaultFocusSpec = "normal";
    inline constexpr StringView kDefaultOthersSpec = "random";

    struct ArenaArgs {
        /// Valid for `RunArena` (`ValidateArenaConfig` is empty).
        ArenaConfig config;
        bool help = false;
        /// With `--logs` nothing is played: `config` then holds only `focus`, the bots of the analysis.
        bool logMode = false;
        String logsPath;
        bool check = false;
        int differences = kDefaultDifferences;
        /// Plays four Normal seats over `config.first` / `count` / `jobs` under `config.settings`; `config` holds the defaults of its
        /// other fields.
        bool tableStats = false;
        /// The study of the whole-hand plans (`ArenaPlanStudy.h`) over the players and seeds of `config`.
        bool planStudy = false;
        /// Where the plan hands of the one focus player end (`ArenaPlanFailures.h`) over the seeds of `config`.
        bool planFailures = false;
        /// The classification point of `planStudy` (`PlanStudyConfig::classesAt`).
        int classesAt = 0;
        /// The rules B of `--compare-rules`, which asks what they change against `config.settings`: the one player of `config.focus`
        /// sits on all four seats, and `config` holds the defaults of the fields that mode does not read.
        Optional<MahjongSettings> compareSettings;
        /// The rules of `--matrix`, in order; empty without the option. With them `config` holds the players and seeds of every row
        /// (`MatrixConfig::arena`).
        Vector<MahjongSettings> matrixRules;
        /// The report as a JSON document (of `ArenaReportJson.h`, with `compareSettings` of `ArenaRuleEffectsReport.h`, with
        /// `matrixRules` of `ArenaMatrixReport.h`), not the text.
        bool json = false;
        /// The Chrome trace file of the whole run, in every mode; empty when no trace was asked for.
        Optional<String> trace;
    };

    /// The options of `--help`; `docs/bot-arena.md` has the same with examples.
    [[nodiscard]] String ArenaUsage();

    /**
     * @brief Reads the arguments (without the name of the program).
     *
     * The options are `ArenaUsage()` and `docs/bot-arena.md`, written `--name=value` (the flags of `ArenaFlags`; what is ignored:
     * `Tools::ReadFlags`). `--help` wins wherever it stands. `--rules` (`Tools::ResolveRulesOption`, which reads a preset file) goes
     * with every mode that plays seeds. `--table-stats` (the constants of the own-draws value,
     * `docs/own-draws-ev.md`) refuses `--focus`, `--others`, `--time` and `--logs`; `--compare-rules` (the same values as `--rules`)
     * takes one player in `--focus` and refuses `--others`, `--time`, `--logs`, `--check`, `--differences` and `--table-stats`;
     * `--matrix` (a list of values of `--rules`) takes at least two players in `--focus` and refuses `--rules`, `--compare-rules`,
     * `--time`, `--logs`, `--check`, `--differences` and `--table-stats`;
     * `--plan-study` refuses `--time`, `--json`, `--logs`, `--check`, `--differences`, `--table-stats`, `--compare-rules` and
     * `--matrix`, and takes the players `ValidatePlanStudyConfig` allows; `--classes-at` (0..`kPlanFromDiscardMax`) needs it;
     * `--plan-failures` refuses the same options and `--plan-study` and `--classes-at`, and takes the one player
     * `ValidatePlanFailuresConfig` allows;
     * `--json` (the report of the played seeds as a document) refuses `--logs`, `--check`, `--differences`, `--table-stats` and
     * `--time`; the log mode (`--logs`) refuses the options
     * that play seeds and a player of `--focus` (the bots the people are compared with) that `ValidateTesterBots` refuses, and
     * `--jobs` then plays whole matches.
     * `--trace` goes with every mode and refuses an empty path. A bad argument is an error text that names it.
     */
    [[nodiscard]] std::expected<ArenaArgs, String> ParseArenaArgs(Span<const StringView> args);

    /// What the program prints: the report or the usage to `out`, an error and the usage to `err`.
    struct ArenaCliOutput {
        String out;
        String err;
    };

    /**
     * @brief The whole program: parses `args`, plays, formats and returns the exit code.
     *
     * The report (with `--json` the document and a newline) and `--help` go to `out`; an error (bad arguments with the usage, a refused action) goes to `err` with its exit code
     * constant. The same arguments give the same bytes, `--time` apart.
     *
     * With `--trace` the run is recorded by the engine's `ScopedTrace` (the profiler's primary backend is put back after it) and `out`
     * is the same as without. A file that cannot be written is one line in `err` and `kExitCannotWrite`, an earlier failure keeping its
     * own code. A build without the profiler writes a file with no zones and says so in `err`.
     */
    [[nodiscard]] int RunArenaCli(Span<const StringView> args, ArenaCliOutput& output);

    /**
     * @brief The same program with the reader of files that `--logs` needs; the overload above has none, so there `--logs` is
     *        `kExitCannotRead`.
     *
     * `--check` exits `kExitOk` even when files are bad: `tools/collect_logs.py` reads the verdicts. The same files give the same
     * bytes, whatever order the source lists them in.
     */
    [[nodiscard]] int RunArenaCli(Span<const StringView> args, const LogSource& source, ArenaCliOutput& output);

}  // namespace BECore::Mahjong::Arena
