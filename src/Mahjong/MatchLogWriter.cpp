#include "MatchLogWriter.h"

#include <BECore/File/File.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Platform.h>
#include <chrono>
#include <cstdlib>
#include <ctime>

namespace BECore::Mahjong {

    namespace {

        constexpr const char* kDefaultDirectory = "logs/matches";
        constexpr const char* kDirectoryVariable = "BAGI_MAHJONG_LOG_DIR";
        constexpr const char* kFileExtension = ".jsonl";
        /// The first suffix of a second file of the same name (`-2`) and how many files of one name are tried: past the last the name stays
        /// taken, so the open below fails (`CreateNew` refuses a name that exists when it looks: see there) and the match goes on unlogged.
        constexpr int kFirstCopySuffix = 2;
        constexpr int kMaxCopySuffix = 100000;

        Path& Directory() {
            static Path directory = DefaultMatchLogDirectory(kBrowserBuild, std::getenv(kDirectoryVariable));
            return directory;
        }

        /// The local time as `2026-11-09T14-03-55` (no colons: the name is a file name on every platform).
        String TimeStamp() {
            const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &now);
#else
            localtime_r(&now, &local);
#endif
            // strftime, not fmt/chrono: the vendored fmt does not compile its tm formatter with the Emscripten clang (consteval FMT_STRING)
            char text[32]{};
            std::strftime(text, sizeof(text), "%Y-%m-%dT%H-%M-%S", &local);
            return text;
        }

        Path FreeFileName(const Path& directory, uint32_t seed) {
            const String stem = Format("{}_seed{}", TimeStamp(), seed);
            Path path = directory / Format("{}{}", stem, kFileExtension);
            for (int copy = kFirstCopySuffix; GetFileInfo(path).has_value() && copy < kMaxCopySuffix; ++copy) {
                path = directory / Format("{}-{}{}", stem, copy, kFileExtension);
            }
            return path;
        }

    }  // namespace

    Path DefaultMatchLogDirectory(bool browser, const char* fromEnvironment) {
        if (browser) {
            return {};
        }
        if (fromEnvironment != nullptr) {
            return Path(fromEnvironment);
        }
        return Path(kDefaultDirectory);
    }

    const Path& MatchLogDirectory() {
        return Directory();
    }

    void SetMatchLogDirectory(Path directory) {
        Directory() = std::move(directory);
    }

    MatchLogWriter::~MatchLogWriter() {
        Close();
    }

    void MatchLogWriter::OnEvent(const MatchLogEvent& event) {
        if (event.kind == MatchLogKind::Start) {
            Close();
            Open(event);
        }
        if (_file.IsOpen()) {
            Write(event);
        }
        if (event.kind == MatchLogKind::End) {
            Close();
        }
    }

    void MatchLogWriter::Open(const MatchLogEvent& start) {
        _path.Clear();
        const Path& directory = MatchLogDirectory();
        if (directory.Empty()) {
            return;
        }
        if (const auto made = CreateDirectories(directory); !made) {
            LOG_WARNING("MatchLogWriter: the folder '{}' could not be made ({}), this match is not logged", directory.View(), made.error());
            return;
        }
        const Path path = FreeFileName(directory, start.seed);
        // CreateNew refuses a file that exists; it is not race-free (the engine has no exclusive create), so two processes that pick one name in the same second can still share it
        auto opened = File::Open(path, FileMode::CreateNew);
        if (!opened) {
            LOG_WARNING("MatchLogWriter: the file '{}' could not be opened ({}), this match is not logged", path.View(), opened.error());
            return;
        }
        _file.Attach(eastl::move(*opened));
        _path = path;
        LOG_INFO("MatchLogWriter: the match is logged to {}", path.View());
    }

    void MatchLogWriter::Close() {
        if (!_file.IsOpen()) {
            return;
        }
        // The close is where a deferred write error shows
        if (const auto closed = _file.Close(); !closed) {
            LOG_WARNING("MatchLogWriter: closing '{}' failed ({}), the log may be incomplete", _path.View(), closed.error());
        }
    }

    void MatchLogWriter::Abandon() {
        _file = {};  // closes without a second report
    }

    void MatchLogWriter::Write(const MatchLogEvent& event) {
        _line.clear();
        AppendEventLine(_line, event);
        _file.Append(_line);
        _file.Flush();
        if (const Optional<String> error = _file.TakeError()) {
            LOG_WARNING("MatchLogWriter: writing to '{}' failed ({}), the rest of this match is not logged", _path.View(), *error);
            Abandon();
        }
    }

}  // namespace BECore::Mahjong
