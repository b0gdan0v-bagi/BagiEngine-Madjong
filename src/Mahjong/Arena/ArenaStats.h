#pragma once

#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>

namespace BECore::Mahjong::Arena {

    using Tools::AverageOf;
    using Tools::IsSignificant;
    using Tools::kIntervalZ;
    using Tools::kMinSeedsForInterval;
    using Tools::kPercent;
    using Tools::MeanCi;
    using Tools::MeanInterval;
    using Tools::PercentOf;

    /// The seats that are not the focus player's: what the `others` rows sum over.
    inline constexpr size_t kOthersSeats = kSeatCount - 1;

    /// What the per-seed series hold, per hand of the seed's four rotations. `StandingScore` is `SeedRow::standingScore / lostHands` and
    /// has no value for a seed in which the focus player lost none.
    CORE_ENUM(SeedMetric, uint8_t, PointsPerHand, WinPercent, DrawnPercent, DeclaredPercent, GaveWinPercent, StandingScore)

    /// The per-seed value of `metric` in seed order. A seed without a value is left out, so the series can be shorter than the rows.
    [[nodiscard]] Vector<double> SeedSeries(const FocusResult& focus, SeedMetric metric);

    [[nodiscard]] MeanInterval MetricInterval(const FocusResult& focus, SeedMetric metric);

    /**
     * @brief The paired difference `a - b` of a metric: the mean and the interval of the per-seed differences.
     *
     * Both players played the same walls, so the difference of a seed is a sample of its own and the interval is much tighter than
     * that of two plain means. The two results must hold the same seeds in the same order, else (or when empty) `n` is 0. A seed where
     * either player has no value is left out.
     */
    [[nodiscard]] MeanInterval PairedDifference(const FocusResult& a, const FocusResult& b, SeedMetric metric);

}  // namespace BECore::Mahjong::Arena
