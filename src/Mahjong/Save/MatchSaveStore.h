#pragma once

#include <BECore/File/Path.h>
#include <BECore/Save/SaveStorage.h>
#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Save/PlayerStats.h>

namespace BECore::Mahjong {

    /// `kWebSaveDirectory` in the browser build whatever the environment says, else `fromEnvironment` (the value of
    /// `BAGI_MAHJONG_SAVE_DIR` or null; empty switches saving off), else `saves`. Pure, so a test can drive both builds.
    [[nodiscard]] Path DefaultMatchSaveDirectory(bool browser, const char* fromEnvironment);

    /// Defaults to `DefaultMatchSaveDirectory`; an empty path switches saving off. Process-wide: `MahjongGame` reads it when it opens its store.
    [[nodiscard]] const Path& MatchSaveDirectory();
    void SetMatchSaveDirectory(Path directory);

    /// False only for `NotRemembered` (a browser whose storage lives in memory, e.g. a private window). Pure.
    [[nodiscard]] constexpr bool SaveStorageRemembers(SaveStorageState state) noexcept {
        return state != SaveStorageState::NotRemembered;
    }

    /// The engine's `GetSaveStorageState()` unless a test plays one with `SetMatchSaveStorage` (nullopt restores the engine's answer).
    [[nodiscard]] SaveStorageState MatchSaveStorage();
    void SetMatchSaveStorage(Optional<SaveStorageState> state);

    /// `Missing` is the usual case (nothing saved, or saving is off); `Broken` is a file that is there and cannot be used.
    CORE_ENUM(SaveProblemKind, uint8_t, Missing, Broken)

    struct SaveProblem {
        SaveProblemKind kind = SaveProblemKind::Missing;
        String detail;
    };

    /**
     * @brief The slots of `MatchSave.h` over a `SaveGameService`; the game owns the store.
     *
     * With saving off every call does nothing and answers "nothing there". It never fails the game: a failed write is one warning
     * and leaves the old file, a failed read is a `SaveProblem`. Not thread safe (the main thread).
     *
     * The saves of the live slots do not wait for the disk (`WriteDurability::Flushed`): they survive a crash or a kill, but after a
     * power loss a live slot may be old, new or damaged. Every other save is synced.
     */
    class MatchSaveStore {
    public:
        explicit MatchSaveStore(FileSystem& fileSystem) : _service(fileSystem) {}

        /// Asking again for the directory that is open, or that has failed, does nothing, so it is cheap to call every frame. False, and
        /// one warning, when the folder cannot be made; an empty path leaves saving off and is not an error.
        bool Open(const Path& directory);

        [[nodiscard]] bool IsOn() const noexcept {
            return _ready;
        }

        /// False, and one warning, when it was not written. The live copy is left alone. @p uploadId and @p statsId are the match's ids in
        /// the upload and in the statistics, empty when it is not uploaded or not counted (`MahjongMatchSave`).
        bool SaveMatch(const Vector<MatchLogEvent>& events, StringView uploadId = {}, StringView statsId = {});
        /// Parsed only (`ParseMatchSaveText`); whether they replay is for `ReplayMatchLog`. @p uploadId and @p statsId, when given, are set
        /// on success only (empty for a slot without one) and are not checked.
        [[nodiscard]] std::expected<Vector<MatchLogEvent>, SaveProblem> LoadMatch(String* uploadId = nullptr, String* statsId = nullptr) const;
        /// Deletes both match slots, the live one first: an interrupted clear leaves no live copy without the match it went on from.
        void ClearMatch();

        /// `SaveMatch` on the live slot.
        bool SaveLiveMatch(const Vector<MatchLogEvent>& events, StringView uploadId = {}, StringView statsId = {});
        [[nodiscard]] std::expected<Vector<MatchLogEvent>, SaveProblem> LoadLiveMatch(String* uploadId = nullptr, String* statsId = nullptr) const;
        void ClearLiveMatch();

        /// A successful save deletes the live copy of the prefs, which is then no newer than this one.
        bool SavePrefs(const MahjongPrefsSave& prefs);
        [[nodiscard]] std::expected<MahjongPrefsSave, SaveProblem> LoadPrefs() const;

        bool SaveLivePrefs(const MahjongPrefsSave& prefs);
        [[nodiscard]] std::expected<MahjongPrefsSave, SaveProblem> LoadLivePrefs() const;

        /// The session is **a secret** (`MahjongOnlineSave`); `LoadOnline` is checked by `ReadOnline`, and its `Broken` detail never holds the token.
        bool SaveOnline(const MahjongOnlineSave& save);
        [[nodiscard]] std::expected<OnlineValues, SaveProblem> LoadOnline() const;
        void ClearOnline();

        bool SaveTutorial(const MahjongTutorialSave& save);
        [[nodiscard]] std::expected<MahjongTutorialSave, SaveProblem> LoadTutorial() const;

        bool SaveStats(const MahjongStatsSave& save);
        /// Checked by `ReadStats`.
        [[nodiscard]] std::expected<MahjongStatsSave, SaveProblem> LoadStats() const;

    private:
        template <typename State>
        bool Write(StringView slot, const State& state, WriteDurability durability);

        bool WriteMatch(StringView slot, const Vector<MatchLogEvent>& events, StringView uploadId, StringView statsId, WriteDurability durability);
        [[nodiscard]] std::expected<Vector<MatchLogEvent>, SaveProblem> ReadMatch(StringView slot, String* uploadId, String* statsId) const;
        [[nodiscard]] std::expected<MahjongPrefsSave, SaveProblem> ReadPrefsSlot(StringView slot) const;

        SaveGameService _service;
        Path _directory;  // also when opening failed
        bool _asked = false;
        bool _ready = false;
    };

}  // namespace BECore::Mahjong
