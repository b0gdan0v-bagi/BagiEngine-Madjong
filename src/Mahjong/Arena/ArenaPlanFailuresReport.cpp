#include "ArenaPlanFailuresReport.h"

#include <Mahjong/Arena/ArenaChartsClasses.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/ToolsCommon/ReportText.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Arena {

    namespace {

        using Tools::AddLeft;
        using Tools::AddRight;
        using Tools::EndLine;
        using Tools::kSignificantWidth;
        using Tools::kSignificantWord;
        using Tools::PercentOf;
        using Tools::Plain;
        using Tools::SignedWithInterval;

        constexpr StringView kFewWord = "few";
        constexpr int kLabelWidth = 24;
        constexpr int kCountWidth = 8;
        constexpr int kShareWidth = 7;
        constexpr int kPointsWidth = 8;
        /// "-1234.56 +- 123.45".
        constexpr int kDifferenceWidth = 18;
        constexpr int kGridWidth = 6;
        /// The columns of the ends: "own".
        constexpr int kEndWidth = 8;
        constexpr Array<StringView, kPlanEndCount> kEndShortNames{"won1s", "wonoth", "own", "other", "drawn"};

        /// `few` (never significant), else `significant` when the interval excludes 0.
        String FewMark(bool few, const MeanInterval& interval) {
            if (few) {
                return Format("{}", kFewWord);
            }
            return Tools::IsSignificant(interval) ? Format("{}", kSignificantWord) : String();
        }

        void AddDifference(String& text, const PlanCell& cell, const MeanInterval& interval) {
            AddRight(text, SignedWithInterval(interval), kDifferenceWidth);
            AddRight(text, FewMark(cell.IsFew(), interval), kSignificantWidth);
        }

        void AddHeader(String& text, const PlanFailuresResult& result, const PlanFailuresTables& tables) {
            const ArenaConfig& config = result.config.arena;
            const ArenaPlayer& focus = config.focus.front();
            const int64_t last = static_cast<int64_t>(config.first) + config.count - 1;
            text.append(Format("Plan failures: seeds {} .. {} ({} seeds, {} hands)\n", config.first, last, config.count, static_cast<int64_t>(config.count) * kSeatCount));
            text.append(Format("focus: {}\ncomparator: {}\nothers: {}\n", focus.name.c_str(), ComparatorOf(focus).name.c_str(), config.others.name.c_str()));
            if (Tools::ReportsRules(config.settings)) {
                text.append(Format("{}\n", Tools::RulesReportLine(config.settings)));
            }
            text.append(Format("{}\n", SeedIntervalLine(config.count).c_str()));
            text.append("a hand is one seed and one seat of the focus player, played with its plan and as the comparator on the same wall; a difference is per hand,\n");
            text.append("the plan run minus the comparator, in points (percent for wins and gave-the-win), clustered by seed\n");
            text.append("a plan hand: the plan was active at some own decision of the seat (ActiveHandPlan is not the speed plan); a never-active hand plays as its comparator\n");
            text.append("ends of a hand for the seat: won one-suit | won other | lost, own discard (another seat won on the seat's discard, a robbed kong it owned included) |\n");
            text.append("lost, other (another seat won otherwise, self-draws too) | drawn\n");
            text.append(Format("{}: fewer than {} hands or {} seeds, never {}\n", kFewWord, kFewRows, kFewSeeds, kSignificantWord));
            text.append(Format("plan hands: {} of {} hands ({}%), never active: {}, never active and different from the comparator: {} (expected 0)\n", tables.plan.hands, tables.all.hands,
                               Plain(PercentOf(tables.plan.hands, tables.all.hands)).c_str(), tables.neverActive, tables.neverActiveDifferent));
            text.append(
                Format("threshold of the entry: {} points a hand over all hands; a ceiling is the most a change could win (an upper estimate), see part 4\n", Plain(kCeilingThreshold).c_str()));
        }

        void AddEndsHeader(String& text, StringView first) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", first), kLabelWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "share %", kShareWidth);
            AddRight(text, "plan pts", kPointsWidth);
            AddRight(text, "cmp pts", kPointsWidth);
            AddRight(text, "plan - cmp", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            EndLine(text, start);
        }

        void AddEndsRow(String& text, StringView label, const PlanCell& cell, int64_t whole) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", label), kLabelWidth);
            if (cell.hands > 0) {
                AddRight(text, Format("{}", cell.hands), kCountWidth);
                AddRight(text, Plain(PercentOf(cell.hands, whole)), kShareWidth);
                AddRight(text, Plain(Tools::AverageOf(cell.planPoints, cell.hands)), kPointsWidth);
                AddRight(text, Plain(Tools::AverageOf(cell.comparatorPoints, cell.hands)), kPointsWidth);
                AddDifference(text, cell, cell.points);
            }
            EndLine(text, start);
        }

        void AddEnds(String& text, const PlanFailuresTables& tables) {
            text.append("\n1. how the plan hands end (by the plan run's end)\n");
            AddEndsHeader(text, "plan hands");
            for (size_t end = 0; end < kPlanEndCount; ++end) {
                AddEndsRow(text, NameOf(static_cast<PlanEnd>(end)), tables.endsOfPlanHands[end], tables.plan.hands);
            }
            AddEndsRow(text, "all plan hands", tables.plan, tables.plan.hands);
            text.append("\n");
            AddEndsHeader(text, "all hands");
            for (size_t end = 0; end < kPlanEndCount; ++end) {
                AddEndsRow(text, NameOf(static_cast<PlanEnd>(end)), tables.endsOfAllHands[end], tables.all.hands);
            }
            AddEndsRow(text, "all hands", tables.all, tables.all.hands);

            text.append("\nplan hands, percent: the plan run's end (rows) by the comparator's end (columns)\n");
            const size_t start = text.size();
            AddLeft(text, "plan run \\ comparator", kLabelWidth);
            for (const StringView name : kEndShortNames) {
                AddRight(text, Format("{}", name), kEndWidth);
            }
            EndLine(text, start);
            for (size_t plan = 0; plan < kPlanEndCount; ++plan) {
                const size_t row = text.size();
                AddLeft(text, Format("{}", NameOf(static_cast<PlanEnd>(plan))), kLabelWidth);
                for (size_t comparator = 0; comparator < kPlanEndCount; ++comparator) {
                    AddRight(text, tables.plan.hands > 0 ? Plain(PercentOf(tables.cross[plan][comparator], tables.plan.hands)) : String(), kEndWidth);
                }
                EndLine(text, row);
            }
        }

        void AddStateRow(String& text, StringView table, StringView bin, const PlanCell& cell, int64_t planHands) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", table), kLabelWidth);
            AddRight(text, Format("{}", bin), kShareWidth);
            if (cell.hands > 0) {
                AddRight(text, Format("{}", cell.hands), kCountWidth);
                AddRight(text, Plain(PercentOf(cell.hands, planHands)), kShareWidth);
                AddDifference(text, cell, cell.points);
                for (const int64_t count : cell.ends) {
                    AddRight(text, Plain(PercentOf(count, cell.hands)), kEndWidth);
                }
                AddRight(text, SignedWithInterval(cell.wins), kDifferenceWidth);
                AddRight(text, SignedWithInterval(cell.gaveWin), kDifferenceWidth);
            }
            EndLine(text, start);
        }

        void AddStates(String& text, const PlanFailuresTables& tables) {
            text.append("\n2. the state when the plan turns on (the first own decision with the plan active; bins fixed before any run)\n");
            const size_t start = text.size();
            AddLeft(text, "feature", kLabelWidth);
            AddRight(text, "bin", kShareWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "share %", kShareWidth);
            AddRight(text, "plan - cmp", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            for (const StringView name : kEndShortNames) {
                AddRight(text, Format("{} %", name), kEndWidth);
            }
            AddRight(text, "wins %", kDifferenceWidth);
            AddRight(text, "gave win %", kDifferenceWidth);
            EndLine(text, start);
            const Span<const PlanStateTable> states = PlanStateTables();
            for (size_t table = 0; table < tables.states.size(); ++table) {
                for (size_t bin = 0; bin < tables.states[table].size(); ++bin) {
                    AddStateRow(text, states[table].name, states[table].bins[bin], tables.states[table][bin], tables.plan.hands);
                }
            }
        }

        size_t LastReachedNumber(const PlanFailuresTables& tables) {
            size_t last = 0;
            for (const Array<PlanCourseRow, kPlanTurnPoints>& rows : tables.course) {
                for (size_t number = 0; number < rows.size(); ++number) {
                    if (rows[number].reached > 0 && number > last) {
                        last = number;
                    }
                }
            }
            return last;
        }

        void AddCourse(String& text, const PlanFailuresTables& tables) {
            text.append("\n3. the course (the own turns of the plan hands, by the discards made; the plan shanten is that of the own-turn view)\n");
            const size_t last = LastReachedNumber(tables);
            const size_t start = text.size();
            AddLeft(text, "group, discards", kLabelWidth);
            AddRight(text, "reached", kCountWidth);
            AddRight(text, "active", kCountWidth);
            AddRight(text, "mean sh", kShareWidth);
            AddRight(text, "ready %", kShareWidth);
            EndLine(text, start);
            for (size_t group = 0; group < kPlanGroupCount; ++group) {
                for (size_t number = 0; number <= last; ++number) {
                    const PlanCourseRow& row = tables.course[group][number];
                    const size_t line = text.size();
                    AddLeft(text, Format("{} {}", NameOf(static_cast<PlanGroup>(group)), number), kLabelWidth);
                    if (row.reached > 0) {
                        AddRight(text, Format("{}", row.reached), kCountWidth);
                        AddRight(text, Format("{}", row.active), kCountWidth);
                        AddRight(text, Plain(Tools::AverageOf(row.shantenSum, row.reached)), kShareWidth);
                        AddRight(text, Plain(PercentOf(row.ready, row.reached)), kShareWidth);
                    }
                    EndLine(text, line);
                }
            }

            text.append("\nthe plan turning off and on (between own decisions; switches = off-switches and turn-ons after an off) and the legal chows, pungs and kongs it refused\n");
            const size_t head = text.size();
            AddLeft(text, "plan hands ending", kLabelWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "off %", kShareWidth);
            AddRight(text, "on again %", kShareWidth + 3);
            AddRight(text, "switches", kCountWidth);
            AddRight(text, "refused %", kShareWidth + 2);
            AddRight(text, "refusals", kCountWidth);
            EndLine(text, head);
            for (size_t end = 0; end <= kPlanEndCount; ++end) {
                const PlanSwitchRow& row = tables.switches[end];
                const size_t line = text.size();
                AddLeft(text, end < kPlanEndCount ? Format("{}", NameOf(static_cast<PlanEnd>(end))) : String("all plan hands"), kLabelWidth);
                if (row.hands > 0) {
                    AddRight(text, Format("{}", row.hands), kCountWidth);
                    AddRight(text, Plain(PercentOf(row.withOff, row.hands)), kShareWidth);
                    AddRight(text, Plain(PercentOf(row.withReactivation, row.hands)), kShareWidth + 3);
                    AddRight(text, Plain(Tools::AverageOf(row.switches, row.hands)), kCountWidth);
                    AddRight(text, Plain(PercentOf(row.withRefusal, row.hands)), kShareWidth + 2);
                    AddRight(text, Format("{}", row.refusals), kCountWidth);
                }
                EndLine(text, line);
            }
        }

        /// The mark of a ceiling: `few`, or `significant` when the interval of the gain is above 0.
        String CeilingMark(const PlanCeiling& ceiling) {
            if (ceiling.IsFew()) {
                return Format("{}", kFewWord);
            }
            return Tools::IsSignificant(ceiling.interval) && ceiling.interval.mean > 0.0 ? Format("{}", kSignificantWord) : String();
        }

        void AddCeilingRow(String& text, StringView label, const PlanCeiling& ceiling) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", label), kLabelWidth);
            if (ceiling.hands > 0) {
                AddRight(text, Format("{}", ceiling.hands), kCountWidth);
                AddRight(text, Format("{}", ceiling.seeds), kCountWidth);
                AddRight(text, Plain(ceiling.value), kPointsWidth);
                AddRight(text, SignedWithInterval(ceiling.interval), kDifferenceWidth);
                AddRight(text, CeilingMark(ceiling), kSignificantWidth);
            }
            EndLine(text, start);
        }

        void AddCeilingHeader(String& text, StringView first) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", first), kLabelWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "seeds", kCountWidth);
            AddRight(text, "ceiling", kPointsWidth);
            AddRight(text, "gain, all hands", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            EndLine(text, start);
        }

        /// A grid cell: the ceiling, then `f` for few or `*` for significant; blank without hands.
        String GridCell(const PlanCeiling& ceiling, bool values) {
            if (ceiling.hands == 0) {
                return {};
            }
            if (!values) {
                return Format("{}", ceiling.hands);
            }
            const String mark = ceiling.IsFew() ? String("f") : (CeilingMark(ceiling).empty() ? String() : String("*"));
            return Format("{}{}", Plain(ceiling.value).c_str(), mark.c_str());
        }

        void AddLeaveGrid(String& text, const PlanFailuresTables& tables, bool values) {
            const size_t start = text.size();
            AddLeft(text, values ? "ceiling, discard N \\ shanten > K" : "hands, discard N \\ shanten > K", kLabelWidth + 8);
            for (int shanten = kLeaveFirstShanten; shanten <= kLeaveLastShanten; ++shanten) {
                AddRight(text, Format("K={}", shanten), kGridWidth);
            }
            EndLine(text, start);
            for (size_t discard = 0; discard < kLeaveDiscards; ++discard) {
                const size_t line = text.size();
                AddLeft(text, Format("N={}", kLeaveFirstDiscard + static_cast<int>(discard)), kLabelWidth + 8);
                for (size_t shanten = 0; shanten < kLeaveShantens; ++shanten) {
                    AddRight(text, GridCell(tables.leave[discard][shanten], values), kGridWidth);
                }
                EndLine(text, line);
            }
        }

        String NameOfCeilingRow(const PlanCeilingRow& row) {
            switch (row.set) {
                case PlanCeilingSet::Leave:
                    return Format("leave a plan, N={} K={}", row.discard, row.shanten);
                case PlanCeilingSet::Late:
                    return Format("do not turn on late, discard >= {}", row.discard);
                case PlanCeilingSet::Danger:
                    return String("danger inside the plan, by the rule");
                case PlanCeilingSet::DangerRaw:
                    return String("danger inside the plan, raw (plan points to 0)");
                case PlanCeilingSet::Claims:
                    return String("claims, refused a claim");
            }
            return {};
        }

        void AddCeilings(String& text, const PlanFailuresTables& tables) {
            text.append("\n4. the ceilings: a change that makes a set of plan hands play as the comparator wins at most max(0, -(sum of plan - comparator over the set)) / (all hands)\n");
            text.append("points a hand over all hands, an upper estimate (the later discards and claims of a real probe are not in it); `f` few, `*` the gain's interval is above 0\n");
            text.append("\nleave a plan: the plan active at an own turn of discard number N or later with plan shanten above K\n");
            AddLeaveGrid(text, tables, true);
            text.append("\n");
            AddLeaveGrid(text, tables, false);

            text.append("\ndo not turn on late: the first active decision at discard N or later\n");
            AddCeilingHeader(text, "first active at");
            for (size_t index = 0; index < kLateDiscards; ++index) {
                AddCeilingRow(text, Format("discard >= {}", kLateFirstDiscard + static_cast<int>(index)), tables.late[index]);
            }

            text.append("\ndanger inside the plan: the plan hands lost on the seat's own discard\n");
            AddCeilingHeader(text, "numbers");
            AddCeilingRow(text, "by the rule", tables.danger);
            AddCeilingRow(text, "raw (plan points to 0)", tables.dangerRaw);

            text.append("\nclaims: the plan hands that refused a legal claim\n");
            AddCeilingHeader(text, "set");
            AddCeilingRow(text, "refused a claim", tables.claims);

            text.append("\nthe weights inside the plan are not measured here: the known +0.4 .. +0.5 of docs/bot-weights.md, \"Re-tuned over level 6\"\n");
            const PlanCeilingRow largest = tables.LargestCeilingRow();
            text.append(Format("largest ceiling: {} points a hand over all hands; threshold of the entry: {}: {}; the row: {}\n", Plain(largest.value).c_str(), Plain(kCeilingThreshold).c_str(),
                               largest.value >= kCeilingThreshold ? "reached" : "not reached", NameOfCeilingRow(largest).c_str()));
        }

        void AddCrossRow(String& text, StringView table, StringView rowBin, StringView columnBin, const PlanCell& cell, int64_t planHands) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", table), kLabelWidth);
            AddRight(text, Format("{}", rowBin), kShareWidth);
            AddRight(text, Format("{}", columnBin), kShareWidth);
            if (cell.hands > 0) {
                AddRight(text, Format("{}", cell.hands), kCountWidth);
                AddRight(text, Plain(PercentOf(cell.hands, planHands)), kShareWidth);
                AddDifference(text, cell, cell.points);
                AddRight(text, SignedWithInterval(cell.wins), kDifferenceWidth);
                AddRight(text, SignedWithInterval(cell.gaveWin), kDifferenceWidth);
            }
            EndLine(text, start);
        }

        void AddCrosses(String& text, const PlanFailuresTables& tables) {
            text.append("\n5. the first active decision, two features at a time (the bins of part 2; the cells of a row add up to its row of part 2)\n");
            const size_t start = text.size();
            AddLeft(text, "rows x columns", kLabelWidth);
            AddRight(text, "row", kShareWidth);
            AddRight(text, "column", kShareWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "share %", kShareWidth);
            AddRight(text, "plan - cmp", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            AddRight(text, "wins %", kDifferenceWidth);
            AddRight(text, "gave win %", kDifferenceWidth);
            EndLine(text, start);
            const Span<const PlanStateTable> features = PlanStateTables();
            const Span<const PlanCrossSpec> specs = PlanCrossSpecs();
            for (size_t index = 0; index < specs.size(); ++index) {
                const PlanStateTable& rows = features[specs[index].row];
                const PlanStateTable& columns = features[specs[index].column];
                const String name = Format("{} x {}", rows.name, columns.name);
                for (size_t row = 0; row < rows.bins.size(); ++row) {
                    for (size_t column = 0; column < columns.bins.size(); ++column) {
                        AddCrossRow(text, name.c_str(), rows.bins[row], columns.bins[column], tables.crosses[index][row][column], tables.plan.hands);
                    }
                }
            }

            text.append("\nthe gap set (plan - whole shanten 2 or 3+, what planDecideGap = 2 refuses) cut by the exception candidates; a cut qualifies when plan - cmp is above 0 with its\n");
            text.append(Format("interval above 0, it holds at least {}% of the plan hands and it is not {}\n", Plain(kExceptionMinShare).c_str(), kFewWord));
            const size_t head = text.size();
            AddLeft(text, "cut", kLabelWidth);
            AddRight(text, "hands", kCountWidth);
            AddRight(text, "share %", kShareWidth);
            AddRight(text, "plan - cmp", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            AddRight(text, "qualifies", kEndWidth + 1);
            EndLine(text, head);
            const auto addCut = [&](StringView label, const PlanCell& cell, bool qualifies) {
                const size_t line = text.size();
                AddLeft(text, Format("{}", label), kLabelWidth);
                if (cell.hands > 0) {
                    AddRight(text, Format("{}", cell.hands), kCountWidth);
                    AddRight(text, Plain(PercentOf(cell.hands, tables.plan.hands)), kShareWidth);
                    AddDifference(text, cell, cell.points);
                    if (qualifies) {
                        AddRight(text, "yes", kEndWidth + 1);
                    }
                }
                EndLine(text, line);
            };
            addCut("gap set, all", tables.gapSet, false);
            const Span<const PlanExceptionCandidate> candidates = PlanExceptionCandidates();
            for (size_t index = 0; index < candidates.size(); ++index) {
                addCut(candidates[index].name, tables.gapCuts[index], QualifiesAsException(tables.gapCuts[index], tables.plan.hands));
            }
        }

    }  // namespace

    String FormatPlanFailuresReport(const PlanFailuresResult& result) {
        const PlanFailuresTables tables = TablesOf(result);
        String text;
        AddHeader(text, result, tables);
        AddEnds(text, tables);
        AddStates(text, tables);
        AddCourse(text, tables);
        AddCeilings(text, tables);
        AddCrosses(text, tables);
        return text;
    }

}  // namespace BECore::Mahjong::Arena
