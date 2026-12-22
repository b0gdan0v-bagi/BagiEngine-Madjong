#include "ArenaRuleEffects.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <cmath>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr size_t kSides = 2;
        constexpr size_t kMedianPercent = 50;
        constexpr size_t kHighPercent = 90;

        /// What one seed gives under one rules. Each seed writes only its own slots.
        struct SideSlot {
            RuleHandRow row;
            Vector<HeldLine> winnerLines;
            /// Of the three losing seats together: an entry per seat that holds the kind.
            Vector<HeldLine> loserLines;
        };

        void FillSlot(const HandModel& hand, SideSlot& slot) {
            const HandSettlement settlement = SettleHand(hand);
            const MahjongSettings& settings = hand.GetSettings();
            RuleHandRow& row = slot.row;
            row.drawn = !IsSeat(settlement.winner);
            row.discards = static_cast<int>(eastl::count_if(hand.Moves().begin(), hand.Moves().end(), [](const HandMove& move) { return move.kind == MoveKind::Discard; }));
            row.deltas = settlement.deltas;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                row.declared += hand.GetHand(seat).callingDeclared ? 1 : 0;
                row.pointsMoved += eastl::max(settlement.deltas[seat], 0);
            }
            if (row.drawn) {
                return;
            }
            row.winScore = settlement.scores[settlement.winner];
            row.selfDraw = hand.Result()->source == WinSource::SelfDraw;
            size_t loser = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Vector<HeldLine> lines = HeldLines(settlement.breakdowns[seat], settings.limit, settings.rules);
                if (seat == settlement.winner) {
                    for (const HeldLine& line : lines) {
                        row.winnerKinds[static_cast<size_t>(line.kind)] = true;
                    }
                    slot.winnerLines = lines;
                } else {
                    row.losingScores[loser++] = settlement.scores[seat];
                    slot.loserLines.insert(slot.loserLines.end(), lines.begin(), lines.end());
                }
            }
        }

        Optional<double> ValueOf(const RuleHandRow& row, RuleMetric metric) {
            switch (metric) {
                case RuleMetric::DrawnPercent:
                    return row.drawn ? kPercent : 0.0;
                case RuleMetric::Discards:
                    return static_cast<double>(row.discards);
                case RuleMetric::DeclaredPercent:
                    return kPercent * row.declared / kSeatCount;
                case RuleMetric::WinScore:
                    if (!row.winScore.has_value()) {
                        return std::nullopt;
                    }
                    return static_cast<double>(*row.winScore);
                case RuleMetric::PointsMoved:
                    return static_cast<double>(row.pointsMoved);
                case RuleMetric::LosingScore: {
                    if (row.drawn) {
                        return std::nullopt;
                    }
                    int sum = 0;
                    for (const int score : row.losingScores) {
                        sum += score;
                    }
                    return static_cast<double>(sum) / static_cast<double>(kOthersSeats);
                }
            }
            return std::nullopt;
        }

        /// `value` is `Optional<double>(const RuleHandRow&)`. Both sides hold the same seeds in the same order.
        template <typename TValue>
        RuleComparison Compare(const Vector<RuleHandRow>& a, const Vector<RuleHandRow>& b, bool paired, const TValue& value) {
            Vector<double> left;
            Vector<double> right;
            Vector<double> differences;
            left.reserve(a.size());
            right.reserve(b.size());
            differences.reserve(a.size());
            for (size_t index = 0; index < a.size(); ++index) {
                const Optional<double> x = value(a[index]);
                const Optional<double> y = value(b[index]);
                if (x) {
                    left.push_back(*x);
                }
                if (y) {
                    right.push_back(*y);
                }
                if (x && y) {
                    differences.push_back(*y - *x);
                }
            }
            RuleComparison comparison;
            comparison.a = MeanCi(left);
            comparison.b = MeanCi(right);
            if (paired) {
                comparison.difference = MeanCi(differences);
            } else if (comparison.a.n > 0 && comparison.b.n > 0) {
                MeanInterval& difference = comparison.difference;
                difference.n = eastl::min(comparison.a.n, comparison.b.n);
                difference.mean = comparison.b.mean - comparison.a.mean;
                if (comparison.a.hasInterval && comparison.b.hasInterval) {
                    difference.half = std::sqrt(comparison.a.half * comparison.a.half + comparison.b.half * comparison.b.half);
                    difference.hasInterval = true;
                }
            }
            return comparison;
        }

        /// The nearest-rank percentile of the sorted `values`, which are not empty.
        int Percentile(const Vector<int>& values, size_t percent) {
            constexpr size_t kWhole = 100;
            const size_t rank = (percent * values.size() + kWhole - 1) / kWhole;
            return values[rank - 1];
        }

        RuleSpread SpreadOf(const Vector<RuleHandRow>& rows) {
            Vector<int> scores;
            Vector<double> winScores;
            Vector<double> points;
            points.reserve(rows.size() * kSeatCount);
            for (const RuleHandRow& row : rows) {
                if (row.winScore.has_value()) {
                    scores.push_back(*row.winScore);
                    winScores.push_back(static_cast<double>(*row.winScore));
                }
                for (const int delta : row.deltas) {
                    points.push_back(static_cast<double>(delta));
                }
            }
            RuleSpread spread;
            spread.pointsSd = MeanCi(points).sd;
            if (!scores.empty()) {
                eastl::sort(scores.begin(), scores.end());
                spread.winScoreSd = MeanCi(winScores).sd;
                spread.winScoreMedian = Percentile(scores, kMedianPercent);
                spread.winScoreP90 = Percentile(scores, kHighPercent);
                spread.winScoreMax = scores.back();
            }
            return spread;
        }

        /// The slots of the rules `side` (0 or 1) summed in seed order.
        RuleSideResult SideOf(const MahjongSettings& settings, const Vector<SideSlot>& slots, size_t side) {
            RuleSideResult result;
            result.settings = settings;
            result.rows.reserve(slots.size() / kSides);
            for (size_t index = side; index < slots.size(); index += kSides) {
                const SideSlot& slot = slots[index];
                result.rows.push_back(slot.row);
                result.won += slot.row.drawn ? 0 : 1;
                result.selfDraws += slot.row.selfDraw ? 1 : 0;
                for (const HeldLine& line : slot.winnerLines) {
                    AddHeldLine(result.winners, line);
                }
                for (const HeldLine& line : slot.loserLines) {
                    AddHeldLine(result.losers, line);
                }
            }
            result.spread = SpreadOf(result.rows);
            return result;
        }

    }  // namespace

    Vector<HeldLine> HeldLines(const ScoreBreakdown& breakdown, int limit, const RuleSet& rules) {
        Vector<HeldLine> held;
        int dora = 0;
        for (const ScoreLine& line : breakdown.lines) {
            dora += IsDoraLine(line.kind) ? line.doubles : 0;
            auto found = eastl::find_if(held.begin(), held.end(), [&line](const HeldLine& one) { return one.kind == line.kind; });
            if (found == held.end()) {
                HeldLine one;
                one.kind = line.kind;
                held.push_back(one);
                found = held.end() - 1;
            }
            found->points += line.points;
            found->doubles += line.doubles;
        }
        for (HeldLine& one : held) {
            if (breakdown.limitHand.has_value()) {
                one.limitHand = true;
                one.limitScore = breakdown.score;
            } else {
                // The dora that stay are still no yaku: without the only one they score nothing.
                const int doraLeft = dora - (IsDoraLine(one.kind) ? one.doubles : 0);
                one.addedScore = breakdown.score - TotalsOf(breakdown.points - one.points, breakdown.doubles - one.doubles, limit, rules, doraLeft).score;
            }
        }
        return held;
    }

    void AddHeldLine(ScoreLineCounts& counts, const HeldLine& line) {
        LineCounts& count = counts[static_cast<size_t>(line.kind)];
        ++count.holdings;
        count.points += line.points;
        count.doubles += line.doubles;
        count.addedScore += line.addedScore;
        count.limitHand = count.limitHand || line.limitHand;
        count.limitScore += line.limitScore;
    }

    bool SameTileSet(const MahjongSettings& a, const MahjongSettings& b) noexcept {
        return a.flowers == b.flowers && a.rules.doraWall == b.rules.doraWall;
    }

    String ValidateRuleEffectsConfig(const RuleEffectsConfig& config) {
        ArenaConfig valid;
        valid.first = config.first;
        valid.count = config.count;
        valid.focus.push_back(config.player);
        valid.others = config.player;
        valid.jobs = config.jobs;
        for (const MahjongSettings* settings : {&config.settingsA, &config.settingsB}) {
            valid.settings = *settings;
            const String problem = ValidateArenaConfig(valid);
            if (!problem.empty()) {
                return problem;
            }
        }
        return {};
    }

    std::expected<RuleEffectsResult, String> RunRuleEffects(const RuleEffectsConfig& config) {
        const String problem = ValidateRuleEffectsConfig(config);
        if (!problem.empty()) {
            return std::unexpected(problem);
        }
        const Array<const MahjongSettings*, kSides> settings{&config.settingsA, &config.settingsB};
        const size_t seedCount = static_cast<size_t>(config.count);
        Vector<SideSlot> slots(seedCount * kSides);
        ArenaPlayers players;
        players.fill(config.player);
        const String error = Tools::PlaySeeds(config.count, config.jobs, [&] {
            return [&](int index) -> String {
                const uint32_t seed = config.first + static_cast<uint32_t>(index);
                for (size_t side = 0; side < kSides; ++side) {
                    SideSlot& slot = slots[static_cast<size_t>(index) * kSides + side];
                    slot.row.seed = seed;
                    const HandObserver observer = [&slot](const HandModel& hand, Seat actor) {
                        if (actor == kNoSeat) {
                            FillSlot(hand, slot);
                        }
                    };
                    const std::expected<HandRecord, String> record = PlayArenaHand(seed, *settings[side], players, false, nullptr, &observer);
                    if (!record.has_value()) {
                        return Format("rules '{}': {}", RulesNameOf(*settings[side]), record.error().c_str());
                    }
                }
                return {};
            };
        });
        if (!error.empty()) {
            return std::unexpected(error);
        }

        RuleEffectsResult result;
        result.first = config.first;
        result.count = config.count;
        result.player = config.player.name;
        result.paired = SameTileSet(config.settingsA, config.settingsB);
        result.a = SideOf(config.settingsA, slots, 0);
        result.b = SideOf(config.settingsB, slots, 1);
        for (size_t metric = 0; metric < kRuleMetricCount; ++metric) {
            result.metrics[metric] = Compare(result.a.rows, result.b.rows, result.paired, [metric](const RuleHandRow& row) { return ValueOf(row, static_cast<RuleMetric>(metric)); });
        }
        for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
            result.winnersHolding[kind] = Compare(result.a.rows, result.b.rows, result.paired, [kind](const RuleHandRow& row) { return Optional<double>(row.winnerKinds[kind] ? kPercent : 0.0); });
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
