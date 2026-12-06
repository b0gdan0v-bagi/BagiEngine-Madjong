#include "MatchSaveStore.h"

#include <Mahjong/Platform.h>
#include <cstdlib>

namespace BECore::Mahjong {

    namespace {

        constexpr const char* kDefaultDirectory = "saves";
        constexpr const char* kDirectoryVariable = "BAGI_MAHJONG_SAVE_DIR";

        Path& Directory() {
            static Path directory = DefaultMatchSaveDirectory(kBrowserBuild, std::getenv(kDirectoryVariable));
            return directory;
        }

        Optional<SaveStorageState>& StorageOverride() {
            static Optional<SaveStorageState> state;
            return state;
        }

        SaveProblem ProblemOf(const SaveError& error) {
            if (error.kind == SaveErrorKind::NotFound) {
                return SaveProblem{SaveProblemKind::Missing, error.detail};
            }
            String detail = error.detail;
            if (detail.empty()) {
                detail = EnumUtils<SaveErrorKind>::ToString(error.kind);
            }
            return SaveProblem{SaveProblemKind::Broken, eastl::move(detail)};
        }

        SaveProblem SavingIsOff() {
            return SaveProblem{SaveProblemKind::Missing, "saving is off"};
        }

    }  // namespace

    Path DefaultMatchSaveDirectory(bool browser, const char* fromEnvironment) {
        if (browser) {
            return Path(kWebSaveDirectory);
        }
        if (fromEnvironment != nullptr) {
            return Path(fromEnvironment);
        }
        return Path(kDefaultDirectory);
    }

    const Path& MatchSaveDirectory() {
        return Directory();
    }

    void SetMatchSaveDirectory(Path directory) {
        Directory() = std::move(directory);
    }

    SaveStorageState MatchSaveStorage() {
        const Optional<SaveStorageState>& forced = StorageOverride();
        return forced ? *forced : GetSaveStorageState();
    }

    void SetMatchSaveStorage(Optional<SaveStorageState> state) {
        StorageOverride() = state;
    }

    bool MatchSaveStore::Open(const Path& directory) {
        if (_asked && directory == _directory) {
            return _ready;
        }
        _asked = true;
        _directory = directory;
        _ready = false;
        if (directory.Empty()) {
            return false;
        }
        if (!_service.Initialize(directory)) {
            LOG_WARNING("MatchSaveStore: the folder '{}' could not be made, nothing is saved", directory.View());
            return false;
        }
        _ready = true;
        return true;
    }

    template <typename State>
    bool MatchSaveStore::Write(StringView slot, const State& state, WriteDurability durability) {
        if (const auto saved = _service.Save(slot, kMahjongSaveSchema, state, durability); !saved) {
            LOG_WARNING("MatchSaveStore: the slot '{}' could not be written: {}", slot, saved.error().detail);
            return false;
        }
        return true;
    }

    bool MatchSaveStore::WriteMatch(StringView slot, const Vector<MatchLogEvent>& events, StringView uploadId, StringView statsId, WriteDurability durability) {
        if (!IsOn()) {
            return false;
        }
        MahjongMatchSave state;
        state.log = MatchSaveText(events);
        state.uploadId = String(uploadId);
        state.statsId = String(statsId);
        return Write(slot, state, durability);
    }

    std::expected<Vector<MatchLogEvent>, SaveProblem> MatchSaveStore::ReadMatch(StringView slot, String* uploadId, String* statsId) const {
        if (!IsOn()) {
            return std::unexpected(SavingIsOff());
        }
        MahjongMatchSave state;  // a failed load may fill it partly, so it is only read after a success
        if (const auto loaded = _service.Load(slot, kMahjongSaveSchema, state); !loaded) {
            return std::unexpected(ProblemOf(loaded.error()));
        }
        auto events = ParseMatchSaveText(StringView(state.log.c_str(), state.log.size()));
        if (!events) {
            return std::unexpected(SaveProblem{SaveProblemKind::Broken, eastl::move(events.error())});
        }
        if (uploadId != nullptr) {
            *uploadId = eastl::move(state.uploadId);
        }
        if (statsId != nullptr) {
            *statsId = eastl::move(state.statsId);
        }
        return eastl::move(*events);
    }

    bool MatchSaveStore::SaveMatch(const Vector<MatchLogEvent>& events, StringView uploadId, StringView statsId) {
        BE_PROFILE_SCOPE("MatchSave::SaveMatch");
        return WriteMatch(kMatchSlot, events, uploadId, statsId, WriteDurability::Synced);
    }

    std::expected<Vector<MatchLogEvent>, SaveProblem> MatchSaveStore::LoadMatch(String* uploadId, String* statsId) const {
        BE_PROFILE_SCOPE("MatchSave::LoadMatch");
        return ReadMatch(kMatchSlot, uploadId, statsId);
    }

