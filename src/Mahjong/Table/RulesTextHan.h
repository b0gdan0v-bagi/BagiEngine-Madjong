#pragma once

#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /*
     * The lists of the rules pages that say what a hand of a table in han scores; `RulesText.cpp` has the pages. Every list is read
     * from the rows of the score table of `settings`, so a row that is off is not listed. Names that are too long for an item of half
     * the plate's width are listed in lines of at most `kRulesMaxLineLength`. Each allocates.
     */

    /// The yaku of `firstHan` to `lastHan` han in a closed hand: the names of those that count the same, a line each kind.
    [[nodiscard]] Vector<String> HanYakuLinesOf(const UIStrings& strings, const MahjongSettings& settings, int firstHan, int lastHan);

    template <int FirstHan, int LastHan>
    [[nodiscard]] Vector<String> HanYakuLines(const UIStrings& strings, const MahjongSettings& settings) {
        return HanYakuLinesOf(strings, settings, FirstHan, LastHan);
    }

    /// The yakuman any hand may score, then those of a closed hand only.
    [[nodiscard]] Vector<String> HanYakumanLines(const UIStrings& strings, const MahjongSettings& settings);

    /// The fu a hand has beside those of its sets.
    [[nodiscard]] Vector<String> HanFuItems(const UIStrings& strings, const MahjongSettings& settings);

    /// Worked examples of the fu of a set; the tiles are any simple and any terminal.
    [[nodiscard]] Vector<String> HanSetFuItems(const UIStrings& strings, const MahjongSettings& settings);

    /// A line a limit: what it pays on a discard and after a self-draw, computed through the table's payment.
    [[nodiscard]] Vector<String> HanLimitLines(const UIStrings& strings, const MahjongSettings& settings);

}  // namespace BECore::Mahjong
