#include <Common/Printers.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/Shanten.h>
#include <Mahjong/Game/ShantenTable.h>
#include <Mahjong/Game/Tile.h>
#include <chrono>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/ShantenReference.h>

/// The shipped `Shanten`, which looks its answer up in `ShantenTables`, against the search of `ShantenReference.h`.
namespace BECore::Mahjong::Tests {

    namespace {

        /// The tiles of the largest group the everyday case walks; the disabled case goes to a whole hand.
        constexpr int kEverydayGroupTiles = 7;
        constexpr int kMostHandTiles = kWinningHandTiles + 1;
        constexpr int kMixedHands = 20000;
        constexpr int kExhaustiveMixedHands = 1000000;
        constexpr int kOverFullHands = 500;
        constexpr int kProbedHands = 3000;

        String HandText(const TileCounts& counts) {
            String text;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] > 0) {
                    AppendFormat(text, "{}x{} ", static_cast<int>(counts[id]), ToString(Tile{id}));
                }
            }
            return text;
        }

        void ExpectTheReferenceNumbers(const TileCounts& counts) {
            for (int meldCount = 0; meldCount <= kSetsInHand; ++meldCount) {
                const int expected = ShantenReference::Shanten(counts, meldCount);
                const int actual = Shanten(counts, meldCount);
                if (actual != expected) {
                    ADD_FAILURE() << ToStd(HandText(counts)) << "with " << meldCount << " melds is " << actual << ", the search says " << expected;
                }
            }
        }

        /// The hand, and the hand with a fifth copy of each kind it holds four times; answers the hands compared.
        int ExpectTheReferenceWithFifthCopies(TileCounts& counts) {
            ExpectTheReferenceNumbers(counts);
            int hands = 1;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] == kCopiesPerTile) {
                    ++counts[id];
                    ExpectTheReferenceNumbers(counts);
                    --counts[id];
                    ++hands;
                }
            }
            return hands;
        }

        /// Seeded hands of any size, some of them with a kind held four times, a few with one held five times.
        template <class Check>
        void ForEachProbedHand(uint32_t seed, Check check) {
            HandMaker maker(seed);
            MahjongRng rng(seed);
            for (int i = 0; i < kProbedHands && !testing::Test::HasFailure(); ++i) {
                TileCounts counts = maker.Make(i % (kMostHandTiles + 1));
                if (i % 3 == 0) {
                    counts[rng.Below(kKindCount)] = static_cast<uint8_t>(i % 21 == 0 ? kCopiesPerTile + 1 : kCopiesPerTile);
                }
                const int meldCount = i % (kSetsInHand + 1);
                SCOPED_TRACE(testing::Message() << "hand " << i << ", " << meldCount << " melds: " << ToStd(HandText(counts)));
                check(counts, meldCount);
            }
        }

        /// Calls `visit(counts)` for every way to hold at most `tilesLeft` tiles at the places of `group` from `place` on.
        template <class Visit>
        void ForEachGroup(TileCounts& counts, int group, int place, int tilesLeft, Visit& visit) {
            if (testing::Test::HasFailure()) {
                return;
            }
            if (place == KindsInGroup(group)) {
                visit(counts);
                return;
            }
            const int id = group * kRanksPerSuit + place;
            for (int held = 0; held <= kCopiesPerTile && held <= tilesLeft; ++held) {
                counts[id] = static_cast<uint8_t>(held);
                ForEachGroup(counts, group, place + 1, tilesLeft - held, visit);
            }
            counts[id] = 0;
        }

        /// Every group of at most `mostTiles` tiles in the place of `group`; answers the hands compared.
        int ExpectEveryGroup(int group, int mostTiles) {
            TileCounts counts{};
            int hands = 0;
            auto check = [&hands](TileCounts& held) { hands += ExpectTheReferenceWithFifthCopies(held); };
            ForEachGroup(counts, group, 0, mostTiles, check);
            return hands;
        }

        void ExpectMixedHands(uint32_t seed, int hands) {
            HandMaker maker(seed);
            for (int i = 0; i < hands && !testing::Test::HasFailure(); ++i) {
                ExpectTheReferenceNumbers(maker.Make(i % (kMostHandTiles + 1)));
            }
        }

    }  // namespace

    TEST(ShantenTableTest, EverySmallGroupOfASuitAndOfTheHonoursHasTheNumberOfTheSearch) {
        ExpectEveryGroup(0, kEverydayGroupTiles);
        ExpectEveryGroup(kHonourGroup, kEverydayGroupTiles);
    }

    TEST(ShantenTableTest, MixedHandsHaveTheNumberOfTheSearch) {
        ExpectMixedHands(21, kMixedHands);
    }

    TEST(ShantenTableTest, HandsWithTwoOverFullKindsHaveTheNumberOfTheSearch) {
        // Neighbours, a gap, two groups, the top of a suit and honours, and more than one copy above four.
        for (const char* hand : {"1p 1p 1p 1p 1p 2p 2p 2p 2p 2p 3p", "7s 7s 7s 7s 7s 7s 9s 9s 9s 9s 9s 8s", "5m 5m 5m 5m 5m Rd Rd Rd Rd Rd 4m 6m", "Ew Ew Ew Ew Ew Sw Sw Sw Sw Sw Sw",
                                 "9p 9p 9p 9p 9p 9p 9p 9p 9p 1s 1s 1s 1s 1s"}) {
            ExpectTheReferenceNumbers(Counts(hand));
        }
        HandMaker maker(22);
        MahjongRng rng(23);
        for (int i = 0; i < kOverFullHands && !testing::Test::HasFailure(); ++i) {
            TileCounts counts = maker.Make(i % kWinningHandTiles);
            const uint32_t first = rng.Below(kKindCount);
            // Mostly a kind within reach of the first, where one piece takes tiles of both.
            const uint32_t second = (first + 1 + rng.Below(i % 4 == 0 ? kKindCount - 1 : kChowReachRanks)) % kKindCount;
            counts[first] = kCopiesPerTile + 1;
            counts[second] = static_cast<uint8_t>(kCopiesPerTile + 1 + i % 2);
            ExpectTheReferenceNumbers(counts);
        }
    }

    TEST(ShantenTableTest, OneTileMoreOrLessHasTheNumberOfTheSearch) {
        ForEachProbedHand(25, [](const TileCounts& counts, int meldCount) {
            const ShantenHand hand(counts, meldCount);
            EXPECT_EQ(hand.Shanten(), ShantenReference::Shanten(counts, meldCount));
            TileCounts changed = counts;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                ++changed[id];
                EXPECT_EQ(hand.ShantenWith(id), ShantenReference::Shanten(changed, meldCount)) << "with " << ToStd(ToString(Tile{id}));
                --changed[id];
                if (counts[id] > 0) {
                    --changed[id];
                    EXPECT_EQ(hand.ShantenWithout(id), ShantenReference::Shanten(changed, meldCount)) << "without " << ToStd(ToString(Tile{id}));
                    ++changed[id];
                }
            }
        });
    }

    TEST(ShantenTableTest, TheImprovingTilesAreThoseTheSearchLowersTheNumberWith) {
        ForEachProbedHand(26, [](const TileCounts& counts, int meldCount) {
            const int current = ShantenReference::Shanten(counts, meldCount);
            Vector<Tile> expected;
            TileCounts probe = counts;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                ++probe[id];
                if (current > kShantenComplete && HasTileNearby(counts, id) && ShantenReference::Shanten(probe, meldCount) < current) {
                    expected.push_back(Tile{id});
                }
                --probe[id];
            }
            EXPECT_EQ(ImprovingTiles(counts, meldCount), expected);
        });
    }

    /// Millions of hands: for a Release build.
    TEST(ShantenTableTest, DISABLED_EveryGroupOfAHandHasTheNumberOfTheSearch) {
        int groups = 0;
        for (int group = 0; group < kShantenGroupCount; ++group) {
            groups += ExpectEveryGroup(group, kWinningHandTiles);
        }
        ExpectMixedHands(24, kExhaustiveMixedHands);
        PrintLine("shanten tables: {} one-group hands and {} mixed hands compared, each with 0..{} melds", groups, kExhaustiveMixedHands, kSetsInHand);
    }

    /// What building the tables costs; a time says something in the build it is meant for only.
    TEST(ShantenTableTest, DISABLED_BuildTimeAndSize) {
        const auto began = std::chrono::steady_clock::now();
        const UniquePtr<ShantenTables> tables = MakeUnique<ShantenTables>();
        const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        PrintLine("shanten tables: built in {:.1f} ms, {} bytes, {} profiles", milliseconds, sizeof(ShantenTables), tables->ProfileCount());
    }

}  // namespace BECore::Mahjong::Tests
