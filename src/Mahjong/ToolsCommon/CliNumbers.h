#pragma once

#include <charconv>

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

    /// The threads that a `--jobs` of `jobs` asks for: 0 is the hardware concurrency (at least 1, at most `kMaxJobs`), any other value is
    /// returned unchanged, the caller checks it.
    [[nodiscard]] int ResolveJobs(int jobs);

}  // namespace BECore::Mahjong::Tools
