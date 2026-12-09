#pragma once

#include <Events/SubscriptionHolder.h>
#include <Games/IGame.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MahjongGameControl.h>
#include <Mahjong/MatchLogWriter.h>
#include <Mahjong/MatchUpload.h>
#include <Mahjong/Online/OnlineClient.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Online/OnlineRatingQuery.h>
#include <Mahjong/PracticeTable.h>
#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HandReview.h>
#include <Mahjong/Table/SoundLevel.h>
#include <Mahjong/Table/StatsText.h>
#include <Mahjong/TutorialTable.h>
#include <Mahjong/UploadPrefs.h>

namespace BECore::Mahjong {

    /// The language the game speaks until `SetLanguage` says otherwise (the default language of `config/UIStrings.xml`).
    inline constexpr StringView kDefaultLanguage = "en";

    /**
     * @brief The `IGame` of mahjong: it owns the `Match` and the `TableSession` over it, which every front end drives.
     *
     * Components reach it through `GetActive()` and change the match only through `GetSession()`. The seed of a match is chosen here
     * (`std::random_device`), never in the rules, which only see it: `StartMatch(seed)` is the seam of a test and of the control API.
     * A match begun through the session is logged, and saved when a person begins it (`StartMatch`; the match `Start()` deals behind
     * `Setup` is not, so it cannot overwrite the saved one); **one started through the non-const `GetMatch()` / `GetLocalMatch()` is
     * neither**. `GetSettings()`, `GetSeats()`, `GetLevels()`, the language, the theme, the hints mode and the animation speed are kept across
     * `Reset()` and `StartMatch`. Contracts of each part: `src/Mahjong/CLAUDE.md`.
     */
    class MahjongGame : public IGame, public SubscriptionHolder {
        BE_CLASS(MahjongGame)
    public:
        MahjongGame();
        ~MahjongGame() override;

        PoolString GetName() const override;
        PoolString GetSceneName() const override;

        /// The adapter of the control API (`MahjongGameControl.h`).
        IControllableGame* AsControllable() override;

#if BE_WITH_EDITOR
        /// The cheat commands and the debug panel of the editor (`Editor/CLAUDE.md`).
        void RegisterEditorTools(GameEditorTools& tools) override;
        /// The events of the local match as the save keeps them (`MatchRecorder::Events`): empty for a match that is not recorded.
        const Vector<MatchLogEvent>& GetRecordedEvents() const {
            return _recorder.Events();
        }
#endif

        /// Applies the saved choices of `Setup` and opens Home over a match: the saved one when it replays (`CanContinue()`), else a
        /// random one that is not saved (`Play` of Home and the form's `Start` begin the one that is). Writes no save. From here to `Stop()` entering the
        /// background syncs the saves as `Stop()` does.
        void Start() override;
        /// Closes the online panel, ends the save on entering the background and gives up the match being recorded for upload (an
        /// `Abandoned` piece), unless the save holds that match: then it stays open for `Continue` to go on under the same id
        /// (`ResumeUpload`; an `Abandoned` piece after the last one would make the continuation a refused piece). Before that syncs what
        /// only the live slots hold or no slot does: the local match, in a room too, and the choices of `Setup`; writes the online slot
        /// when it changed.
        void Stop() override;
        void Reset() override;

        /// The save of a frame: the match in progress (not while a room's table is up), the progress of the tutorial, the choices of `Setup`
        /// and the online slot, each when it differs from what was written last. A move and a changed choice do not wait for the disk: a crash or a kill keeps them,
        /// a power loss may not. The first save of a match, the end of a hand and the online slot are synced. Cheap when nothing changed,
        /// so a frame hook can call it (one write for a burst of computer steps). `src/Mahjong/Save/CLAUDE.md`.
        void FlushSave();

        /// Whether `Start()` put a saved match on the table behind Home. Cleared by `ContinueMatch()`, any new match and the panel closing.
        bool CanContinue() const {
            return _canContinue;
        }
        /// Closes Home or `Setup` (and the rules) and plays the saved match on. Ignored, false, when `CanContinue()` is not true.
        bool ContinueMatch();

        /// Whether what the game saves is there at the next visit: false with saving off for any reason (no folder, a browser that does
        /// not remember). Read at `Start()`.
        [[nodiscard]] bool SavesAreRemembered() const;

