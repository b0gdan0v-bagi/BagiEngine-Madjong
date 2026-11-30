#pragma once

#include <Mahjong/Arena/ArenaMatrix.h>

namespace BECore::Mahjong::Arena {

    /// The `"format"` member of the document of `FormatMatrixJson`.
    inline constexpr StringView kMatrixJsonFormat = "bagi-arena-matrix";
    /// Grows when a member changes meaning or goes; a new member does not change it.
    inline constexpr int kMatrixJsonVersion = 1;

    /**
     * @brief The text of the matrix: the header with the seeds, the others, the players by number (`[1]` is the baseline) and the
     *        rules with their hashes; the baseline's own points a hand and wins % under each rules; then, for points a hand and for
     *        wins %, a table rules x player of the paired difference against `[1]`.
     *
     * `result` is one of `RunMatrix`: at least one row and two focus players. The tables are in `docs/bot-arena.md`. Fixed-width
     * columns and a fixed precision: the same result gives the same bytes on every platform.
     */
    [[nodiscard]] String FormatMatrixReport(const MatrixResult& result);

    /**
     * @brief The matrix as one JSON document on one line.
     *
     * An object with `format`, `rows` and `version`. A row, in the order of the rules, is `{report, rules}`: `report` is the whole
     * `bagi-arena-report` object of `ArenaReportJson.h` for those rules, so a reader of that document reads a row, and `rules` is
     * `{hash, name}`, the classic too. Keys in byte order.
     */
    [[nodiscard]] String FormatMatrixJson(const MatrixResult& result);

}  // namespace BECore::Mahjong::Arena
