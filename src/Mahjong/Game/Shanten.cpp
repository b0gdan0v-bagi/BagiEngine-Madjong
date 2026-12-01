#include "Shanten.h"

namespace BECore::Mahjong {

    namespace {

        int ClampMeldCount(int meldCount) noexcept {
            return meldCount < 0 ? 0 : (meldCount > kSetsInHand ? kSetsInHand : meldCount);
        }

    }  // namespace

    ShantenHand::ShantenHand(const TileCounts& counts, int meldCount) : _tables(ShantenTables::Get()), _counts(counts), _needed(kSetsInHand - ClampMeldCount(meldCount)) {
        for (int group = 0; group < kShantenGroupCount; ++group) {
            uint32_t index = 0;
            for (int place = 0; place < KindsInGroup(group); ++place) {
                const uint8_t count = counts[group * kRanksPerSuit + place];
                if (count > kCopiesPerTile) {
                    _overFull = true;
                    return;
                }
                index += count * kShantenIndexWeights[place];
            }
            _indices[group] = index;
            _groups[group] = _tables.IdOf(group, index);
        }
        const ShantenTables::ProfileId firstTwo = _tables.Combine(_groups[0], _groups[1]);
        const ShantenTables::ProfileId lastTwo = _tables.Combine(_groups[2], _groups[3]);
        _others = {_tables.Combine(_groups[1], lastTwo), _tables.Combine(_groups[0], lastTwo), _tables.Combine(firstTwo, _groups[3]), _tables.Combine(firstTwo, _groups[2])};
    }

    int ShantenHand::NumberOfChanged(uint8_t id, int delta) const {
        TileCounts changed = _counts;
        changed[id] = static_cast<uint8_t>(changed[id] + delta);
        return _tables.NumberOfOverFull(changed, _needed);
    }

    int Shanten(const TileCounts& counts, int meldCount) {
        return ShantenHand(counts, meldCount).Shanten();
    }

    Vector<Tile> ImprovingTiles(const TileCounts& counts, int meldCount) {
        const FixedVector<Tile, kKindCount> improving = FixedImprovingTiles(counts, meldCount);
        return Vector<Tile>(improving.begin(), improving.end());
    }

    FixedVector<Tile, kKindCount> FixedImprovingTiles(const TileCounts& counts, int meldCount) {
        FixedVector<Tile, kKindCount> improving;
        const ShantenHand hand(counts, meldCount);
        const int current = hand.Shanten();
        if (current <= kShantenComplete) {
            return improving;
        }
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (HasTileNearby(counts, id) && hand.ShantenWith(id) < current) {
                improving.push_back(Tile{id});
            }
        }
        return improving;
    }

}  // namespace BECore::Mahjong