        /// The match the table shows: the display copy of the room's table while `IsOnlineTable()`, else the position of the practice while
        /// `IsPracticeOpen()`, else the hand of the tutorial while `IsTutorialOpen()`, else the local one.
        Match& GetMatch() {
            if (_onlineTable) {
                return _displayMatch;
            }
            if (_practice.IsOpen()) {
                return _practice.GetMatch();
            }
            return _tutorial.IsOpen() ? _tutorial.GetMatch() : _match;
        }
        const Match& GetMatch() const {
            if (_onlineTable) {
                return _displayMatch;
            }
            if (_practice.IsOpen()) {
                return _practice.GetMatch();
            }
            return _tutorial.IsOpen() ? _tutorial.GetMatch() : _match;
        }

        /// The session over the match the table shows. In a room and in the practice it is a display session (remote mode: nothing is
        /// played through it, `Game/TableSession.h`). The tutorial's plays, but the person acts only through its `TutorialTable`.
        TableSession& GetSession() {
            if (_onlineTable) {
                return _displaySession;
            }
            if (_practice.IsOpen()) {
                return _practice.GetSession();
            }
            return _tutorial.IsOpen() ? _tutorial.GetSession() : _session;
        }
        const TableSession& GetSession() const {
            if (_onlineTable) {
                return _displaySession;
            }
            if (_practice.IsOpen()) {
                return _practice.GetSession();
            }
            return _tutorial.IsOpen() ? _tutorial.GetSession() : _session;
        }

        /// This machine's own match and session, whatever the table shows: what the save, the match log, the upload and the control API see.
        Match& GetLocalMatch() {
            return _match;
        }
        const Match& GetLocalMatch() const {
            return _match;
        }
        TableSession& GetLocalSession() {
            return _session;
        }
        const TableSession& GetLocalSession() const {
            return _session;
        }

        /// Whether the table shows a room's game (a table in the `Game` stage, or frozen in `Reconnecting`). It is the state of the last
        /// `SyncOnlineTable()`, so it moves at one place of the frame. While it holds the control API answers `no_active_model`; when it
        /// ends Home opens over the local game as it was.
        bool IsOnlineTable() const {
            return _onlineTable;
        }
        /// Brings the display pair up to date with the client (`Online/OnlineMirror.h`); called right after `GetOnline().Update()`, works
        /// only when `OnlineClient::Version()` moved.
        void SyncOnlineTable();
        /// Whether a room's table has just ended with a word of the client to say: the online panel is open and shows it. True once.
        bool TakeRoomEndNotice() {
            const bool due = _roomEndNotice;
            _roomEndNotice = false;
            return due;
        }

        /// The writer of the match log (`MatchLogWriter.h`); `FilePath()` is the file of the current (or last) match.
        const MatchLogWriter& GetMatchLog() const {
            return _log;
        }

        /// The recorder of the match for the tester upload (`MatchUpload.h`). Off until a sink and a consent of `Granted` are given: with
        /// the defaults nothing is buffered or sent. The match `Continue` offers goes on in it under its saved id (`ResumeUpload`).
        MatchUploader& GetUpload() {
            return _upload;
        }
        const MatchUploader& GetUpload() const {
            return _upload;
        }

        /// Takes the match `Continue` resumed on in the upload, under the id its save holds, when the uploader is armed (a sink, the consent
        /// `Granted`) and the table still is that match: the pieces already cut are cut again from the saved events and sent again
        /// (`MatchUploader::ResumeMatch`). The saved id is kept from `Start()` until this has been tried, whatever the result: a try that
        /// fails (the tester said no or was not asked) forgets it and the next save of the match writes none, so that match is never
        /// sent. `Start()` tries when a sink is already set; the scene's component, which arms the uploader a frame later, calls it
        /// right after the consent is applied. True when the upload took the match on.
        bool ResumeUpload();

        /// The tester's choice about sending the matches (`UploadPrefs.h`): a plain member; the game itself does nothing with it.
        UploadPrefs& GetUploadPrefs() {
            return _uploadPrefs;
        }
        const UploadPrefs& GetUploadPrefs() const {
            return _uploadPrefs;
        }

        /// The settings of the next match; a match in progress keeps the ones it was started with.
        const MahjongSettings& GetSettings() const {
            return _settings;
        }
        void SetSettings(const MahjongSettings& settings) {
            _settings = settings;
        }

