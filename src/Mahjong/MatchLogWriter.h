#pragma once

#include <BECore/File/Path.h>
#include <BECore/File/TextFileWriter.h>
#include <Mahjong/Game/MatchLog.h>

namespace BECore::Mahjong {

    /// Empty (logging off) in the browser build whatever the environment says, else `fromEnvironment` (the value of
    /// `BAGI_MAHJONG_LOG_DIR` or null; empty switches logging off), else `logs/matches`. Pure, so a test can drive both builds.
    [[nodiscard]] Path DefaultMatchLogDirectory(bool browser, const char* fromEnvironment);

    /// The folder the match logs are written to, relative to the working directory unless absolute. An empty path switches logging off.
    /// Process-wide: `MatchLogWriter` reads it when a match starts.
    [[nodiscard]] const Path& MatchLogDirectory();
    void SetMatchLogDirectory(Path directory);

    /**
     * @brief The sink that writes a match down: one JSON line per event (`MatchLogJson.h`) into a file of its own.
     *
     * Opened at the `Start` event and closed at `End`, at the next `Start` and by the destructor; the name and the folder are in
     * `src/Mahjong/CLAUDE.md`, "Match log". Every line is handed to the OS at once (`TextFileWriter::Flush`), so a crash, a kill or a
     * match given up keeps the log up to its last event; the file is never synced to the disk, so a power loss may lose its end. No
     * `Sync` belongs here: events are logged on the main thread on every move, and a disk sync takes milliseconds, on a busy disk
     * seconds or more. **It never fails the game:** a folder or file that cannot be made, or a write that fails, is one warning, the
     * file is closed and the match goes on unlogged.
     */
    class MatchLogWriter final : public IMatchLogSink {
    public:
        MatchLogWriter() = default;
        ~MatchLogWriter() override;
        MatchLogWriter(const MatchLogWriter&) = delete;
        MatchLogWriter& operator=(const MatchLogWriter&) = delete;

        void OnEvent(const MatchLogEvent& event) override;

        /// The file of the match being written, or of the last one (empty when none was opened or logging is off).
        [[nodiscard]] const Path& FilePath() const noexcept {
            return _path;
        }
        [[nodiscard]] bool IsOpen() const noexcept {
            return _file.IsOpen();
        }

    private:
        void Open(const MatchLogEvent& start);
        void Close();
        void Abandon();
        void Write(const MatchLogEvent& event);

        static constexpr size_t kBufferBytes = 4096;

        TextFileWriter<kBufferBytes> _file;
        Path _path;
        /// The line being written, kept so a steady match allocates nothing per event beyond its growth.
        String _line;
    };

}  // namespace BECore::Mahjong
