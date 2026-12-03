#include "ArenaPlanFailuresTables.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Arena/ArenaChartsClasses.h>

namespace BECore::Mahjong::Arena {

    namespace {

        // The upper edges of the bins (the last bin is everything above): fixed before any run, see the header.
        constexpr Array<int, 4> kDiscardEdges{0, 2, 5, 8};
        constexpr Array<int, 4> kPlanShantenEdges{1, 2, 3, 4};
        constexpr Array<int, 3> kPlanMinusWholeEdges{0, 1, 2};
        constexpr Array<int, 4> kHonoursEdges{3, 4, 5, 6};
        constexpr Array<int, 4> kSuitAndHonoursEdges{9, 10, 11, 12};

        constexpr Array<StringView, 5> kDiscardBins{"0", "1-2", "3-5", "6-8", "9+"};
        constexpr Array<StringView, 5> kPlanShantenBins{"<=1", "2", "3", "4", "5+"};
        constexpr Array<StringView, 4> kPlanMinusWholeBins{"0", "1", "2", "3+"};
        constexpr Array<StringView, 5> kHonoursBins{"<=3", "4", "5", "6", "7+"};
        constexpr Array<StringView, 5> kSuitAndHonoursBins{"<=9", "10", "11", "12", "13+"};

        constexpr Array<StringView, kPlanEndCount> kEndNames{"won one-suit", "won other", "lost, own discard", "lost, other", "drawn"};
        constexpr Array<StringView, kPlanGroupCount> kGroupNames{"won", "lost", "drawn"};

        /// The index of the first bin whose upper edge holds `value`, the last bin when none does.
        template <size_t N>
        size_t BinOfEdges(int value, const Array<int, N>& edges) noexcept {
            size_t bin = 0;
            while (bin < N && value > edges[bin]) {
                ++bin;
            }
            return bin;
        }

        size_t DiscardOfFirst(const PlanFirstActive& first) noexcept {
            return DiscardBinOf(first.discard);
        }
        size_t PlanShantenOfFirst(const PlanFirstActive& first) noexcept {
            return PlanShantenBinOf(first.planShanten);
        }
        size_t PlanMinusWholeOfFirst(const PlanFirstActive& first) noexcept {
            return PlanMinusWholeBinOf(first.planShanten - first.wholeShanten);
        }
        size_t HonoursOfFirst(const PlanFirstActive& first) noexcept {
            return HonoursBinOf(first.honours);
        }
        size_t SuitAndHonoursOfFirst(const PlanFirstActive& first) noexcept {
            return SuitAndHonoursBinOf(first.suitAndHonours);
        }

        constexpr Array<PlanStateTable, 5> kStateTables{{
            {"discards", kDiscardBins, DiscardOfFirst},
            {"plan shanten", kPlanShantenBins, PlanShantenOfFirst},
            {"plan - whole", kPlanMinusWholeBins, PlanMinusWholeOfFirst},
            {"honours", kHonoursBins, HonoursOfFirst},
            {"suit + honours", kSuitAndHonoursBins, SuitAndHonoursOfFirst},
        }};

        constexpr Array<PlanCrossSpec, 4> kCrossSpecs{{{2, 0}, {2, 3}, {2, 4}, {0, 3}}};

        // The exception candidates of the decide-once probe, fixed with its criterion before the run (`docs/bot-search.md`, "Decide once").
        bool HonoursFiveOrMore(const PlanFirstActive& first) noexcept {
            return first.honours >= 5;
        }
        bool HonoursSixOrMore(const PlanFirstActive& first) noexcept {
            return first.honours >= 6;
        }
        bool SuitAndHonoursElevenOrMore(const PlanFirstActive& first) noexcept {
            return first.suitAndHonours >= 11;
        }
        bool SuitAndHonoursTwelveOrMore(const PlanFirstActive& first) noexcept {
            return first.suitAndHonours >= 12;
        }

        constexpr Array<PlanExceptionCandidate, 4> kExceptionCandidates{{
            {"honours >= 5", HonoursFiveOrMore},
            {"honours >= 6", HonoursSixOrMore},
            {"suit + honours >= 11", SuitAndHonoursElevenOrMore},
            {"suit + honours >= 12", SuitAndHonoursTwelveOrMore},
        }};

        using Traces = Vector<PlanHandTrace>;

        /// Calls `body(begin, end)` for each run of adjacent traces of one seed.
        template <typename TBody>
        void ForEachSeed(const Traces& traces, const TBody& body) {
            size_t begin = 0;
            while (begin < traces.size()) {
                size_t end = begin + 1;
                while (end < traces.size() && traces[end].seed == traces[begin].seed) {
                    ++end;
                }
                body(begin, end);
                begin = end;
            }
        }