        /// The player's own choice of the rules: the name of a shipped preset (the classic until chosen), saved with the other choices.
        /// `GetSettings()` may differ: a control `reset` with `rules` sets them and is no choice.
        [[nodiscard]] StringView GetChosenRules() const {
            return _chosenRules.Empty() ? kClassicRulesName : _chosenRules.ToStringView();
        }
        /// Makes the shipped preset of that name the choice and puts it into the settings of the next match (`ApplyPreset`). False, and
        /// nothing changes, for a name no shipped preset has.
        bool ChooseRules(StringView name);

        /// Who plays each seat in the next match.
        const SeatSetup& GetSeats() const {
            return _seats;
        }
        void SetSeats(const SeatSetup& seats) {
            _seats = seats;
        }

        /// The level of each seat in the next match (`kDefaultLevel`). All four are kept, also those of person seats, so a seat that turns
        /// computer again keeps its level.
        const SeatLevels& GetLevels() const {
            return _levels;
        }
        void SetLevels(const SeatLevels& levels) {
            _levels = levels;
        }
        /// All four seats at `level`.
        void SetLevel(ComputerLevel level) {
            _levels = UniformLevels(level);
        }

        /// Begins a match through the session with `GetSettings()`, `GetSeats()`, `GetLevels()` and `seed` (one seed is one match). Nothing
        /// changes for settings that are not playable (`BadSettings`). A match that began closes the setup panel.
        MatchStatus StartMatch(uint32_t seed);

        /// `StartMatch` with a seed from `std::random_device`; a refusal is logged and returned.
        MatchStatus StartRandomMatch();

        /// `StartMatch` from a position (`Match::Start(settings, seed, state)`): the first hand is the fixed deal of `state`. The match is
        /// saved like any a person begins, and **never uploaded**: a built position is nobody's game. A refusal (`BadSettings`, `BadDeal`)
        /// records nothing and changes neither the match nor the choices. The control API's `set_state`.
        MatchStatus StartFixedMatch(uint32_t seed, const FixedStart& state);

        /// Puts the table where `events` (a match log from its `Start`) leave it (`TableSession::ResumeMatch`): the seats and levels of
        /// the first `Start` become the next match's, the setup and the rules close. Saved like any match a person begins, **never
        /// uploaded**, and the log echoes into the match log file and the save. A log that does not replay is refused with the session's
        /// `ReplayError`, records nothing and changes neither the match nor the choices. The control API's `set_state`.
        std::expected<void, ReplayError> StartFromLog(const Vector<MatchLogEvent>& events);

        /// Whether the root menu is up: its page Home (`IsHomeOpen()`) or the form `Setup` (`OpenSetup()`). Every new match and every
        /// control action close it. While it is open the table is not played, and every guard "not under `Setup`" holds for Home too.
        bool IsSetupOpen() const {
            return _setupOpen;
        }
        /// Whether the root menu shows its page Home, not the form `Setup`; of use while `IsSetupOpen()`.
        bool IsHomeOpen() const {
            return _homeOpen;
        }
        /// Whether a page lies over Home (Options, the rules, the statistics, Online, the practice, a tutorial), so that Home's buttons cannot
        /// be pressed and an action event of one is out of date.
        bool IsHomeCovered() const {
            return IsOptionsOpen() || IsRulesOpen() || IsStatsOpen() || IsOnlineOpen() || IsPracticeOpen() || IsTutorialOpen();
        }
        /// Opens the form `Setup` (the root menu's second page), over Home or alone.
        void OpenSetup() {
            _setupOpen = true;
            _homeOpen = false;
            _statsOpen = false;
            _practice.Close();
            _tutorial.Close();
        }
        /// Opens Home and ends the practice and the tutorial as `OpenSetup()` does. Leaves `CanContinue()`, `NothingToLose()` and `Options`
        /// alone, so the offer of `Continue` survives a visit to the form and back.
        BE_FUNCTION void OpenHome() {
            _setupOpen = true;
            _homeOpen = true;
            _statsOpen = false;
            _practice.Close();
            _tutorial.Close();
        }
        /// Closes the whole root menu, Home too.
        BE_FUNCTION void CloseSetup() {
            _practice.Close();
            _tutorial.Close();
            _tutorialOfferDue = false;
            _setupOpen = false;
            _homeOpen = false;
            _optionsOpen = false;
            _statsOpen = false;
            _canContinue = false;  // whoever closes the panel has moved on from the offer
            _dealtUnseen = false;  // and sees the table, which can be played from here
        }

