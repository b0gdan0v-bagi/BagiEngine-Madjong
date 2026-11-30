#pragma once

#include <Mahjong/ToolsCommon/MeanInterval.h>

namespace BECore::Mahjong::Tools {

    /// The digits after the point of every plain number of a report.
    inline constexpr int kPlainPrecision = 2;
    inline constexpr StringView kColumnGap = "  ";

    /// Ends the line that began at `lineStart`: the spaces at its right end go, a newline comes. A blank end of an earlier line stays.
    inline void EndLine(String& text, size_t lineStart) {
        size_t end = text.size();
        while (end > lineStart && text[end - 1] == ' ') {
            --end;
        }
        text.resize(end);
        text.push_back('\n');
    }

    /// The first cell of a line: left-aligned in `width`, no gap before it.
    inline void AddLeft(String& text, const String& cell, int width) {
        text.append(Format("{:<{}}", cell, width));
    }

    /// A cell right-aligned in `width` after `kColumnGap`.
    inline void AddRight(String& text, const String& cell, int width) {
        text.append(Format("{}{:>{}}", kColumnGap, cell, width));
    }

    [[nodiscard]] inline String Plain(double value, int precision = kPlainPrecision) {
        return Format("{:.{}f}", value, precision);
    }

    /// `mean +- half`, or the mean alone when there is no interval. A reading of no samples is not told apart (its mean is 0): a report
    /// that wants a word for it checks `interval.n` first.
    [[nodiscard]] inline String WithInterval(const MeanInterval& interval) {
        if (!interval.hasInterval) {
            return Plain(interval.mean);
        }
        return Format("{:.{}f} +- {:.{}f}", interval.mean, kPlainPrecision, interval.half, kPlainPrecision);
    }

    /// The word a report puts beside a difference whose interval excludes 0.
    inline constexpr StringView kSignificantWord = "significant";
    inline constexpr int kSignificantWidth = static_cast<int>(kSignificantWord.size());

    /// `WithInterval` for a difference: the mean carries its sign.
    [[nodiscard]] inline String SignedWithInterval(const MeanInterval& interval) {
        if (!interval.hasInterval) {
            return Format("{:+.{}f}", interval.mean, kPlainPrecision);
        }
        return Format("{:+.{}f} +- {:.{}f}", interval.mean, kPlainPrecision, interval.half, kPlainPrecision);
    }

    [[nodiscard]] inline Vector<double> AsDoubles(const Vector<int>& values) {
        Vector<double> result;
        result.reserve(values.size());
        for (const int value : values) {
            result.push_back(static_cast<double>(value));
        }
        return result;
    }

}  // namespace BECore::Mahjong::Tools
