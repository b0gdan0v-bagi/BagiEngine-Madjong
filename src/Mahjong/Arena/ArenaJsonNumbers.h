#pragma once

#include <Mahjong/Arena/ArenaReportJson.h>
#include <cmath>

/// How every document of the arena writes a number and an interval (`ArenaReportJson.h`); only the writers include it.
namespace BECore::Mahjong::Arena::JsonNumbers {

    inline constexpr double kScale = 1000000.0;
    static_assert(kArenaReportJsonPrecision == 6, "Rounded() scales by 10^kArenaReportJsonPrecision");

    /// Rounded to the precision of the document, and never a negative zero.
    [[nodiscard]] inline double Rounded(double value) {
        const double rounded = std::round(value * kScale) / kScale;
        return rounded == 0.0 ? 0.0 : rounded;
    }

    inline void WriteRounded(JsonWriter& writer, StringView key, double value) {
        writer.Member(key, Rounded(value));
    }

    /// The members of an interval in key order; the object stays open, for `significant` of a difference.
    inline void BeginInterval(JsonWriter& writer, const MeanInterval& interval) {
        writer.BeginObject();
        WriteRounded(writer, "half", interval.hasInterval ? interval.half : 0.0);
        writer.Member("hasInterval", interval.hasInterval);
        WriteRounded(writer, "mean", interval.mean);
    }

    inline void WriteInterval(JsonWriter& writer, const MeanInterval& interval) {
        BeginInterval(writer, interval);
        writer.EndObject();
    }

    /// The interval of a difference, with `significant`.
    inline void WritePaired(JsonWriter& writer, const MeanInterval& interval) {
        BeginInterval(writer, interval);
        writer.Member("significant", IsSignificant(interval));
        writer.EndObject();
    }

}  // namespace BECore::Mahjong::Arena::JsonNumbers