        /// Whether leaving the app from Home or `Setup` loses nothing: no room's table, and the local match is not in a hand or is still the one
        /// `Start()` dealt behind a menu that has not been closed since. The system Back is not taken on such a menu, so it quits;
        /// Escape closes the menu as on any other.
        [[nodiscard]] bool NothingToLose() const {
            return !_onlineTable && (_dealtUnseen || _match.GetPhase() != MatchPhase::InHand);
        }

        /// Whether the page `Options` is open over the table. `CloseSetup()` closes it too.
        bool IsOptionsOpen() const {
            return _optionsOpen;
        }
        void OpenOptions() {
            _optionsOpen = true;
        }
        BE_FUNCTION void CloseOptions() {
            _optionsOpen = false;
        }

        /// Whether the rules screen (`Table/RulesText.h`) is open. A new match, every control action, a room's table coming up and a room's end
        /// that shows its word on the online panel close it.
        bool IsRulesOpen() const {
            return _rulesOpen;
        }
        void OpenRules() {
            _rulesOpen = true;
        }
        BE_FUNCTION void CloseRules() {
            _rulesOpen = false;
        }

        /// Whether the review of the hand just played can be opened: the table is a hand over on this machine and no tutorial's, and its match
        /// is recorded (the review is replayed from the recorder's events; a match dealt behind `Setup` is not recorded).
        bool CanReview() const;
        /// `CanReview()` and a person acted in the hand: what the button `Review` under the score table shows for (a watched match has none).
        bool ReviewOffered() const;
        /// Builds the review of the hand over once and keeps it until `CloseReview()`. Changes nothing, and warns once, when `CanReview()` is
        /// false, the hand holds no decision of a person or the events do not replay. Opening does not touch the match.
        void OpenReview();
        BE_FUNCTION void CloseReview() {
            _review.reset();
        }
        bool IsReviewOpen() const {
            return _review.has_value();
        }
        /// The kept review, `nullptr` while none is open.
        const HandReview* GetReview() const {
            return _review ? &*_review : nullptr;
        }
        /// How many reviews `OpenReview()` has built. A new review lives where the last one did, so this is what tells a screen that it
        /// shows an old one.
        uint64_t ReviewsBuilt() const {
            return _reviewsBuilt;
        }

        /// Whether the online panel (`Online/OnlineScreens.h`) is open over the menu. `CloseSetup()` does not close it, so closing the panel
        /// gives the player Home (or the form) and its `Continue` offer back; `Start()` and `Stop()` close it.
        bool IsOnlineOpen() const {
            return _onlineOpen;
        }
        void OpenOnline() {
            _onlineOpen = true;
        }
        void CloseOnline() {
            _onlineOpen = false;
        }

        /// Whether the screen `Statistics` (`Table/StatsText.h`) is open over the table. `OpenSetup()` and `CloseSetup()` close it, so every
        /// new match, `Continue`, accepted control action and room's table do, and so do `OpenTutorial`, `Start()` and `Stop()`.
        [[nodiscard]] bool IsStatsOpen() const {
            return _statsOpen;
        }
        /// Opens it on its first page, on the online numbers at a room's table and else on the device's, and closes `Options`, the rules
        /// and the review. False, and nothing changes, under the form `Setup` (Home allows it) or the online panel and in the practice or
        /// the tutorial.
        bool OpenStats();
        void CloseStats() {
            _statsOpen = false;
        }
        /// What the screen is turned to, of use while `IsStatsOpen()`.
        [[nodiscard]] StatsScreen& GetStatsScreen() {
            return _statsScreen;
        }
        [[nodiscard]] const StatsScreen& GetStatsScreen() const {
            return _statsScreen;
        }

        /// Whether a modal panel covers the table: no click is taken, no computer steps, no hint is shown.
        bool IsTablePaused() const {
            return _setupOpen || _optionsOpen || _statsOpen || _rulesOpen || IsReviewOpen() || _onlineOpen;
        }

