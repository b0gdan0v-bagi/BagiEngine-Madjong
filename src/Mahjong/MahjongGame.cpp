#include "MahjongGame.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/LifecycleEvents.h>
#include <BECore/UI/UIThemes.h>
#include <Games/GameManager.h>
#include <Generated/MahjongGame.gen.hpp>
#include <Mahjong/BuildInfo.h>
#include <Mahjong/Platform.h>
#include <random>

namespace BECore::Mahjong {

    namespace {

        constexpr int kMatchIdWords = 4;  // 4 x 32 bits

        /// A random id of 128 bits as 32 hex digits, from `std::random_device` alone: nothing of the seed, the time or the machine.
        String RandomMatchId() {
            std::random_device device;
            String id;
            for (int word = 0; word < kMatchIdWords; ++word) {
                id.append(Format("{:08x}", static_cast<uint32_t>(device())));
            }
            return id;
        }

    }  // namespace

    MahjongGame::MahjongGame() : _store(CoreManager::GetFileSystem()) {
        _recorder.SetNext(&_upload);
        _upload.SetNext(&_log);
        _upload.SetMatchIdSource(RandomMatchId);  // used only for a match that is recorded: with no sink or consent it is never called
        _session.SetLogSink(&_recorder);
        _session.SetLogOrigin(MakeMatchOrigin(kBrowserBuild));  // every front end is stamped: the session writes it into each Start
        _session.SetMoveObserver(&_coach);
    }

    MahjongGame::~MahjongGame() {
        _session.SetMoveObserver(nullptr);
    }

    void MahjongGame::SetHintsMode(HintsMode mode) {
        _hintsMode = mode;
        _coach.SetEnabled(mode == HintsMode::Coach);
        SyncRoomCoach(false);
    }

    void MahjongGame::SyncRoomCoach(bool restart) {
        if (restart) {
            _roomCoach.SetEnabled(false);  // a changed value drops the note and the tallies
        }
        _roomCoach.SetEnabled(_onlineTable && CoachActive());
    }

    MoveContext MahjongGame::CoachContext() const {
        if (!_onlineTable) {
            return _session.Context();
        }
        return MoveContext{_roomTables, _displayMatch.HandsPlayed(), static_cast<size_t>(_displaySession.StartCount()), 1};
    }

    TableView MahjongGame::ViewerTableView(Seat viewer) const {
        TableView view = MakeTableView(GetMatch().Hand(), viewer);
        if (_onlineTable && _online->Stage() == OnlineStage::Game) {
            ListHandActions(_online->Table(), view.legal);
        }
        return view;
    }

    MahjongGame* MahjongGame::GetActive() {
        auto* active = GameManager::GetInstance().GetActive();
        return active ? active->Cast<MahjongGame>() : nullptr;
    }

    PoolString MahjongGame::GetName() const {
        return "Mahjong"_intern;
    }

    PoolString MahjongGame::GetSceneName() const {
        return "MahjongScene"_intern;
    }

    IControllableGame* MahjongGame::AsControllable() {
        return &_control;
    }

    bool MahjongGame::SetLanguage(PoolString language) {
        if (!CoreManager::GetUIStrings().HasLanguage(language)) {
            return false;
        }
        _language = language;
        ApplyLanguage();
        return true;
    }

    void MahjongGame::ApplyLanguage() const {
        UIStrings& strings = CoreManager::GetUIStrings();
        if (strings.HasLanguage(_language)) {
            strings.SetLanguage(_language);
        }
    }

    bool MahjongGame::SetTheme(PoolString theme) {
        if (!CoreManager::GetUIThemes().HasTheme(theme)) {
            return false;
        }
        _theme = theme;
        ApplyTheme();
        return true;
    }

    void MahjongGame::ApplyTheme() const {
        UIThemes& themes = CoreManager::GetUIThemes();
        if (themes.HasTheme(_theme)) {
            themes.SetTheme(_theme);
        }
    }

    const Path& MahjongGame::SaveDirectory() const {
        static const Path none;  // by reference: a path by value would allocate in every `FlushSave()`
        return _storage == SaveStorageState::NotRemembered ? none : MatchSaveDirectory();
    }

    bool MahjongGame::SavesAreRemembered() const {
        return _store.IsOn() && SaveStorageRemembers(_storage);
    }

