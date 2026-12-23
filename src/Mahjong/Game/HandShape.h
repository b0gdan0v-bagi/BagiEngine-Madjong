#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// A hand is four sets and a pair.
    inline constexpr int kSetsInHand = 4;
    inline constexpr int kTilesPerSet = 3;
    /// A kong holds every copy of its tile.
    inline constexpr int kTilesPerKong = kCopiesPerTile;
    inline constexpr int kLastChowStartRank = kRanksPerSuit - kTilesPerSet + 1;
    inline constexpr int kTilesInPair = 2;
    /// Tiles of a winning hand, the concealed ones and the melds together; a kong counts as a set of 3 (its fourth tile is not counted).
    inline constexpr int kWinningHandTiles = kSetsInHand * kTilesPerSet + kTilesInPair;
    /// Pairs of the seven-pairs shape (`IsSevenPairs`).
    inline constexpr int kPairsInSevenPairs = 7;
    inline constexpr int kOrphanKinds = 13;
    /// How far apart (in ranks) two tiles of one chow may be.
    inline constexpr int kChowReachRanks = kTilesPerSet - 1;

    /// One set of a decomposition: a chow (`first` is its lowest tile) or a pung (`first` is the tile). Never a kong: kongs are melds.
    struct ShapeSet {
        MeldKind kind = MeldKind::Pung;
        Tile first;

        constexpr bool operator==(const ShapeSet&) const noexcept = default;
    };

    /// The concealed tiles split into sets and a pair. `sets` are in the order of `first` (a pung before the chows of the same `first`).
    struct Decomposition {
        Tile pair;
        Vector<ShapeSet> sets;

        bool operator==(const Decomposition&) const = default;
    };

    /// The three tiles of the chow that starts at `first`, lowest first; `first` has to be a suit tile of rank 1..`kLastChowStartRank`.
    [[nodiscard]] constexpr Array<Tile, kTilesPerSet> ChowTiles(Tile first) noexcept {
        Array<Tile, kTilesPerSet> tiles;
        for (int step = 0; step < kTilesPerSet; ++step) {
            tiles[step] = Tile{static_cast<uint8_t>(first.Id() + step)};
        }
        return tiles;
    }

    /// The claimed kind and, for a chow, one more.
    inline constexpr int kMostBarredTiles = 2;
    /// Kinds a seat may not discard (`BarredAfter`).
    using BarredTiles = FixedVector<Tile, kMostBarredTiles>;

    /// What kuikae (`RuleSet::noKuikae`) bars right after the claim that made `meld`: the claimed kind, then, for a chow that took it
    /// at one end, the kind that would have filled the other end (claimed 4 with 5 6: 4 and 7; claimed 6 with 4 5: 6 and 3; no 10 and
    /// no 0). Empty for a kong and for a meld that no claim made.
    [[nodiscard]] BarredTiles BarredAfter(const Meld& meld) noexcept;

    /// Whether `tile` is one of `barred`.
    [[nodiscard]] bool IsBarred(const BarredTiles& barred, Tile tile) noexcept;

    /// The tiles a meld of `kind` lies as: three for a chow and a pung, four for a kong.
    [[nodiscard]] constexpr int MeldTileCount(MeldKind kind) noexcept {
        return kind == MeldKind::Kong ? kTilesPerKong : kTilesPerSet;
    }

    /// The tile at `part` (`0 .. MeldTileCount(meld.kind) - 1`) of a meld as laid: a chow runs up from `meld.first`, every tile of a
    /// pung or a kong is `meld.first` (invalid for a kong the viewer may not see).
    [[nodiscard]] Tile MeldTileAt(const Meld& meld, int part) noexcept;

    /// Whether the tiles of `meld` include a five of a suit, the one a red five can take the place of.
    [[nodiscard]] bool HoldsSuitFive(const Meld& meld) noexcept;

    using MeldFaceList = FixedVector<Tile, kTilesPerKong>;

    /// The faces of a meld in the order it lies (`MeldTileAt`), the red five of a `Meld::red` one in its place: the five of a chow,
    /// the last tile of a pung or a kong.
    [[nodiscard]] MeldFaceList MeldFaces(const Meld& meld) noexcept;

    /// Counts the playable tiles of `tiles` (a bonus or an invalid tile is skipped).
    [[nodiscard]] TileCounts CountTiles(const Vector<Tile>& tiles) noexcept;

    /// The tiles the melds hold, per kind (a chow one of each of its three, a pung three, a kong four).
    [[nodiscard]] TileCounts CountMeldTiles(const Vector<Meld>& melds) noexcept;

    [[nodiscard]] int TotalTiles(const TileCounts& counts) noexcept;

    /**
     * @brief Every way to split `counts` into `setsNeeded` sets and one pair.
     *
     * A set is a chow (three consecutive ranks of one suit; never an honour, never wrapping from 9 to 1) or a pung. `counts` has to
     * hold exactly `3 * setsNeeded + 2` tiles, otherwise (or for `setsNeeded` outside 0..4) the result is empty. Two decompositions
     * with the same pair and the same sets are one: each split is returned once. Seven pairs and thirteen orphans have none,
     * although `IsWinningShape` accepts them.
     */
    [[nodiscard]] Vector<Decomposition> Decompose(const TileCounts& counts, int setsNeeded);

    /// Whether `counts` holds a tile that kind `id` could sit next to in a set or a pair (the same kind, or a suit tile within two
    /// ranks). A kind that fails this cannot complete the hand, except for thirteen orphans. Shared by `IsWaiting` and the improving
    /// tiles of the shanten.
    [[nodiscard]] bool HasTileNearby(const TileCounts& counts, uint8_t id) noexcept;

    /// The number of different terminals and honours `counts` holds.
    [[nodiscard]] int CountOrphanKinds(const TileCounts& counts) noexcept;

    /// Thirteen orphans: every terminal and every honour at least once, 14 tiles, nothing else (so one of them twice).
    [[nodiscard]] bool IsThirteenOrphans(const TileCounts& counts) noexcept;

    /// Seven pairs: seven different kinds twice each (a four of a kind is not two pairs), and either all of one suit (no honours) or
    /// all honours (what the limit hands `SevenPairsOneSuit` and `SevenPairsHonours` are told apart by); pairs of mixed suits are no
    /// win. With `anySuits` (`RuleSet::sevenPairsAnySuits`, which every function here takes) any seven kinds are.
    [[nodiscard]] bool IsSevenPairs(const TileCounts& counts, bool anySuits = false) noexcept;

    /**
     * @brief Whether `counts` (the concealed tiles after the winning tile) plus `meldCount` melds is a winning hand.
     *
     * The concealed part has to hold `3 * (4 - meldCount) + 2` tiles and split into `4 - meldCount` sets and a pair. A kong is a meld
     * like any other, so it does not change the count. With no melds thirteen orphans and seven pairs win as well. `meldCount`
     * outside 0..4 is never a win. No heap allocation, so `IsWaiting` makes none either.
     */
    [[nodiscard]] bool IsWinningShape(const TileCounts& counts, int meldCount, bool anySuits = false);

    /**
     * @brief The kinds that complete a waiting hand: `counts` holds the 13 - 3 * `meldCount` concealed tiles and one more tile of
     * the returned kind makes `IsWinningShape`. In the order of the tile ids. Empty when the hand is not waiting or the tile count is
     * wrong.
     *
     * A kind whose four copies are all in `counts` and `meldTiles` (the tiles of the seat's melds, `CountMeldTiles`) is not offered:
     * the seat cannot win on a fifth copy.
     */
    [[nodiscard]] Vector<Tile> WinningTiles(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, bool anySuits = false);

    /// Whether `WinningTiles(counts, meldCount, meldTiles, anySuits)` is not empty, cheaper: it stops at the first winning kind.
    [[nodiscard]] bool IsWaiting(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, bool anySuits = false);

    /// Whether some kind of `kinds` (a count above 0) is one of `WinningTiles(counts, meldCount, meldTiles, anySuits)`. No allocation.
    [[nodiscard]] bool WaitsOnAny(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, const TileCounts& kinds, bool anySuits = false);

    /// Whether `hand` may win on no tile another seat gives (`RuleSet::furiten`): it let a winning tile go by (`passedWin`), or it
    /// waits on a kind it has discarded. `drawn`, a tile drawn this turn, is no part of the waiting hand. No allocation.
    [[nodiscard]] bool IsFuriten(const PlayerHand& hand, bool anySuits = false, Tile drawn = Tile{});

    /**
     * @brief Whether a concealed kong of `drawn`, the fourth copy just drawn, leaves what a waiting hand waits on: `held` is the
     *        concealed tiles without it (three copies of `drawn` among them), the melds as for `WinningTiles`.
     *
     * True when `held` waits, `drawn` is none of its waits and every split of every winning hand has `drawn` as a pung. Allocates.
     */
    [[nodiscard]] bool KongKeepsWait(const TileCounts& held, Tile drawn, int meldCount, const TileCounts& meldTiles, bool anySuits = false);

    /// The waits of a seat: `hand.concealed` against `hand.melds`, the copies in the melds counted. Use this one for a seat.
    [[nodiscard]] Vector<Tile> WinningTiles(const PlayerHand& hand, bool anySuits = false);

}  // namespace BECore::Mahjong
