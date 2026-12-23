#pragma once

#include <Mahjong/Game/ComputerView.h>

namespace BECore::Mahjong {

    /// What a wait is judged by besides the tiles. The default asks nothing of the discards and takes the hand as declared.
    struct WaitTerms {
        /// The seat plays for a yaku (`PlaysForYaku`): the hand is declared only when the seat has declared or `declaring`, and a wait
        /// in furiten (`IsWaitInFuriten`) takes no tile another seat gives.
        bool yaku = false;
        /// The discard under rating declares the hand.
        bool declaring = false;
        /// The discard under rating, which joins what the seat has discarded; invalid where the hand is judged as it is.
        Tile discarded;
    };

    /**
     * @brief Whether the hand `counts` (3n + 1 tiles with `meldCount` melds) is furiten under `terms`: a tile that completes it is one the
     *        seat has discarded, `terms.discarded` included, or a winning tile has gone by (a record that an undeclared seat loses with
     *        its discard). False unless `terms.yaku` and the rules keep furiten.
     */
    [[nodiscard]] bool IsWaitInFuriten(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles, const WaitTerms& terms);

    /**
     * @brief The tiles that complete the hand `counts` (3n + 1 tiles with `meldCount` melds) **and whose win the rules would accept**.
     *
     * Where no minimum is asked (`AsksMinimum`, so the classic) this is `WinningTiles` itself: the same vector, nothing scored, no
     * rng. Where one is asked, a kind stays only if a made-up win with it (`ScoreSeat` of the hand plus the tile, the seat's melds
     * and bonus tiles as the view has them) is allowed (`MaySeatWin`) and reaches the minimum (`ReachesMinimum`), by a self-draw or by
     * a discard: a kind counts when either source does. The hand is judged as declared, as `OwnDraws` values it, so a seat that has
     * not yet declared is not called dead for the declaration it is about to make; with `terms.yaku` it is judged as it is or as
     * `terms.declaring` makes it.
     *
     * The circumstances a view cannot hold (the last tile, the loose tile of a kong, robbing a kong) are taken as false, so the answer
     * is a lower bound: a kind that reaches the minimum only through one of them is not counted. `view` gives the rules, the winds and
     * the copies in sight; the melds, bonus tiles and discard count are `view.own`'s.
     */
    [[nodiscard]] Vector<Tile> WinningTilesReaching(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles, const WaitTerms& terms = {});

    /// As above for a whole hand (the seat's own, `view.own`): the melds, bonus tiles and discard count are `hand`'s.
    [[nodiscard]] Vector<Tile> WinningTilesReaching(const TableView& view, const PlayerHand& hand, const WaitTerms& terms = {});

}  // namespace BECore::Mahjong