    void MahjongGame::Start() {
        LeaveOnlineTable(false);
        _syncedClient = kNotSynced;     // a client that is still in a room shows its table again at the next sync
        _storage = MatchSaveStorage();  // the page has settled it before the start; read once
        _store.Open(SaveDirectory());
        ApplySavedPrefs();
        ApplySavedOnline();
        CloseOnline();
        // The saved match is the table behind the panel; else a match is dealt at once so that the table is never empty, and it is not
        // recorded: only the match that the person begins may take the place of the saved one
        const bool resumed = ResumeSavedMatch();
        if (!resumed) {
            BeginRandomMatch(false);
        }
        OpenSetup();
        _canContinue = resumed;
        _dealtUnseen = !resumed;  // after the deal, whose start closes the panel and so clears it
        // Only now, with the slots read: an earlier flush would write the defaults over them
        UnsubscribeAll();
        Subscribe<LifecycleEvents::EnterBackgroundEvent, &MahjongGame::FlushSave>(this);
    }

    void MahjongGame::Stop() {
        UnsubscribeAll();
        CloseOnline();
        FlushSave();
        _upload.Abandon();  // a match given up by the game closing tells the store so
    }

    void MahjongGame::Reset() {
        StartRandomMatch();
    }

    bool MahjongGame::ContinueMatch() {
        if (!_canContinue) {
            return false;
        }
        CloseSetup();  // clears the offer
        CloseRules();
        CloseReview();
        return true;
    }

    bool MahjongGame::CanReview() const {
        return !_onlineTable && _recorder.IsRecording() && _session.GetPhase() == SessionPhase::HandOver;
    }

    bool MahjongGame::ReviewOffered() const {
        if (!CanReview()) {
            return false;
        }
        // The hand over is not settled yet, so its events are those after the last `Settlement` (or the `Start`)
        const Vector<MatchLogEvent>& events = _recorder.Events();
        for (auto event = events.rbegin(); event != events.rend() && event->kind != MatchLogKind::Settlement && event->kind != MatchLogKind::Start; ++event) {
            if (event->kind == MatchLogKind::Action && event->by == SeatKind::Person) {
                return true;
            }
        }
        return false;
    }

    void MahjongGame::OpenReview() {
        if (!CanReview()) {
            LOG_WARNING("MahjongGame: no review: the table is not a recorded hand over");
            return;
        }
        std::expected<HandReview, ReplayError> built = BuildHandReview(_recorder.Events());
        if (!built) {
            LOG_WARNING("MahjongGame: no review: the recorded hand does not replay: {}", EnumUtils<ReplayProblem>::ToString(built.error().problem));
            return;
        }
        if (built->decisions.empty()) {
            LOG_WARNING("MahjongGame: no review: no person decided anything in the hand");
            return;
        }
        _review = std::move(*built);
        ++_reviewsBuilt;
    }

    MatchStatus MahjongGame::StartMatch(uint32_t seed) {
        return BeginMatch(seed, true);
    }

    MatchStatus MahjongGame::StartRandomMatch() {
        return BeginRandomMatch(true);
    }

    MatchStatus MahjongGame::BeginMatch(uint32_t seed, bool record) {
        ApplyLanguage();
        ApplyTheme();
        _recorder.SetRecording(record);
        _upload.SetRecording(record);  // the match dealt behind the panel is nobody's game
        const MatchStatus started = _session.StartMatch(_settings, seed, _seats, _levels);
        if (started.has_value()) {
            CloseSetup();
            CloseRules();
            CloseReview();
        }
        return started;
    }

    MatchStatus MahjongGame::BeginRandomMatch(bool record) {
        std::random_device device;
        const MatchStatus started = BeginMatch(device(), record);
        if (!started.has_value()) {
            LOG_ERROR("MahjongGame: the match did not start: {}", EnumUtils<MatchError>::ToString(started.error()));
        }
        return started;
    }

    void MahjongGame::ApplySavedPrefs() {
        const std::expected<MahjongPrefsSave, SaveProblem> loaded = _store.LoadPrefs();
        if (!loaded) {
            if (loaded.error().kind == SaveProblemKind::Broken) {
                LOG_WARNING("MahjongGame: the saved settings are not used: {}", loaded.error().detail);
            }
            return;
        }
        _savedPrefs = *loaded;  // what the slot holds, so nothing is written until a choice changes
        const std::expected<PrefsValues, String> values = ReadPrefs(*loaded);
        if (!values) {
            LOG_WARNING("MahjongGame: the saved settings are not used: {}", values.error());
            return;
        }
        SetLanguage(PoolString::Intern(StringView(values->language.c_str(), values->language.size())));  // a language the table lacks stays out
        SetTheme(PoolString::Intern(StringView(values->theme.c_str(), values->theme.size())));           // so does a theme
        SetHintsMode(values->hintsMode);
        _seats = values->seats;
        _settings.handsPerMatch = values->handsPerMatch;
        _levels = values->levels;
        _animationSpeed = values->speed;
    }

