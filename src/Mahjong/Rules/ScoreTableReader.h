#pragma once

#include <Mahjong/Game/ScoreTable.h>
#include <expected>
#include <pugixml.hpp>

namespace BECore::Mahjong {

    /*
     * The reader of a score table (`../Game/ScoreTable.h`) as a rule preset file writes it. The format, what a table read over another
     * one changes and what is refused: `src/Mahjong/Rules/CLAUDE.md`.
     */

    /// The element of a preset file that holds its score table.
    inline constexpr StringView kScoreTableElement = "table";

    /**
     * @brief The table that `element` makes of `base`, its formulas compiled, or what is wrong with it.
     *
     * With no `base` the element is a whole table of its own. An error names `presetName`, the group, the row and the attribute, and for
     * a formula the column in its text. A table is shared and lives as long as the process: equal canonical texts give one pointer, so
     * two rule sets have the same table exactly when they hold the same pointer. Safe from several threads; needs no `CoreManager`.
     */
    [[nodiscard]] std::expected<const ScoreRuleTable*, String> ReadScoreTable(const pugi::xml_node& element, StringView presetName, const ScoreRuleTable* base);

}  // namespace BECore::Mahjong