    void MatchSaveStore::ClearMatch() {
        ClearLiveMatch();
        if (IsOn()) {
            _service.Delete(kMatchSlot);
        }
    }

    bool MatchSaveStore::SaveLiveMatch(const Vector<MatchLogEvent>& events, StringView uploadId, StringView statsId) {
        BE_PROFILE_SCOPE("MatchSave::SaveLiveMatch");
        return WriteMatch(kMatchLiveSlot, events, uploadId, statsId, WriteDurability::Flushed);
    }

    std::expected<Vector<MatchLogEvent>, SaveProblem> MatchSaveStore::LoadLiveMatch(String* uploadId, String* statsId) const {
        BE_PROFILE_SCOPE("MatchSave::LoadLiveMatch");
        return ReadMatch(kMatchLiveSlot, uploadId, statsId);
    }

    void MatchSaveStore::ClearLiveMatch() {
        if (IsOn()) {
            _service.Delete(kMatchLiveSlot);
        }
    }

    bool MatchSaveStore::SavePrefs(const MahjongPrefsSave& prefs) {
        if (!IsOn() || !Write(kPrefsSlot, prefs, WriteDurability::Synced)) {
            return false;
        }
        _service.Delete(kPrefsLiveSlot);
        return true;
    }

    std::expected<MahjongPrefsSave, SaveProblem> MatchSaveStore::ReadPrefsSlot(StringView slot) const {
        if (!IsOn()) {
            return std::unexpected(SavingIsOff());
        }
        MahjongPrefsSave state;
        const auto loaded = _service.Load(slot, kMahjongSaveSchema, state);
        if (!loaded) {
            return std::unexpected(ProblemOf(loaded.error()));
        }
        if (loaded->version < kMahjongSaveScaleVersion) {
            ConvertPrefsToScale(state);
        }
        return state;
    }

    std::expected<MahjongPrefsSave, SaveProblem> MatchSaveStore::LoadPrefs() const {
        return ReadPrefsSlot(kPrefsSlot);
    }

    bool MatchSaveStore::SaveLivePrefs(const MahjongPrefsSave& prefs) {
        return IsOn() && Write(kPrefsLiveSlot, prefs, WriteDurability::Flushed);
    }

    std::expected<MahjongPrefsSave, SaveProblem> MatchSaveStore::LoadLivePrefs() const {
        return ReadPrefsSlot(kPrefsLiveSlot);
    }

    bool MatchSaveStore::SaveOnline(const MahjongOnlineSave& save) {
        return IsOn() && Write(kOnlineSlot, save, WriteDurability::Synced);
    }

    std::expected<OnlineValues, SaveProblem> MatchSaveStore::LoadOnline() const {
        if (!IsOn()) {
            return std::unexpected(SavingIsOff());
        }
        MahjongOnlineSave state;
        if (const auto loaded = _service.Load(kOnlineSlot, kMahjongSaveSchema, state); !loaded) {
            return std::unexpected(ProblemOf(loaded.error()));
        }
        std::expected<OnlineValues, String> values = ReadOnline(state);
        if (!values) {
            return std::unexpected(SaveProblem{SaveProblemKind::Broken, eastl::move(values.error())});
        }
        return eastl::move(*values);
    }

    void MatchSaveStore::ClearOnline() {
        if (IsOn()) {
            _service.Delete(kOnlineSlot);
        }
    }

    bool MatchSaveStore::SaveTutorial(const MahjongTutorialSave& save) {
        return IsOn() && Write(kTutorialSlot, save, WriteDurability::Synced);
    }

    std::expected<MahjongTutorialSave, SaveProblem> MatchSaveStore::LoadTutorial() const {
        if (!IsOn()) {
            return std::unexpected(SavingIsOff());
        }
        MahjongTutorialSave state;  // a failed load may fill it partly, so it is only handed out after a success
        if (const auto loaded = _service.Load(kTutorialSlot, kMahjongSaveSchema, state); !loaded) {
            return std::unexpected(ProblemOf(loaded.error()));
        }
        return state;
    }

    bool MatchSaveStore::SaveStats(const MahjongStatsSave& save) {
        return IsOn() && Write(kStatsSlot, save, WriteDurability::Synced);
    }

    std::expected<MahjongStatsSave, SaveProblem> MatchSaveStore::LoadStats() const {
        if (!IsOn()) {
            return std::unexpected(SavingIsOff());
        }
        MahjongStatsSave state;  // a failed load may fill it partly, so it is only checked after a success
        if (const auto loaded = _service.Load(kStatsSlot, kMahjongSaveSchema, state); !loaded) {
            return std::unexpected(ProblemOf(loaded.error()));
        }
        std::expected<MahjongStatsSave, String> checked = ReadStats(eastl::move(state));
        if (!checked) {
            return std::unexpected(SaveProblem{SaveProblemKind::Broken, eastl::move(checked.error())});
        }
        return eastl::move(*checked);
    }

}  // namespace BECore::Mahjong
