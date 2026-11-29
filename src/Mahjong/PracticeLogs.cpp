#include "PracticeLogs.h"

#include <BECore/File/File.h>
#include <EASTL/sort.h>
#include <Mahjong/MatchLogJson.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kLogExtension = ".jsonl";

        /// Calls `visit` with the name of each log file of `directory` until it returns false.
        void WalkLogs(const Path& directory, FunctionRef<bool(StringView name)> visit) {
            if (directory.Empty()) {
                return;
            }
            // A folder that is not there or cannot be read holds no log
            [[maybe_unused]] const auto walked =
                WalkDirectory(directory, WalkMode::Folder, [&](StringView name, FileKind kind) { return kind != FileKind::File || PathExtension(name) != kLogExtension || visit(name); });
        }

    }  // namespace

    bool HasPracticeLogs(const Path& directory) {
        bool found = false;
        WalkLogs(directory, [&](StringView) {
            found = true;
            return false;
        });
        return found;
    }

    LogPracticeSource::LogPracticeSource(const Path& directory, uint32_t seed) : _rng(seed) {
        WalkLogs(directory, [&](StringView name) {
            _files.push_back(directory / name);
            return true;
        });
        // Sorted before the shuffle: the order of a walk is the system's
        eastl::sort(_files.begin(), _files.end());
        if (_files.size() > kPracticeMaxLogFiles) {
            _files.erase(_files.begin(), _files.end() - kPracticeMaxLogFiles);
        }
        _rng.Shuffle(_files);
    }

    void LogPracticeSource::Load(const Path& file) {
        const std::expected<String, String> text = ReadTextFile(file, kPracticeMaxLogBytes);
        if (!text.has_value()) {
            return;
        }
        const std::expected<Vector<MatchLogEvent>, String> events = ParseMatchLog(*text);
        if (!events.has_value() || events->empty() || _served.contains(events->front().seed)) {
            return;
        }
        _pending = PracticePuzzlesFromLog(*events);
        if (!_pending.empty()) {
            _served.insert(events->front().seed);
            _rng.Shuffle(_pending);
        }
    }

    Optional<PracticePuzzle> LogPracticeSource::Next() {
        // Every file once at most: with no position in any of them there is nothing to wait for
        for (size_t tried = 0; tried < _files.size() && _pending.empty(); ++tried) {
            if (_nextFile == _files.size()) {
                _nextFile = 0;
                _served.clear();
            }
            Load(_files[_nextFile++]);
        }
        if (_pending.empty()) {
            return std::nullopt;
        }
        Optional<PracticePuzzle> puzzle = eastl::move(_pending.back());
        _pending.pop_back();
        return puzzle;
    }

}  // namespace BECore::Mahjong
