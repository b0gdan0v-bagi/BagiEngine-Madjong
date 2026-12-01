#include "Shanten.h"

#include <Mahjong/Game/ShantenTable.h>

namespace BECore::Mahjong {

    namespace {

        int ClampMeldCount(int meldCount) noexcept {
            return meldCount < 0 ? 0 : (meldCount > kSetsInHand ? kSetsInHand : meldCount);
        }

    }  // namespace

    int Shanten(const TileCounts& counts, int meldCount) {
        const ShantenTables& tables = ShantenTables::Get();
        const int needed = kSetsInHand - ClampMeldCount(meldCount);
        Array<ShantenTables::ProfileId, kShantenGroupCount> groups{};
        for (int group = 0; group < kShantenGroupCount; ++group) {
            uint32_t index = 0;
            for (int place = 0; place < KindsInGroup(group); ++place) {
                const uint8_t count = counts[group * kRanksPerSuit + place];
                if (count > kCopiesPerTile) {
                    return tables.NumberOfOverFull(counts, needed);
                }
                index += count * kShantenIndexWeights[place];
            }
            groups[group] = tables.IdOf(group, index);
        }
        return tables.Number(tables.Combine(tables.Combine(groups[0], groups[1]), tables.Combine(groups[2], groups[3])), needed);
    }

    Vector<Tile> ImprovingTiles(const TileCounts& counts, int meldCount) {
        const FixedVector<Tile, kKindCount> improving = FixedImprovingTiles(counts, meldCount);
        return Vector<Tile>(improving.begin(), improving.end());
    }

    FixedVector<Tile, kKindCount> FixedImprovingTiles(const TileCounts& counts, int meldCount) {
        return ImprovingTilesBy(counts, [meldCount](const TileCounts& hand) { return Shanten(hand, meldCount); });
    }

}  // namespace BECore::Mahjong
