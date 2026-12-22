#include "Score.h"

#include <Mahjong/Game/ScoreReading.h>

namespace BECore::Mahjong {

    namespace {

        /// A `cap` or a `score` a formula answered, held to what a score may be: a multiple of the rounding in `0..LimitCap`.
        int ClampToLimit(int value, int limit, int rounding) noexcept {
            return RoundDownTo(eastl::clamp(value, 0, LimitCap(limit, rounding)), rounding);
        }

        /// The lines of the reading being scored as they are written.
        struct ReadingLines {
            ScoreBreakdown& breakdown;
            /// What `lines.points` of a formula reads
            ScoreLinesFacts facts;
            size_t most = 0;
            Tile winning;
        };

        /// Writes the lines `rows` give over `context`. `subject` is the tile of what the context is about (the set's first tile, the
        /// pair, the bonus tile; invalid for the whole hand).
        void AddLines(const Vector<ScoreLineRow>& rows, const Context& context, Tile subject, ReadingLines& lines) {
            ScoreBreakdown& breakdown = lines.breakdown;
            for (const ScoreLineRow& row : rows) {
                if (breakdown.lines.size() >= lines.most) {
                    return;
                }
                if (!row.when.value.Evaluate(context)) {
                    continue;
                }
                const int points = ClampLinePoints(row.points.value.Evaluate(context));
                const int doubles = eastl::clamp(row.doubles.value.Evaluate(context), 0, kMaxRuleDoubles);
                // So a points value or a double that the rules set to 0 does not show in the score.
                if (points == 0 && doubles == 0) {
                    continue;
                }
                Tile tile;
                if (row.tile == ScoreTileSource::Winning) {
                    tile = lines.winning;
                } else if (row.tile != ScoreTileSource::None) {
                    tile = subject;
                }
                breakdown.lines.push_back({row.kind, tile, points, doubles});
                breakdown.points = AddSaturating(breakdown.points, points);
                breakdown.doubles = AddSaturating(breakdown.doubles, doubles);
                lines.facts.points = breakdown.points;
            }
        }

        /// Every line of one reading, group by group, and what they come to.
        void ScoreOneReading(const ScoreInput& input, const ScoreRuleTable& table, const ScoreHandFacts& hand, const ScoreReadingFacts& reading, ScoreBreakdown& breakdown) {
            breakdown.ClearKeepingCapacity();
            breakdown.won = input.won;
            const bool ofTheSet = input.hand.bonus.size() <= static_cast<size_t>(kBonusCount);
            ReadingLines lines{breakdown, {}, ofTheSet ? static_cast<size_t>(kMaxHandScoreLines) : std::numeric_limits<size_t>::max(), hand.winning.tile};
            const Context whole = MakeScoreHandContext(input.rules, hand, lines.facts);
            for (const ScoreGroup group : EnumUtils<ScoreGroup>::Values()) {
                if (IsWinnerGroup(group) && !input.won) {
                    continue;
                }
                const Vector<ScoreLineRow>& rows = table.Rows(group);
                switch (ScoreScopeOf(group)) {
                    case ScoreScope::Hand:
                        AddLines(rows, whole, Tile{}, lines);
                        break;
                    case ScoreScope::Set:
                        for (const ScoreSetFacts& set : reading.sets) {
                            AddLines(rows, MakeScoreSetContext(input.rules, hand, lines.facts, set), set.first.tile, lines);
                        }
                        break;
                    case ScoreScope::Pair:
                        if (reading.pair.valid) {
                            AddLines(rows, MakeScorePairContext(input.rules, hand, reading.pair), reading.pair.tile, lines);
                        }
                        break;
                    case ScoreScope::Bonus:
                        for (const Tile bonus : input.hand.bonus) {
                            const ScoreTileFacts& tile = ScoreTileFactsOf(bonus);
                            AddLines(rows, MakeScoreBonusContext(input.rules, hand, lines.facts, tile), tile.tile, lines);
                        }
                        break;
                    case ScoreScope::Shape:
                        AddLines(rows, MakeScoreShapeContext(input.rules, hand, lines.facts, reading), reading.pair.tile, lines);
                        break;
                    case ScoreScope::Limit:
                    case ScoreScope::Totals:
                    case ScoreScope::Payment:
                    case ScoreScope::MayWin:
                    case ScoreScope::MinimumAsked:
                    case ScoreScope::MinimumMet:
                    case ScoreScope::Claim:
                        break;
                }
            }
            int dora = 0;
            for (const ScoreLine& line : breakdown.lines) {
                if (line.kind == ScoreKind::Dora || line.kind == ScoreKind::UraDora) {
                    dora = AddSaturating(dora, line.doubles);
                }
            }
            const ScoreTotals totals = TotalsOf(breakdown.points, breakdown.doubles, input.limit, input.rules, dora);
            breakdown.raw = totals.raw;
            breakdown.score = totals.score;
        }

