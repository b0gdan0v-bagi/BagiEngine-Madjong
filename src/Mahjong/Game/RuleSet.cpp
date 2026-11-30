#include "RuleSet.h"

#include <Generated/RuleSet.gen.hpp>
#include <Mahjong/Game/MahjongSettings.h>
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

    }  // namespace

    bool IsPlayable(const RuleSet& rules) noexcept {
        return ArePlayable(rules.points) && ArePlayable(rules.doubles) && IsWithin(rules.play.minimumScore, 0, kMaxLimit) && IsWithin(rules.rounding, 1, kMaxScoreRounding) &&
               IsWithin(rules.severalKongsCount, 1, kMaxSeveralKongsCount) && IsWithin(rules.obviousCopies, 1, kCopiesPerTile) && IsWithin(rules.eastPaymentFactor, 1, kMaxEastPaymentFactor);
    }

}  // namespace BECore::Mahjong