    void MahjongGame::SyncOnlineTable() {
        if (!_online || _online->Version() == _syncedClient) {
            return;
        }
        _syncedClient = _online->Version();
        const OnlineStage stage = _online->Stage();
        const bool live = _online->HasTable() && (stage == OnlineStage::Game || stage == OnlineStage::Reconnecting);
        if (!live) {
            if (_onlineTable) {
                LeaveOnlineTable(true);
            }
            return;
        }
        const OnlineTable& table = _online->Table();
        MakeDisplayState(table, _online->Lobby(), _displayState);
        _displayState.hand.moves = _tracker.Follow(table);
        const TableKey key = KeyOf(table);
        const bool newTable = !_onlineTable || IsAnotherTable(_tableKey, key);
        _tableKey = key;
        ShowOnlineTable(_displayMatch, _displaySession, _displayState, newTable);
        if (!_onlineTable) {
            _onlineTable = true;
            EnterOnlineTable();
        }
        SyncRoomCoach(false);  // the room's setting may have moved with this view
    }

    void MahjongGame::EnterOnlineTable() {
        _noticeAtTable = _online->Notice().serial;
        ++_roomTables;
        SyncRoomCoach(true);
        const bool offer = _canContinue;
        const bool dealtUnseen = _dealtUnseen;
        CloseSetup();
        _canContinue = offer;  // the saved match is still there for when the room is left
        _dealtUnseen = dealtUnseen;
        CloseRules();
        CloseReview();
        CloseOnline();
    }

    void MahjongGame::LeaveOnlineTable(bool openSetup) {
        _tableKey = TableKey{};
        _tracker.Reset();
        if (!_onlineTable) {
            return;
        }
        _onlineTable = false;
        SyncRoomCoach(true);
        if (openSetup) {
            OpenSetup();
            // A room that ended with a word of the client (not one the player asked for: `Leave` makes none) says it on the online panel
            const OnlineNotice& notice = _online->Notice();
            if (notice.serial != _noticeAtTable && !notice.key.empty()) {
                CloseRules();  // they lie over the panel, and Back would act on the panel behind them
                OpenOnline();
                _roomEndNotice = true;
            }
        }
    }

    OnlineClient& MahjongGame::GetOnline() {
        if (!_online) {
            _online = MakeUnique<OnlineClient>(eastl::move(_onlineSettings));
            _online->SetClock(eastl::move(_onlineClock));
        }
        return *_online;
    }

    bool MahjongGame::SetOnlineSettings(RoomClientSettings settings) {
        if (_online) {
            return false;
        }
        _onlineSettings = eastl::move(settings);
        return true;
    }

    void MahjongGame::SetOnlineClock(OnlineClock clock) {
        if (_online) {
            _online->SetClock(eastl::move(clock));
            return;
        }
        _onlineClock = eastl::move(clock);
    }

    void MahjongGame::SetOnlineName(StringView name) {
        if (_storedOnline.name != name) {
            _storedOnline.name.assign(name.data(), name.size());
            _onlineDirty = true;
        }
    }

    void MahjongGame::ApplySavedOnline() {
        const std::expected<OnlineValues, SaveProblem> loaded = _store.LoadOnline();
        if (!loaded) {
            if (loaded.error().kind == SaveProblemKind::Broken) {
                LOG_WARNING("MahjongGame: the saved online play is not used: {}", loaded.error().detail);
            }
            return;
        }
        _storedOnline = *loaded;
        _onlineDirty = false;  // the slot holds exactly this
    }

    void MahjongGame::FollowOnlineSession() {
        if (!_online || _online->SessionRevision() == _seenSessionRevision) {
            return;
        }
        _seenSessionRevision = _online->SessionRevision();
        _storedOnline.session = _online->SessionToKeep();  // invalid when the client forgot it
        _onlineDirty = true;
    }