        [[nodiscard]] PlanEnd PlanEndOf(const PlanHandTrace& trace) noexcept {
            return EndOf(trace.end, trace.seat);
        }

        [[nodiscard]] PlanEnd ComparatorEndOf(const PlanHandTrace& trace) noexcept {
            return EndOf(trace.comparatorEnd, trace.seat);
        }

        [[nodiscard]] double GaveWin(PlanEnd end) noexcept {
            return end == PlanEnd::LostOwnDiscard ? 1.0 : 0.0;
        }

        /// The cell of the hands `in` takes: the sums, the ends, and the paired differences clustered by seed.
        template <typename TIn>
        PlanCell CellOf(const Traces& traces, const TIn& in) {
            PlanCell cell;
            Vector<SeedShare> points;
            Vector<SeedShare> wins;
            Vector<SeedShare> gave;
            ForEachSeed(traces, [&](size_t begin, size_t end) {
                SeedShare pointShare;
                SeedShare winShare;
                SeedShare gaveShare;
                for (size_t index = begin; index < end; ++index) {
                    const PlanHandTrace& trace = traces[index];
                    if (!in(trace)) {
                        continue;
                    }
                    ++pointShare.hands;
                    pointShare.sum += trace.points - trace.comparatorPoints;
                    winShare.sum += Tools::kPercent * (static_cast<int>(trace.Won()) - static_cast<int>(trace.ComparatorWon()));
                    gaveShare.sum += Tools::kPercent * (GaveWin(PlanEndOf(trace)) - GaveWin(ComparatorEndOf(trace)));
                    cell.planPoints += trace.points;
                    cell.comparatorPoints += trace.comparatorPoints;
                    ++cell.ends[static_cast<size_t>(PlanEndOf(trace))];
                }
                if (pointShare.hands > 0) {
                    winShare.hands = pointShare.hands;
                    gaveShare.hands = pointShare.hands;
                    cell.hands += pointShare.hands;
                    ++cell.seeds;
                    points.push_back(pointShare);
                    wins.push_back(winShare);
                    gave.push_back(gaveShare);
                }
            });
            cell.points = ClusteredMean(points);
            cell.wins = ClusteredMean(wins);
            cell.gaveWin = ClusteredMean(gave);
            return cell;
        }

        /**
         * The ceiling of a change that touches the set S (`in`): the change makes S play as the comparator, so what it gains is what
         * the hands of S lose against it. `max(0, sum over S of gain) / (all hands)`, in points a hand over all hands, with the
         * interval over all hands: a seed counts all its hands, S or not, so a rare set is a small number and a wide interval, never
         * the mean of a few lucky hands. `gain` is `comparatorPoints - points` for the paired ceiling.
         */
        template <typename TIn, typename TGain>
        PlanCeiling CeilingOf(const Traces& traces, const TIn& in, const TGain& gain) {
            PlanCeiling ceiling;
            Vector<SeedShare> seeds;
            ForEachSeed(traces, [&](size_t begin, size_t end) {
                SeedShare share{static_cast<int>(end - begin), 0.0};
                int inSet = 0;
                for (size_t index = begin; index < end; ++index) {
                    if (in(traces[index])) {
                        ++inSet;
                        share.sum += gain(traces[index]);
                    }
                }
                ceiling.hands += inSet;
                ceiling.seeds += inSet > 0 ? 1 : 0;
                seeds.push_back(share);
            });
            ceiling.interval = ClusteredMean(seeds);
            ceiling.value = eastl::max(0.0, ceiling.interval.mean);
            return ceiling;
        }

        int ComparatorGain(const PlanHandTrace& trace) noexcept {
            return trace.comparatorPoints - trace.points;
        }

        /// The plan points taken to 0: what is gained when the hands of S were never lost to the seat's own discard.
        int RawGain(const PlanHandTrace& trace) noexcept {
            return -trace.points;
        }

        /// The plan hand is active at an own turn of discard number `discard` or later with a plan shanten above `shanten`.
        bool FarFrom(const PlanHandTrace& trace, int discard, int shanten) noexcept {
            if (!trace.active) {
                return false;
            }
            for (size_t number = static_cast<size_t>(discard); number < kPlanTurnPoints; ++number) {
                const PlanTurnPoint& point = trace.turns[number];
                if (point.seen && point.active && point.planShanten > shanten) {
                    return true;
                }
            }
            return false;
        }

        void AddCourse(PlanFailuresTables& tables, const PlanHandTrace& trace) {
            Array<PlanCourseRow, kPlanTurnPoints>& rows = tables.course[static_cast<size_t>(GroupOf(PlanEndOf(trace)))];
            for (size_t number = 0; number < kPlanTurnPoints; ++number) {
                const PlanTurnPoint& point = trace.turns[number];
                if (!point.seen) {
                    continue;
                }
                PlanCourseRow& row = rows[number];
                ++row.reached;
                row.active += point.active ? 1 : 0;
                row.shantenSum += point.planShanten;
                row.ready += point.planShanten <= 0 ? 1 : 0;
            }
        }

