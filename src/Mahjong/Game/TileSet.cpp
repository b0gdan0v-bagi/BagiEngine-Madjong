#include "TileSet.h"

namespace BECore::Mahjong {

    Vector<Tile> BuildTileSet(bool flowers, bool redFives) {
        Vector<Tile> tiles;
        tiles.reserve(flowers ? kTileSetSizeWithBonus : kTileSetSize);
        for (uint8_t id = 0; id < kKindCount; ++id) {
            for (uint8_t copy = 0; copy < kCopiesPerTile; ++copy) {
                const Tile tile{id};
                const bool red = redFives && copy == kCopiesPerTile - 1 && tile.Rank() == Tile::kRedRank;
                tiles.push_back(red ? Tile::RedFive(tile.Suit()) : tile);
            }
        }
        if (flowers) {
            for (uint8_t id = kFirstFlowerId; id < kTileIdCount; ++id) {
                tiles.push_back(Tile{id});
            }
        }
        return tiles;
    }

}  // namespace BECore::Mahjong
