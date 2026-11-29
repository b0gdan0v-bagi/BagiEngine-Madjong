#pragma once

#include <BECore/File/Path.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Table/PracticeSession.h>

namespace BECore::Mahjong {

    /// Of the match logs of a folder, the newest ones by name (the name starts with the time) a practice takes its positions from.
    inline constexpr size_t kPracticeMaxLogFiles = 50;
    /// The largest log file a practice reads: several times what a long match writes.
    inline constexpr size_t kPracticeMaxLogBytes = size_t{4} * 1024 * 1024;

    /// Whether `directory` (`MatchLogDirectory()`) holds a match log file; false for an empty path (logging off, the browser) and for
    /// a folder that cannot be read. It does not look into the files, so a source over them may still give nothing.
    [[nodiscard]] bool HasPracticeLogs(const Path& directory);

    /**
     * @brief The positions of the person's own match logs (`PracticePuzzlesFromLog`).
     *
     * The files of the folder are listed once, at construction (`kPracticeMaxLogFiles`), and put in an order drawn from `seed`; a file
     * is read when its positions are needed and they are served in an order drawn from the same seed, so one seed and one set of files
     * give one sequence. A file that cannot be read, does not parse (a last line cut short) or does not replay is passed over, as is
     * one of a match already served in this round (a resumed match is written to a new file too). After the last file it starts over.
     * Nothing only when no file gives a position.
     */
    class LogPracticeSource final : public IPracticeSource {
    public:
        LogPracticeSource(const Path& directory, uint32_t seed);

        [[nodiscard]] Optional<PracticePuzzle> Next() override;

    private:
        /// Fills `_pending` with the positions of `file`, if it has any to give.
        void Load(const Path& file);

        MahjongRng _rng;
        Vector<Path> _files;
        size_t _nextFile = 0;
        /// The match seeds of the files served in this round.
        Set<uint32_t> _served;
        /// The positions of the file in turn that are still to be served, the next one last.
        Vector<PracticePuzzle> _pending;
    };

}  // namespace BECore::Mahjong
