#pragma once

#include <charconv>
#include <expected>
#include <limits>

namespace BECore::Mahjong::Tools {

    /// The whole of `text` as a number of type `T`; nullopt for an empty text, a `+`, a space, a letter and a value past the type. A `-` parses
    /// only for a signed `T`.
    template <typename T>
    [[nodiscard]] Optional<T> ParseWhole(StringView text) {
        if (text.empty()) {
            return std::nullopt;
        }
        T value{};
        const char* const end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc() || parsed.ptr != end) {
            return std::nullopt;
        }
        return value;
    }

    /// The one sentence of every CLI that refuses a number; a front end that checks only part of the range itself still says all of it here.
    template <typename T>
    [[nodiscard]] String NotWholeNumber(StringView option, StringView value, T smallest, T largest) {
        return Format("{}: \"{}\" is not a whole number from {} to {}", option, value, smallest, largest);
    }

    /// `value` as a number of `T` from `smallest` to `largest`, both ends included, or `NotWholeNumber`.
    template <typename T>
    [[nodiscard]] std::expected<T, String> ParseRanged(StringView option, StringView value, T smallest, T largest) {
        const Optional<T> number = ParseWhole<T>(value);
        if (!number.has_value() || *number < smallest || *number > largest) {
            return std::unexpected(NotWholeNumber(option, value, smallest, largest));
        }
        return *number;
    }

    /// The threads that a `--jobs` of `jobs` asks for: 0 is the hardware concurrency (at least 1, at most `kMaxJobs`), any other value is
    /// returned unchanged, the caller checks it.
    [[nodiscard]] int ResolveJobs(int jobs);

    /// The threads of `--jobs N`: N from 1 to `kMaxJobs`, and 0 as `ResolveJobs` reads it.
    [[nodiscard]] std::expected<int, String> ParseJobs(StringView option, StringView value);

}  // namespace BECore::Mahjong::Tools
