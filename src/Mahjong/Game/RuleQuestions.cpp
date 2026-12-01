#include "RuleQuestions.h"

#include <Mahjong/Game/ScoreTable.h>

namespace BECore::Mahjong {

    namespace {

        bool AskClaim(const RuleSet& rules, ScoreFormula<bool> ScoreClaimFormulas::* formula, bool fromPrevious) noexcept {
            const ScoreRuleTable* table = ScoreTableOf(rules);
            if (table == nullptr) {
                return false;
            }
            ScoreClaimFacts claim;
            claim.fromPrevious = fromPrevious;
            return (table->claim.*formula).value.Evaluate(MakeScoreClaimContext(rules, claim));
        }

    }  // namespace

    bool MaySeatWin(const RuleSet& rules, bool callingDeclared, WinSource source) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return false;
        }
        ScoreCallFacts call;
        call.callingDeclared = callingDeclared;
        call.source = source;
        return table->win.may.value.Evaluate(MakeScoreMayWinContext(rules, call));
    }

    bool AsksMinimum(const RuleSet& rules) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        return table != nullptr && table->win.minimumAsked.value.Evaluate(MakeScoreMinimumAskedContext(rules));
    }

    bool ReachesMinimum(const RuleSet& rules, const ScoreBreakdown& win) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return false;
        }
        if (!AsksMinimum(rules)) {
            return true;
        }
        ScoreScoredFacts scored;
        scored.points = win.points;
        scored.doubles = win.doubles;
        scored.score = win.score;
        return table->win.minimumMet.value.Evaluate(MakeScoreMinimumMetContext(rules, scored));
    }

    bool MayChow(const RuleSet& rules, bool fromPrevious) noexcept {
        return AskClaim(rules, &ScoreClaimFormulas::chow, fromPrevious);
    }

    bool MayRobKong(const RuleSet& rules, bool fromPrevious) noexcept {
        return AskClaim(rules, &ScoreClaimFormulas::robKong, fromPrevious);
    }

    bool HasChows(const RuleSet& rules) noexcept {
        return MayChow(rules, true) || MayChow(rules, false);
    }

    bool HasKongRobbing(const RuleSet& rules) noexcept {
        return MayRobKong(rules, true) || MayRobKong(rules, false);
    }

}  // namespace BECore::Mahjong
