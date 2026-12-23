#include "HandShape.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/Shanten.h>

namespace BECore::Mahjong {

    namespace {

        bool IsOrphan(Tile tile) noexcept {
            return tile.IsTerminal() || tile.IsHonour();
        }

        /// The sets a walk has chosen: the tiles beside the pair hold no more than `kSetsInHand` of them.
        using SetStack = FixedVector<ShapeSet, kSetsInHand>;

        /// Walks the splits of `counts` into sets only (nothing may be left over), from the lowest kind upwards. `sets` is the stack of
        /// the sets chosen so far; `visit(sets)` is called for each complete split and returns true to stop the walk. Returns true when
        /// stopped. The lowest tile can only sit in a set that starts at it: at most one pung and, for every other copy, a chow, so each
        /// split is met exactly once.
        template <class Visit>
        bool VisitSplits(TileCounts& counts, uint8_t from, SetStack& sets, Visit& visit) {
            uint8_t id = from;
            while (id < kKindCount && counts[id] == 0) {
                ++id;
            }
            if (id == kKindCount) {
                return visit(sets);
            }

            const Tile tile{id};
            const int held = counts[id];
            const size_t stackSize = sets.size();
            for (int pung = 0; pung <= 1; ++pung) {
                const int chows = held - pung * kTilesPerSet;
                if (chows < 0) {
                    break;
                }
                const bool chowsFit = chows == 0 || (tile.IsSuit() && tile.Rank() <= kLastChowStartRank && counts[id + 1] >= chows && counts[id + 2] >= chows);
                if (!chowsFit) {
                    continue;
                }

                counts[id] = 0;
                if (chows > 0) {
                    counts[id + 1] -= static_cast<uint8_t>(chows);
                    counts[id + 2] -= static_cast<uint8_t>(chows);
                }
                if (pung == 1) {
                    sets.push_back({MeldKind::Pung, tile});
                }
                for (int i = 0; i < chows; ++i) {
                    sets.push_back({MeldKind::Chow, tile});
                }

                const bool stop = VisitSplits(counts, static_cast<uint8_t>(id + 1), sets, visit);

                sets.resize(stackSize);
                counts[id] = static_cast<uint8_t>(held);
                if (chows > 0) {
                    counts[id + 1] += static_cast<uint8_t>(chows);
                    counts[id + 2] += static_cast<uint8_t>(chows);
                }
                if (stop) {
                    return true;
                }
            }
            return false;
        }

