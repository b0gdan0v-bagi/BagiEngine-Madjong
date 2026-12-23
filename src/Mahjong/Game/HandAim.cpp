#include "HandAim.h"

#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        /// Above every distance a shape can have, so a shape that is not measured never is the least.
        constexpr int kNoShape = kWinningHandTiles;

        /// One bit per `Tile::Id()`.
        using KindMask = uint64_t;
        static_assert(kKindCount <= 64);

        constexpr KindMask BitOf(uint8_t id) noexcept {
            return KindMask{1} << id;
        }

        /// What a hand with no meld holds towards the two shapes without sets.
        struct LooseShapes {
            int kinds = 0;
            int pairs = 0;
            int orphanKinds = 0;
            bool orphanPair = false;

            explicit LooseShapes(const TileCounts& counts) noexcept {
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    if (counts[id] == 0) {
                        continue;
                    }
                    ++kinds;
                    pairs += counts[id] > 1 ? 1 : 0;
                    if (!Tile{id}.IsSimple()) {
                        ++orphanKinds;
                        orphanPair = orphanPair || counts[id] > 1;
                    }
                }
            }

            /// Seven pairs are seven different kinds, so a hand with fewer kinds also has to find the missing ones.
            [[nodiscard]] int SevenPairs() const noexcept {
                return kPairsInSevenPairs - 1 - pairs + eastl::max(0, kPairsInSevenPairs - kinds);
            }

            [[nodiscard]] int Orphans() const noexcept {
                return kOrphanKinds - orphanKinds - (orphanPair ? 1 : 0);
            }
        };

        /// The kinds of `mask`, in the order of the tile ids.
        FixedVector<Tile, kKindCount> KindsOf(KindMask mask) noexcept {
            FixedVector<Tile, kKindCount> kinds;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if ((mask & BitOf(id)) != 0) {
                    kinds.push_back(Tile{id});
                }
            }
            return kinds;
        }

    }  // namespace

    bool PlaysForYaku(const TableView& view, const LevelProfile& profile) noexcept {
        return profile.yakuPlay && view.rules.lockedCalling && AsksMinimum(view.rules);
    }

    HandAim::HandAim(const TableView& view, const LevelProfile& profile) noexcept : _yaku(Mahjong::PlaysForYaku(view, profile)) {
        if (!_yaku) {
            return;
        }
        // A shape that is off as a limit hand, or pairs of mixed suits that the rules refuse, would not give the hand a yaku.
        _sevenPairs = view.rules.sevenPairsAnySuits;
        _thirteenOrphans = view.rules.limitHands.thirteenOrphans;
    }

    int HandAim::Distance(const TileCounts& counts, int meldCount) const {
        const int sets = Shanten(counts, meldCount);
        if (!_yaku || meldCount != 0) {
            return sets;
        }
        const LooseShapes shapes(counts);
        return eastl::min({sets, _sevenPairs ? shapes.SevenPairs() : kNoShape, _thirteenOrphans ? shapes.Orphans() : kNoShape});
    }

    int HandAim::DistanceWithout(const ShantenHand& held, TileCounts& counts, int meldCount, uint8_t id) const {
        if (!_yaku) {
            return held.ShantenWithout(id);
        }
        --counts[id];
        const int distance = Distance(counts, meldCount);
        ++counts[id];
        return distance;
    }

    FixedVector<Tile, kKindCount> HandAim::Improving(const TileCounts& counts, int meldCount) const {
        if (!_yaku || meldCount != 0) {
            return FixedImprovingTiles(counts, meldCount);
        }
        const int least = Distance(counts, meldCount);
        if (least <= kShantenComplete) {
            return {};
        }
        const LooseShapes shapes(counts);
        KindMask mask = 0;
        if (Shanten(counts, meldCount) == least) {
            for (const Tile tile : FixedImprovingTiles(counts, meldCount)) {
                mask |= BitOf(tile.Id());
            }
        }
        const bool pairs = _sevenPairs && shapes.SevenPairs() == least;
        const bool orphans = _thirteenOrphans && shapes.Orphans() == least;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            const bool pairsGain = pairs && (counts[id] == 1 || (counts[id] == 0 && shapes.kinds < kPairsInSevenPairs));
            const bool orphansGain = orphans && !Tile{id}.IsSimple() && (counts[id] == 0 || (counts[id] == 1 && !shapes.orphanPair));
            if (pairsGain || orphansGain) {
                mask |= BitOf(id);
            }
        }
        return KindsOf(mask);
    }

}  // namespace BECore::Mahjong
