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

        /// Calls `report(tile, kind)` for each row of `setDoubles` that doubles an open pung of a tile of the ids `firstId` to
        /// `endId` (excluded).
        template <typename TReport>
        void AskOpenPungs(const RuleSet& rules, Wind seatWind, Wind roundWind, uint8_t firstId, uint8_t endId, const TReport& report) noexcept {
            const ScoreRuleTable* table = ScoreTableOf(rules);
            if (table == nullptr) {
                return;
            }
            ScoreHandFacts hand;
            SetScoreHandWinds(hand, seatWind, roundWind);
            const ScoreLinesFacts lines;
            // The default set is an open pung; its tile is changed under the context.
            ScoreSetFacts pung;
            const Context context = MakeScoreSetContext(rules, hand, lines, pung);
            for (uint8_t id = firstId; id < endId; ++id) {
                pung.first = ScoreTileFactsOf(Tile{id});
                for (const ScoreLineRow& row : table->Rows(ScoreGroup::SetDoubles)) {
                    if (row.when.value.Evaluate(context) && row.doubles.value.Evaluate(context) > 0) {
                        report(Tile{id}, row.kind);
                    }
                }
            }
        }

        /// Whether the row of `CallingFirstHand` doubles a win whose calling hand was declared after `discardCount` discards.
        bool DoublesDeclaration(const RuleSet& rules, const ScoreRuleTable& table, Wind seatWind, Wind roundWind, int discardCount) noexcept {
            ScoreHandFacts hand;
            SetScoreHandWinds(hand, seatWind, roundWind);
            // The group is asked about a winner only.
            hand.won = true;
            hand.callingDeclared = true;
            hand.callingAtDiscardCount = discardCount;
            const ScoreLinesFacts lines;
            const Context context = MakeScoreHandContext(rules, hand, lines);
            for (const ScoreLineRow& row : table.Rows(ScoreGroup::Circumstances)) {
                if (row.kind == ScoreKind::CallingFirstHand && row.when.value.Evaluate(context) && row.doubles.value.Evaluate(context) > 0) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    ValueTiles ValueTilesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept {
        ValueTiles values;
        AskOpenPungs(rules, seatWind, roundWind, 0, kKindCount, [&values](Tile tile, ScoreKind) { values.Add(tile); });
        return values;
    }

    bool IsValueTile(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept {
        bool doubled = false;
        if (tile.IsPlayable()) {
            AskOpenPungs(rules, seatWind, roundWind, tile.Id(), static_cast<uint8_t>(tile.Id() + 1), [&doubled](Tile, ScoreKind) { doubled = true; });
        }
        return doubled;
    }

    WindDoubles WindDoublesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept {
        WindDoubles winds;
        AskOpenPungs(rules, seatWind, roundWind, kFirstWindId, kFirstDragonId, [&winds](Tile tile, ScoreKind kind) {
            if (kind == ScoreKind::OwnWindSet) {
                winds.seat.Add(tile);
            } else if (kind == ScoreKind::RoundWindSet) {
                winds.round.Add(tile);
            }
        });
        return winds;
    }

    int SetPointsOf(const RuleSet& rules, MeldKind kind, bool concealed, Tile tile) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return 0;
        }
        const ScoreHandFacts hand;
        const ScoreLinesFacts lines;
        ScoreSetFacts set;
        set.kind = kind;
        set.concealed = concealed;
        set.first = ScoreTileFactsOf(tile);
        const Context context = MakeScoreSetContext(rules, hand, lines, set);
        int points = 0;
        for (const ScoreLineRow& row : table->Rows(ScoreGroup::SetPoints)) {
            if (row.when.value.Evaluate(context)) {
                points = AddSaturating(points, ClampLinePoints(row.points.value.Evaluate(context)));
            }
        }
        return points;
    }

    int CapFanOf(const RuleSet& rules, int limit) noexcept {
        const int most = TotalsOf(0, kMostFan, limit, rules).score;
        for (int fan = 0; fan < kMostFan; ++fan) {
            if (TotalsOf(0, fan, limit, rules).score == most) {
                return fan;
            }
        }
        return kMostFan;
    }

    int FanOfScore(const RuleSet& rules, int limit, int score) noexcept {
        for (int fan = 0; fan < kMostFan; ++fan) {
            if (TotalsOf(0, fan, limit, rules).score >= score) {
                return fan;
            }
        }
        return CapFanOf(rules, limit);
    }

    bool IsCallingOptional(const RuleSet& rules) noexcept {
        for (const WinSource source : EnumUtils<WinSource>::Values()) {
            if (!MaySeatWin(rules, false, source)) {
                return false;
            }
        }
        return true;
    }

    bool MayWinUndeclared(const RuleSet& rules) noexcept {
        for (const WinSource source : EnumUtils<WinSource>::Values()) {
            if (MaySeatWin(rules, false, source)) {
                return true;
            }
        }
        return false;
    }

    bool DeclarationPays(const RuleSet& rules, Wind seatWind, Wind roundWind, int discardCount) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        return table != nullptr && (!IsCallingOptional(rules) || DoublesDeclaration(rules, *table, seatWind, roundWind, discardCount));
    }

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