        /// Whether the practice ("what do you discard?", `PracticeTable.h`) may be opened: no room's table and no tutorial, the form
        /// `Setup` (Home allows it), the screen `Statistics` and the online panel closed.
        [[nodiscard]] bool CanPractice() const;
        /// Puts a practice position on the table, from dealt positions of a seed from `std::random_device`, and closes `Options`, the rules
        /// and the review. False, and nothing changes, when `CanPractice()` is not true or a practice is open. From Home it closes Home.
        /// `OpenSetup()`, `OpenHome()` and `CloseSetup()` end it, so every new match, `Continue`, accepted control action and room's table do.
        bool OpenPractice();
        /// `OpenPractice()` with the seed given: the seam of a test.
        bool OpenPractice(uint32_t seed);
        /// The table shows the local game again, as it was; Home is up again when the practice was opened from it.
        void ClosePractice();
        [[nodiscard]] bool IsPracticeOpen() const;
        /// The position on show, its answer and the score; of use while `IsPracticeOpen()`.
        [[nodiscard]] const PracticeSession& GetPractice() const;
        /// The one answer to the position on show: the discard of `tile` (`PracticeTable::Answer`).
        bool AnswerPractice(Tile tile);
        /// The next position, after an answer.
        bool NextPractice();
        /// Whether there were match logs to take positions from when the practice was opened.
        [[nodiscard]] bool PracticeHasLogs() const;
        /// `PracticeTable::SetFromLogs`.
        bool SetPracticeFromLogs(bool fromLogs);
        [[nodiscard]] bool PracticeFromLogs() const;

        /// Puts the hand of `script` on the tutorial's table (`TutorialTable.h`), again from its deal when one is open, and closes the root menu,
        /// `Options`, the rules, the review, the practice and the online panel; `CanContinue()` and `NothingToLose()` keep what they know.
        /// False, and nothing changes, in a room and for a position the match refuses. `OpenSetup()` and `CloseSetup()` end it, so every new
        /// match, `Continue`, accepted control action and room's table do, and so do `Start()` and `Stop()`.
        bool OpenTutorial(const TutorialScript& script);
        /// Ends an open tutorial and opens Home over the local game as it was; nothing with none open.
        void EndTutorial();
        [[nodiscard]] bool IsTutorialOpen() const {
            return _tutorial.IsOpen();
        }
        /// The table of the tutorial, of use while `IsTutorialOpen()`: what holds it, filters and performs the person's action and brings it
        /// to a mark. It is opened and closed through the game only.
        [[nodiscard]] TutorialTable& GetTutorialTable() {
            return _tutorial;
        }
        [[nodiscard]] const TutorialTable& GetTutorialTable() const {
            return _tutorial;
        }
        /// What the player has done in the tutorials: a runner over the shipped steps borrows it. `Start()` reads it from its save slot,
        /// `FlushSave()` writes it when it moved.
        [[nodiscard]] TutorialProgress& GetTutorialProgress() {
            return _tutorialProgress;
        }
        /// Whether the guided hand is to be offered over the Home that `Start()` opened: only with saves that are remembered (else the
        /// offer would return at every visit), until the offer is answered or the guided hand begun, and never once the root menu closed. It is made over Home only, not over the form.
        [[nodiscard]] bool IsTutorialOfferDue() const;

        /// The numbers of the matches of one person against computers on this machine and, apart from them, of online matches as this
        /// device's seat saw them (`Save/PlayerStats.h`; what counts: `src/Mahjong/CLAUDE.md`, "Statistics"). `Start()` reads them from
        /// their slot, `FlushSave()` writes them when they moved.
        [[nodiscard]] const MahjongStatsSave& GetStats() const {
            return _stats;
        }
        /// Moves with every change of `GetStats()`.
        [[nodiscard]] uint64_t StatsVersion() const {
            return _statsVersion;
        }
        /// Erases the numbers and the recent matches, local and online; the match in progress goes on being counted.
        void ResetStats();
        /// The match in progress is counted no further, neither a later hand nor its end; the counted hands stay. Whatever changes the
        /// match from outside the table (the control API, a cheat) calls it before it acts.
        void ExcludeMatchFromStats() {
            _statsId.clear();
        }
        /// What the date (`YYYY-MM-DD`) of a counted hand or match is read from, the local date until set: the seam of a test.
        void SetStatsDate(MoveOnlyFunction<String()> date) {
            _statsDate = eastl::move(date);
        }

        /// The client of the online play, made on first use. It lives as long as the game, so the screens and the table of a room read the
        /// same one.
        OnlineClient& GetOnline();
        const OnlineClient* FindOnline() const {
            return _online.get();
        }
        /// The seam for a test transport. False, and nothing changes, once the client exists.
        bool SetOnlineSettings(RoomClientSettings settings);
        /// The seam for a test's page of tickets (`OnlineClient`). False, and nothing changes, once the client exists.
        bool SetOnlineTickets(UniquePtr<IOnlineTickets> tickets);
        /// The question of the signed-in player's rating, for the page `Rating` of `Statistics`, made on first use. The screen's component
        /// asks, updates and drops it.
        OnlineRatingQuery& GetRatingQuery();
        OnlineRatingQuery* FindRatingQuery() {
            return _ratingQuery.get();
        }
        /// The seam for the transport and the page of tickets of that question in a test. False, and nothing changes, once it exists.
        bool SetRatingQuerySource(RoomClientSettings settings, UniquePtr<IOnlineTickets> tickets);
        /// The time `GetOnline().Update()` reads, for a test; kept until the client exists, then handed to it. Never refused.
        void SetOnlineClock(OnlineClock clock);

