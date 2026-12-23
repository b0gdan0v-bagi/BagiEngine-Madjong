#include "FixedWall.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/TileSet.h>

namespace BECore::Mahjong {

    namespace {

        /// Collects the problems and the count of every face still unused.
        class SetCounter {
        public:
            SetCounter(bool flowers, bool redFives, Vector<FixedDealProblem>& problems) : _flowers(flowers), _redFives(redFives), _problems(problems) {
                for (const Tile tile : BuildTileSet(flowers, redFives)) {
                    ++Count(tile);
                }
            }

            void Take(Tile tile, const String& member) {
                int& left = Count(tile);
                if (--left < 0) {
                    _problems.push_back({member, Format("uses more copies of {} than the set has{}", ToString(tile), WhyNone(tile))});
                    left = 0;
                }
            }

            /// The unused tiles in the order of the set: per id the plain copies, then the red one.
            [[nodiscard]] Vector<Tile> Unused() const {
                Vector<Tile> unused;
                for (uint8_t id = 0; id < kTileIdCount; ++id) {
                    const Tile tile{id};
                    unused.insert(unused.end(), static_cast<size_t>(_left[id]), tile);
                    if (tile.Rank() == Tile::kRedRank) {
                        unused.insert(unused.end(), static_cast<size_t>(_redLeft[SuitIndex(tile)]), Tile::RedFive(tile.Suit()));
                    }
                }
                return unused;
            }

        private:
            [[nodiscard]] static size_t SuitIndex(Tile tile) noexcept {
                return static_cast<size_t>(tile.Suit()) - 1;
            }
            [[nodiscard]] int& Count(Tile tile) noexcept {
                return tile.IsRed() ? _redLeft[SuitIndex(tile)] : _left[tile.Id()];
            }
            /// Why the set has no `tile` at all; empty when it has some.
            [[nodiscard]] StringView WhyNone(Tile tile) const noexcept {
                if (tile.IsBonus() && !_flowers) {
                    return " (the set has no bonus tiles: flowers is off)";
                }
                return tile.IsRed() && !_redFives ? " (the set has no red fives: redFives is off)" : "";
            }

            bool _flowers;
            bool _redFives;
            Vector<FixedDealProblem>& _problems;
            Array<int, kTileIdCount> _left{};
            Array<int, kSuitCount> _redLeft{};
        };

        /// The playable tiles of a list; an invalid tile is a problem and is left out.
        Vector<Tile> ValidTiles(const Vector<Tile>& tiles, const String& member, Vector<FixedDealProblem>& problems) {
            Vector<Tile> valid;
            valid.reserve(tiles.size());
            for (size_t i = 0; i < tiles.size(); ++i) {
                if (tiles[i].IsValid()) {
                    valid.push_back(tiles[i]);
                } else {
                    problems.push_back({member, Format("tile {} is not a tile", i)});
                }
            }
            return valid;
        }

        String HandMember(Seat seat) {
            return Format("hands[{}]", seat);
        }

        /// The indicators of `member` the wall takes: none under a shape without them, at most `kMostDoraIndicators`.
        Vector<Tile> Indicators(const Vector<Tile>& tiles, const String& member, WallShape shape, Vector<FixedDealProblem>& problems) {
            if (!tiles.empty() && shape != kDoraWallShape) {
                problems.push_back({member, "the wall of these rules has no indicators"});
                return {};
            }
            Vector<Tile> valid = ValidTiles(tiles, member, problems);
            if (valid.size() > kMostDoraIndicators) {
                problems.push_back({member, Format("at most {} indicators, has {}", kMostDoraIndicators, valid.size())});
                valid.resize(kMostDoraIndicators);
            }
            return valid;
        }

    }  // namespace

    FixedWallBuild BuildFixedWall(const FixedDeal& deal, bool flowers, WallShape shape, bool redFives) {
        FixedWallBuild build;
        Vector<FixedDealProblem>& problems = build.problems;

        Seat east = deal.east;
        if (!IsSeat(east)) {
            problems.push_back({"east", Format("{} is not a seat", east)});
            east = 0;
        }

        SetCounter set(flowers, redFives, problems);
        Array<Vector<Tile>, kSeatCount> hands;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const String member = HandMember(seat);
            if (deal.hands[seat].size() != static_cast<size_t>(kDealtTiles)) {
                problems.push_back({member, Format("needs {} tiles, has {}", kDealtTiles, deal.hands[seat].size())});
            }
            hands[seat] = ValidTiles(deal.hands[seat], member, problems);
            for (const Tile tile : hands[seat]) {
                set.Take(tile, member);
            }
        }
        const Vector<Tile> live = ValidTiles(deal.live, "live", problems);
        const Vector<Tile> loose = ValidTiles(deal.loose, "loose", problems);
        const Vector<Tile> dora = Indicators(deal.dora, "dora", shape, problems);
        const Vector<Tile> ura = Indicators(deal.ura, "ura", shape, problems);
        for (const Tile tile : dora) {
            set.Take(tile, "dora");
        }
        for (const Tile tile : ura) {
            set.Take(tile, "ura");
        }
        for (const Tile tile : live) {
            set.Take(tile, "live");
        }
        for (const Tile tile : loose) {
            set.Take(tile, "loose");
        }