    bool MahjongGame::ResumeSavedMatch() {
        std::expected<Vector<MatchLogEvent>, SaveProblem> loaded = _store.LoadMatch();
        if (!loaded) {
            if (loaded.error().kind == SaveProblemKind::Broken) {
                LOG_WARNING("MahjongGame: the saved match is not used: {}", loaded.error().detail);
            }
            return false;
        }
        const Vector<MatchLogEvent>& events = *loaded;
        Match scratch;  // the replay is checked here, and a finished match is not offered, before the session is touched
        if (const ReplayStatus replayed = ReplayMatchLog(events, scratch); !replayed) {
            LOG_WARNING("MahjongGame: the saved match is not used: event {} does not replay ({})", replayed.error().index, EnumUtils<ReplayProblem>::ToString(replayed.error().problem));
            return false;
        }
        if (scratch.GetPhase() == MatchPhase::Finished) {
            return false;
        }
        ApplyLanguage();
        ApplyTheme();
        _recorder.SetRecording(true);  // the match goes on being saved
        // Not uploaded: the replay below goes through the whole chain and would record the match again under a new id, and the part
        // played before cannot be rejoined (the match id is not in the save). The next `BeginMatch` records again.
        _upload.SetRecording(false);
        const MatchLogEvent& start = events.front();
        if (const ReplayStatus resumed = _session.ResumeMatch(events, start.seats, start.levels); !resumed) {
            LOG_WARNING("MahjongGame: the saved match is not used: event {} was refused ({})", resumed.error().index, EnumUtils<ReplayProblem>::ToString(resumed.error().problem));
            return false;
        }
        _savedCounter = _recorder.Counter();  // the slot already holds exactly this
        // The panel shows the resumed match's own choices when it opens again (the prefs may be newer than the match)
        _seats = start.seats;
        _levels = start.levels;
        if (start.settings.handsPerMatch == kFullMatchHands || start.settings.handsPerMatch == kShortMatchHands) {
            _settings.handsPerMatch = start.settings.handsPerMatch;
        }
        return true;
    }

    MatchStatus MahjongGame::StartFixedMatch(uint32_t seed, const FixedStart& state) {
        ApplyLanguage();
        _recorder.SetRecording(true);
        _upload.SetRecording(false);
        const MatchStatus started = _session.StartMatch(_settings, seed, _seats, _levels, state);
        if (started.has_value()) {
            CloseSetup();
            CloseRules();
            CloseReview();
        }
        return started;
    }

    std::expected<void, ReplayError> MahjongGame::StartFromLog(const Vector<MatchLogEvent>& events) {
        if (events.empty()) {
            return std::unexpected(ReplayError{0, ReplayProblem::NoStart});
        }
        ApplyLanguage();
        const bool wasRecorded = _recorder.IsRecording();
        const bool wasUploaded = _upload.IsRecording();
        _recorder.SetRecording(true);
        _upload.SetRecording(false);
        const MatchLogEvent& start = events.front();
        if (std::expected<void, ReplayError> resumed = _session.ResumeMatch(events, start.seats, start.levels); !resumed) {
            _recorder.SetRecording(wasRecorded);
            _upload.SetRecording(wasUploaded);
            return resumed;
        }
        _seats = start.seats;
        _levels = start.levels;
        CloseSetup();
        CloseRules();
        CloseReview();
        return {};
    }

    void MahjongGame::FlushSave() {
        FollowOnlineSession();  // also with saving off: `StoredOnline()` follows the client
        if (!_store.Open(SaveDirectory())) {
            return;
        }
        // The match of a room is no match of this machine: the slot keeps the local one for `Continue`
        if (const uint64_t counter = _recorder.Counter(); !_onlineTable && counter != _savedCounter) {
            _savedCounter = counter;
            if (_recorder.IsRecording()) {  // a match dealt behind the panel is not kept, and must not touch the slot
                if (_recorder.Finished()) {
                    _store.ClearMatch();
                } else {
                    _store.SaveMatch(_recorder.Events());
                }
            }
        }
        const int hands = _settings.handsPerMatch;
        const bool handsAreAChoice = hands == kFullMatchHands || hands == kShortMatchHands;
        const MahjongPrefsSave prefs = MakePrefs(_language.ToStringView(), HintsOn(), _seats, handsAreAChoice ? hands : _savedPrefs.hands, _levels, _animationSpeed, CoachOn(), _theme.ToStringView());
        if (!(prefs == _savedPrefs)) {
            _savedPrefs = prefs;
            _store.SavePrefs(prefs);
        }
        if (_onlineDirty) {
            _onlineDirty = false;  // a failed write is one warning and is not retried until something changes
            if (_storedOnline.name.empty() && !_storedOnline.session.IsValid()) {
                _store.ClearOnline();
            } else {
                _store.SaveOnline(MakeOnlineSave(_storedOnline.name, _storedOnline.session));
            }
        }
    }

}  // namespace BECore::Mahjong