        /// The name the player chose (empty: none), the turn limit they pick for a room they host and the session to offer `Return` for
        /// (`IsValid()` false: none), the one of the `online` slot until the client's own moves, then the client's. **The token is a
        /// secret**: it is read here to be handed to `OnlineClient::Resume` and nowhere else.
        const OnlineValues& StoredOnline() const {
            return _storedOnline;
        }
        /// Remembers the player's name; saved by `FlushSave()` when it differs.
        void SetOnlineName(StringView name);
        /// Remembers the `Host` form's pick, one of `kTurnLimitChoices` (another value changes nothing); saved the same way.
        void SetOnlineTurnLimit(int seconds);

        /// The language of the words, an id of `config/UIStrings.xml`.
        PoolString GetLanguage() const {
            return _language;
        }
        /// Picks the language and applies it to the string table. False, and nothing changes, for a language the table does not have.
        bool SetLanguage(PoolString language);

        /// The colour theme, an id of `config/UIThemes.xml` (`kDefaultTheme` until chosen). A choice of this machine, no rule: the control API reads it, never sets it.
        PoolString GetTheme() const {
            return _theme;
        }
        /// Picks the theme and applies it to the table of themes. False, and nothing changes, for a theme the table does not have.
        bool SetTheme(PoolString theme);

        /// The player's own choice of hints (`Table/Coach.h`), no rule: the control API does not know it. A change drops the note and the
        /// tally of the coach (`GetCoach()` is enabled exactly while the mode is Coach).
        HintsMode GetHintsMode() const {
            return _hintsMode;
        }
        void SetHintsMode(HintsMode mode);
        /// Hints and Coach (every hint rule is the same in both).
        bool HintsOn() const {
            return _hintsMode != HintsMode::Off;
        }
        /// Hints or Off, as `SetHintsMode`.
        void SetHintsOn(bool on) {
            SetHintsMode(on ? HintsMode::Hints : HintsMode::Off);
        }
        bool CoachOn() const {
            return _hintsMode == HintsMode::Coach;
        }
        /// The mode at the table on screen: the player's choice; `Off` in the practice, in the tutorial and in a room whose host did not allow hints
        /// (`OnlineTable::hintsAllowed`). What decides whether a hint is on screen asks `HintsActive()` / `CoachActive()`, not the three above.
        HintsMode EffectiveHintsMode() const {
            if (_practice.IsOpen() || _tutorial.IsOpen()) {
                return HintsMode::Off;  // the practice asks a question and the tutorial's step says what to do
            }
            return _onlineTable && !_online->Table().hintsAllowed ? HintsMode::Off : _hintsMode;
        }
        bool HintsActive() const {
            return EffectiveHintsMode() != HintsMode::Off;
        }
        bool CoachActive() const {
            return EffectiveHintsMode() == HintsMode::Coach;
        }
        /// The coach's ledger for the table on screen: the local game's, or, while `IsOnlineTable()`, the room's own (fed by
        /// `MahjongTableComponent`); the two never mix. The room's starts afresh when a table starts or ends or the room's setting changes.
        const CoachLedger& GetCoach() const {
            return _onlineTable ? _roomCoach : _coach;
        }
        CoachLedger& GetCoach() {
            return _onlineTable ? _roomCoach : _coach;
        }
        /// The keys of the ledger of `GetCoach()` for the hand on screen. In a room the display session's `StartCount()` moves with every
        /// hand, so the match is a count of the room's tables and the hand adds that start count.
        MoveContext CoachContext() const;

        /// The view of @p viewer on the table on screen, the one thing every hint, the keeps-waiting bars and the coach's `before` are
        /// worked out from: `MakeTableView` of the displayed hand. A display hand lists no action, so in a room (stage `Game`) `legal` is
        /// the server's hand actions. Whether the viewer is the one to act is not asked here (`MahjongTableComponent` gates its buttons on
        /// that); a caller that offers something to the person checks it itself.
        [[nodiscard]] TableView ViewerTableView(Seat viewer) const;

