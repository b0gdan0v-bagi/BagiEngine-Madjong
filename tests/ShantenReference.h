#pragma once

#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/Shanten.h>
#include <Mahjong/Game/Tile.h>

/**
 * What the shanten tests share: the reference, a depth-first search over the readings of a hand that the shipped `Shanten` has to
 * agree with, and the seeded hands both are asked about. Header only.
 */
namespace BECore::Mahjong::Tests {

    namespace ShantenReference {

        /// The roles the lowest tile of the search can play, in the order they are tried. The copies of one kind take roles in
        /// non-decreasing order, so two orders of the same roles are not walked twice.
        CORE_ENUM(Role, uint8_t, Pung, Chow, Pair, PartialPair, PartialNeighbour, PartialGap, Isolated)

        constexpr int kMostSetsNeeded = kSetsInHand;
        constexpr int kNeighbourRanks = 1;
        /// A set lowers the number by two steps with three tiles: the most a tile can do is 2/3 of a step.
        constexpr int kStepsPerSet = 2;

        /// The search over the readings of `held` into sets, partial sets and a pair, on its own copy of the counts.
        class Searcher {
        public:
            Searcher(const TileCounts& counts, int needed) : _needed(needed) {
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    _held[id] = static_cast<int8_t>(counts[id]);
                    _remaining += _held[id];
                }
            }

            int Run() {
                Walk(0, Role::Pung, 0, 0, 0);
                return _best;
            }

        private:
            [[nodiscard]] bool Done() const noexcept {
                return _best <= kShantenComplete;
            }

            /// The lowest kind that is still held, from `id` on (kKindCount when none); the role restarts when the kind changes.
            [[nodiscard]] int NextKind(int id, Role& role) const noexcept {
                while (id < kKindCount && _held[id] == 0) {
                    ++id;
                    role = Role::Pung;
                }
                return id;
            }

            [[nodiscard]] bool CanStartChow(int id, int span) const noexcept {
                const Tile tile{static_cast<uint8_t>(id)};
                return tile.IsSuit() && tile.Rank() + span <= kRanksPerSuit;
            }

            /// The number the reading so far stands at if no tile that is left helped any more.
            [[nodiscard]] int ValueNow(int sets, int partials, int pair) const noexcept {
                const int usefulPartials = partials < _needed - sets ? partials : _needed - sets;
                return 2 * _needed - 2 * sets - usefulPartials - pair;
            }

            void Walk(int id, Role role, int sets, int partials, int pair) {
                // A tile that is left lowers the number by at most 2/3 of a step (a set takes 3 tiles for 2 steps), so a reading that
                // cannot get below the best even then is not walked on.
                if (Done() || ValueNow(sets, partials, pair) - (kStepsPerSet * _remaining) / kTilesPerSet >= _best) {
                    return;
                }
                id = NextKind(id, role);
                if (id == kKindCount) {
                    // A set found after the partial sets can leave more of them than the hand has room for: only the room counts.
                    // No `min` with `_best`: the cut above guarantees `ValueNow < _best` here (nothing is left to lower it).
                    _best = ValueNow(sets, partials, pair);
                    return;
                }
                const int blocks = sets + partials;
                const int8_t copies = _held[id];

                if (role <= Role::Pung && copies >= kTilesPerSet && sets < _needed) {
                    TakeSame(id, kTilesPerSet, -1);
                    Walk(id, Role::Pung, sets + 1, partials, pair);
                    TakeSame(id, kTilesPerSet, 1);
                }
                const bool chowFits = CanStartChow(id, kTilesPerSet - 1) && _held[id + 1] > 0 && _held[id + kChowReachRanks] > 0;
                if (role <= Role::Chow && sets < _needed && chowFits) {
                    TakeChow(id, -1);
                    Walk(id, Role::Chow, sets + 1, partials, pair);
                    TakeChow(id, 1);
                }
                if (role <= Role::Pair && pair == 0 && copies >= kTilesInPair) {
                    TakeSame(id, kTilesInPair, -1);
                    Walk(id, Role::Pair, sets, partials, 1);
                    TakeSame(id, kTilesInPair, 1);
                }
                if (blocks < _needed) {
                    WalkPartials(id, role, sets, partials, pair);
                }
                if (role <= Role::Isolated) {
                    TakeSame(id, 1, -1);
                    Walk(id, Role::Isolated, sets, partials, pair);
                    TakeSame(id, 1, 1);
                }
            }

            /// The branches that take a partial set; the caller has checked that one more block is wanted.
            void WalkPartials(int id, Role role, int sets, int partials, int pair) {
                if (role <= Role::PartialPair && _held[id] >= kTilesInPair) {
                    TakeSame(id, kTilesInPair, -1);
                    Walk(id, Role::PartialPair, sets, partials + 1, pair);
                    TakeSame(id, kTilesInPair, 1);
                }
                if (role <= Role::PartialNeighbour && CanStartChow(id, kNeighbourRanks) && _held[id + kNeighbourRanks] > 0) {
                    TakePartial(id, kNeighbourRanks, -1);
                    Walk(id, Role::PartialNeighbour, sets, partials + 1, pair);
                    TakePartial(id, kNeighbourRanks, 1);
                }
                if (role <= Role::PartialGap && CanStartChow(id, kChowReachRanks) && _held[id + kChowReachRanks] > 0) {
                    TakePartial(id, kChowReachRanks, -1);
                    Walk(id, Role::PartialGap, sets, partials + 1, pair);
                    TakePartial(id, kChowReachRanks, 1);
                }
            }

            void TakeSame(int id, int count, int delta) noexcept {
                _held[id] = static_cast<int8_t>(_held[id] + count * delta);
                _remaining += count * delta;
            }