        // Unused tiles in the order of the set: the front pads, the last ones are the dead wall.
        Vector<Tile> pool = set.Unused();
        size_t nextPad = 0;
        bool padRanOut = false;
        const auto pad = [&pool, &nextPad, &padRanOut, &problems]() {
            if (nextPad >= pool.size()) {
                if (!padRanOut) {
                    problems.push_back({"", "the set has no unused tiles left to pad with"});
                    padRanOut = true;
                }
                return Tile{static_cast<uint8_t>(0)};
            }
            return pool[nextPad++];
        };

        Vector<Tile> order;
        // The reserve; the tiles past its size refill it from the live tail.
        Vector<Tile> refills;
        for (size_t i = 0; i < loose.size(); ++i) {
            if (i < shape.reserve) {
                order.push_back(loose[i]);
            } else {
                refills.push_back(loose[i]);
            }
        }
        while (order.size() < shape.reserve) {
            order.push_back(pad());
        }

        // The deal, in the order DealHands takes the tiles: four at a time from East, three times, then one each.
        const auto dealt = [&](Seat seat, int from, int count) {
            for (int i = from; i < from + count; ++i) {
                const size_t index = static_cast<size_t>(i);
                order.push_back(index < hands[seat].size() ? hands[seat][index] : pad());
            }
        };
        for (int round = 0; round < kDealBlockRounds; ++round) {
            for (int step = 0; step < kSeatCount; ++step) {
                dealt((east + step) % kSeatCount, round * kDealBlock, kDealBlock);
            }
        }
        for (int step = 0; step < kSeatCount; ++step) {
            dealt((east + step) % kSeatCount, kDealBlockRounds * kDealBlock, 1);
        }

        // The live wall after the deal: `live`, padding, and the refills at the very end.
        const size_t ringSize = static_cast<size_t>(RingSize(StacksPerSide(flowers)));
        const size_t dealtSize = order.size();
        const size_t liveNeeded = live.size() + refills.size();
        const size_t liveAvailable = ringSize > dealtSize + shape.dead ? ringSize - dealtSize - shape.dead : 0;
        size_t liveWanted = liveAvailable;
        if (deal.liveAfterDeal.has_value()) {
            const int cut = *deal.liveAfterDeal;
            if (cut < 0 || static_cast<size_t>(cut) < liveNeeded || static_cast<size_t>(cut) > liveAvailable) {
                problems.push_back(
                    {"liveAfterDeal", Format("{} is outside {}..{} (`live` and the refills at least, the ring after the deal and the dead wall at most)", cut, liveNeeded, liveAvailable)});
                const size_t cutSize = cut < 0 ? 0 : static_cast<size_t>(cut);
                liveWanted = eastl::max(liveNeeded, eastl::min(cutSize, liveAvailable));
            } else {
                liveWanted = static_cast<size_t>(cut);
            }
        } else if (liveWanted < liveNeeded) {
            problems.push_back({"live", "`live` and the refills do not fit the live wall"});
        }
        for (const Tile tile : live) {
            order.push_back(tile);
        }
        const size_t padTo = dealtSize + eastl::max(liveWanted, liveNeeded) - refills.size();
        while (order.size() < padTo) {
            order.push_back(pad());
        }
        for (auto it = refills.rbegin(); it != refills.rend(); ++it) {
            order.push_back(*it);
        }

        const size_t unnamed = shape.dead - dora.size() - ura.size();
        if (pool.size() - nextPad < unnamed) {
            problems.push_back({"", "the set has too few unused tiles for the dead wall"});
        }
        Vector<Tile> dead(shape.dead);
        const auto place = [&dead](const Vector<Tile>& tiles, size_t at) { eastl::copy(tiles.begin(), tiles.end(), dead.begin() + at); };
        place(dora, 0);
        place(ura, kMostDoraIndicators);
        size_t nextDead = pool.size() >= unnamed ? pool.size() - unnamed : 0;
        for (Tile& tile : dead) {
            if (!tile.IsValid() && nextDead < pool.size()) {
                tile = pool[nextDead++];
            }
        }
        for (const Tile tile : dead) {
            if (tile.IsValid()) {
                order.push_back(tile);
            }
        }
        build.wall = Wall::FromOrder(eastl::move(order), shape);
        return build;
    }

    std::expected<Wall, String> TryBuildFixedWall(const FixedDeal& deal, bool flowers, WallShape shape, bool redFives) {
        FixedWallBuild build = BuildFixedWall(deal, flowers, shape, redFives);
        if (!build.problems.empty()) {
            const FixedDealProblem& first = build.problems.front();
            return std::unexpected(first.member.empty() ? Format("deal: {}", first.what) : Format("deal.{}: {}", first.member, first.what));
        }
        return eastl::move(build.wall);
    }

}  // namespace BECore::Mahjong
