#include "RuleSet.h"

#include <Generated/RuleSet.gen.hpp>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    namespace {

        /// The number of kongs at which no hand doubles: all four are a limit hand.
        constexpr int kMaxSeveralKongsCount = 4;

        [[nodiscard]] constexpr bool IsWithin(int value, int least, int most) noexcept {
            return value >= least && value <= most;
        }

        [[nodiscard]] bool ArePlayable(const ScorePoints& points) noexcept {
            const auto isAmount = [](int value) { return IsWithin(value, 0, kMaxRulePoints); };
            const auto isFactor = [](int value) { return IsWithin(value, 1, kMaxRuleFactor); };
            return isAmount(points.win) && isAmount(points.winTileFromWall) && isAmount(points.onlyWinningTile) && isAmount(points.openSimplePung) && isAmount(points.pair) && isAmount(points.bonus) &&
                   isFactor(points.honourFactor) && isFactor(points.concealedFactor) && isFactor(points.kongFactor);
        }

        /// Every field is a number of doubles, so a new one is bounded with no change here.
        [[nodiscard]] bool ArePlayable(const ScoreDoubles& doubles) noexcept {
            bool playable = true;
            ScoreDoubles::ForEachFieldStatic(doubles, [&playable](const auto&, int value) { playable = playable && IsWithin(value, 0, kMaxRuleDoubles); });
            return playable;
        }

        // The fields of `RuleSet` younger than the hashes that logs carry
        constexpr StringView kFlowersField = "flowers";
        constexpr StringView kLimitField = "limit";
        constexpr StringView kSevenPairsAnySuitsField = "sevenPairsAnySuits";
        constexpr StringView kWaitShapesField = "waitShapes";
        constexpr StringView kDoraWallField = "doraWall";
        constexpr StringView kHeldTileKongsField = "heldTileKongs";
        constexpr StringView kOrphansRobConcealedKongField = "orphansRobConcealedKong";
        constexpr StringView kQuietLastTileField = "quietLastTile";
        constexpr StringView kClosedCallingField = "closedCalling";
        constexpr StringView kCallingStakeField = "callingStake";
        constexpr StringView kLockedCallingField = "lockedCalling";
        constexpr StringView kFuritenField = "furiten";
        constexpr StringView kNoKuikaeField = "noKuikae";
        constexpr StringView kHonbaPaymentField = "honbaPayment";
        constexpr StringView kDrawPoolField = "drawPool";
        constexpr StringView kNagashiScoreField = "nagashiScore";
        constexpr StringView kLiabilityField = "liability";
        constexpr StringView kAllRonWinField = "allRonWin";
        constexpr StringView kAbortiveDrawsField = "abortiveDraws";
        constexpr StringView kDealerRepeatsField = "dealerRepeats";
        constexpr StringView kTargetScoreField = "targetScore";
        constexpr StringView kBankruptEndsField = "bankruptEnds";
        constexpr StringView kDealerFirstEndsField = "dealerFirstEnds";
        constexpr StringView kStartingScoreField = "startingScore";
        constexpr StringView kHandsPerMatchField = "handsPerMatch";
        constexpr StringView kRedFivesField = "redFives";
        constexpr StringView kShownConcealedKongField = "shownConcealedKong";
        /// Room for any `int` in decimal
        constexpr size_t kDecimalBytes = 12;

        /// FNV-1a, continued from `hash`.
        void HashText(uint64_t& hash, StringView text) noexcept {
            for (const char character : text) {
                hash ^= static_cast<uint8_t>(character);
                hash *= StringUtils::kHashPrime;
            }
        }

        /// Whether field `name` holds the value that keeps the play the rules had before it, so it stays out of the hash.
        [[nodiscard]] bool KeepsOldPlay(const RuleSet& rules, StringView name) noexcept {
            return (name == kFlowersField && !rules.flowers) || (name == kLimitField && rules.limit == 0) || (name == kSevenPairsAnySuitsField && !rules.sevenPairsAnySuits) ||
                   (name == kWaitShapesField && !rules.waitShapes) || (name == kDoraWallField && !rules.doraWall) || (name == kHeldTileKongsField && !rules.heldTileKongs) ||
                   (name == kOrphansRobConcealedKongField && !rules.orphansRobConcealedKong) || (name == kQuietLastTileField && !rules.quietLastTile) ||
                   (name == kClosedCallingField && !rules.closedCalling) || (name == kCallingStakeField && rules.callingStake == 0) || (name == kLockedCallingField && !rules.lockedCalling) ||
                   (name == kFuritenField && !rules.furiten) || (name == kNoKuikaeField && !rules.noKuikae) || (name == kHonbaPaymentField && rules.honbaPayment == 0) ||
                   (name == kDrawPoolField && rules.drawPool == 0) || (name == kNagashiScoreField && rules.nagashiScore == 0) || (name == kLiabilityField && !rules.liability) ||
                   (name == kAllRonWinField && !rules.allRonWin) || (name == kAbortiveDrawsField && !rules.abortiveDraws) || (name == kDealerRepeatsField && !rules.dealerRepeats) ||
                   (name == kTargetScoreField && rules.targetScore == 0) || (name == kBankruptEndsField && !rules.bankruptEnds) || (name == kDealerFirstEndsField && !rules.dealerFirstEnds) ||
                   (name == kStartingScoreField && rules.startingScore == 0) || (name == kHandsPerMatchField && rules.handsPerMatch == 0) || (name == kRedFivesField && !rules.redFives) ||
                   (name == kShownConcealedKongField && !rules.shownConcealedKong);
        }

        /// A number or a switch as `name=value;`, a nested struct as `name{...}`: no two rule sets give one text.
        template <typename T>
        void HashFields(uint64_t& hash, const T& value) noexcept {
            T::ForEachFieldStatic(value, [&hash, &value](StringView name, const auto& field) {
                if constexpr (std::is_same_v<T, RuleSet>) {
                    if (KeepsOldPlay(value, name)) {
                        return;
                    }
                }
                HashText(hash, name);
                if constexpr (std::is_integral_v<std::remove_cvref_t<decltype(field)>>) {
                    char digits[kDecimalBytes];
                    const std::to_chars_result written = std::to_chars(digits, digits + kDecimalBytes, static_cast<int>(field));
                    HashText(hash, "=");
                    HashText(hash, StringView(digits, static_cast<size_t>(written.ptr - digits)));
                    HashText(hash, ";");
                } else {
                    HashText(hash, "{");
                    HashFields(hash, field);
                    HashText(hash, "}");
                }
            });
        }

    }  // namespace

    RuleSet::RuleSet() noexcept : RuleSet(ClassicRules()) {}

    bool IsPlayable(const RuleSet& rules) noexcept {
        return ScoreTableOf(rules) != nullptr && !(rules.flowers && rules.doraWall) && ArePlayable(rules.points) && ArePlayable(rules.doubles) && IsWithin(rules.play.minimumScore, 0, kMaxLimit) &&
               IsWithin(rules.rounding, 1, kMaxScoreRounding) && IsWithin(rules.severalKongsCount, 1, kMaxSeveralKongsCount) && IsWithin(rules.obviousCopies, 1, kCopiesPerTile) &&
               IsWithin(rules.eastPaymentFactor, 1, kMaxEastPaymentFactor) && IsWithin(rules.limit, 0, kMaxLimit) && IsWithin(rules.callingStake, 0, kMaxRulePoints) &&
               IsWithin(rules.honbaPayment, 0, kMaxRulePoints) && IsWithin(rules.drawPool, 0, kMaxLimit) && IsWithin(rules.nagashiScore, 0, kMaxLimit) && IsWithin(rules.targetScore, 0, kMaxScore) &&
               IsWithin(rules.startingScore, 0, kMaxScore) && IsWithin(rules.handsPerMatch, 0, kMaxHandsPerMatch) && rules.handsPerMatch % kRoundsPerMatch == 0 &&
               (rules.dealerRepeats || (rules.targetScore == 0 && !rules.dealerFirstEnds));
    }

    uint64_t RulesHash(const RuleSet& rules) noexcept {
        uint64_t hash = StringUtils::kHashOffset;
        HashFields(hash, rules);
        if (const ScoreRuleTable* table = ScoreTableOf(rules); table != nullptr && table->digest != kClassicScoreTableDigest) {
            HashText(hash, "table{");
            HashText(hash, table->canonicalText);
            HashText(hash, "}");
        }
        return hash;
    }

}  // namespace BECore::Mahjong