            void TakeChow(int id, int delta) noexcept {
                for (int step = 0; step < kTilesPerSet; ++step) {
                    TakeSame(id + step, 1, delta);
                }
            }

            void TakePartial(int id, int distance, int delta) noexcept {
                TakeSame(id, 1, delta);
                TakeSame(id + distance, 1, delta);
            }

            Array<int8_t, kKindCount> _held{};
            /// The tiles of `_held` taken together: the tiles no role has been given yet.
            int _remaining = 0;
            int _needed = 0;
            int _best = 2 * kMostSetsNeeded;
        };

        /// The number of `Shanten` by the search; `counts` and `meldCount` are read as `Shanten` reads them.
        inline int Shanten(const TileCounts& counts, int meldCount) {
            const int needed = kSetsInHand - (meldCount < 0 ? 0 : (meldCount > kSetsInHand ? kSetsInHand : meldCount));
            return Searcher(counts, needed).Run();
        }

    }  // namespace ShantenReference

    /// One tile in this many of a crowded hand is of any kind.
    inline constexpr uint32_t kStrangerOneIn = 6;

    /// How `FillRandom` picks the kinds.
    CORE_ENUM(Spread, uint8_t, AnyKind, MostlyOneSuit, OneSuit)

    /// The four kinds of hand `HandMaker::Make` draws: the three spreads, and sets with a pair and a few swaps.
    CORE_ENUM(HandStyle, uint8_t, Random, MostlyOneSuit, OneSuit, NearComplete)

    /// Seeded hands of a given size: random, near-complete, mostly one suit or one suit (the hands where the search has the most
    /// readings to walk).
    class HandMaker {
    public:
        explicit HandMaker(uint32_t seed) : _rng(seed) {}

        /// A hand of `size` concealed tiles; never more than four of a kind.
        TileCounts Make(int size) {
            TileCounts counts{};
            const auto style = static_cast<HandStyle>(_rng.Below(static_cast<uint32_t>(EnumUtils<HandStyle>::Values().size())));
            if (style == HandStyle::Random) {
                FillRandom(counts, size, Spread::AnyKind);
            } else if (style == HandStyle::MostlyOneSuit) {
                FillRandom(counts, size, Spread::MostlyOneSuit);
            } else if (style == HandStyle::OneSuit) {
                FillRandom(counts, size, Spread::OneSuit);
            } else {
                FillNearComplete(counts, size);
            }
            return counts;
        }

    private:
        /// Tiles of any kind, or mostly of one suit with a few strangers, or of one suit alone: chows and partial sets are likely.
        void FillRandom(TileCounts& counts, int size, Spread spread) {
            const uint8_t suitBase = static_cast<uint8_t>(_rng.Below(kSuitCount) * kRanksPerSuit);
            int placed = 0;
            while (placed < size) {
                const bool stranger = spread == Spread::AnyKind || (spread == Spread::MostlyOneSuit && _rng.Below(kStrangerOneIn) == 0);
                const uint8_t id = stranger ? RandomKind() : static_cast<uint8_t>(suitBase + _rng.Below(kRanksPerSuit));
                placed += Add(counts, id, 1) ? 1 : 0;
            }
        }

        /// Sets and a pair of random kinds, then a few tiles swapped for random ones: many of them are complete or waiting.
        void FillNearComplete(TileCounts& counts, int size) {
            const int sets = (size - kTilesInPair) / kTilesPerSet + 1;
            int placed = 0;
            for (int i = 0; i < sets && placed + kTilesPerSet <= size; ++i) {
                placed += AddSet(counts);
            }
            if (placed + kTilesInPair <= size && Add(counts, RandomKind(), kTilesInPair)) {
                placed += kTilesInPair;
            }
            while (placed < size) {
                placed += Add(counts, RandomKind(), 1) ? 1 : 0;
            }
            const int swaps = static_cast<int>(_rng.Below(3));
            for (int i = 0; i < swaps; ++i) {
                Swap(counts);
            }
        }

        int AddSet(TileCounts& counts) {
            const uint8_t id = RandomKind();
            const Tile tile{id};
            if (_rng.Below(3) == 0 || !tile.IsSuit() || tile.Rank() > kLastChowStartRank) {
                return Add(counts, id, kTilesPerSet) ? kTilesPerSet : 0;
            }
            if (counts[id] < kCopiesPerTile && counts[id + 1] < kCopiesPerTile && counts[id + 2] < kCopiesPerTile) {
                ++counts[id];
                ++counts[id + 1];
                ++counts[id + 2];
                return kTilesPerSet;
            }
            return 0;
        }

        bool Add(TileCounts& counts, uint8_t id, int copies) {
            if (counts[id] + copies > kCopiesPerTile) {
                return false;
            }
            counts[id] = static_cast<uint8_t>(counts[id] + copies);
            return true;
        }

        /// Replaces one held tile by a random other kind (nothing happens when the new kind is full).
        void Swap(TileCounts& counts) {
            const uint8_t out = RandomKind();
            const uint8_t in = RandomKind();
            if (counts[out] > 0 && counts[in] < kCopiesPerTile) {
                --counts[out];
                ++counts[in];
            }
        }

        uint8_t RandomKind() {
            return static_cast<uint8_t>(_rng.Below(kKindCount));
        }

        MahjongRng _rng;
    };

    /// The concealed tiles of a hand with `meldCount` melds: `3n + 1` (waiting at best) or `3n + 2` (can be complete).
    inline int HandSize(int meldCount, bool extraTile) {
        return kWinningHandTiles - 1 - meldCount * kTilesPerSet + (extraTile ? 1 : 0);
    }

}  // namespace BECore::Mahjong::Tests