        /// The pace of the table (`Table/AnimationSpeed.h`), saved with the other choices. No rule: the control API neither knows it nor
        /// waits for it.
        AnimationSpeed GetAnimationSpeed() const {
            return _animationSpeed;
        }
        void SetAnimationSpeed(AnimationSpeed speed) {
            _animationSpeed = speed;
        }

        /// How loud the game is (`Table/SoundLevel.h`), saved with the other choices; `MahjongSoundComponent` applies it.
        SoundLevel GetSoundLevel() const {
            return _soundLevel;
        }
        void SetSoundLevel(SoundLevel level) {
            _soundLevel = level;
        }

        /// The active game, or nullptr when no game is active or the active game is not Mahjong.
        static MahjongGame* GetActive();

    private:
        /// The statistics' place in the log chain of the local session, between the recorder and the upload: no other session reaches it.
        class StatsSink final : public IMatchLogSink {
        public:
            explicit StatsSink(MahjongGame& game) : _game(game) {}
            void OnEvent(const MatchLogEvent& event) override;

        private:
            MahjongGame& _game;
        };

        /// An empty table, or one without the language, is left alone.
        void ApplyLanguage() const;
        /// An empty table, or one without the theme, is left alone.
        void ApplyTheme() const;

        /// `StartMatch` with `record`: whether the match is kept for the save.
        MatchStatus BeginMatch(uint32_t seed, bool record);
        MatchStatus BeginRandomMatch(bool record);
        /// None while the storage is not remembered: nothing is saved or offered.
        const Path& SaveDirectory() const;
        void ApplySavedPrefs();
        void ApplySavedOnline();
        /// The progress becomes what the slot holds, empty with none or a broken one.
        void ApplySavedTutorial();
        void WriteTutorialSave();
        /// The statistics become what the slot holds, empty with none or a broken one.
        void ApplySavedStats();
        void WriteStatsSave();
        /// The resumed match goes on being counted under the id its save holds, a hand that is over already included.
        void ResumeStats(const String& statsId);
        /// An event of the local session: a start ends the counting, a finished hand and an end are counted while the match has an id.
        void FollowStats(const MatchLogEvent& event);
        void CountStatsHand();
        void CountStatsMatch();
        /// The finished hand on the room's table, and the match once it is `match_over`, go into the online numbers, each once.
        void CountOnlineStats();
        /// The first person of the local session, the only one of a match that counts; `kNoSeat` with none.
        [[nodiscard]] Seat StatsPerson() const;
        [[nodiscard]] String StatsDate();
        /// Marks the slot to be written.
        void FollowOnlineSession();
        /// The panels over the table close; what is known of the menu under them (the offer of `Continue`, `NothingToLose()`) stays.
        void EnterOnlineTable();
        /// The room's ledger is enabled exactly while `CoachActive()`, dropped with @p restart.
        void SyncRoomCoach(bool restart);
        /// The display pair is forgotten; with @p openHome Home opens over the local game.
        void LeaveOnlineTable(bool openHome);
        /// False (one warning unless nothing is saved or it is finished) when the saved match cannot be put on the table.
        bool ResumeSavedMatch();
        /// The id the saved match was uploaded under, while it is not yet taken on: empty when none, or once a new match has begun.
        const String& PendingUploadId() const;
        /// The save when no frame may follow (the background, `Stop()`): what `FlushSave()` writes, the match and the choices synced.
        void SaveAtRest();
        void WriteSaves(bool atRest);
        void WriteMatchSave(bool atRest);

