#include "MahjongGame.h"

#include <Apps/AppManager.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/LifecycleEvents.h>
#include <BECore/UI/UIThemes.h>
#include <Generated/MahjongGame.gen.hpp>
#include <Mahjong/BuildInfo.h>
#include <Mahjong/Platform.h>
#include <Mahjong/Rules/RulePresets.h>
#include <random>

namespace BECore::Mahjong {

    namespace {

        constexpr int kMatchIdWords = 4;  // 4 x 32 bits

        /// `MoveContext::personCount` of a room: this machine judges the moves of its own viewer only.
        constexpr int kPeopleJudgedInARoom = 1;

        /// A random id of 128 bits as 32 hex digits, from `std::random_device` alone: nothing of the seed, the time or the machine.
        String RandomMatchId() {
            std::random_device device;
            String id;
            for (int word = 0; word < kMatchIdWords; ++word) {
                id.append(Format("{:08x}", static_cast<uint32_t>(device())));
            }
            return id;
        }

        /// False, and one warning naming @p what, when the saved @p events do not replay on @p match.
        bool ReplaysSaved(const Vector<MatchLogEvent>& events, StringView what, Match& match) {
            const ReplayStatus replayed = ReplayMatchLog(events, match);
            if (!replayed) {
                LOG_WARNING("MahjongGame: {} is not used: event {} does not replay ({})", what, replayed.error().index, EnumUtils<ReplayProblem>::ToString(replayed.error().problem));
            }
            return replayed.has_value();
        }

        /// The choices of a loaded prefs slot; nothing when there is none, and nothing with one warning naming @p what when it cannot be used.
        Optional<PrefsValues> UsablePrefs(const std::expected<MahjongPrefsSave, SaveProblem>& loaded, StringView what) {
            if (!loaded) {
                if (loaded.error().kind == SaveProblemKind::Broken) {
                    LOG_WARNING("MahjongGame: {} are not used: {}", what, loaded.error().detail);
                }
                return std::nullopt;
            }
            std::expected<PrefsValues, String> values = ReadPrefs(*loaded);
            if (!values) {
                LOG_WARNING("MahjongGame: {} are not used: {}", what, values.error());
                return std::nullopt;
            }
            return std::move(*values);
        }

    }  // namespace

    MahjongGame::MahjongGame() : _store(CoreManager::GetFileSystem()) {
        _recorder.SetNext(&_statsSink);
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
        return MoveContext{
            .startCount = _roomTables,                                         // the ledger's match: which room table is shown
            .handsPlayed = _displayMatch.HandsPlayed(),                        // as the server tells it
            .historySize = static_cast<size_t>(_displaySession.StartCount()),  // no history here: moves with every hand, a replayed one too
            .personCount = kPeopleJudgedInARoom,
        };
    }

    TableView MahjongGame::ViewerTableView(Seat viewer) const {
        TableView view = MakeTableView(GetMatch().Hand(), viewer);
        if (_onlineTable && _online->Stage() == OnlineStage::Game) {
            ListHandActions(_online->Table(), view.legal);
        }
        return view;
    }

    MahjongGame* MahjongGame::GetActive() {
        auto* active = AppManager::GetInstance().GetActive();
        return active ? active->Cast<MahjongGame>() : nullptr;
    }

    PoolString MahjongGame::GetName() const {
        return "Mahjong"_intern;
    }

    PoolString MahjongGame::GetSceneName() const {
        return "MahjongScene"_intern;
    }

    IControllableApp* MahjongGame::AsControllable() {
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
        _tutorial.Close();  // before its progress is replaced
        ApplySavedTutorial();
        ApplySavedStats();  // before the match: a resumed one may have a hand to count
        CloseStats();
        CloseOnline();
        // The saved match is the table behind the panel; else a match is dealt at once so that the table is never empty, and it is not
        // recorded: only the match that the person begins may take the place of the saved one
        const bool resumed = ResumeSavedMatch();
        if (!resumed) {
            BeginRandomMatch(false);
        }
        OpenHome();
        _canContinue = resumed;
        _dealtUnseen = !resumed;                   // after the deal, whose start closes the panel and so clears it
        _tutorialOfferDue = SavesAreRemembered();  // likewise
        if (resumed && _upload.HasSink()) {
            ResumeUpload();  // an uploader armed before the start; the scene's component arms it a frame later and tries then
        }
        // Only now, with the slots read: an earlier flush would write the defaults over them
        UnsubscribeAll();
        Subscribe<LifecycleEvents::EnterBackgroundEvent, &MahjongGame::SaveAtRest>(this);
    }

