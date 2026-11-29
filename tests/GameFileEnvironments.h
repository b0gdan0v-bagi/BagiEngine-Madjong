#pragma once

#include <BECore/File/File.h>
#include <BECore/File/Path.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MatchLogWriter.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <gtest/gtest.h>

/**
 * The global environments that keep the tests off the disk: a `MahjongGame` writes a match log and a save under the working directory.
 * They hold for the whole run of a binary that has any file including this header, so a file whose cases build a game includes it (itself
 * or through its fixture) and does not lean on another file of the same binary.
 */
namespace BECore::Mahjong::Tests {

    /// The folder under the temporary directory that every test of the process writes its logs into (and that goes at the end).
    inline Path& MatchLogSessionFolder() {
        static Path folder;
        return folder;
    }

    /// Points the writer at a fresh temporary folder for the whole run of the test binary, so that the many tests that start a
    /// `MahjongGame` (and so write a log) leave nothing in the build folder or the repository, and removes it at the end.
    class MatchLogFolderEnvironment final : public ::testing::Environment {
    public:
        void SetUp() override {
            _before = MatchLogDirectory();
            MatchLogSessionFolder() = BECore::Tests::TestTempPath("bagi-mahjong-match-logs");
            SetMatchLogDirectory(MatchLogSessionFolder() / "default");
        }

        void TearDown() override {
            BECore::Tests::RemoveDirectory(MatchLogSessionFolder());
            SetMatchLogDirectory(_before);
        }

    private:
        Path _before;
    };

    /// Switches saving off for the whole run of the test binary: the games that tests build must not write `saves/`.
    class SavingOffEnvironment final : public ::testing::Environment {
    public:
        void SetUp() override {
            _before = MatchSaveDirectory();
            SetMatchSaveDirectory(Path());
        }

        void TearDown() override {
            SetMatchSaveDirectory(_before);
        }

    private:
        Path _before;
    };

    /// `inline` makes each one registration for all the files of a binary that include the header.
    inline ::testing::Environment* const kMatchLogFolderEnvironment = ::testing::AddGlobalTestEnvironment(new MatchLogFolderEnvironment);
    inline ::testing::Environment* const kSavingOffEnvironment = ::testing::AddGlobalTestEnvironment(new SavingOffEnvironment);

}  // namespace BECore::Mahjong::Tests
