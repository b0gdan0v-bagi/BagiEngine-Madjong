#pragma once

#include <Mahjong/Arena/ArenaStats.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>

namespace BECore::Mahjong::Arena {

    struct ArenaReportOptions {
        /// The score-line tables.
        bool kinds = true;
    };

    /**
     * @brief The text of the report of `result`: the header (with a line for rules other than the classic), the table of the focus
     *        players, the table of how their hands end, the paired rows, the score-line tables and, with timing, the table of the time
     *        per decision.
     *
     * The tables and their columns are in `docs/bot-arena.md`. With `result.timing` the last table is wall clock, the one thing in the
     * report that is not deterministic.
     *
     * Fixed-width columns, numbers by `Format` with a fixed precision and no locale: the same result gives the same bytes on every
     * platform. A new column goes in a table of its own: the main table keeps its bytes.
     *
     * With `ArenaRatingUnit` set the table "rating" follows "how the hands end".
     */
    [[nodiscard]] String FormatArenaReport(const ArenaResult& result, const ArenaReportOptions& options = {});

    /**
     * @brief The unit `U` of the rating table (points a hand worth one level, `RatingUnitOf`) when `result` has one, else none.
     *
     * The table is for the one run whose points are the room's scale: the classic rules and the three other seats level 8 as it
     * stands (the network on), so a focus player's mean points a hand are what `docs/rating-by-points.md` calls `x`. Any other
     * run has no table and no member of the document.
     */
    [[nodiscard]] Optional<double> ArenaRatingUnit(const ArenaResult& result);

    /// `2000 + 100 * points / unit` for the mean and the half of an interval of points a hand: a rating, not a margin of a counted hand.
    [[nodiscard]] Tools::MeanInterval RatingOfPoints(const Tools::MeanInterval& points, double unit);

    /// The line of a header that says what the `+-` of a table over `seeds` seeds of four rotations is, without the newline.
    [[nodiscard]] String SeedIntervalLine(int seeds);

}  // namespace BECore::Mahjong::Arena
