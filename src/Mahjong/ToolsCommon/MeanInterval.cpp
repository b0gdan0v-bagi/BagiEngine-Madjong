#include "MeanInterval.h"

#include <cmath>

namespace BECore::Mahjong::Tools {

    MeanInterval MeanCi(const Vector<double>& values) {
        MeanInterval interval;
        interval.n = values.size();
        if (values.empty()) {
            return interval;
        }
        double sum = 0.0;
        for (const double value : values) {
            sum += value;
        }
        const double count = static_cast<double>(values.size());
        interval.mean = sum / count;
        if (values.size() < kMinSeedsForInterval) {
            return interval;
        }
        double squares = 0.0;
        for (const double value : values) {
            const double deviation = value - interval.mean;
            squares += deviation * deviation;
        }
        interval.sd = std::sqrt(squares / (count - 1.0));
        interval.half = kIntervalZ * interval.sd / std::sqrt(count);
        interval.hasInterval = true;
        return interval;
    }

    bool IsSignificant(const MeanInterval& interval) noexcept {
        return interval.hasInterval && (interval.mean - interval.half > 0.0 || interval.mean + interval.half < 0.0);
    }

}  // namespace BECore::Mahjong::Tools
