#include <Common/Printers.h>
#include <Common/Require.h>
#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaPlanClasses.h>
#include <Mahjong/Game/Deal.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Arena {

    namespace {

        using namespace Tests;
        using BECore::Tests::Require;

        PlayerHand HandOf(const char* concealed, std::initializer_list<Meld> melds = {}) {
            PlayerHand hand;
            hand.concealed = Require(ParseTiles(concealed));
            for (const Meld& meld : melds) {
                hand.melds.push_back(meld);
            }
            return hand;
        }

        /// The features of a hand of South in the East round under the classic rules.
        PlanHandFeatures FeaturesOf(const PlayerHand& hand) {
            return ClassifyPlanHand(hand, Wind::South, Wind::East, RuleSet{});
        }

        /// The name of the class the table `name` puts `features` in; an unknown table fails the case.
        StringView ClassIn(StringView name, const PlanHandFeatures& features) {
            for (const PlanClassTable& table : PlanClassTables()) {
                if (table.name == name) {
                    const size_t index = table.classOf(features);
                    EXPECT_LT(index, table.classes.size()) << ToStd(name);
                    return index < table.classes.size() ? table.classes[index] : StringView();
                }
            }
            ADD_FAILURE() << "no table " << ToStd(name);
            return {};
        }

        struct BinCase {
            int value;
            const char* name;
        };

        /// `table` puts the features that `set` makes of each value in the class of that name.
        void ExpectBins(const char* table, void (*set)(PlanHandFeatures&, int), std::initializer_list<BinCase> cases) {
            for (const BinCase& bin : cases) {
                PlanHandFeatures features;
                set(features, bin.value);
                EXPECT_EQ(ClassIn(table, features), StringView(bin.name)) << table << " at " << bin.value;
            }
        }

        void ExpectCell(const char* table, int first, int second, void (*set)(PlanHandFeatures&, int, int), const char* name) {
            PlanHandFeatures features;
            set(features, first, second);
            EXPECT_EQ(ClassIn(table, features), StringView(name)) << table << " at " << first << " and " << second;
        }

    }  // namespace

    TEST(ArenaPlanClassesTest, TheTablesAreTheNineOfTheStudyInTheirOrder) {
        const Vector<StringView> expected{"suit", "suit+honours", "honours", "pairs", "triplets", "value pair", "shanten", "suit x honours", "pairs x shanten"};
        Vector<StringView> names;
        size_t classes = 0;
        for (const PlanClassTable& table : PlanClassTables()) {
            names.push_back(table.name);
            classes += table.classes.size();
        }
        EXPECT_EQ(names, expected);
        constexpr size_t kClasses = 5 + 5 + 5 + 5 + 2 + 2 + 4 + 12 + 6;
        EXPECT_EQ(classes, kClasses);
    }

    TEST(ArenaPlanClassesTest, TheOneWayTablesBinAtTheirEdges) {
        ExpectBins("suit", [](PlanHandFeatures& f, int v) { f.longestSuit = v; }, {{0, "0-4"}, {4, "0-4"}, {5, "5"}, {6, "6"}, {7, "7"}, {8, "8+"}, {14, "8+"}});
        ExpectBins("honours", [](PlanHandFeatures& f, int v) { f.honours = v; }, {{0, "0-1"}, {1, "0-1"}, {2, "2"}, {3, "3"}, {4, "4"}, {5, "5+"}, {13, "5+"}});
        ExpectBins("pairs", [](PlanHandFeatures& f, int v) { f.pairs = v; }, {{0, "0"}, {1, "1"}, {2, "2"}, {3, "3"}, {4, "4+"}, {6, "4+"}});
        ExpectBins("triplets", [](PlanHandFeatures& f, int v) { f.triplets = v; }, {{0, "0"}, {1, "1+"}, {4, "1+"}});
        ExpectBins("value pair", [](PlanHandFeatures& f, int v) { f.valuePair = v != 0; }, {{0, "no"}, {1, "yes"}});
        ExpectBins("shanten", [](PlanHandFeatures& f, int v) { f.shanten = v; }, {{0, "0-2"}, {2, "0-2"}, {3, "3"}, {4, "4"}, {5, "5+"}, {8, "5+"}});
        // The suit and the honours are counted together.
        ExpectBins("suit+honours",
                   [](PlanHandFeatures& f, int v) {
                       f.longestSuit = 4;
                       f.honours = v - 4;
                   },
                   {{4, "0-6"}, {6, "0-6"}, {7, "7"}, {8, "8"}, {9, "9"}, {10, "10+"}, {13, "10+"}});
    }

    TEST(ArenaPlanClassesTest, TheTwoWayTablesBinAtTheirEdges) {
        const auto suitHonours = [](PlanHandFeatures& f, int suit, int honours) {
            f.longestSuit = suit;
            f.honours = honours;
        };
        ExpectCell("suit x honours", 4, 2, suitHonours, "0-4 x 0-2");
        ExpectCell("suit x honours", 4, 3, suitHonours, "0-4 x 3-4");
        ExpectCell("suit x honours", 5, 4, suitHonours, "5 x 3-4");
        ExpectCell("suit x honours", 5, 5, suitHonours, "5 x 5+");
        ExpectCell("suit x honours", 6, 0, suitHonours, "6 x 0-2");
        ExpectCell("suit x honours", 7, 2, suitHonours, "7+ x 0-2");
        ExpectCell("suit x honours", 8, 5, suitHonours, "7+ x 5+");
        const auto pairsShanten = [](PlanHandFeatures& f, int pairs, int shanten) {
            f.pairs = pairs;
            f.shanten = shanten;
        };
        ExpectCell("pairs x shanten", 0, 3, pairsShanten, "0-1 x 0-3");
        ExpectCell("pairs x shanten", 1, 4, pairsShanten, "0-1 x 4+");
        ExpectCell("pairs x shanten", 2, 0, pairsShanten, "2 x 0-3");
        ExpectCell("pairs x shanten", 2, 4, pairsShanten, "2 x 4+");
        ExpectCell("pairs x shanten", 3, 3, pairsShanten, "3+ x 0-3");
        ExpectCell("pairs x shanten", 5, 6, pairsShanten, "3+ x 4+");
    }

    TEST(ArenaPlanClassesTest, TheFeaturesOfAConcealedHand) {
        const PlanHandFeatures features = FeaturesOf(HandOf("1p 2p 3p 4p 5p 1s 2s 1m Ew Ew Rd Wd Gd"));
        EXPECT_EQ(features.longestSuit, 5);
        EXPECT_EQ(features.honours, 5);
        EXPECT_EQ(features.pairs, 1);
        EXPECT_EQ(features.triplets, 0);
        // The round wind.
        EXPECT_TRUE(features.valuePair);
        EXPECT_EQ(features.shanten, 3);
        // A pair of a wind that is neither the seat's nor the round's, and a value tile held once.
        const PlanHandFeatures plain = FeaturesOf(HandOf("1p 2p 3p 4p 5p 1s 2s 1m Ww Ww Rd Wd Gd"));
        EXPECT_EQ(plain.pairs, 1);
        EXPECT_FALSE(plain.valuePair);
    }

    TEST(ArenaPlanClassesTest, FourOfAKindInTheHandAreOnePairAndOneTriplet) {
        const PlanHandFeatures features = FeaturesOf(HandOf("Nw Nw Nw Nw 1p 4p 7p 1s 4s 7s 1m 4m 7m"));
        EXPECT_EQ(features.honours, 4);
        EXPECT_EQ(features.pairs, 1);
        EXPECT_EQ(features.triplets, 1);
        EXPECT_FALSE(features.valuePair);
    }

    TEST(ArenaPlanClassesTest, TheMeldsCountWithTheirTilesAndPungsAndKongsAsPairsAndTriplets) {
        PlayerHand hand = HandOf("7p 7p 7p 9s", {OpenChow(T("1p")), OpenPung(T("Rd")), ConcealedKong(T("2s"))});
        const PlanHandFeatures features = FeaturesOf(hand);
        // Three tiles of the chow and three in the hand; the bamboo are the four of the kong and one more.
        EXPECT_EQ(features.longestSuit, 6);
        EXPECT_EQ(features.honours, 3);
        // A chow is neither a pair nor a triplet.
        EXPECT_EQ(features.pairs, 3);
        EXPECT_EQ(features.triplets, 3);
        EXPECT_TRUE(features.valuePair);
        EXPECT_EQ(features.shanten, 0);
        hand.bonus = Require(ParseTiles("F1 T2"));
        EXPECT_EQ(FeaturesOf(hand), features);
    }

    TEST(ArenaPlanClassesTest, TheDealtHandsOfTheSeedsWallAreThoseTheHandBeginsWith) {
        constexpr uint32_t kFirstSeed = 4000;
        constexpr uint32_t kSeeds = kSeatCount;
        for (const bool flowers : {false, true}) {
            const MahjongSettings settings = SettingsWithFlowers(flowers);
            for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed) {
                ArenaDeal deal = MakeArenaDeal(seed, settings);
                const Array<PlayerHand, kSeatCount> dealt = DealHands(deal.wall, deal.east, settings.flowers);
                bool seen = false;
                const HandObserver observer = [&](const HandModel& hand, Seat) {
                    if (seen) {
                        return;
                    }
                    seen = true;
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        PlayerHand held = hand.GetHand(seat);
                        if (seat == deal.east) {
                            // East has drawn its first tile already.
                            EXPECT_TRUE(held.RemoveConcealed(hand.DrawnTile(seat)));
                        }
                        EXPECT_EQ(TileIds(held.concealed), TileIds(dealt[seat].concealed)) << "seed " << seed << " seat " << seat;
                    }
                };
                ASSERT_TRUE(PlayArenaHand(seed, settings, FourNormalPlayers(), false, nullptr, &observer).has_value());
                EXPECT_TRUE(seen);
            }
        }
    }

}  // namespace BECore::Mahjong::Arena
