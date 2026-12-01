#pragma once

#include <BECore/Types/Types.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// The number `Shanten` answers for a complete hand (four sets and a pair).
    inline constexpr int kShantenComplete = -1;

    /**
     * @brief How many tiles a hand is away from four sets and a pair, the standard count.
     *
     * `counts` are the concealed tiles (a kind may be held up to four times; a count above four is the caller's bug), `meldCount` the
     * melds of the seat (0..4, clamped; they are not in `counts` and count as complete sets). With `needed = 4 - meldCount` the number is
     * `2 * needed - 2 * sets - min(partials, needed - sets) - (pair ? 1 : 0)`, the least over the readings of the tiles into complete
     * sets, partial sets (two tiles of a chow, or a pair that is not the pair of the hand) and one pair.
     *
     * The same formula reads for both sizes of hand. A hand of `3n + 1` tiles (13 with no melds) waits at 0 and can never be -1; a
     * hand of `3n + 2` tiles is `kShantenComplete` (-1) when it is four sets and a pair.
     *
     * Only the shape of four sets and a pair is looked at: seven pairs and thirteen orphans are not, so a hand of six pairs has a
     * high number. A copy limit is not applied: "waiting" can mean waiting on a fifth copy that does not exist (`WinningTiles` knows
     * the copies).
     *
     * Looked up in `ShantenTables`, with no heap allocation; the first call of a process builds them. A hand with a count above four
     * gets its number too, at a much higher cost.
     */
    [[nodiscard]] int Shanten(const TileCounts& counts, int meldCount);

    /**
     * @brief The one rule of `ImprovingTiles`, for a caller that has the shanten from elsewhere (a table of its own, say).
     *
     * `shantenOf(const TileCounts&)` answers `Shanten` of a hand with the caller's melds. It is asked for `counts` first and, unless
     * that hand is complete, for `counts` with one tile added, of each kind that has a held tile nearby (`HasTileNearby`), in the
     * order of the ids.
     */
    template <typename ShantenFn>
    [[nodiscard]] FixedVector<Tile, kKindCount> ImprovingTilesBy(const TileCounts& counts, ShantenFn&& shantenOf) {
        FixedVector<Tile, kKindCount> improving;
        const int current = shantenOf(counts);
        if (current <= kShantenComplete) {
            return improving;
        }
        TileCounts probe = counts;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (!HasTileNearby(counts, id)) {
                continue;
            }
            ++probe[id];
            if (shantenOf(probe) < current) {
                improving.push_back(Tile{id});
            }
            --probe[id];
        }
        return improving;
    }

    /**
     * @brief The kinds whose addition lowers `Shanten(counts, meldCount)` by one, in the order of the tile ids.
     *
     * Meant for a hand of `3n + 1` tiles (the player after a discard): the tiles it is waiting for when it is at 0, the tiles that
     * take it one step nearer otherwise. Empty for a complete hand. A kind of which the caller passes four copies is still listed:
     * the caller subtracts the copies it cannot get.
     */
    [[nodiscard]] Vector<Tile> ImprovingTiles(const TileCounts& counts, int meldCount);

    /// `ImprovingTiles` in a list that allocates nothing, for a caller on a hot path.
    [[nodiscard]] FixedVector<Tile, kKindCount> FixedImprovingTiles(const TileCounts& counts, int meldCount);

}  // namespace BECore::Mahjong
