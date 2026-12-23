#include "Wall.h"

#include <Mahjong/Game/TileSet.h>

namespace BECore::Mahjong {

    Wall Wall::FromOrder(Vector<Tile> order, WallShape shape) {
        Wall wall;
        const size_t loose = eastl::min(shape.reserve, order.size());
        const size_t dead = eastl::min(shape.dead, order.size() - loose);
        const size_t liveEnd = order.size() - dead;
        wall._loose.assign(order.begin(), order.begin() + loose);
        wall._dead.assign(order.begin() + liveEnd, order.end());
        wall._live.assign(order.begin() + loose, order.begin() + liveEnd);
        wall._liveBegin = 0;
        wall._liveEnd = wall._live.size();
        return wall;
    }

    Wall Wall::FromParts(Vector<Tile> loose, Vector<Tile> live, Vector<Tile> dead) {
        Wall wall;
        wall._loose = eastl::move(loose);
        wall._live = eastl::move(live);
        wall._dead = eastl::move(dead);
        wall._liveBegin = 0;
        wall._liveEnd = wall._live.size();
        return wall;
    }

    Optional<Tile> Wall::Draw() {
        if (LiveCount() == 0) {
            return std::nullopt;
        }
        return _live[_liveBegin++];
    }

    Optional<Tile> Wall::DrawLoose() {
        if (_loose.empty()) {
            return std::nullopt;
        }
        const Tile tile = _loose.front();
        _loose.erase(_loose.begin());
        if (LiveCount() > 0) {
            _loose.push_back(_live[--_liveEnd]);
        }
        return tile;
    }

    Wall MakeWall(MahjongRng& rng, const MahjongSettings& settings, Seat east) {
        Vector<Tile> ring = BuildTileSet(settings.flowers, settings.rules.redFives);
        rng.Shuffle(ring);

        WallBreak wallBreak;
        wallBreak.eastDice = rng.Roll2d6();
        wallBreak.ownerDice = rng.Roll2d6();
        wallBreak.seat = (east + BreakSide(wallBreak.eastDice)) % kSeatCount;
        wallBreak.index = BreakIndex(wallBreak.eastDice, wallBreak.ownerDice, StacksPerSide(settings.flowers));

        eastl::rotate(ring.begin(), ring.begin() + wallBreak.index, ring.end());
        Wall wall = Wall::FromOrder(eastl::move(ring), WallShapeOf(settings.rules));
        wall._break = wallBreak;
        return wall;
    }

}  // namespace BECore::Mahjong
