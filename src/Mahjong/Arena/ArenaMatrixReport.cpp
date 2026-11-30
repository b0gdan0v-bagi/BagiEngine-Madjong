#include "ArenaMatrixReport.h"

#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaReportJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/ToolsCommon/ReportText.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Arena {

    namespace {

        using Tools::AddLeft;
        using Tools::AddRight;
        using Tools::EndLine;
        using Tools::kSignificantWidth;
        using Tools::kSignificantWord;
        using Tools::SignedWithInterval;
        using Tools::WithInterval;

        constexpr int kRulesMinWidth = 22;
        /// "-1234.56 +- 123.45".
        constexpr int kCellWidth = 20;
        constexpr StringView kRulesTitle = "rules";

        int RulesWidth(const MatrixResult& result) {
            int width = kRulesMinWidth;
            for (const ArenaResult& row : result.rows) {
                width = eastl::max(width, static_cast<int>(RulesNameOf(row.settings).size()));
            }
            return width;
        }

        void AddHeader(String& text, const MatrixResult& result) {
            const ArenaResult& first = result.rows.front();
            const int64_t last = static_cast<int64_t>(first.first) + first.count - 1;
            text.append(Format("Bot arena matrix: seeds {} .. {} ({} seeds, {} hands per focus player under each rules)\n", first.first, last, first.count,
                               static_cast<int64_t>(first.count) * static_cast<int64_t>(kSeatCount)));
            text.append(Format("others: {}\n", first.others.name));
            text.append("players ([1] is the baseline):\n");
            for (size_t index = 0; index < first.focus.size(); ++index) {
                text.append(Format("  [{}] {}\n", index + 1, first.focus[index].player.name));
            }
            for (const ArenaResult& row : result.rows) {
                text.append(Format("{}\n", Tools::RulesReportLine(row.settings)));
            }
            text.append(Format("{}\n", SeedIntervalLine(first.count)));
        }

        void AddBaselineTable(String& text, const MatrixResult& result, int rulesWidth) {
            text.append("\n[1] under each rules\n");
            size_t start = text.size();
            AddLeft(text, String(kRulesTitle), rulesWidth);
            AddRight(text, "points/hand", kCellWidth);
            AddRight(text, "wins %", kCellWidth);
            EndLine(text, start);
            for (const ArenaResult& row : result.rows) {
                const FocusResult& baseline = row.focus.front();
                start = text.size();
                AddLeft(text, Format("{}", RulesNameOf(row.settings)), rulesWidth);
                AddRight(text, WithInterval(MetricInterval(baseline, SeedMetric::PointsPerHand)), kCellWidth);
                AddRight(text, WithInterval(MetricInterval(baseline, SeedMetric::WinPercent)), kCellWidth);
                EndLine(text, start);
            }
        }

        void AddDifferenceTable(String& text, const MatrixResult& result, int rulesWidth, StringView title, SeedMetric metric) {
            text.append(Format("\n{}, paired difference against [1] (the same seeds under the same rules)\n", title));
            const size_t players = result.rows.front().focus.size();
            size_t start = text.size();
            AddLeft(text, String(kRulesTitle), rulesWidth);
            for (size_t index = 1; index < players; ++index) {
                AddRight(text, Format("[{}]", index + 1), kCellWidth);
                AddRight(text, "", kSignificantWidth);
            }
            EndLine(text, start);
            for (const ArenaResult& row : result.rows) {
                start = text.size();
                AddLeft(text, Format("{}", RulesNameOf(row.settings)), rulesWidth);
                for (size_t index = 1; index < players; ++index) {
                    const MeanInterval difference = PairedDifference(row.focus[index], row.focus.front(), metric);
                    AddRight(text, SignedWithInterval(difference), kCellWidth);
                    AddRight(text, IsSignificant(difference) ? Format("{}", kSignificantWord) : String(), kSignificantWidth);
                }
                EndLine(text, start);
            }
        }

    }  // namespace

    String FormatMatrixReport(const MatrixResult& result) {
        String text;
        const int rulesWidth = RulesWidth(result);
        AddHeader(text, result);
        AddBaselineTable(text, result, rulesWidth);
        AddDifferenceTable(text, result, rulesWidth, "points/hand", SeedMetric::PointsPerHand);
        AddDifferenceTable(text, result, rulesWidth, "wins %", SeedMetric::WinPercent);
        return text;
    }

    String FormatMatrixJson(const MatrixResult& result) {
        String text;
        JsonWriter writer(text);
        writer.BeginObject();
        writer.Member("format", kMatrixJsonFormat);
        writer.Key("rows");
        writer.BeginArray();
        for (const ArenaResult& row : result.rows) {
            writer.BeginObject();
            writer.Key("report");
            WriteArenaReport(writer, row);
            writer.Key("rules");
            WriteRules(writer, row.settings);
            writer.EndObject();
        }
        writer.EndArray();
        writer.Member("version", kMatrixJsonVersion);
        writer.EndObject();
        return text;
    }

}  // namespace BECore::Mahjong::Arena
