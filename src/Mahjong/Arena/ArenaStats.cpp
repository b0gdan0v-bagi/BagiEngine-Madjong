#include "ArenaStats.h"

namespace BECore::Mahjong::Arena {

    namespace {

        /// Per hand; empty when the row has no value for `metric`.
        Optional<double> RowNumber(const SeedRow& row, SeedMetric metric) {
            switch (metric) {
                case SeedMetric::PointsPerHand:
                    return static_cast<double>(row.pointsOfFocus) / kSeatCount;
                case SeedMetric::WinPercent:
                    return kPercent * row.winsOfFocus / kSeatCount;
                case SeedMetric::DrawnPercent:
                    return kPercent * row.drawn / kSeatCount;
                case SeedMetric::DeclaredPercent:
                    return kPercent * row.declared / kSeatCount;
                case SeedMetric::GaveWinPercent:
                    return kPercent * row.gaveWin / kSeatCount;
                case SeedMetric::StandingScore:
                    if (row.lostHands == 0) {
                        return std::nullopt;
                    }
                    return static_cast<double>(row.standingScore) / row.lostHands;
            }
            return 0.0;
        }

    }  // namespace

    Vector<double> SeedSeries(const FocusResult& focus, SeedMetric metric) {
        Vector<double> series;
        series.reserve(focus.rows.size());
        for (const SeedRow& row : focus.rows) {
            if (const Optional<double> value = RowNumber(row, metric)) {
                series.push_back(*value);
            }
        }
        return series;
    }

    MeanInterval MetricInterval(const FocusResult& focus, SeedMetric metric) {
        return MeanCi(SeedSeries(focus, metric));
    }

    MeanInterval PairedDifference(const FocusResult& a, const FocusResult& b, SeedMetric metric) {
        if (a.rows.size() != b.rows.size()) {
            return {};
        }
        Vector<double> differences;
        differences.reserve(a.rows.size());
        for (size_t index = 0; index < a.rows.size(); ++index) {
            if (a.rows[index].seed != b.rows[index].seed) {
                return {};
            }
            const Optional<double> left = RowNumber(a.rows[index], metric);
            const Optional<double> right = RowNumber(b.rows[index], metric);
            if (left && right) {
                differences.push_back(*left - *right);
            }
        }
        return MeanCi(differences);
    }

}  // namespace BECore::Mahjong::Arena
