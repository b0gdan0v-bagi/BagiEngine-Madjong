#pragma once

#include <Mahjong/Game/ComputerView.h>

namespace BECore::Mahjong {

    /**
     * @brief The tiles that complete the hand `counts` (3n + 1 tiles with `meldCount` melds) **and whose win the rules would accept**.
     *
     * Where no minimum is asked (`AsksMinimum`, so the classic) this is `WinningTiles` itself: the same vector, nothing scored, no
     * rng. Where one is asked, a kind stays only if a made-up win with it (`ScoreSeat` of the hand plus the tile, the seat's melds
     * and bonus tiles as the view has them) is allowed (`MaySeatWin`) and reaches the minimum (`ReachesMinimum`), by a self-draw or by
     * a discard: a kind counts when either source does. The hand is judged as declared, as `OwnDraws` values it, so a seat that has
     * not yet declared is not called dead for the declaration it is about to make.
     *
     * The circumstances a view cannot hold (the last tile, the loose tile of a kong, robbing a kong) are taken as false, so the answer
     * is a lower bound: a kind that reaches the minimum only through one of them is not counted. `view` gives the rules, the winds and
     * the copies in sight; the melds, bonus tiles and discard count are `view.own`'s.
     */
    [[nodiscard]] Vector<Tile> WinningTilesReaching(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles);

    /// As above for a whole hand (the seat's own, `view.own`): the melds, bonus tiles and discard count are `hand`'s.
    [[nodiscard]] Vector<Tile> WinningTilesReaching(const TableView& view, const PlayerHand& hand);

}  // namespace BECore::Mahjong
