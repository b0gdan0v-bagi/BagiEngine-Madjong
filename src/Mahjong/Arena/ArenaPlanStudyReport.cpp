#include "ArenaPlanStudyReport.h"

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
        using Tools::Plain;
        using Tools::SignedWithInterval;

        constexpr StringView kAllName = "all";
        constexpr StringView kFewWord = "few";
        /// "pairs x shanten", "0-4 x 0-2".
        constexpr int kTableWidth = 15;
        constexpr int kClassWidth = 9;
        constexpr int kHandsWidth = 8;
        constexpr int kSeedsWidth = 7;
        /// "[1] wins %", "[1] points".
        constexpr int kBaselineWidth = 10;
        /// "-1234.56 +- 123.45".
        constexpr int kDifferenceWidth = 18;

        void AddHeader(String& text, const PlanStudyResult& result) {
            const ArenaConfig& config = result.config.arena;
            const int64_t last = static_cast<int64_t>(config.first) + config.count - 1;
            text.append(Format("Plan study: seeds {} .. {} ({} seeds, {} hands per focus player)\n", config.first, last, config.count, static_cast<int64_t>(config.count) * kSeatCount));
            for (size_t index = 0; index < config.focus.size(); ++index) {
                text.append(Format("[{}] {}\n", index + 1, config.focus[index].name.c_str()));
            }
            text.append(Format("others: {}\n", config.others.name.c_str()));
            if (Tools::ReportsRules(config.settings)) {
                text.append(Format("{}\n", Tools::RulesReportLine(config.settings)));
            }
            if (result.config.classesAt == 0) {
                text.append("classes of the dealt hand\n");
            } else {
                text.append(Format("classes of the seat's hand after its discard {}\n", result.config.classesAt));
            }
            text.append(Format("hands that ended before that, in no row: {}\n", result.unreached));
            text.append(Format("{}\n", SeedIntervalLine(config.count).c_str()));
            text.append("a hand is one seed and one seat of the focus player; a difference is per hand, minus [1] on the same walls\n");
            text.append(Format("{}: fewer than {} hands or {} seeds, never {}\n", kFewWord, kFewRows, kFewSeeds, kSignificantWord));
        }

        void AddDifference(String& text, const PlanStudyRow& row, const MeanInterval& interval) {
            AddRight(text, SignedWithInterval(interval), kDifferenceWidth);
            String mark;
            if (row.IsFew()) {
                mark = Format("{}", kFewWord);
            } else if (Tools::IsSignificant(interval)) {
                mark = Format("{}", kSignificantWord);
            }
            AddRight(text, mark, kSignificantWidth);
        }

        void AddRow(String& text, StringView table, StringView name, const PlanStudyRow& row, size_t other) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", table), kTableWidth);
            AddRight(text, Format("{}", name), kClassWidth);
            if (row.hands > 0) {
                AddRight(text, Format("{}", row.hands), kHandsWidth);
                AddRight(text, Format("{}", row.seeds), kSeedsWidth);
                AddRight(text, Plain(Tools::PercentOf(row.baselineWins, row.hands)), kBaselineWidth);
                AddRight(text, Plain(Tools::AverageOf(row.baselinePoints, row.hands)), kBaselineWidth);
                const PlanDifference& difference = row.differences[other];
                AddDifference(text, row, difference.points);
                AddDifference(text, row, difference.wins);
            }
            EndLine(text, start);
        }

        void AddBlock(String& text, const PlanStudyResult& result, size_t other) {
            text.append(Format("\n[{}] {} against [1]\n", other + 2, result.config.arena.focus[other + 1].name.c_str()));
            const size_t start = text.size();
            AddLeft(text, "table", kTableWidth);
            AddRight(text, "class", kClassWidth);
            AddRight(text, "hands", kHandsWidth);
            AddRight(text, "seeds", kSeedsWidth);
            AddRight(text, "[1] wins %", kBaselineWidth);
            AddRight(text, "[1] points", kBaselineWidth);
            AddRight(text, "points/hand", kDifferenceWidth);
            AddRight(text, "", kSignificantWidth);
            AddRight(text, "wins %", kDifferenceWidth);
            EndLine(text, start);
            AddRow(text, kAllName, "", result.all, other);
            const Span<const PlanClassTable> tables = PlanClassTables();
            for (size_t table = 0; table < result.tables.size(); ++table) {
                for (size_t index = 0; index < result.tables[table].size(); ++index) {
                    AddRow(text, tables[table].name, tables[table].classes[index], result.tables[table][index], other);
                }
            }
        }

    }  // namespace

    String FormatPlanStudyReport(const PlanStudyResult& result) {
        String text;
        AddHeader(text, result);
        for (size_t other = 0; other + 1 < result.config.arena.focus.size(); ++other) {
            AddBlock(text, result, other);
        }
        return text;
    }

}  // namespace BECore::Mahjong::Arena