        /// Calls `visit(pair, sets)` for every decomposition of `counts` into `setsNeeded` sets and a pair; `visit` returns true to
        /// stop. Returns true when stopped.
        template <class Visit>
        bool VisitDecompositions(TileCounts counts, int setsNeeded, Visit&& visit) {
            if (setsNeeded < 0 || setsNeeded > kSetsInHand || TotalTiles(counts) != setsNeeded * kTilesPerSet + kTilesInPair) {
                return false;
            }
            SetStack sets;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] < kTilesInPair) {
                    continue;
                }
                counts[id] -= kTilesInPair;
                auto withPair = [&](const SetStack& found) { return visit(Tile{id}, found); };
                const bool stop = VisitSplits(counts, 0, sets, withPair);
                counts[id] += kTilesInPair;
                if (stop) {
                    return true;
                }
            }
            return false;
        }

        /// The number of kinds `counts` holds exactly twice.
        int CountPairKinds(const TileCounts& counts) noexcept {
            return static_cast<int>(eastl::count(counts.begin(), counts.end(), static_cast<uint8_t>(kTilesInPair)));
        }

        /// Calls `visit(tile)` for each kind that completes the waiting hand `counts` (the rules of `WinningTiles`), in the order of the
        /// ids; `visit` returns true to stop. Returns true when stopped. Only kinds next to a held tile are probed (`HasTileNearby`); a
        /// hand with no melds and 12 or more kinds of orphans can still become thirteen orphans with a kind it does not hold, so
        /// there every orphan is probed as well. Four sets and a pair are asked of the shanten tables, which answer for most hands at
        /// once that no kind completes them; only a hand with no melds is also probed for the two other shapes.
        template <class Visit>
        bool VisitWinningKinds(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, bool anySuits, Visit&& visit) {
            if (meldCount < 0 || meldCount > kSetsInHand || TotalTiles(counts) != kWinningHandTiles - 1 - meldCount * kTilesPerSet) {
                return false;
            }
            const bool orphansPossible = meldCount == 0 && CountOrphanKinds(counts) >= kOrphanKinds - 1;
            const bool pairsPossible = meldCount == 0 && CountPairKinds(counts) >= kPairsInSevenPairs - 1;
            const ShantenHand held(counts, meldCount);
            // One tile lowers the number by one at most.
            const bool setsPossible = held.Shanten() <= kShantenComplete + 1;
            if (!setsPossible && !orphansPossible && !pairsPossible) {
                return false;
            }
            TileCounts probe = counts;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] + meldTiles[id] >= kCopiesPerTile || !(HasTileNearby(counts, id) || (orphansPossible && IsOrphan(Tile{id})))) {
                    continue;
                }
                bool wins = setsPossible && held.ShantenWith(id) == kShantenComplete;
                if (!wins && (orphansPossible || pairsPossible)) {
                    ++probe[id];
                    wins = IsThirteenOrphans(probe) || IsSevenPairs(probe, anySuits);
                    --probe[id];
                }
                if (wins && visit(Tile{id})) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    bool HasTileNearby(const TileCounts& counts, uint8_t id) noexcept {
        if (counts[id] > 0) {
            return true;
        }
        const Tile tile{id};
        if (!tile.IsSuit()) {
            return false;
        }
        const int rank = tile.Rank();
        for (int distance = -kChowReachRanks; distance <= kChowReachRanks; ++distance) {
            const int other = rank + distance;
            if (distance != 0 && other >= 1 && other <= kRanksPerSuit && counts[id + distance] > 0) {
                return true;
            }
        }
        return false;
    }

    TileCounts CountTiles(const Vector<Tile>& tiles) noexcept {
        TileCounts counts{};
        for (const Tile tile : tiles) {
            if (tile.IsPlayable()) {
                ++counts[tile.Id()];
            }
        }
        return counts;
    }

    BarredTiles BarredAfter(const Meld& meld) noexcept {
        BarredTiles barred;
        if (!meld.fromDiscard || meld.kind == MeldKind::Kong) {
            return barred;
        }
        barred.push_back(meld.claimed.Plain());
        if (meld.kind == MeldKind::Chow && meld.first.IsSuit()) {
            if (SameKind(meld.claimed, meld.first) && meld.first.Rank() + kTilesPerSet <= kRanksPerSuit) {
                barred.push_back(Tile{static_cast<uint8_t>(meld.first.Id() + kTilesPerSet)});
            } else if (meld.claimed.Id() == meld.first.Id() + kTilesPerSet - 1 && meld.first.Rank() > 1) {
                barred.push_back(Tile{static_cast<uint8_t>(meld.first.Id() - 1)});
            }
        }
        return barred;
    }

    bool IsBarred(const BarredTiles& barred, Tile tile) noexcept {
        return eastl::find(barred.begin(), barred.end(), tile.Plain()) != barred.end();
    }

    Tile MeldTileAt(const Meld& meld, int part) noexcept {
        if (meld.kind == MeldKind::Chow && meld.first.IsSuit()) {
            return Tile::Suited(meld.first.Suit(), meld.first.Rank() + part);
        }
        return meld.first;
    }

    bool HoldsSuitFive(const Meld& meld) noexcept {
        const int rank = meld.first.Rank();
        return meld.first.IsSuit() && rank <= Tile::kRedRank && Tile::kRedRank < rank + (meld.kind == MeldKind::Chow ? kTilesPerSet : 1);
    }

    MeldFaceList MeldFaces(const Meld& meld) noexcept {
        MeldFaceList faces;
        const int count = MeldTileCount(meld.kind);
        for (int part = 0; part < count; ++part) {
            const Tile tile = MeldTileAt(meld, part);
            const bool redHere = meld.red && tile.Rank() == Tile::kRedRank && (meld.kind == MeldKind::Chow || part == count - 1);
            faces.push_back(redHere ? Tile::RedFive(tile.Suit()) : tile);
        }
        return faces;
    }

    TileCounts CountMeldTiles(const Vector<Meld>& melds) noexcept {
        TileCounts counts{};
        for (const Meld& meld : melds) {
            if (!meld.first.IsPlayable()) {
                continue;
            }
            if (meld.kind == MeldKind::Chow) {
                // A chow is three consecutive ranks of one suit, so its lowest tile is a 1..7; anything else is no chow and holds nothing.
                if (!meld.first.IsSuit() || meld.first.Rank() > kLastChowStartRank) {
                    continue;
                }
                for (const Tile member : ChowTiles(meld.first)) {
                    ++counts[member.Id()];
                }
            } else {
                counts[meld.first.Id()] += MeldTileCount(meld.kind);
            }
        }
        return counts;
    }

    int TotalTiles(const TileCounts& counts) noexcept {
        int total = 0;
        for (const uint8_t count : counts) {
            total += count;
        }
        return total;
    }

    Vector<Decomposition> Decompose(const TileCounts& counts, int setsNeeded) {
        Vector<Decomposition> found;
        VisitDecompositions(counts, setsNeeded, [&](Tile pair, const SetStack& sets) {
            found.push_back({pair, Vector<ShapeSet>(sets.begin(), sets.end())});
            return false;
        });
        return found;
    }

    int CountOrphanKinds(const TileCounts& counts) noexcept {
        int kinds = 0;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            kinds += counts[id] > 0 && IsOrphan(Tile{id}) ? 1 : 0;
        }
        return kinds;
    }

    bool IsThirteenOrphans(const TileCounts& counts) noexcept {
        if (TotalTiles(counts) != kWinningHandTiles) {
            return false;
        }
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (IsOrphan(Tile{id}) != (counts[id] > 0)) {
                return false;
            }
        }
        return true;
    }

    bool IsSevenPairs(const TileCounts& counts, bool anySuits) noexcept {
        if (TotalTiles(counts) != kWinningHandTiles) {
            return false;
        }
        bool allHonours = true;
        bool oneSuit = true;
        TileSuit suit = TileSuit::None;
        int pairs = 0;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (counts[id] == 0) {
                continue;
            }
            if (counts[id] != kTilesInPair) {
                return false;
            }
            ++pairs;
            const Tile tile{id};
            allHonours = allHonours && tile.IsHonour();
            if (!tile.IsSuit() || (suit != TileSuit::None && tile.Suit() != suit)) {
                oneSuit = false;
            }
            suit = tile.IsSuit() ? tile.Suit() : suit;
        }
        return pairs == kPairsInSevenPairs && (anySuits || allHonours || oneSuit);
    }

    bool IsWinningShape(const TileCounts& counts, int meldCount, bool anySuits) {
        if (meldCount < 0 || meldCount > kSetsInHand) {
            return false;
        }
        if (meldCount == 0 && (IsThirteenOrphans(counts) || IsSevenPairs(counts, anySuits))) {
            return true;
        }
        return TotalTiles(counts) == kWinningHandTiles - meldCount * kTilesPerSet && Shanten(counts, meldCount) == kShantenComplete;
    }

    Vector<Tile> WinningTiles(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, bool anySuits) {
        Vector<Tile> tiles;
        VisitWinningKinds(counts, meldCount, meldTiles, anySuits, [&](Tile tile) {
            tiles.push_back(tile);
            return false;
        });
        return tiles;
    }

    bool IsWaiting(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, bool anySuits) {
        return VisitWinningKinds(counts, meldCount, meldTiles, anySuits, [](Tile) { return true; });
    }

    bool WaitsOnAny(const TileCounts& counts, int meldCount, const TileCounts& meldTiles, const TileCounts& kinds, bool anySuits) {
        return VisitWinningKinds(counts, meldCount, meldTiles, anySuits, [&kinds](Tile tile) { return kinds[tile.Id()] > 0; });
    }

    bool IsFuriten(const PlayerHand& hand, bool anySuits, Tile drawn) {
        TileCounts held = CountTiles(hand.concealed);
        if (drawn.IsPlayable() && held[drawn.Id()] > 0) {
            --held[drawn.Id()];
        }
        return hand.passedWin || WaitsOnAny(held, static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds), hand.discardedKinds, anySuits);
    }

    bool KongKeepsWait(const TileCounts& held, Tile drawn, int meldCount, const TileCounts& meldTiles, bool anySuits) {
        const Vector<Tile> waits = WinningTiles(held, meldCount, meldTiles, anySuits);
        if (waits.empty() || eastl::find(waits.begin(), waits.end(), drawn.Plain()) != waits.end()) {
            return false;
        }
        const ShapeSet pung{MeldKind::Pung, drawn.Plain()};
        TileCounts probe = held;
        for (const Tile wait : waits) {
            ++probe[wait.Id()];
            const Vector<Decomposition> splits = Decompose(probe, kSetsInHand - meldCount);
            --probe[wait.Id()];
            for (const Decomposition& split : splits) {
                if (eastl::find(split.sets.begin(), split.sets.end(), pung) == split.sets.end()) {
                    return false;
                }
            }
        }
        return true;
    }

    Vector<Tile> WinningTiles(const PlayerHand& hand, bool anySuits) {
        return WinningTiles(CountTiles(hand.concealed), static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds), anySuits);
    }

}  // namespace BECore::Mahjong
