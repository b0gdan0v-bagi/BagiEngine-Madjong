#include "ArenaReport.h"

#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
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
        using Tools::WithInterval;

        constexpr int kNameMinWidth = 22;
        constexpr int kHandsWidth = 7;
        /// "100.00 +- 100.00", "-1234.56 +- 123.45".
        constexpr int kWinsCellWidth = 16;
        constexpr int kPointsCellWidth = 20;
        constexpr int kPercentWidth = 10;
        constexpr int kScoreWidth = 14;
        /// "self-draw % of wins", "-1234.56 +- 123.45", "points/lost hand".
        constexpr int kSelfDrawWidth = 19;
        constexpr int kStandingCellWidth = 18;
        constexpr int kLostPointsWidth = 16;
        constexpr int kDecisionsWidth = 12;
        constexpr int kMicrosecondsWidth = 15;
        constexpr int kShareMinWidth = 10;
        constexpr int kKindMinWidth = 24;
        constexpr const char* kIndent = "  ";
        constexpr StringView kOthersLabel = "others (per seat)";
        constexpr double kNanosecondsPerMicrosecond = 1000.0;

        int NameWidth(const ArenaResult& result) {
            int width = kNameMinWidth;
            for (const FocusResult& focus : result.focus) {
                width = eastl::max(width, static_cast<int>(focus.player.name.size()));
            }
            return width;
        }

        void AddHeader(String& text, const ArenaResult& result) {
            const int64_t last = static_cast<int64_t>(result.first) + result.count - 1;
            text.append(
                Format("Bot arena: seeds {} .. {} ({} seeds, {} hands per focus player)\n", result.first, last, result.count, static_cast<int64_t>(result.count) * static_cast<int64_t>(kSeatCount)));
            text.append("focus: ");
            for (size_t index = 0; index < result.focus.size(); ++index) {
                text.append(Format("{}{}", index == 0 ? "" : ", ", result.focus[index].player.name));
            }
            text.append(Format("; others: {}\n", result.others.name));
            if (Tools::ReportsRules(result.settings)) {
                text.append(Format("{}\n", Tools::RulesReportLine(result.settings)));
            }
            text.append(Format("{}\n", SeedIntervalLine(result.count)));
        }

        void AddMainTable(String& text, const ArenaResult& result, int nameWidth) {
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "hands", kHandsWidth);
            AddRight(text, "wins %", kWinsCellWidth);
            AddRight(text, "points/hand", kPointsCellWidth);
            AddRight(text, "drawn %", kPercentWidth);
            AddRight(text, "declared %", kPercentWidth);
            AddRight(text, "avg win score", kScoreWidth);
            EndLine(text, start);
            for (const FocusResult& focus : result.focus) {
                start = text.size();
                AddLeft(text, focus.player.name, nameWidth);
                AddRight(text, Format("{}", focus.focus.hands), kHandsWidth);
                AddRight(text, WithInterval(MetricInterval(focus, SeedMetric::WinPercent)), kWinsCellWidth);
                AddRight(text, WithInterval(MetricInterval(focus, SeedMetric::PointsPerHand)), kPointsCellWidth);
                AddRight(text, Plain(PercentOf(focus.focus.drawn, focus.focus.hands)), kPercentWidth);
                AddRight(text, Plain(PercentOf(focus.focus.declared, focus.focus.hands)), kPercentWidth);
                AddRight(text, Plain(AverageOf(focus.focus.winScore, focus.focus.wins)), kScoreWidth);
                EndLine(text, start);

                const ArenaTally& others = focus.others;
                start = text.size();
                AddLeft(text, Format("{}{}", kIndent, kOthersLabel), nameWidth);
                AddRight(text, Format("{}", others.hands / static_cast<int64_t>(kOthersSeats)), kHandsWidth);
                AddRight(text, Plain(PercentOf(others.wins, others.hands)), kWinsCellWidth);
                AddRight(text, Plain(AverageOf(others.points, others.hands)), kPointsCellWidth);
                AddRight(text, Plain(PercentOf(others.drawn, others.hands)), kPercentWidth);
                AddRight(text, Plain(PercentOf(others.declared, others.hands)), kPercentWidth);
                AddRight(text, Plain(AverageOf(others.winScore, others.wins)), kScoreWidth);
                EndLine(text, start);
            }
        }

        /// The table "how the hands end": per focus player and for its others, how often the seat gave the win, how often a win of the
        /// seat was a self-draw, and what the seat's hands cost it when another seat won. The columns with intervals are the two that
        /// have a per-seed value (`GaveWinPercent`, `StandingScore`); the others are ratios of the totals.
        void AddStyleTable(String& text, const ArenaResult& result, int nameWidth) {
            text.append("\nhow the hands end\n");
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "gave win %", kWinsCellWidth);
            AddRight(text, "self-draw % of wins", kSelfDrawWidth);
            AddRight(text, "standing score", kStandingCellWidth);
            AddRight(text, "points/lost hand", kLostPointsWidth);
            EndLine(text, start);
            for (const FocusResult& focus : result.focus) {
                start = text.size();
                AddLeft(text, focus.player.name, nameWidth);
                AddRight(text, WithInterval(MetricInterval(focus, SeedMetric::GaveWinPercent)), kWinsCellWidth);
                AddRight(text, Plain(PercentOf(focus.focus.selfDraws, focus.focus.wins)), kSelfDrawWidth);
                AddRight(text, WithInterval(MetricInterval(focus, SeedMetric::StandingScore)), kStandingCellWidth);
                AddRight(text, Plain(AverageOf(focus.focus.lostPoints, focus.focus.lost)), kLostPointsWidth);
                EndLine(text, start);

                const ArenaTally& others = focus.others;
                start = text.size();
                AddLeft(text, Format("{}{}", kIndent, kOthersLabel), nameWidth);
                AddRight(text, Plain(PercentOf(others.gaveWin, others.hands)), kWinsCellWidth);
                AddRight(text, Plain(PercentOf(others.selfDraws, others.wins)), kSelfDrawWidth);
                AddRight(text, Plain(AverageOf(others.standingScore, others.lost)), kStandingCellWidth);
                AddRight(text, Plain(AverageOf(others.lostPoints, others.lost)), kLostPointsWidth);
                EndLine(text, start);
            }
            text.append("gave win %: the hands another seat won on the seat's discard (or by robbing its kong), of all its hands\n");
            text.append("lost hand: a hand another seat won; standing score: the seat's mean score over its lost hands; points/lost hand: its mean change of points over them\n");
        }

        /// The table "rating": what each focus player's points a hand against the level-8 seats stand for on the scale of the rated room.
        /// The arena counts the hands dealt and the room's formula the hands of the match (8 or 16), so a number here sits a little
        /// closer to 2000 than the room's would.
        void AddRatingTable(String& text, const ArenaResult& result, int nameWidth, double unit) {
            text.append(Format("\nrating of the points a hand (2000 + 100 * points/hand / {}; level 8 is 2000, one level is 100)\n", Plain(unit)));
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "rating", kWinsCellWidth);
            EndLine(text, start);
            for (const FocusResult& focus : result.focus) {
                start = text.size();
                AddLeft(text, focus.player.name, nameWidth);
                AddRight(text, WithInterval(RatingOfPoints(MetricInterval(focus, SeedMetric::PointsPerHand), unit)), kWinsCellWidth);
                EndLine(text, start);
            }
            text.append("rating: counted over the hands dealt (a match of 16 hands deals about 16.2), where the room divides by the 16: a rating here is a little closer to 2000 than the room's\n");
        }

        void AddPairedCell(String& text, const MeanInterval& interval, int cellWidth) {
            AddRight(text, SignedWithInterval(interval), cellWidth);
            AddRight(text, IsSignificant(interval) ? Format("{}", kSignificantWord) : String(), kSignificantWidth);
        }

        void AddPairedTable(String& text, const ArenaResult& result, int nameWidth) {
            const FocusResult& baseline = result.focus.front();
            text.append(Format("\npaired difference against {} (the same seeds)\n", baseline.player.name));
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "points/hand", kPointsCellWidth);
            AddRight(text, "", kSignificantWidth);
            AddRight(text, "wins %", kWinsCellWidth);
            EndLine(text, start);
            for (size_t index = 1; index < result.focus.size(); ++index) {
                const FocusResult& focus = result.focus[index];
                start = text.size();
                AddLeft(text, focus.player.name, nameWidth);
                AddPairedCell(text, PairedDifference(focus, baseline, SeedMetric::PointsPerHand), kPointsCellWidth);
                AddPairedCell(text, PairedDifference(focus, baseline, SeedMetric::WinPercent), kWinsCellWidth);
                EndLine(text, start);
            }
        }

        void AddStylePairedTable(String& text, const ArenaResult& result, int nameWidth) {
            const FocusResult& baseline = result.focus.front();
            text.append(Format("\npaired difference against {} (the same seeds), how the hands end\n", baseline.player.name));
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "gave win %", kWinsCellWidth);
            AddRight(text, "", kSignificantWidth);
            AddRight(text, "standing score", kStandingCellWidth);
            EndLine(text, start);
            for (size_t index = 1; index < result.focus.size(); ++index) {
                const FocusResult& focus = result.focus[index];
                start = text.size();
                AddLeft(text, focus.player.name, nameWidth);
                AddPairedCell(text, PairedDifference(focus, baseline, SeedMetric::GaveWinPercent), kWinsCellWidth);
                AddPairedCell(text, PairedDifference(focus, baseline, SeedMetric::StandingScore), kStandingCellWidth);
                EndLine(text, start);
            }
        }

        void AddKindTable(String& text, const FocusResult& focus) {
            Vector<size_t> kinds;
            for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
                if (focus.focus.winsByKind[kind] > 0 || focus.others.winsByKind[kind] > 0) {
                    kinds.push_back(kind);
                }
            }
            text.append(Format("\nscore lines in the won hands, % of the won hands ({}: {} wins, others: {} wins)\n", focus.player.name, focus.focus.wins, focus.others.wins));
            if (kinds.empty()) {
                text.append("no won hand\n");
                return;
            }
            int kindWidth = kKindMinWidth;
            for (const size_t kind : kinds) {
                kindWidth = eastl::max(kindWidth, static_cast<int>(EnumUtils<ScoreKind>::ToString(static_cast<ScoreKind>(kind)).size()));
            }
            const int focusWidth = eastl::max(kShareMinWidth, static_cast<int>(focus.player.name.size()));
            size_t start = text.size();
            AddLeft(text, "line", kindWidth);
            AddRight(text, focus.player.name, focusWidth);
            AddRight(text, "others", kShareMinWidth);
            EndLine(text, start);
            for (const size_t kind : kinds) {
                start = text.size();
                AddLeft(text, Format("{}", EnumUtils<ScoreKind>::ToString(static_cast<ScoreKind>(kind))), kindWidth);
                AddRight(text, Plain(PercentOf(focus.focus.winsByKind[kind], focus.focus.wins)), focusWidth);
                AddRight(text, Plain(PercentOf(focus.others.winsByKind[kind], focus.others.wins)), kShareMinWidth);
                EndLine(text, start);
            }
        }

        void AddTimingRow(String& text, const String& name, const ArenaTally& tally, int nameWidth) {
            const size_t start = text.size();
            AddLeft(text, name, nameWidth);
            AddRight(text, Format("{}", tally.decisions), kDecisionsWidth);
            AddRight(text, Plain(AverageOf(tally.nanoseconds, tally.decisions) / kNanosecondsPerMicrosecond), kMicrosecondsWidth);
            AddRight(text, Plain(tally.slowestNanoseconds / kNanosecondsPerMicrosecond), kMicrosecondsWidth);
            EndLine(text, start);
        }

        void AddTimingTable(String& text, const ArenaResult& result, int nameWidth) {
            text.append("\ntime per decision (wall clock, not deterministic)\n");
            size_t start = text.size();
            AddLeft(text, "player", nameWidth);
            AddRight(text, "decisions", kDecisionsWidth);
            AddRight(text, "us per decision", kMicrosecondsWidth);
            AddRight(text, "slowest us", kMicrosecondsWidth);
            EndLine(text, start);
            for (const FocusResult& focus : result.focus) {
                AddTimingRow(text, focus.player.name, focus.focus, nameWidth);
                AddTimingRow(text, Format("{}others ({} seats)", kIndent, kOthersSeats), focus.others, nameWidth);
            }
        }

    }  // namespace

    String SeedIntervalLine(int seeds) {
        if (seeds < static_cast<int>(kMinSeedsForInterval)) {
            return Format("{} seed: no interval (it needs at least {} seeds)", seeds, kMinSeedsForInterval);
        }
        return Format("+- is {} standard errors over the seeds (a 95 percent interval); the {} rotations of a seed play one wall, so a seed is one sample", kIntervalZ, kSeatCount);
    }

    Optional<double> ArenaRatingUnit(const ArenaResult& result) {
        if (Tools::ReportsRules(result.settings)) {
            return std::nullopt;
        }
        const ArenaPlayer& others = result.others;
        if (others.random || others.oracle != OracleKind::None || others.net || !(others.profile == kLevel8Profile)) {
            return std::nullopt;
        }
        const Optional<int> code = RulesCodeOf(kClassicRulesName);
        return code ? RatingUnitOf(*code) : std::nullopt;
    }

    Tools::MeanInterval RatingOfPoints(const Tools::MeanInterval& points, double unit) {
        const double scale = static_cast<double>(kRatingPerLevel) / unit;
        Tools::MeanInterval rating = points;
        rating.mean = static_cast<double>(kPointAnchorRating) + scale * points.mean;
        rating.sd = scale * points.sd;
        rating.half = scale * points.half;
        return rating;
    }

    String FormatArenaReport(const ArenaResult& result, const ArenaReportOptions& options) {
        String text;
        const int nameWidth = NameWidth(result);
        AddHeader(text, result);
        text.append("\n");
        AddMainTable(text, result, nameWidth);
        AddStyleTable(text, result, nameWidth);
        if (const Optional<double> unit = ArenaRatingUnit(result)) {
            AddRatingTable(text, result, nameWidth, *unit);
        }
        if (result.focus.size() > 1) {
            AddPairedTable(text, result, nameWidth);
            AddStylePairedTable(text, result, nameWidth);
        }
        if (options.kinds) {
            for (const FocusResult& focus : result.focus) {
                AddKindTable(text, focus);
            }
        }
        if (result.timing) {
            AddTimingTable(text, result, nameWidth);
        }
        return text;
    }

}  // namespace BECore::Mahjong::Arena
