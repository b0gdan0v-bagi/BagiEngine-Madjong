#include "ArenaRuleEffectsReport.h"

#include <Mahjong/Arena/ArenaJsonNumbers.h>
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
        using Tools::Plain;
        using Tools::SignedWithInterval;

        constexpr int kMetricWidth = 24;
        constexpr int kValueWidth = 10;
        /// "-1234.56 +- 123.45".
        constexpr int kDifferenceWidth = 20;
        constexpr int kKindWidth = 30;
        constexpr int kPercentWidth = 7;
        constexpr int kPointsWidth = 8;
        constexpr int kDoublesWidth = 9;
        /// "- (1000000.00)", a limit hand.
        constexpr int kAddedWidth = 14;

        /// The rows of the table of the hands that compare the two rules, in the order of the text.
        struct MetricName {
            RuleMetric metric;
            StringView label;
            StringView key;
        };

        constexpr Array<MetricName, kRuleMetricCount> kMetricNames{{
            {RuleMetric::DrawnPercent, "drawn %", "drawnPercent"},
            {RuleMetric::Discards, "discards per hand", "discards"},
            {RuleMetric::DeclaredPercent, "declared %", "declaredPercent"},
            {RuleMetric::WinScore, "winning score", "winScore"},
            {RuleMetric::PointsMoved, "points moved per hand", "pointsMoved"},
            {RuleMetric::LosingScore, "losing seat score", "losingScore"},
        }};

        /// The places of `kMetricNames` in the byte order of their keys.
        constexpr Array<size_t, kRuleMetricCount> kMetricKeyOrder{2, 1, 0, 5, 4, 3};

        /// The numbers of one rules that are not compared; an empty value is a blank cell and a `null`.
        Optional<double> SelfDrawPercentOfWins(const RuleSideResult& side) {
            return side.won > 0 ? Optional<double>(PercentOf(side.selfDraws, side.won)) : std::nullopt;
        }

        Optional<double> WinScoreSd(const RuleSideResult& side) {
            return side.won >= static_cast<int64_t>(kMinSeedsForInterval) ? Optional<double>(side.spread.winScoreSd) : std::nullopt;
        }

        Optional<int> OfWinScores(const RuleSideResult& side, int value) {
            return side.won > 0 ? Optional<int>(value) : std::nullopt;
        }

        Optional<double> MeanOf(const MeanInterval& interval) {
            return interval.n > 0 ? Optional<double>(interval.mean) : std::nullopt;
        }

        /// What a table of score lines says about one kind under one rules.
        struct LineCells {
            Optional<double> percent;
            Optional<double> points;
            Optional<double> doubles;
            Optional<double> addedScore;
            Optional<double> limitScore;
        };

        /// @p seatHands is what `percent` is of.
        LineCells CellsOf(const LineCounts& count, int64_t seatHands) {
            LineCells cells;
            if (seatHands > 0) {
                cells.percent = PercentOf(count.holdings, seatHands);
            }
            if (count.holdings > 0) {
                cells.points = AverageOf(count.points, count.holdings);
                cells.doubles = AverageOf(count.doubles, count.holdings);
                if (count.limitHand) {
                    cells.limitScore = AverageOf(count.limitScore, count.holdings);
                } else {
                    cells.addedScore = AverageOf(count.addedScore, count.holdings);
                }
            }
            return cells;
        }

        int64_t LosingSeatHands(const RuleSideResult& side) {
            return side.won * static_cast<int64_t>(kOthersSeats);
        }

        /// The kinds a table has a row for: held under either rules.
        Vector<size_t> HeldKinds(const ScoreLineCounts& a, const ScoreLineCounts& b) {
            Vector<size_t> kinds;
            for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
                if (a[kind].holdings > 0 || b[kind].holdings > 0) {
                    kinds.push_back(kind);
                }
            }
            return kinds;
        }

        // ----- the text -----

        String Cell(const Optional<double>& value) {
            return value ? Plain(*value) : String();
        }

        String Cell(const Optional<int>& value) {
            return value ? Format("{}", *value) : String();
        }

        void AddDifference(String& text, const MeanInterval& difference) {
            AddRight(text, difference.n > 0 ? SignedWithInterval(difference) : String(), kDifferenceWidth);
            AddRight(text, IsSignificant(difference) ? Format("{}", kSignificantWord) : String(), kSignificantWidth);
        }

        void AddHeader(String& text, const RuleEffectsResult& result) {
            const int64_t last = static_cast<int64_t>(result.first) + result.count - 1;
            text.append(Format("Rule effects: seeds {} .. {} ({} seeds, one hand a seed under each of the rules), {} on all four seats\n", result.first, last, result.count, result.player));
            text.append(Format("A {}\n", Tools::RulesReportLine(result.a.settings)));
            text.append(Format("B {}\n", Tools::RulesReportLine(result.b.settings)));
            const bool sameTiles = result.a.settings.flowers == result.b.settings.flowers;
            text.append(result.paired ? "same walls: paired\n" : sameTiles ? "different walls: unpaired\n" : "different tile sets: unpaired\n");
            if (result.count < static_cast<int>(kMinSeedsForInterval)) {
                text.append(Format("{} seed: no interval (it needs at least {} seeds)\n", result.count, kMinSeedsForInterval));
            } else {
                text.append(Format("+- is {} standard errors over the seeds (a 95 percent interval)\n", kIntervalZ));
            }
        }

        void AddPlainRow(String& text, StringView label, const String& a, const String& b) {
            const size_t start = text.size();
            AddLeft(text, Format("{}", label), kMetricWidth);
            AddRight(text, a, kValueWidth);
            AddRight(text, b, kValueWidth);
            EndLine(text, start);
        }

        void AddHandsTable(String& text, const RuleEffectsResult& result) {
            text.append("\nthe hands\n");
            const size_t header = text.size();
            AddLeft(text, "metric", kMetricWidth);
            AddRight(text, "A", kValueWidth);
            AddRight(text, "B", kValueWidth);
            AddRight(text, "B - A", kDifferenceWidth);
            EndLine(text, header);
            for (const MetricName& name : kMetricNames) {
                const RuleComparison& comparison = result.metrics[static_cast<size_t>(name.metric)];
                const size_t start = text.size();
                AddLeft(text, Format("{}", name.label), kMetricWidth);
                AddRight(text, Cell(MeanOf(comparison.a)), kValueWidth);
                AddRight(text, Cell(MeanOf(comparison.b)), kValueWidth);
                AddDifference(text, comparison.difference);
                EndLine(text, start);
            }
            const RuleSideResult& a = result.a;
            const RuleSideResult& b = result.b;
            AddPlainRow(text, "self-draw % of wins", Cell(SelfDrawPercentOfWins(a)), Cell(SelfDrawPercentOfWins(b)));
            AddPlainRow(text, "winning score sd", Cell(WinScoreSd(a)), Cell(WinScoreSd(b)));
            AddPlainRow(text, "winning score median", Cell(OfWinScores(a, a.spread.winScoreMedian)), Cell(OfWinScores(b, b.spread.winScoreMedian)));
            AddPlainRow(text, "winning score 90 %", Cell(OfWinScores(a, a.spread.winScoreP90)), Cell(OfWinScores(b, b.spread.winScoreP90)));
            AddPlainRow(text, "winning score max", Cell(OfWinScores(a, a.spread.winScoreMax)), Cell(OfWinScores(b, b.spread.winScoreMax)));
            AddPlainRow(text, "seat points change sd", Plain(a.spread.pointsSd), Plain(b.spread.pointsSd));
        }

        void AddLineCells(String& text, const LineCells& cells) {
            AddRight(text, Cell(cells.percent), kPercentWidth);
            AddRight(text, Cell(cells.points), kPointsWidth);
            AddRight(text, Cell(cells.doubles), kDoublesWidth);
            AddRight(text, cells.limitScore ? Format("- ({})", Plain(*cells.limitScore)) : Cell(cells.addedScore), kAddedWidth);
        }

        /// The columns of the rules `letter`.
        void AddLineHeader(String& text, StringView letter) {
            AddRight(text, Format("{} %", letter), kPercentWidth);
            AddRight(text, Format("{} points", letter), kPointsWidth);
            AddRight(text, Format("{} doubles", letter), kDoublesWidth);
            AddRight(text, Format("{} added", letter), kAddedWidth);
        }

        /// The winners' table with `differences` (by kind), the other seats' without.
        void AddLinesTable(String& text, StringView title, const ScoreLineCounts& a, int64_t seatHandsA, const ScoreLineCounts& b, int64_t seatHandsB,
                           const Array<RuleComparison, kScoreKindCount>* differences) {
            text.append(Format("\n{}\n", title));
            const Vector<size_t> kinds = HeldKinds(a, b);
            if (kinds.empty()) {
                text.append("no won hand\n");
                return;
            }
            const size_t header = text.size();
            AddLeft(text, "line", kKindWidth);
            AddLineHeader(text, "A");
            AddLineHeader(text, "B");
            if (differences != nullptr) {
                AddRight(text, "B - A per 100 hands", kDifferenceWidth);
            }
            EndLine(text, header);
            for (const size_t kind : kinds) {
                const size_t start = text.size();
                AddLeft(text, Format("{}", EnumUtils<ScoreKind>::ToString(static_cast<ScoreKind>(kind))), kKindWidth);
                AddLineCells(text, CellsOf(a[kind], seatHandsA));
                AddLineCells(text, CellsOf(b[kind], seatHandsB));
                if (differences != nullptr) {
                    AddDifference(text, (*differences)[kind].difference);
                }
                EndLine(text, start);
            }
        }

        void AddNotes(String& text, bool paired) {
            text.append("\n");
            text.append(paired ? "B - A: the mean of the differences of the seeds that have a value under both rules, so a score row need not be B minus A\n"
                               : "B - A: the difference of the two means; its half-width is sqrt(hA^2 + hB^2)\n");
            text.append("winning score, losing seat score: of the won hands; a losing seat score is the mean of the three seats that did not win\n");
            text.append("%: of the won hands (the winners) or of their losing seat-hands; points, doubles, added: means over the hands that hold the line\n");
            text.append("added: the score minus that of the same reading without the line; a limit hand has none, - (n) is its mean score\n");
            text.append("B - A per 100 hands: the hands whose winner holds the line, of all hands, drawn ones too\n");
            text.append("a line worth nothing under the rules is not written, so a switched-off double reads as 0 %\n");
        }

        // ----- the document -----

        using JsonNumbers::Rounded;
        using JsonNumbers::WritePaired;
        using JsonNumbers::WriteRounded;

        void WriteOptional(JsonWriter& writer, StringView key, const Optional<double>& value) {
            writer.Key(key);
            if (value) {
                writer.Value(Rounded(*value));
            } else {
                writer.Null();
            }
        }

        void WriteOptional(JsonWriter& writer, StringView key, const Optional<int>& value) {
            writer.Key(key);
            if (value) {
                writer.Value(*value);
            } else {
                writer.Null();
            }
        }

        void WriteDifference(JsonWriter& writer, const MeanInterval& difference) {
            writer.Key("difference");
            if (difference.n > 0) {
                WritePaired(writer, difference);
            } else {
                writer.Null();
            }
        }

        void WriteSide(JsonWriter& writer, const RuleSideResult& side) {
            writer.BeginObject();
            WriteRounded(writer, "pointsSd", side.spread.pointsSd);
            writer.Key("rules");
            WriteRules(writer, side.settings);
            WriteOptional(writer, "selfDrawPercentOfWins", SelfDrawPercentOfWins(side));
            WriteOptional(writer, "winScoreMax", OfWinScores(side, side.spread.winScoreMax));
            WriteOptional(writer, "winScoreMedian", OfWinScores(side, side.spread.winScoreMedian));
            WriteOptional(writer, "winScoreP90", OfWinScores(side, side.spread.winScoreP90));
            WriteOptional(writer, "winScoreSd", WinScoreSd(side));
            writer.Member("won", side.won);
            writer.EndObject();
        }

        void WriteLineCells(JsonWriter& writer, const LineCells& cells) {
            writer.BeginObject();
            WriteOptional(writer, "addedScore", cells.addedScore);
            WriteOptional(writer, "doubles", cells.doubles);
            WriteOptional(writer, "limitScore", cells.limitScore);
            WriteOptional(writer, "percent", cells.percent);
            WriteOptional(writer, "points", cells.points);
            writer.EndObject();
        }

        void WriteLines(JsonWriter& writer, const ScoreLineCounts& a, int64_t seatHandsA, const ScoreLineCounts& b, int64_t seatHandsB, const Array<RuleComparison, kScoreKindCount>* differences) {
            writer.BeginArray();
            for (const size_t kind : HeldKinds(a, b)) {
                writer.BeginObject();
                writer.Key("a");
                WriteLineCells(writer, CellsOf(a[kind], seatHandsA));
                writer.Key("b");
                WriteLineCells(writer, CellsOf(b[kind], seatHandsB));
                if (differences != nullptr) {
                    WriteDifference(writer, (*differences)[kind].difference);
                }
                writer.Member("kind", EnumUtils<ScoreKind>::ToString(static_cast<ScoreKind>(kind)));
                writer.EndObject();
            }
            writer.EndArray();
        }

        void WriteMetrics(JsonWriter& writer, const RuleEffectsResult& result) {
            writer.BeginObject();
            for (const size_t place : kMetricKeyOrder) {
                const MetricName& name = kMetricNames[place];
                const RuleComparison& comparison = result.metrics[static_cast<size_t>(name.metric)];
                writer.Key(name.key);
                writer.BeginObject();
                WriteOptional(writer, "a", MeanOf(comparison.a));
                WriteOptional(writer, "b", MeanOf(comparison.b));
                WriteDifference(writer, comparison.difference);
                writer.EndObject();
            }
            writer.EndObject();
        }

    }  // namespace

    String FormatRuleEffectsReport(const RuleEffectsResult& result) {
        String text;
        AddHeader(text, result);
        AddHandsTable(text, result);
        AddLinesTable(text, "score lines of the winners", result.a.winners, result.a.won, result.b.winners, result.b.won, &result.winnersHolding);
        AddLinesTable(text, "score lines of the seats that did not win a won hand, per seat-hand", result.a.losers, LosingSeatHands(result.a), result.b.losers, LosingSeatHands(result.b), nullptr);
        AddNotes(text, result.paired);
        return text;
    }

    String FormatRuleEffectsJson(const RuleEffectsResult& result) {
        String text;
        JsonWriter writer(text);
        writer.BeginObject();
        writer.Key("a");
        WriteSide(writer, result.a);
        writer.Key("b");
        WriteSide(writer, result.b);
        writer.Member("first", result.first);
        writer.Member("format", kRuleEffectsJsonFormat);
        writer.Key("loserLines");
        WriteLines(writer, result.a.losers, LosingSeatHands(result.a), result.b.losers, LosingSeatHands(result.b), nullptr);
        writer.Key("metrics");
        WriteMetrics(writer, result);
        writer.Member("paired", result.paired);
        writer.Member("player", result.player.c_str());
        writer.Member("seeds", result.count);
        writer.Member("version", kRuleEffectsJsonVersion);
        writer.Key("winnerLines");
        WriteLines(writer, result.a.winners, result.a.won, result.b.winners, result.b.won, &result.winnersHolding);
        writer.EndObject();
        return text;
    }

}  // namespace BECore::Mahjong::Arena
