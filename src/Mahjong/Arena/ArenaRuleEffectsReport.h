#pragma once

#include <Mahjong/Arena/ArenaRuleEffects.h>

namespace BECore::Mahjong::Arena {

    /// The `"format"` member of the document of `FormatRuleEffectsJson`.
    inline constexpr StringView kRuleEffectsJsonFormat = "bagi-arena-rule-effects";
    /// Grows when a member changes meaning or goes; a new member does not change it.
    inline constexpr int kRuleEffectsJsonVersion = 1;

    /**
     * @brief The text of what a rule changes: the header with both rules (the classic named too) and whether the seeds are paired,
     *        the table of the hands, the score lines of the winners and those of the other seats of the won hands.
     *
     * The columns are in `docs/bot-arena.md`. A cell without a sample is blank; a line neither rules' seats held has no row.
     * Fixed-width columns and a fixed precision: the same result gives the same bytes on every platform.
     */
    [[nodiscard]] String FormatRuleEffectsReport(const RuleEffectsResult& result);

    /**
     * @brief The numbers of `FormatRuleEffectsReport` as one JSON document on one line.
     *
     * An object with `format`, `version`, `first`, `seeds`, `player`, `paired`, `a` and `b` (the two rules), `metrics`, `winnerLines`
     * and `loserLines`.
     * - `a`, `b`: `rules` (`{hash, name}`, the classic too), `won`, and plain numbers `selfDrawPercentOfWins`, `winScoreSd`,
     *   `winScoreMedian`, `winScoreP90`, `winScoreMax`, `pointsSd`.
     * - `metrics`: by name (`declaredPercent`, `discards`, `drawnPercent`, `losingScore`, `pointsMoved`, `winScore`), each
     *   `{a, b, difference}`: two means and B - A as `{half, hasInterval, mean, significant}`.
     * - `winnerLines`, `loserLines`: an array in the order of `ScoreKind`, each `{kind, a, b}` with `a` and `b`
     *   `{percent, points, doubles, addedScore, limitScore}` (`percent` of the won hands, or of the losing seat-hands of them); a
     *   winner's entry also has `difference`, B - A of the winners holding the line per 100 hands.
     *
     * A number without a sample is `null`, as is the `difference` of such a metric, and so is `addedScore` of a limit hand and
     * `limitScore` of every other line. Keys in byte order, numbers as in `ArenaReportJson.h`.
     */
    [[nodiscard]] String FormatRuleEffectsJson(const RuleEffectsResult& result);

}  // namespace BECore::Mahjong::Arena
