#pragma once

namespace BECore::Mahjong::Tools {

    /// The normal approximation of a 95 percent interval; fine from about a hundred samples.
    inline constexpr double kIntervalZ = 1.96;
    inline constexpr size_t kMinSeedsForInterval = 2;
    inline constexpr double kPercent = 100.0;

    /// A mean over independent units and its interval `mean - half .. mean + half`.
    struct MeanInterval {
        size_t n = 0;
        double mean = 0.0;
        double sd = 0.0;
        double half = 0.0;
        /// False when there are fewer than `kMinSeedsForInterval` samples: `sd` and `half` are 0 and mean nothing.
        bool hasInterval = false;
    };

    /**
     * @brief The mean of `values`, its sample standard deviation and `half = kIntervalZ * sd / sqrt(n)`.
     *
     * The values are one per independent unit: a seed in the arena (its four rotations play one wall), a world in the analyzer, a
     * match in the log reports. No values give `n` 0; one value gives its mean and no interval.
     */
    [[nodiscard]] MeanInterval MeanCi(const Vector<double>& values);

    /// The interval excludes 0; without an interval never.
    [[nodiscard]] bool IsSignificant(const MeanInterval& interval) noexcept;

    /// `kPercent * part / whole`, 0 for no `whole`: the ratios of totals of every report.
    [[nodiscard]] inline double PercentOf(int64_t part, int64_t whole) noexcept {
        return whole > 0 ? kPercent * static_cast<double>(part) / static_cast<double>(whole) : 0.0;
    }

    /// `sum / count`, 0 for no `count`.
    [[nodiscard]] inline double AverageOf(int64_t sum, int64_t count) noexcept {
        return count > 0 ? static_cast<double>(sum) / static_cast<double>(count) : 0.0;
    }

}  // namespace BECore::Mahjong::Tools