        void AddSwitches(PlanSwitchRow& row, const PlanHandTrace& trace) {
            ++row.hands;
            row.withOff += trace.offSwitches > 0 ? 1 : 0;
            row.withReactivation += trace.reactivations > 0 ? 1 : 0;
            row.switches += trace.offSwitches + trace.reactivations;
            row.withRefusal += trace.refusedClaims > 0 ? 1 : 0;
            row.refusals += trace.refusedClaims;
        }

    }  // namespace

    PlanEnd EndOf(const PlanHandEnd& end, Seat seat) noexcept {
        if (end.winner == kNoSeat) {
            return PlanEnd::Drawn;
        }
        if (end.winner == seat) {
            return end.oneSuit ? PlanEnd::WonOneSuit : PlanEnd::WonOther;
        }
        return end.from == seat ? PlanEnd::LostOwnDiscard : PlanEnd::LostOther;
    }

    StringView NameOf(PlanEnd end) noexcept {
        return kEndNames[static_cast<size_t>(end)];
    }

    PlanGroup GroupOf(PlanEnd end) noexcept {
        switch (end) {
            case PlanEnd::WonOneSuit:
            case PlanEnd::WonOther:
                return PlanGroup::Won;
            case PlanEnd::LostOwnDiscard:
            case PlanEnd::LostOther:
                return PlanGroup::Lost;
            case PlanEnd::Drawn:
                break;
        }
        return PlanGroup::Drawn;
    }

    StringView NameOf(PlanGroup group) noexcept {
        return kGroupNames[static_cast<size_t>(group)];
    }

    bool PlanCell::IsFew() const noexcept {
        return hands < kFewRows || seeds < kFewSeeds;
    }

    bool PlanCeiling::IsFew() const noexcept {
        return hands < kFewRows || seeds < kFewSeeds;
    }

    Span<const PlanStateTable> PlanStateTables() noexcept {
        return kStateTables;
    }

    size_t DiscardBinOf(int discard) noexcept {
        return BinOfEdges(discard, kDiscardEdges);
    }

    size_t PlanShantenBinOf(int planShanten) noexcept {
        return BinOfEdges(planShanten, kPlanShantenEdges);
    }

    size_t PlanMinusWholeBinOf(int difference) noexcept {
        return BinOfEdges(difference, kPlanMinusWholeEdges);
    }

    size_t HonoursBinOf(int honours) noexcept {
        return BinOfEdges(honours, kHonoursEdges);
    }

    size_t SuitAndHonoursBinOf(int suitAndHonours) noexcept {
        return BinOfEdges(suitAndHonours, kSuitAndHonoursEdges);
    }

    Span<const PlanCrossSpec> PlanCrossSpecs() noexcept {
        return kCrossSpecs;
    }

    Span<const PlanExceptionCandidate> PlanExceptionCandidates() noexcept {
        return kExceptionCandidates;
    }

    bool IsInGapSet(const PlanFirstActive& first) noexcept {
        return PlanMinusWholeBinOf(first.planShanten - first.wholeShanten) >= 2;
    }

    bool QualifiesAsException(const PlanCell& cell, int64_t planHands) noexcept {
        return !cell.IsFew() && Tools::PercentOf(cell.hands, planHands) >= kExceptionMinShare && cell.points.mean > 0.0 && Tools::IsSignificant(cell.points);
    }

    double PlanFailuresTables::LargestCeiling() const noexcept {
        return LargestCeilingRow().value;
    }

    PlanCeilingRow PlanFailuresTables::LargestCeilingRow() const noexcept {
        PlanCeilingRow largest{PlanCeilingSet::Leave, kLeaveFirstDiscard, kLeaveFirstShanten, leave[0][0].value};
        // Offered in the report's order, and only a larger value moves it.
        const auto offer = [&largest](const PlanCeilingRow& row) {
            if (row.value > largest.value) {
                largest = row;
            }
        };
        for (size_t discard = 0; discard < kLeaveDiscards; ++discard) {
            for (size_t shanten = 0; shanten < kLeaveShantens; ++shanten) {
                offer({PlanCeilingSet::Leave, kLeaveFirstDiscard + static_cast<int>(discard), kLeaveFirstShanten + static_cast<int>(shanten), leave[discard][shanten].value});
            }
        }
        for (size_t index = 0; index < kLateDiscards; ++index) {
            offer({PlanCeilingSet::Late, kLateFirstDiscard + static_cast<int>(index), 0, late[index].value});
        }
        offer({PlanCeilingSet::Danger, 0, 0, danger.value});
        offer({PlanCeilingSet::DangerRaw, 0, 0, dangerRaw.value});
        offer({PlanCeilingSet::Claims, 0, 0, claims.value});
        return largest;
    }

