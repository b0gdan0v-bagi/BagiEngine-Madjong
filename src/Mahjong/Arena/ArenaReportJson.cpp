#include "ArenaReportJson.h"

#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr double kScale = 1000000.0;
        static_assert(kArenaReportJsonPrecision == 6, "Rounded() scales by 10^kArenaReportJsonPrecision");

        /// Rounded to the precision of the document, and never a negative zero.
        double Rounded(double value) {
            const double rounded = std::round(value * kScale) / kScale;
            return rounded == 0.0 ? 0.0 : rounded;
        }

        void WriteRounded(JsonWriter& writer, StringView key, double value) {
            writer.Member(key, Rounded(value));
        }

        /// The members of an interval in key order; `significant` follows for a paired one.
        void BeginInterval(JsonWriter& writer, const MeanInterval& interval) {
            writer.BeginObject();
            WriteRounded(writer, "half", interval.hasInterval ? interval.half : 0.0);
            writer.Member("hasInterval", interval.hasInterval);
            WriteRounded(writer, "mean", interval.mean);
        }

        void WriteInterval(JsonWriter& writer, const MeanInterval& interval) {
            BeginInterval(writer, interval);
            writer.EndObject();
        }

        void WritePaired(JsonWriter& writer, const MeanInterval& interval) {
            BeginInterval(writer, interval);
            writer.Member("significant", IsSignificant(interval));
            writer.EndObject();
        }

        void WriteOthersRow(JsonWriter& writer, const ArenaTally& others, int64_t seats) {
            writer.BeginObject();
            WriteRounded(writer, "avgWinScore", AverageOf(others.winScore, others.wins));
            WriteRounded(writer, "declaredPercent", PercentOf(others.declared, others.hands));
            WriteRounded(writer, "drawnPercent", PercentOf(others.drawn, others.hands));
            writer.Member("hands", others.hands / seats);
            WriteRounded(writer, "pointsPerHand", AverageOf(others.points, others.hands));
            WriteRounded(writer, "winPercent", PercentOf(others.wins, others.hands));
            writer.EndObject();
        }

        void WriteOthersEnds(JsonWriter& writer, const ArenaTally& others) {
            writer.BeginObject();
            WriteRounded(writer, "gaveWinPercent", PercentOf(others.gaveWin, others.hands));
            WriteRounded(writer, "pointsPerLostHand", AverageOf(others.lostPoints, others.lost));
            WriteRounded(writer, "selfDrawPercentOfWins", PercentOf(others.selfDraws, others.wins));
            WriteRounded(writer, "standingScore", AverageOf(others.standingScore, others.lost));
            writer.EndObject();
        }

        void WriteEnds(JsonWriter& writer, const FocusResult& focus) {
            writer.BeginObject();
            writer.Key("gaveWinPercent");
            WriteInterval(writer, MetricInterval(focus, SeedMetric::GaveWinPercent));
            writer.Key("others");
            WriteOthersEnds(writer, focus.others);
            WriteRounded(writer, "pointsPerLostHand", AverageOf(focus.focus.lostPoints, focus.focus.lost));
            WriteRounded(writer, "selfDrawPercentOfWins", PercentOf(focus.focus.selfDraws, focus.focus.wins));
            writer.Key("standingScore");
            WriteInterval(writer, MetricInterval(focus, SeedMetric::StandingScore));
            writer.EndObject();
        }

        void WritePairedAgainst(JsonWriter& writer, const FocusResult& focus, const FocusResult& baseline) {
            writer.BeginObject();
            writer.Member("against", baseline.player.name.c_str());
            writer.Key("gaveWinPercent");
            WritePaired(writer, PairedDifference(focus, baseline, SeedMetric::GaveWinPercent));
            writer.Key("pointsPerHand");
            WritePaired(writer, PairedDifference(focus, baseline, SeedMetric::PointsPerHand));
            writer.Key("standingScore");
            WritePaired(writer, PairedDifference(focus, baseline, SeedMetric::StandingScore));
            writer.Key("winPercent");
            WritePaired(writer, PairedDifference(focus, baseline, SeedMetric::WinPercent));
            writer.EndObject();
        }

        void WriteFocus(JsonWriter& writer, const FocusResult& focus, const FocusResult& baseline, bool isBaseline) {
            writer.BeginObject();
            WriteRounded(writer, "avgWinScore", AverageOf(focus.focus.winScore, focus.focus.wins));
            WriteRounded(writer, "declaredPercent", PercentOf(focus.focus.declared, focus.focus.hands));
            WriteRounded(writer, "drawnPercent", PercentOf(focus.focus.drawn, focus.focus.hands));
            writer.Key("ends");
            WriteEnds(writer, focus);
            writer.Member("hands", focus.focus.hands);
            writer.Member("name", focus.player.name.c_str());
            writer.Key("others");
            WriteOthersRow(writer, focus.others, static_cast<int64_t>(kOthersSeats));
            writer.Key("paired");
            if (isBaseline) {
                writer.Null();
            } else {
                WritePairedAgainst(writer, focus, baseline);
            }
            writer.Key("pointsPerHand");
            WriteInterval(writer, MetricInterval(focus, SeedMetric::PointsPerHand));
            writer.Key("winPercent");
            WriteInterval(writer, MetricInterval(focus, SeedMetric::WinPercent));
            writer.EndObject();
        }

    }  // namespace

    void WriteArenaReport(JsonWriter& writer, const ArenaResult& result) {
        writer.BeginObject();
        writer.Member("first", result.first);
        writer.Key("focus");
        writer.BeginArray();
        for (size_t index = 0; index < result.focus.size(); ++index) {
            WriteFocus(writer, result.focus[index], result.focus.front(), index == 0);
        }
        writer.EndArray();
        writer.Member("format", kArenaReportJsonFormat);
        writer.Member("handsPerFocus", static_cast<int64_t>(result.count) * static_cast<int64_t>(kSeatCount));
        writer.Member("others", result.others.name.c_str());
        if (Tools::ReportsRules(result.settings)) {
            writer.Key("rules");
            WriteRules(writer, result.settings);
        }
        writer.Member("seeds", result.count);
        writer.Member("version", kArenaReportJsonVersion);
        writer.EndObject();
    }

    String FormatArenaReportJson(const ArenaResult& result) {
        String text;
        JsonWriter writer(text);
        WriteArenaReport(writer, result);
        return text;
    }

}  // namespace BECore::Mahjong::Arena
