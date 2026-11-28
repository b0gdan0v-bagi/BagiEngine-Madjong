#include <Common/Require.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>

/**
 * The test helper `FixedWall.h` itself. Pure logic: no engine services.
 */
namespace BECore::Mahjong::Tests {

    using BECore::Tests::Require;

    namespace {

        constexpr size_t kFullWall = 136;
        constexpr size_t kFullWallWithBonus = 144;
        constexpr size_t kDealtTotal = static_cast<size_t>(kDealtTiles) * kSeatCount;

    }  // namespace

    TEST(FixedWallTest, LayoutIsLooseThenTheDealThenLiveThenPaddingThenDead) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.live = "Gd Gd 9m";
        spec.loose = "Nw Nw";
        const Wall wall = MakeFixedWall(spec, false);

        EXPECT_EQ(wall.Remaining(), kFullWall);
        EXPECT_EQ(TileIds(wall.LooseTiles()), TileIds("Nw Nw"));
        EXPECT_EQ(wall.DeadWallSize(), kDeadWallTiles);
        EXPECT_EQ(wall.LiveCount(), kFullWall - kLooseTiles - kDeadWallTiles);

        // The deal takes 52 tiles from the front of the live wall, then `live` follows in order.
        Wall dealing = wall;
        [[maybe_unused]] const auto hands = DealHands(dealing, 0, false);
        const Vector<Tile> after = dealing.LiveTiles();
        ASSERT_GE(after.size(), 3U);
        EXPECT_EQ(TileIds(Vector<Tile>(after.begin(), after.begin() + 3)), TileIds("Gd Gd 9m"));
    }

    TEST(FixedWallTest, TheDealGivesEachSeatItsHandForEveryEast) {
        const FixedWallSpec spec = MakeSampleHandsSpec();
        for (const Seat east : {0, 1, 2, 3}) {
            Wall wall = MakeFixedWall(spec, false, east);
            const Array<PlayerHand, kSeatCount> hands = DealHands(wall, east, false);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                Vector<Tile> expected = ParseTiles(spec.hands[seat]).value();
                std::sort(expected.begin(), expected.end());
                EXPECT_EQ(TileIds(hands[seat].concealed), TileIds(expected)) << "east " << east << " seat " << seat;
            }
        }
    }

    TEST(FixedWallTest, TheWallAndTheHandsAreExactlyTheSet) {
        // Padding never makes a fifth copy: the whole thing is the set, once.
        for (const bool flowers : {false, true}) {
            FixedWallSpec spec = MakeSampleHandsSpec();
            spec.live = "Rd Rd Rd";
            Wall wall = MakeFixedWall(spec, flowers);
            const size_t total = flowers ? kFullWallWithBonus : kFullWall;
            EXPECT_EQ(wall.Remaining(), total);
            const Array<PlayerHand, kSeatCount> hands = DealHands(wall, 0, flowers);
            Vector<int> expected = TileIds(BuildTileSet(flowers));
            std::sort(expected.begin(), expected.end());
            EXPECT_EQ(EveryTileId(hands, wall), expected);
        }
    }

    TEST(FixedWallTest, TheRefillsSitAtTheEndOfTheLiveWallJustBeforeTheDeadWall) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.loose = "8s 9s 1s 2s";  // reserve 8s, 9s; the refills 1s, 2s in this order
        Wall wall = MakeFixedWall(spec, false);
        [[maybe_unused]] const auto hands = DealHands(wall, 0, false);

        EXPECT_EQ(Require(wall.DrawLoose()).Id(), TileIds("8s").front());
        EXPECT_EQ(TileIds(wall.LooseTiles()), TileIds("9s 1s"));
        EXPECT_EQ(Require(wall.DrawLoose()).Id(), TileIds("9s").front());
        EXPECT_EQ(TileIds(wall.LooseTiles()), TileIds("1s 2s"));
    }

    TEST(FixedWallTest, LiveAfterDealCutsTheLiveWall) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.live = "1p 2p";
        spec.loose = "8s 9s 1s";
        spec.liveAfterDeal = 5;
        Wall wall = MakeFixedWall(spec, false);
        EXPECT_EQ(wall.Remaining(), kLooseTiles + kDealtTotal + 5 + kDeadWallTiles);
        [[maybe_unused]] const auto hands = DealHands(wall, 0, false);

        EXPECT_EQ(wall.LiveCount(), 5U);
        const Vector<Tile> live = wall.LiveTiles();
        EXPECT_EQ(TileIds(Vector<Tile>(live.begin(), live.begin() + 2)), TileIds("1p 2p"));
        EXPECT_EQ(live.back().Id(), TileIds("1s").front());
        EXPECT_EQ(wall.DeadWallSize(), kDeadWallTiles);

        // Draining the live wall leaves the reserve and the dead wall.
        while (wall.Draw().has_value()) {
        }
        EXPECT_EQ(wall.Remaining(), kLooseTiles + kDeadWallTiles);
    }

    TEST(FixedWallTest, ALiveAfterDealOutsideTheRangeFailsOnceAndIsClamped) {
        FixedWallSpec negative = MakeSampleHandsSpec();
        negative.live = "1p 2p";
        negative.liveAfterDeal = -3;
        Wall tooShort = Wall::FromOrder({});
        EXPECT_NONFATAL_FAILURE(tooShort = MakeFixedWall(negative, false), "liveAfterDeal -3");
        [[maybe_unused]] const auto shortHands = DealHands(tooShort, 0, false);
        EXPECT_EQ(tooShort.LiveCount(), 2u);  // what `live` needs

        FixedWallSpec large = MakeSampleHandsSpec();
        large.liveAfterDeal = static_cast<int>(kFullWall);
        Wall tooLong = Wall::FromOrder({});
        EXPECT_NONFATAL_FAILURE(tooLong = MakeFixedWall(large, false), "liveAfterDeal 136");
        EXPECT_EQ(tooLong.Remaining(), kFullWall);
        [[maybe_unused]] const auto longHands = DealHands(tooLong, 0, false);
        EXPECT_EQ(tooLong.LiveCount(), kFullWall - kLooseTiles - kDealtTotal - kDeadWallTiles);
    }

    TEST(FixedWallTest, EachBonusTileDealtTakesARefillFromTheLiveTail) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.hands[0] = "F1 1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s";
        spec.loose = "4s 5s";
        spec.liveAfterDeal = 6;
        Wall wall = MakeFixedWall(spec, true);
        [[maybe_unused]] const auto hands = DealHands(wall, 0, true);

        EXPECT_EQ(wall.LiveCount(), 5u);  // liveAfterDeal minus the one bonus tile dealt
    }

    TEST(FixedWallTest, BonusTilesInASpecNeedTheFlowersSet) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.hands[0] = "F1 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s";
        EXPECT_NONFATAL_FAILURE([[maybe_unused]] const auto built = MakeFixedWall(spec, false), "more copies of F1");
        Wall wall = MakeFixedWall(spec, true);
        EXPECT_EQ(wall.Remaining(), kFullWallWithBonus);
    }

    TEST(FixedWallTest, AFifthCopyFailsTheTest) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.live = "1p 1p 1p";  // 1p is in seat 0 and seat 2 already: five copies
        EXPECT_NONFATAL_FAILURE([[maybe_unused]] const auto built = MakeFixedWall(spec, false), "more copies of 1p");
    }

    TEST(FixedWallTest, ABadHandFailsTheTest) {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.hands[3] = "1p 2p";
        EXPECT_NONFATAL_FAILURE([[maybe_unused]] const auto built = MakeFixedWall(spec, false), "needs 13 tiles");
        FixedWallSpec garbled = MakeSampleHandsSpec();
        garbled.live = "1p zz";
        EXPECT_NONFATAL_FAILURE([[maybe_unused]] const auto built = MakeFixedWall(garbled, false), "cannot read the tiles");
    }

    namespace {

        /// The strict builder's answer to the deal of `MakeSampleHandsSpec` after `change`.
        template <typename Change>
        std::expected<Wall, String> TryDeal(Change&& change, bool flowers = false) {
            FixedDeal deal = MakeFixedDeal(MakeSampleHandsSpec());
            change(deal);
            return TryBuildFixedWall(deal, flowers);
        }

        void ExpectRefused(const std::expected<Wall, String>& built, const char* needle) {
            ASSERT_FALSE(built.has_value());
            EXPECT_NE(built.error().find(needle), String::npos) << ToStd(built.error());
        }

    }  // namespace

    TEST(FixedWallTest, TheStrictBuilderGivesTheWallTheLenientOneGives) {
        for (const bool flowers : {false, true}) {
            FixedWallSpec spec = MakeSampleHandsSpec();
            spec.live = "Gd Gd 9m";
            spec.loose = "8s 9s 1s";
            spec.liveAfterDeal = 6;
            for (const Seat east : {0, 2}) {
                const FixedDeal deal = MakeFixedDeal(spec, east);
                const std::expected<Wall, String> strict = TryBuildFixedWall(deal, flowers);
                ASSERT_TRUE(strict.has_value()) << ToStd(strict.error());
                const FixedWallBuild lenient = BuildFixedWall(deal, flowers);
                EXPECT_TRUE(lenient.problems.empty());
                EXPECT_EQ(TileIds(strict->LooseTiles()), TileIds(lenient.wall.LooseTiles()));
                EXPECT_EQ(TileIds(strict->LiveTiles()), TileIds(lenient.wall.LiveTiles()));
                EXPECT_EQ(TileIds(strict->DeadWall()), TileIds(lenient.wall.DeadWall()));
            }
        }
    }

    TEST(FixedWallTest, TheStrictBuilderNamesTheMemberOfTheFirstProblem) {
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.live = *ParseTiles("1p 1p 1p"); }), "deal.live: uses more copies of 1p");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.hands[0][0] = *TryParse("F1"); }), "deal.hands[0]: uses more copies of F1");
        EXPECT_TRUE(TryDeal([](FixedDeal& deal) { deal.hands[0][0] = *TryParse("F1"); }, true).has_value());
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.hands[2].resize(12); }), "deal.hands[2]: needs 13 tiles, has 12");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.hands[1].push_back(*TryParse("2p")); }), "deal.hands[1]: needs 13 tiles, has 14");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.loose.push_back(Tile{static_cast<uint8_t>(250)}); }), "deal.loose: tile 0 is not a tile");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.east = 4; }), "deal.east: 4 is not a seat");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.east = -1; }), "deal.east: -1 is not a seat");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.liveAfterDeal = -3; }), "deal.liveAfterDeal: -3 is outside");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.liveAfterDeal = static_cast<int>(kFullWall); }), "deal.liveAfterDeal: 136 is outside");
        ExpectRefused(TryDeal([](FixedDeal& deal) { deal.live = Vector<Tile>(kFullWall, *TryParse("Ew")); }), "deal.live");
    }

    TEST(FixedWallTest, TheStrictBuilderRefusesALiveWallThatDoesNotFit) {
        ExpectRefused(TryDeal([](FixedDeal& deal) {
                          deal.liveAfterDeal = 1;
                          deal.live = *ParseTiles("Gd Gd Rd");
                      }),
                      "deal.liveAfterDeal: 1 is outside 3..");
    }

    TEST(FixedWallTest, TheDealComparesByItsMembers) {
        const FixedDeal deal = MakeFixedDeal(MakeSampleHandsSpec());
        FixedDeal other = deal;
        EXPECT_EQ(deal, other);
        other.east = 1;
        EXPECT_NE(deal, other);
        FixedStart start{deal, 3, {1, 2, 3, 4}};
        FixedStart same = start;
        EXPECT_EQ(start, same);
        same.scores[2] = 0;
        EXPECT_NE(start, same);
    }

}  // namespace BECore::Mahjong::Tests
