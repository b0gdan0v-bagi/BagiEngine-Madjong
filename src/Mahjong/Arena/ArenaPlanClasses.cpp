#include "ArenaPlanClasses.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Shanten.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr StringView kSuitNames[] = {"0-4", "5", "6", "7", "8+"};
        constexpr StringView kSuitHonourNames[] = {"0-6", "7", "8", "9", "10+"};
        constexpr StringView kHonourNames[] = {"0-1", "2", "3", "4", "5+"};
        constexpr StringView kPairNames[] = {"0", "1", "2", "3", "4+"};
        constexpr StringView kTripletNames[] = {"0", "1+"};
        constexpr StringView kValuePairNames[] = {"no", "yes"};
        constexpr StringView kShantenNames[] = {"0-2", "3", "4", "5+"};
        /// The longest suit by the honours: a row of three per suit bin.
        constexpr StringView kSuitByHonourNames[] = {"0-4 x 0-2", "0-4 x 3-4", "0-4 x 5+", "5 x 0-2", "5 x 3-4", "5 x 5+", "6 x 0-2", "6 x 3-4", "6 x 5+", "7+ x 0-2", "7+ x 3-4", "7+ x 5+"};
        /// The pairs by the shanten: a row of two per bin of pairs.
        constexpr StringView kPairsByShantenNames[] = {"0-1 x 0-3", "0-1 x 4+", "2 x 0-3", "2 x 4+", "3+ x 0-3", "3+ x 4+"};

        /// The bin of `value` among `bins` that start at `first`, one number each; the end bins take everything beyond them.
        size_t Bin(int value, int first, size_t bins) noexcept {
            return static_cast<size_t>(eastl::clamp(value - first, 0, static_cast<int>(bins) - 1));
        }

        size_t SuitClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.longestSuit, 4, eastl::size(kSuitNames));
        }

        size_t SuitHonourClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.longestSuit + features.honours, 6, eastl::size(kSuitHonourNames));
        }

        size_t HonourClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.honours, 1, eastl::size(kHonourNames));
        }

        size_t PairClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.pairs, 0, eastl::size(kPairNames));
        }

        size_t TripletClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.triplets, 0, eastl::size(kTripletNames));
        }

        size_t ValuePairClass(const PlanHandFeatures& features) noexcept {
            return features.valuePair ? 1 : 0;
        }

        size_t ShantenClass(const PlanHandFeatures& features) noexcept {
            return Bin(features.shanten, 2, eastl::size(kShantenNames));
        }

        size_t SuitByHonourClass(const PlanHandFeatures& features) noexcept {
            constexpr size_t kHonourBins = 3;
            const size_t suit = Bin(features.longestSuit, 4, eastl::size(kSuitByHonourNames) / kHonourBins);
            const size_t honours = features.honours <= 2 ? 0 : features.honours <= 4 ? 1 : 2;
            return suit * kHonourBins + honours;
        }

        size_t PairsByShantenClass(const PlanHandFeatures& features) noexcept {
            constexpr size_t kShantenBins = 2;
            const size_t pairs = Bin(features.pairs, 1, eastl::size(kPairsByShantenNames) / kShantenBins);
            const size_t shanten = features.shanten <= 3 ? 0 : 1;
            return pairs * kShantenBins + shanten;
        }

        const PlanClassTable kTables[] = {
            {"suit", kSuitNames, &SuitClass},
            {"suit+honours", kSuitHonourNames, &SuitHonourClass},
            {"honours", kHonourNames, &HonourClass},
            {"pairs", kPairNames, &PairClass},
            {"triplets", kTripletNames, &TripletClass},
            {"value pair", kValuePairNames, &ValuePairClass},
            {"shanten", kShantenNames, &ShantenClass},
            {"suit x honours", kSuitByHonourNames, &SuitByHonourClass},
            {"pairs x shanten", kPairsByShantenNames, &PairsByShantenClass},
        };

    }  // namespace

    PlanHandFeatures ClassifyPlanHand(const PlayerHand& hand, Wind seatWind, Wind roundWind, const RuleSet& rules) {
        const TileCounts concealed = CountTiles(hand.concealed);
        const TileCounts melded = CountMeldTiles(hand.melds);
        PlanHandFeatures features;
        Array<int, kSuitCount> suits{};
        for (uint8_t id = 0; id < kKindCount; ++id) {
            const Tile tile{id};
            const int held = concealed[id] + melded[id];
            if (tile.IsSuit()) {
                suits[static_cast<size_t>(tile.Suit()) - 1] += held;
            } else {
                features.honours += held;
            }
            if (concealed[id] >= kTilesInPair) {
                ++features.pairs;
                features.valuePair = features.valuePair || IsValueTile(tile, seatWind, roundWind, rules);
            }
            features.triplets += concealed[id] >= kTilesPerSet ? 1 : 0;
        }
        features.longestSuit = *eastl::max_element(suits.begin(), suits.end());
        for (const Meld& meld : hand.melds) {
            if (meld.kind != MeldKind::Chow) {
                ++features.pairs;
                ++features.triplets;
                features.valuePair = features.valuePair || IsValueTile(meld.first, seatWind, roundWind, rules);
            }
        }
        features.shanten = Shanten(concealed, static_cast<int>(hand.melds.size()));
        return features;
    }

    Span<const PlanClassTable> PlanClassTables() noexcept {
        return kTables;
    }

}  // namespace BECore::Mahjong::Arena