    PlanFailuresTables TablesOf(const PlanFailuresResult& result) {
        const Traces& traces = result.traces;
        PlanFailuresTables tables;
        const auto always = [](const PlanHandTrace&) { return true; };
        const auto isPlanHand = [](const PlanHandTrace& trace) { return trace.active; };
        tables.all = CellOf(traces, always);
        tables.plan = CellOf(traces, isPlanHand);
        tables.neverActive = tables.all.hands - tables.plan.hands;
        tables.neverActiveDifferent = result.neverActiveDifferent;

        for (size_t end = 0; end < kPlanEndCount; ++end) {
            tables.endsOfPlanHands[end] = CellOf(traces, [end](const PlanHandTrace& trace) { return trace.active && static_cast<size_t>(PlanEndOf(trace)) == end; });
            tables.endsOfAllHands[end] = CellOf(traces, [end](const PlanHandTrace& trace) { return static_cast<size_t>(PlanEndOf(trace)) == end; });
        }

        for (const PlanStateTable& table : PlanStateTables()) {
            Vector<PlanCell> cells;
            cells.reserve(table.bins.size());
            for (size_t bin = 0; bin < table.bins.size(); ++bin) {
                cells.push_back(CellOf(traces, [&table, bin](const PlanHandTrace& trace) { return trace.active && table.binOf(trace.first) == bin; }));
            }
            tables.states.push_back(eastl::move(cells));
        }

        const Span<const PlanStateTable> features = PlanStateTables();
        for (const PlanCrossSpec& spec : PlanCrossSpecs()) {
            const PlanStateTable& rows = features[spec.row];
            const PlanStateTable& columns = features[spec.column];
            Vector<Vector<PlanCell>> grid;
            for (size_t row = 0; row < rows.bins.size(); ++row) {
                Vector<PlanCell>& line = grid.emplace_back();
                for (size_t column = 0; column < columns.bins.size(); ++column) {
                    line.push_back(CellOf(traces, [&](const PlanHandTrace& trace) { return trace.active && rows.binOf(trace.first) == row && columns.binOf(trace.first) == column; }));
                }
            }
            tables.crosses.push_back(eastl::move(grid));
        }
        tables.gapSet = CellOf(traces, [](const PlanHandTrace& trace) { return trace.active && IsInGapSet(trace.first); });
        for (const PlanExceptionCandidate& candidate : PlanExceptionCandidates()) {
            tables.gapCuts.push_back(CellOf(traces, [&candidate](const PlanHandTrace& trace) { return trace.active && IsInGapSet(trace.first) && candidate.holds(trace.first); }));
        }

        for (const PlanHandTrace& trace : traces) {
            if (!trace.active) {
                continue;
            }
            const PlanEnd end = PlanEndOf(trace);
            ++tables.cross[static_cast<size_t>(end)][static_cast<size_t>(ComparatorEndOf(trace))];
            AddCourse(tables, trace);
            AddSwitches(tables.switches[static_cast<size_t>(end)], trace);
            AddSwitches(tables.switches[kPlanEndCount], trace);
        }

        for (size_t discard = 0; discard < kLeaveDiscards; ++discard) {
            for (size_t shanten = 0; shanten < kLeaveShantens; ++shanten) {
                const int number = kLeaveFirstDiscard + static_cast<int>(discard);
                const int above = kLeaveFirstShanten + static_cast<int>(shanten);
                tables.leave[discard][shanten] = CeilingOf(traces, [number, above](const PlanHandTrace& trace) { return FarFrom(trace, number, above); }, ComparatorGain);
            }
        }
        for (size_t index = 0; index < kLateDiscards; ++index) {
            const int number = kLateFirstDiscard + static_cast<int>(index);
            tables.late[index] = CeilingOf(traces, [number](const PlanHandTrace& trace) { return trace.active && trace.first.discard >= number; }, ComparatorGain);
        }
        const auto lostByOwnDiscard = [](const PlanHandTrace& trace) { return trace.active && PlanEndOf(trace) == PlanEnd::LostOwnDiscard; };
        tables.danger = CeilingOf(traces, lostByOwnDiscard, ComparatorGain);
        tables.dangerRaw = CeilingOf(traces, lostByOwnDiscard, RawGain);
        tables.claims = CeilingOf(traces, [](const PlanHandTrace& trace) { return trace.active && trace.refusedClaims > 0; }, ComparatorGain);
        return tables;
    }

}  // namespace BECore::Mahjong::Arena