    void MahjongGame::Stop() {
        UnsubscribeAll();
        CloseStats();
        CloseOnline();
        _tutorial.Close();
        SaveAtRest();
        // A match given up by the game closing tells the store so, but one the save holds goes on after `Continue` under the same id,
        // and an `Abandoned` piece would close it
        if (_upload.MatchId() != _keptUploadId) {
            _upload.Abandon();
        }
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
        return !_onlineTable && !_tutorial.IsOpen() && _recorder.IsRecording() && _session.GetPhase() == SessionPhase::HandOver;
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
            // One person against computers is counted, recorded or not: the match dealt behind the panel is played too
            if (_session.PersonCount() == 1) {
                _statsId = RandomMatchId();
            }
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
        const std::expected<MahjongPrefsSave, SaveProblem> synced = _store.LoadPrefs();
        _syncedPrefs = synced ? *synced : MahjongPrefsSave{};
        _savedPrefs = _syncedPrefs;  // what a slot holds, so nothing is written until a choice changes
        // A synced save deletes the live copy, so one that is there is the newer
        const std::expected<MahjongPrefsSave, SaveProblem> live = _store.LoadLivePrefs();
        Optional<PrefsValues> values = UsablePrefs(live, "the latest settings");
        const bool liveIsThere = live || live.error().kind == SaveProblemKind::Broken;
        _liveSlotUnusable = liveIsThere && !values;
        if (values) {
            _savedPrefs = *live;
        } else {
            values = UsablePrefs(synced, "the saved settings");
        }
        if (!values) {
            return;
        }
        SetLanguage(PoolString::Intern(StringView(values->language.c_str(), values->language.size())));  // a language the table lacks stays out
        SetTheme(PoolString::Intern(StringView(values->theme.c_str(), values->theme.size())));           // so does a theme
        SetHintsMode(values->hintsMode);
        _seats = values->seats;
        _levels = values->levels;
        _animationSpeed = values->speed;
        _soundLevel = values->sound;
        if (!ChooseRules(values->rules)) {
            LOG_WARNING("MahjongGame: the saved rules '{}' are no preset of this build: the classic is chosen", values->rules);
            ChooseRules(kClassicRulesName);
        }
        // After the rules, whose numbers the choice gets; the slot names it by those of rules that bring none
        _settings.handsPerMatch = MatchHandsOf(_settings.rules, values->handsPerMatch == kShortMatchHands ? MatchLength::Short : MatchLength::Full);
    }

