#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Score.h>

namespace BECore::Mahjong {

    /*
     * The questions about a rule set that the formulas of its score table answer. This is the one place that evaluates the conditions
     * of a win and of claims, so the model and whoever foresees it agree. Rules with no table answer no. Nothing allocates.
     */

    /// Whether a seat may win by `source`, `callingDeclared` when it has declared its calling hand. The shape and the minimum are
    /// asked apart.
    [[nodiscard]] bool MaySeatWin(const RuleSet& rules, bool callingDeclared, WinSource source) noexcept;

    /// Whether a win has to be scored to be allowed.
    [[nodiscard]] bool AsksMinimum(const RuleSet& rules) noexcept;

    /// Whether a win of this breakdown reaches the minimum: yes where none is asked (`AsksMinimum`). A limit hand has no points and
    /// no doubles, its `score` alone.
    [[nodiscard]] bool ReachesMinimum(const RuleSet& rules, const ScoreBreakdown& win) noexcept;

    /// Whether a seat may take a discard for a chow; `fromPrevious`: it is the next seat after the discarder.
    [[nodiscard]] bool MayChow(const RuleSet& rules, bool fromPrevious) noexcept;

    /// Whether a seat may win with the tile added to a kong; `fromPrevious`: it is the next seat after the kong's owner.
    [[nodiscard]] bool MayRobKong(const RuleSet& rules, bool fromPrevious) noexcept;

    /// Whether some seat may chow at all.
    [[nodiscard]] bool HasChows(const RuleSet& rules) noexcept;

    /// Whether some seat may rob a kong at all.
    [[nodiscard]] bool HasKongRobbing(const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