        Match _match;
        MahjongSettings _settings;
        PoolString _chosenRules;  // empty: the classic
        SeatSetup _seats = kDefaultSeatSetup;
        SeatLevels _levels = UniformLevels(kDefaultLevel);
        BE_REFLECT_FIELD BE_FIELD_ATTRS(readonly) bool _setupOpen = false;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(readonly) bool _homeOpen = false;  // with _setupOpen: the page is Home, not the form
        bool _practiceFromHome = false;                                    // the open practice came from Home, which ClosePractice gives back
        bool _rulesOpen = false;
        Optional<HandReview> _review;
        uint64_t _reviewsBuilt = 0;
        bool _optionsOpen = false;
        bool _onlineOpen = false;
        HintsMode _hintsMode = kDefaultHintsMode;
        AnimationSpeed _animationSpeed = kDefaultAnimationSpeed;
        SoundLevel _soundLevel = kDefaultSoundLevel;
        PoolString _language = PoolString::Intern(kDefaultLanguage);
        PoolString _theme = PoolString::Intern(kDefaultTheme);
        UploadPrefs _uploadPrefs;
        MatchLogWriter _log;          // before _session: the session reports to it, so it goes last
        MatchUploader _upload;        // forwards to _log
        StatsSink _statsSink{*this};  // forwards to _upload
        MatchRecorder _recorder;      // the session's sink; forwards to _statsSink
        MatchSaveStore _store;
        SaveStorageState _storage = SaveStorageState::NotApplicable;  // `MatchSaveStorage()` at the last `Start()`
        uint64_t _savedCounter = 0;                                   // the recorder's counter at the last write of the match
        uint64_t _checkpointCounter = 0;                              // the counter the synced match slot is up to date with
        uint64_t _checkpointStart = 0;                                // `StartCount()` of the match that slot holds, 0: none
        String _pendingUploadId;                                      // the valid id read from the resumed match's slot until `ResumeUpload()` has tried; stale once a new match begins
        uint64_t _resumedStart = 0;                                   // `StartCount()` of the match `_pendingUploadId` belongs to
        String _keptUploadId;                                         // the id the last successful write of the match carried, empty: none
        MahjongPrefsSave _savedPrefs;                                 // what the newest prefs slot holds (the defaults while there is none)
        MahjongPrefsSave _syncedPrefs;                                // what `settings`, the synced one, holds (the same)
        bool _liveSlotUnusable = false;                               // `settings-live` is there and broken or refused: the save at rest replaces `settings`, which deletes it
        bool _canContinue = false;
        bool _dealtUnseen = false;  // the table is the one `Start()` dealt, and `Setup` has not been closed over it
        RoomClientSettings _onlineSettings;
        UniquePtr<IOnlineTickets> _onlineTickets;  // until the client exists; empty: the page's
        OnlineClock _onlineClock;                  // until the client exists
        OnlineValues _storedOnline;
        uint32_t _seenSessionRevision = 0;  // of the client, when `_storedOnline.session` last took its session
        bool _onlineDirty = false;          // the name, the session or the turn limit moved since the slot was written
        TableSession _session{_match};      // after _match: it keeps a reference
        CoachLedger _coach;                 // after _session, which holds a pointer to it (the destructor lets it go)
        CoachLedger _roomCoach;             // the ledger of a room's table: nobody observes the display session, the table component feeds it
        uint64_t _roomTables = 0;           // the tables of a room shown so far: the match of the room's ledger
        MahjongGameControl _control{*this};
        UniquePtr<OnlineClient> _online;
        RoomClientSettings _ratingSettings;
        UniquePtr<IOnlineTickets> _ratingTickets;  // until the query exists; empty: the page's
        UniquePtr<OnlineRatingQuery> _ratingQuery;
        // The table of a room as a display copy (`Online/OnlineMirror.h`); the local pair above never sees it
        Match _displayMatch;
        TableSession _displaySession{_displayMatch};  // after _displayMatch: it keeps a reference
        MoveTracker _tracker;
        DisplayState _displayState;  // members, so a view keeps the capacity of the last
        TableKey _tableKey;
        static constexpr uint64_t kNotSynced = std::numeric_limits<uint64_t>::max();
        uint64_t _syncedClient = kNotSynced;  // `OnlineClient::Version()` of the last `SyncOnlineTable()`
        bool _onlineTable = false;
        uint32_t _noticeAtTable = 0;  // `OnlineClient::Notice().serial` when the table went live: a later one is a word for the player
        bool _roomEndNotice = false;
        PracticeTable _practice;  // the third pair; the local one never sees it either
        TutorialTable _tutorial;  // the fourth, unseen by the local one as well
        TutorialProgress _tutorialProgress;
        uint64_t _savedTutorialVersion = 0;  // the progress's version at the last write of its slot
        MahjongStatsSave _stats;
        String _statsId;  // the id under which the local match is counted, empty: it does not count
        uint64_t _statsVersion = 0;
        uint64_t _savedStatsVersion = 0;  // `_statsVersion` at the last write of the slot
        MoveOnlyFunction<String()> _statsDate;
        bool _statsOpen = false;
        StatsScreen _statsScreen;
        bool _tutorialOfferDue = false;
    };

}  // namespace BECore::Mahjong