    bool MahjongGame::ChooseRules(StringView name) {
        const RulePreset* preset = FindRulePreset(name);
        if (preset == nullptr) {
            return false;
        }
        ApplyPresetKeepingLength(_settings, *preset);
        _chosenRules = preset->name;
        return true;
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
        CountOnlineStats();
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

    void MahjongGame::LeaveOnlineTable(bool openHome) {
        _tableKey = TableKey{};
        _tracker.Reset();
        if (!_onlineTable) {
            return;
        }
        _onlineTable = false;
        SyncRoomCoach(true);
        if (openHome) {
            OpenHome();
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
            _online = MakeUnique<OnlineClient>(eastl::move(_onlineSettings), eastl::move(_onlineTickets));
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

    bool MahjongGame::SetOnlineTickets(UniquePtr<IOnlineTickets> tickets) {
        if (_online) {
            return false;
        }
        _onlineTickets = eastl::move(tickets);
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

    void MahjongGame::SetOnlineTurnLimit(int seconds) {
        if (IsTurnLimitChoice(seconds) && _storedOnline.turnLimitSeconds != seconds) {
            _storedOnline.turnLimitSeconds = seconds;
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
        _pendingUploadId.clear();
        String checkpointId;
        String statsId;
        const std::expected<Vector<MatchLogEvent>, SaveProblem> checkpoint = _store.LoadMatch(&checkpointId, &statsId);
        if (!checkpoint) {
            if (checkpoint.error().kind == SaveProblemKind::Broken) {
                LOG_WARNING("MahjongGame: the saved match is not used: {}", checkpoint.error().detail);
            }
            return false;
        }
        Match scratch;  // the replay is checked here, and a finished match is not offered, before the session is touched
        if (!ReplaysSaved(*checkpoint, "the saved match", scratch)) {
            return false;
        }
        const Vector<MatchLogEvent>* chosen = &*checkpoint;
        MatchPhase phase = scratch.GetPhase();
        // The live copy has the latest moves, but it was not synced: it is taken only when it goes on from the synced one and replays
        String liveId;
        String liveStatsId;
        const std::expected<Vector<MatchLogEvent>, SaveProblem> live = _store.LoadLiveMatch(&liveId, &liveStatsId);
        if (!live) {
            if (live.error().kind == SaveProblemKind::Broken) {
                LOG_WARNING("MahjongGame: the live copy of the saved match is not used: {}", live.error().detail);
            }
        } else if (Match latest; ContinuesSavedMatch(*checkpoint, *live) && ReplaysSaved(*live, "the live copy of the saved match", latest)) {
            chosen = &*live;
            phase = latest.GetPhase();
            checkpointId = std::move(liveId);  // the ids of the slot taken
            statsId = std::move(liveStatsId);
        }
        if (phase == MatchPhase::Finished) {
            return false;
        }
        const Vector<MatchLogEvent>& events = *chosen;
        ApplyLanguage();
        ApplyTheme();
        _recorder.SetRecording(true);  // the match goes on being saved
        // The replay below goes through the whole chain and would record the match again under a new id, so the uploader is off for it;
        // `ResumeUpload` takes the match on under the saved id once the consent is known. The next `BeginMatch` records again.
        _upload.SetRecording(false);
        const MatchLogEvent& start = events.front();
        if (const ReplayStatus resumed = _session.ResumeMatch(events, start.seats, start.levels); !resumed) {
            LOG_WARNING("MahjongGame: the saved match is not used: event {} was refused ({})", resumed.error().index, EnumUtils<ReplayProblem>::ToString(resumed.error().problem));
            return false;
        }
        ResumeStats(statsId);
        _savedCounter = _recorder.Counter();  // the slots already hold this, so only a change is written
        _resumedStart = _session.StartCount();
        if (IsValidMatchId(checkpointId)) {  // the file is the browser's storage: an id that is not one is none
            _pendingUploadId = checkpointId;
            _keptUploadId = checkpointId;  // what the slots hold until a write says otherwise
        } else {
            _keptUploadId.clear();
        }
        // The replay skips the passes an older log has after a settled window. No live copy could go on from such a checkpoint, so it does not
        // count as this match, and the first change writes it anew
        const bool held = ContinuesSavedMatch(*checkpoint, _recorder.Events());
        _checkpointStart = held ? _session.StartCount() : 0;
        _checkpointCounter = held && _recorder.Events().size() == checkpoint->size() ? _savedCounter : 0;
        // The panel shows the resumed match's own choices when it opens again (the prefs may be newer than the match)
        _seats = start.seats;
        _levels = start.levels;
        if (const Optional<MatchLength> length = MatchLengthOf(start.settings.rules, start.settings.handsPerMatch)) {
            _settings.handsPerMatch = MatchHandsOf(_settings.rules, *length);  // the settings stay under the player's own rules
        }
        return true;
    }

    MatchStatus MahjongGame::StartFixedMatch(uint32_t seed, const FixedStart& state) {
        ApplyLanguage();
        ApplyTheme();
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
        _recorder.SetRecording(true);
        _upload.SetRecording(false);
        const MatchLogEvent& start = events.front();
        if (std::expected<void, ReplayError> resumed = _session.ResumeMatch(events, start.seats, start.levels); !resumed) {
            return resumed;
        }
        ApplyLanguage();
        ApplyTheme();
        _seats = start.seats;
        _levels = start.levels;
        CloseSetup();
        CloseRules();
        CloseReview();
        return {};
    }

    const String& MahjongGame::PendingUploadId() const {
        static const String kNone;
        return _resumedStart == _session.StartCount() ? _pendingUploadId : kNone;
    }

    bool MahjongGame::ResumeUpload() {
        if (PendingUploadId().empty()) {
            return false;
        }
        const String id = std::move(_pendingUploadId);
        _pendingUploadId.clear();
        const bool resumedTable = !_onlineTable && _recorder.IsRecording() && !_recorder.Finished();
        if (resumedTable && _upload.ResumeMatch(id, _recorder.Events())) {
            return true;
        }
        if (resumedTable && _upload.Consent() == UploadConsent::Granted) {
            LOG_WARNING("MahjongGame: the saved match is not uploaded: the upload did not take it on");
        }
        // The match is not sent, so the slots must not keep an id that a later visit with a yes would take for the match's own: the next
        // flush writes the synced slot anew, without it
        _savedCounter = _checkpointCounter = 0;
        _checkpointStart = 0;
        return false;
    }

    void MahjongGame::FlushSave() {
        WriteSaves(false);
    }

    void MahjongGame::SaveAtRest() {
        WriteSaves(true);
    }

    void MahjongGame::WriteMatchSave(bool atRest) {
        // The match of a room is no match of this machine, so a frame leaves the slots alone meanwhile. The recorder holds the local match
        // only, which at rest is synced in a room too
        if (!atRest && _onlineTable) {
            return;
        }
        // At rest the synced slot is brought up to date, also when the live one already is
        const uint64_t counter = _recorder.Counter();
        if (counter == (atRest ? _checkpointCounter : _savedCounter)) {
            return;
        }
        if (!atRest) {
            _savedCounter = counter;  // a failed write is one warning, and a frame does not retry it until something changes
        }
        if (!_recorder.IsRecording()) {  // a match dealt behind the panel is not kept, and must not touch the slots
            return;
        }
        if (_recorder.Finished()) {
            _store.ClearMatch();
            _keptUploadId.clear();
            _checkpointStart = 0;
            _savedCounter = _checkpointCounter = counter;
            return;
        }
        const bool held = _checkpointStart == _session.StartCount();
        // The id of the match in the upload; a saved match not yet taken on (the component arms the uploader a frame after `Start()`)
        // keeps the one it was read with
        const String& uploadId = _upload.IsRecording() ? _upload.MatchId() : PendingUploadId();
        if (!atRest && held && _session.GetPhase() != SessionPhase::HandOver) {
            if (_store.SaveLiveMatch(_recorder.Events(), uploadId, _statsId)) {
                _keptUploadId = uploadId;
            }
        } else if (_store.SaveMatch(_recorder.Events(), uploadId, _statsId)) {
            _keptUploadId = uploadId;
            if (!held) {
                _store.ClearLiveMatch();  // an older live copy, of the same seed for one, must not go on from the new match
            }
            _checkpointStart = _session.StartCount();
            _savedCounter = _checkpointCounter = counter;
        }
    }

    void MahjongGame::WriteSaves(bool atRest) {
        FollowOnlineSession();  // also with saving off: `StoredOnline()` follows the client
        if (!_store.Open(SaveDirectory())) {
            return;
        }
        // Before the match: a kill between the two can then only play a counted hand, or offer a counted match, again
        WriteStatsSave();
        WriteMatchSave(atRest);
        WriteTutorialSave();
        const Optional<MatchLength> length = MatchLengthOf(_settings.rules, _settings.handsPerMatch);
        const int hands = length ? DefaultHandsOf(*length) : _savedPrefs.hands;
        const MahjongPrefsSave prefs = MakePrefs(_language.ToStringView(), HintsOn(), _seats, hands, _levels, _animationSpeed, CoachOn(), _theme.ToStringView(), GetChosenRules(), _soundLevel);
        if (!atRest) {
            if (!(prefs == _savedPrefs)) {
                _savedPrefs = prefs;
                _liveSlotUnusable = !_store.SaveLivePrefs(prefs) && _liveSlotUnusable;  // a written copy replaces the unusable one
            }
        } else if (_liveSlotUnusable || !(prefs == _syncedPrefs && prefs == _savedPrefs)) {  // the second: changed back with no frame between
            if (!(prefs == _savedPrefs)) {
                // A kill between the two writes keeps the live copy, which `ApplySavedPrefs` prefers: it must not be an older choice
                _store.SaveLivePrefs(prefs);
            }
            if (_store.SavePrefs(prefs)) {  // deletes the live copy, an unusable one too
                _savedPrefs = _syncedPrefs = prefs;
                _liveSlotUnusable = false;
            }
        }
        if (_onlineDirty) {
            _onlineDirty = false;  // a failed write is one warning and is not retried until something changes
            if (_storedOnline.name.empty() && !_storedOnline.session.IsValid() && _storedOnline.turnLimitSeconds == kDefaultTurnLimitSeconds) {
                _store.ClearOnline();
            } else {
                _store.SaveOnline(MakeOnlineSave(_storedOnline.name, _storedOnline.session, _storedOnline.turnLimitSeconds));
            }
        }
    }

}  // namespace BECore::Mahjong
