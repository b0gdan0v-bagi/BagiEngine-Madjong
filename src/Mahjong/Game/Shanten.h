#pragma once

#include <BECore/Types/Types.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ShantenTable.h>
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
     * @brief A hand whose number is asked with one tile more or less.
     *
     * It keeps what each group of the hand offers `ShantenTables`, so a probe looks up only the group of the tile that changes. A
     * value for the stack, with its own copy of the counts and no heap allocation. Every number is the one `Shanten` answers for
     * the changed counts, with the same meld count.
     */
    class ShantenHand {
    public:
        ShantenHand(const TileCounts& counts, int meldCount);

        [[nodiscard]] int Shanten() const {
            return _overFull ? _tables.NumberOfOverFull(_counts, _needed) : _tables.Number(_tables.Combine(_others[0], _groups[0]), _needed);
        }

        /// With one more tile of kind `id` (below `kKindCount`), a fifth copy included.
        [[nodiscard]] int ShantenWith(uint8_t id) const {
            if (_overFull || _counts[id] >= kCopiesPerTile) {
                return NumberOfChanged(id, 1);
            }
            return NumberWithIndex(GroupOfKind(id), _indices[GroupOfKind(id)] + kShantenIndexWeights[PlaceInGroup(id)]);
        }

        /// With one tile of kind `id` less; the hand has to hold the kind.
        [[nodiscard]] int ShantenWithout(uint8_t id) const {
            ASSERT(_counts[id] > 0);
            if (_overFull) {
                return NumberOfChanged(id, -1);
            }
            return NumberWithIndex(GroupOfKind(id), _indices[GroupOfKind(id)] - kShantenIndexWeights[PlaceInGroup(id)]);
        }

    private:
        /// The number with `index` for the group `group` and the other groups as they are.
        [[nodiscard]] int NumberWithIndex(int group, uint32_t index) const {
            return _tables.Number(_tables.Combine(_others[group], _tables.IdOf(group, index)), _needed);
        }

        /// The number for counts that have no index: the hand with `delta` tiles of kind `id` added.
        [[nodiscard]] int NumberOfChanged(uint8_t id, int delta) const;

        const ShantenTables& _tables;
        TileCounts _counts;
        int _needed = 0;
        /// A kind is held more than `kCopiesPerTile` times: the groups below are not filled.
        bool _overFull = false;
        Array<uint32_t, kShantenGroupCount> _indices{};
        Array<ShantenTables::ProfileId, kShantenGroupCount> _groups{};
        /// Per group, the combination of the other three.
        Array<ShantenTables::ProfileId, kShantenGroupCount> _others{};
    };

    /**
     * @brief The kinds whose addition lowers `Shanten(counts, meldCount)` by one, in the order of the tile ids.
     *
     * Meant for a hand of `3n + 1` tiles (the player after a discard): the tiles it is waiting for when it is at 0, the tiles that
     * take it one step nearer otherwise. Empty for a complete hand. A kind of which the caller passes four copies is still listed:
     * the caller subtracts the copies it cannot get.
     */
    [[nodiscard]] Vector<Tile> ImprovingTiles(const TileCounts& counts, int meldCount);

    /// The one rule of the improving kinds, in a list that allocates nothing (`ImprovingTiles` is this one in a `Vector`): only a
    /// kind with a held tile nearby (`HasTileNearby`) is asked about.
    [[nodiscard]] FixedVector<Tile, kKindCount> FixedImprovingTiles(const TileCounts& counts, int meldCount);

}  // namespace BECore::Mahjong
