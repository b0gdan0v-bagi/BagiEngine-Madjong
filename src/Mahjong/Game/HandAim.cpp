#include "HandAim.h"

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

        constexpr KindMask kEveryKind = (KindMask{1} << kKindCount) - 1;

        /// The kinds `holds` is true of.
        constexpr KindMask MaskOfKinds(bool (*holds)(Tile)) noexcept {
            KindMask mask = 0;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                mask |= holds(Tile{id}) ? BitOf(id) : 0;
            }
            return mask;
        }

        constexpr KindMask kHonourKinds = MaskOfKinds([](Tile tile) { return tile.IsHonour(); });
        constexpr KindMask kSimpleKinds = MaskOfKinds([](Tile tile) { return tile.IsSimple(); });

        /// The tiles of one suit.
        constexpr KindMask SuitKinds(uint8_t suitIndex) noexcept {
            return ((KindMask{1} << kRanksPerSuit) - 1) << (suitIndex * kRanksPerSuit);
        }

        /// One way of an open hand to a yaku: the tiles of the hand it can use and the sets it still has to make of them.
        struct Route {
            TileCounts kept{};
            /// The kinds that the route can use at all.
            KindMask allowed = kEveryKind;
            /// The melds, a set the route keeps in the hand counted as one.
            int meldCount = 0;
            /// 1 while the set kept is a pair: its third copy has to come.
            int extra = 0;
            /// That pair's tile; invalid with none.
            Tile pair;
        };

        /// The distance of `route` when the shanten of its kept tiles is `shanten` and they are `total`: a route that leaves tiles out
        /// holds too few for `Shanten`, which counts on a spare tile to start each set from, so the tiles short are a floor.
        int RouteDistance(const Route& route, int shanten, int total) noexcept {
            const int tilesShort = (kSetsInHand - route.meldCount) * kTilesPerSet + kTilesInPair - 1 - total;
            return eastl::max(shanten, tilesShort) + route.extra;
        }

        int RouteDistance(const Route& route) {
            return RouteDistance(route, Shanten(route.kept, route.meldCount), TotalTiles(route.kept));
        }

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

    template <typename TVisit>
    void HandAim::VisitRoutes(const TileCounts& counts, int meldCount, TVisit&& visit) const {
        const auto restricted = [&](KindMask allowed) {
            Route route{.allowed = allowed, .meldCount = meldCount};
            for (uint8_t id = 0; id < kKindCount; ++id) {
                route.kept[id] = (allowed & BitOf(id)) != 0 ? counts[id] : 0;
            }
            visit(route);
        };
        // A laid value set is the yaku: every other route is this one with tiles left out.
        if (_valueMeld) {
            restricted(kEveryKind);
            return;
        }
        for (uint8_t id = 0; id < kKindCount; ++id) {
            const bool triplet = counts[id] >= kTilesPerSet;
            const bool pair = counts[id] == kTilesInPair && _unseenValues.Contains(Tile{id});
            if (!_values.Contains(Tile{id}) || !(triplet || pair)) {
                continue;
            }
            Route route{.kept = counts, .meldCount = meldCount + 1, .extra = pair ? 1 : 0, .pair = pair ? Tile{id} : Tile{}};
            route.kept[id] = static_cast<uint8_t>(route.kept[id] - (pair ? kTilesInPair : kTilesPerSet));
            visit(route);
        }
        if (_simpleMelds) {
            restricted(kSimpleKinds);
        }
        for (uint8_t suit = 0; suit < kSuitCount; ++suit) {
            if ((_meldSuits & ~(1U << suit)) == 0) {
                restricted(SuitKinds(suit) | kHonourKinds);
            }
        }
    }

    HandAim::HandAim(const TableView& view, const LevelProfile& profile) noexcept : _yaku(Mahjong::PlaysForYaku(view, profile)) {
        if (!_yaku) {
            return;
        }
        // A shape that is off as a limit hand, or pairs of mixed suits that the rules refuse, would not give the hand a yaku.
        _sevenPairs = view.rules.sevenPairsAnySuits;
        _thirteenOrphans = view.rules.limitHands.thirteenOrphans;
        _values = ValueTilesOf(view.rules, view.seatWind, view.roundWind);
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (_values.Contains(Tile{id}) && view.visible[id] < kCopiesPerTile) {
                _unseenValues.Add(Tile{id});
            }
        }
        for (const Meld& meld : view.own.melds) {
            Lay(meld);
        }
    }

    void HandAim::Lay(const Meld& meld) noexcept {
        const Tile first = meld.first;
        const bool chow = meld.kind == MeldKind::Chow;
        _open = _open || !meld.concealed;
        _valueMeld = _valueMeld || (!chow && _values.Contains(first));
        _simpleMelds = _simpleMelds && first.IsSimple() && (!chow || MeldTileAt(meld, kTilesPerSet - 1).IsSimple());
        if (first.IsSuit()) {
            _meldSuits = static_cast<uint8_t>(_meldSuits | (1U << (static_cast<int>(first.Suit()) - 1)));
        }
    }

    HandAim HandAim::With(const Meld& meld) const noexcept {
        HandAim laid = *this;
        if (_yaku) {
            laid.Lay(meld);
        }
        return laid;
    }

    int HandAim::Distance(const TileCounts& counts, int meldCount) const {
        if (_yaku && _open) {
            int least = kNoRouteDistance;
            VisitRoutes(counts, meldCount, [&least](const Route& route) { least = eastl::min(least, RouteDistance(route)); });
            return least;
        }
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
        if (_yaku && _open) {
            const int least = Distance(counts, meldCount);
            if (least <= kShantenComplete || least >= kNoRouteDistance) {
                return {};
            }
            KindMask mask = 0;
            VisitRoutes(counts, meldCount, [&mask, least](const Route& route) {
                if (RouteDistance(route) != least) {
                    return;
                }
                const ShantenHand held(route.kept, route.meldCount);
                const int total = TotalTiles(route.kept);
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    if ((route.allowed & BitOf(id)) != 0 && RouteDistance(route, held.ShantenWith(id), total + 1) < least) {
                        mask |= BitOf(id);
                    }
                }
                // The third copy of the pair kept makes the set.
                if (route.pair.IsValid()) {
                    mask |= BitOf(route.pair.Id());
                }
            });
            return KindsOf(mask);
        }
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