        /// The score of the limit rows that hold, no reading scored: the first one's line and number, or under `limitsStack` a line of
        /// each and their numbers added up.
        Optional<ScoreBreakdown> ScoreLimitHand(const ScoreInput& input, const ScoreRuleTable& table, const ScoreHandFacts& hand) {
            ScoreTotalFacts total;
            total.limit = input.limit;
            const Context totals = MakeScoreTotalsContext(input.rules, total);
            total.cap = ClampToLimit(table.totals.cap.value.Evaluate(totals), input.limit, input.rules.rounding);
            const Context context = MakeScoreLimitContext(input.rules, hand, total);
            ScoreBreakdown breakdown;
            int sum = 0;
            for (const ScoreLimitRow& row : table.limits) {
                if (breakdown.lines.size() >= static_cast<size_t>(kMaxHandScoreLines) || !row.when.value.Evaluate(context)) {
                    continue;
                }
                // Written although it carries neither points nor doubles.
                breakdown.lines.push_back({row.kind, Tile{}, 0, 0});
                sum = AddSaturating(sum, eastl::max(row.score.value.Evaluate(context), 0));
                if (!table.limitsStack) {
                    break;
                }
            }
            if (breakdown.lines.empty()) {
                return std::nullopt;
            }
            breakdown.won = true;
            breakdown.limitHand = breakdown.lines.front().kind;
            breakdown.raw = ClampToLimit(sum, input.limit, input.rules.rounding);
            breakdown.score = breakdown.raw;
            return breakdown;
        }

    }  // namespace

    ScoreTotals TotalsOf(int points, int doubles, int limit, const RuleSet& rules, int dora) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return {};
        }
        ScoreTotalFacts total;
        total.points = points;
        total.doubles = doubles;
        total.dora = dora;
        total.limit = limit;
        const Context context = MakeScoreTotalsContext(rules, total);
        // Each result is stored in `total` for the next formula.
        total.raw = eastl::max(table->totals.raw.value.Evaluate(context), 0);
        total.cap = ClampToLimit(table->totals.cap.value.Evaluate(context), limit, rules.rounding);
        return {total.raw, ClampToLimit(table->totals.score.value.Evaluate(context), limit, rules.rounding)};
    }

    ScoreBreakdown ScoreSeat(const ScoreInput& input) {
        ScoreBreakdown best;
        best.won = input.won;
        const ScoreRuleTable* table = ScoreTableOf(input.rules);
        if (table == nullptr) {
            return best;
        }
        ScoreHandFacts hand;
        FillScoreHandFacts(input, *table, hand);
        if (input.won) {
            if (Optional<ScoreBreakdown> limitHand = ScoreLimitHand(input, *table, hand)) {
                return eastl::move(*limitHand);
            }
        }
        // The two breakdowns trade places, so the lines of a reading that lost are written over.
        ScoreBreakdown candidate;
        bool first = true;
        for (const ScoreReadingFacts& reading : hand.readings) {
            ScoreOneReading(input, *table, hand, reading, candidate);
            if (first || candidate.raw > best.raw) {
                eastl::swap(best, candidate);
                first = false;
            }
        }
        return best;
    }

}  // namespace BECore::Mahjong
