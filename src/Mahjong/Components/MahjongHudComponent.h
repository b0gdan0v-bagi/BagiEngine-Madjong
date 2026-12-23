#pragma once

#include <BECore/Scene/IComponent.h>
#include <BECore/Widgets/PanelAssets/PanelDataSources.h>
#include <Mahjong/Components/ScreenBackHandler.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Online/OnlineClient.h>
#include <Mahjong/Table/HudFacts.h>

namespace BECore {

    class UIStrings;

    namespace InputEvents {
        struct ActionEvent;
    }

    namespace SDLEvents {
        struct KeyDownEvent;
    }

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    struct HandReview;

    /**
     * @brief The words and numbers of the HUD, the home screen and the seat choice of a new game: the canvases `Hud`, `Home` and `Setup`
     *        (`config/nodes/MahjongHud.xml`, `MahjongHome.xml`, `MahjongSetup.xml`) show what this component publishes to `CoreManager::GetUIVars()` and emit the actions it answers. What each
     *        screen holds: `src/Mahjong/Components/CLAUDE.md`, "The HUD (`MahjongHudComponent`)".
     *
     * **Not answered here:** the close buttons `MahjongOptionsBack`, `MahjongRulesClose`, `MahjongReviewClose` and `MahjongSetupClose` call the
     * game from the scene's bindings (`config/MahjongBindings.xml`); Escape and Back close the same screens here (`TakeEscape`).
     *
     * **Variables** are set only when `TableSession::Version()`, the game or the version of `UIStrings` (the language) moved, in the current
     * language of the string table. Per screen position of the four seats (0 bottom; the seat there is the viewer's, `BottomSeat`) they are
     * the plate and panel words of `MakeCenterPanel`, and `lastMove`. They carry no tile a seat could not see (the last move is public: a
     * concealed kong names no tile).
     *
     * **Two elements are data:** `MoveLine` and `MatchOver` are shown and hidden by the state machines of `config/MahjongBindings.xml`.
     * The component only keeps the facts they read (`MakeHudFacts`, refreshed where its words are), registers them as the binding source
     * `hudFacts` for as long as it lives, and emits `HudFactsChangedEvent` in a draw in which they moved; it decides no visibility of these
     * two itself.
     *
     * **Home.** The root menu has two pages (`MahjongGame::IsHomeOpen()`): the component shows `Home` exactly while the menu is up on it, and
     * `HomeContinue` and `HomePlaySmall` while `CanContinue()` and `HomePlay` while not (one large primary button; `HomePlaySmall` is the small
     * twin of `HomePlay`, the same action). `MahjongPlay` begins a match at once with the game's seats, levels and hands and the chosen
     * rules (`ChooseRules` puts the preset into the settings; a refusal puts the old settings back and leaves Home up); it takes nothing of the
     * form's pending choices. `MahjongHomeSetup` opens the form. `MahjongContinue` is taken on both pages; every other action of the form is ignored
     * on Home, and `MahjongPlay` and `MahjongHomeSetup` while a page lies over Home or the form is up. `MahjongRules` from Home opens the rules
     * screen on the chosen preset (a preview, dropped as the form's is), `MahjongOptions` and `MahjongPractice` open their pages over it.
     *
     * **Setup.** The component shows and hides the modal `Setup` every frame after `MahjongGame::IsSetupOpen()` and not `IsHomeOpen()`. It changes the pending seats,
     * levels, hands and rules and their variables; `MahjongStart` gives them to the game (of the settings: `handsPerMatch` and what the preset says) and begins
     * a match from a random seed (`StartRandomMatch`); a start the game refuses leaves the panel open and everything as it was. A person's
     * seat keeps its pending level for when it turns computer again. `SetupClose` and Escape apply no pending choice and begin no match.
     * The pending rule preset is that of the saved match while `CanContinue()`, else that of the game's settings. The pending hands are a
     * full or a short match of it (`MatchHandsOf`), and `MahjongSetRules` keeps which of the two. It takes
     * the name of a shipped preset only; `MahjongStart` puts it into the settings (`ApplyPreset`) and, once the match began, makes it the
     * player's choice (`MahjongGame::ChooseRules`). `MahjongSetupRules` opens the rules screen over the panel on the pending preset. The cross and Escape go back to Home.
     * `MahjongContinue` is ignored while the panel is closed or `CanContinue()` is false. The language action is accepted only while
     * `Options` is open, and a language the table does not have is refused (the variable shows the language the game really has).
     *
     * **Practice.** `MahjongPractice` (the buttons `OptionsPractice`, hidden in a room, and `HomePractice`) is taken only while `Options` or Home
     * is up and `MahjongGame::CanPractice()`. While the practice is open `HudMenu` is hidden and `MahjongOptions` and `MahjongReview` are ignored.
     *
     * **Tutorial.** While `MahjongGame::IsTutorialOpen()` `HudMenu` is hidden, the score table shows without `HandOverAction`, and
     * `MahjongNewGame`, `MahjongOptions`, `MahjongNextHand` and `MahjongReview` are ignored.
     *
     * **Options.** `MahjongSetSpeed` takes `slow` | `normal` | `fast` (`TryParseSpeed`); any other text, and the action while the page is
     * closed, is ignored. `MahjongSetTheme` takes a theme id of the table of themes (`MahjongGame::SetTheme`): an id it lacks, and the action
     * while the page is closed, changes nothing (the variable `themeChoice` shows the theme the game really has).
     * The level is not set here: it is a choice of each computer seat on `Setup`.
     *
     * **Escape and Back.** The system Back of a phone (`AppLifecycle::HandleBack()`) is one more way to press Escape (`TakeEscape()`). One
     * press is one step on the topmost of: the review, the rules, `Statistics`, `Options`, the offer of the tutorial, `Setup` (to Home), Home
     * (closes the menu), the practice, the
     * tutorial, the score table or the standings, the hot-seat cover. A screen does what its button does: it closes (the rules from any
     * page, the practice back to the local table), the score table `NextHand`, the standings `NewGame`. The offer and the tutorial are
     * skipped (`MahjongTutorialComponent::RequestSkip`), applied at its update. The cover takes the press and stays, so no hand is shown.
     * So does an end screen while its button cannot be pressed: the score table is held back (`HandOverHeld`), the consent question lies
     * over it, or in a room the button would send nothing. The component keeps a Back handler on the stack only while one of these screens
     * is up, as of the last draw. One exception, for Back alone: on `Setup` or Home as the topmost screen with `MahjongGame::NothingToLose()` the
     * press is not taken (no handler is kept, and one still held from the last draw passes it on), so the app quits and Back cannot go
     * round between the standings and the menu.
     *
     * **Saving.** Every `SceneUpdateEvent` of the active game calls `MahjongGame::FlushSave()`, so a burst of computer steps is one write.
     *
     * **The end of a hand and of a match.** `HandOver` and `HandOverAction` wait while `MahjongTableComponent::HandOverHeld()`, but their
     * variables are published at once. `MahjongNextHand` settles the hand (`TableSession::NextHand`) and deals on; with several winners
     * (`WinnersOf`) it first turns the plate to each of the others, and reads `Next winner` until then. Both end screens read only
     * public data (the hands are open once the hand is over) and are published when the session's or the string table's version moved.
     *
     * **A room** (`MahjongGame::IsOnlineTable()`): the plates and sentences name the players (`SeatWho`); `newGameWord`, the caption of
     * `NewGame` in `HudMenu` and `MatchOver`, is `hud.leaveRoom` and `MahjongNewGame` leaves the room (`OnlineClient::Leave`, once);
     * `MahjongNextHand` sends the server's `next_hand` (`OnlineClient::Act`) and the button is disabled while none is listed; `handOverCoach`
     * says how many have read the plate; `lastMove` is the first there is of the lost connection, the countdown of the own turn time, the
     * client's own word and the word that a computer moved for this player (`OnlineClient::TurnClock()`), else the last move. The countdown
     * and that word show there while a hand is played, and beside the count in `handOverCoach`. Nothing says another seat's time.
     *
     * **The rules screen.** The page number is this component's (`CurrentRulesPage()`, 0 when the screen opens); `MahjongRulesNext` /
     * `MahjongRulesBack` turn the pages (clamped) and are ignored while the screen is not open. The pages are those
     * of the rules of the table's match (before any match: of the game's settings); opened from `Setup`, until it closes, those of the
     * game's settings with the pending preset. The page is set when the page, the open state, the
     * version of `UIStrings` or a setting the pages read moved; it changes no state of the table.
     *
     * **The review screen** (`Review` and `ReviewAction`, the same shape): shown exactly while `MahjongGame::IsReviewOpen()`. The page is this
     * component's (`CurrentReviewPage()`, 0 when the review opens, clamped to the decisions it holds); `FormatReviewPage` is published, the
     * card through `PublishHintCard`, when the page, the open state, the game's review or the version of `UIStrings` moved. `MahjongReviewNext` /
     * `MahjongReviewBack` are ignored while the review is closed, and Escape closes it. It reads and changes no state of the table.
     * **The button `Review`** under the score table (`HandOverAction`) is shown exactly while `MahjongGame::ReviewOffered()`, published with
     * the other words of the plate; `MahjongReview` opens the review unless a screen is up, the plate waits for the flying tile or the game
     * offers none. The review hides `HandOver` and `HandOverAction` and `HudMenu` while it is open; `MahjongNextHand` closes it first.
     */
    class MahjongHudComponent : public IComponent {
        BE_CLASS(MahjongHudComponent)
    public:
        MahjongHudComponent() = default;
        ~MahjongHudComponent() override;

        void OnAttached() override;
        void OnDraw() override;

        /// The page of the rules the screen shows (0 while the rules are closed).
        [[nodiscard]] int CurrentRulesPage() const noexcept {
            return _rulesPage;
        }

        /// The page of the review the screen shows (0 while the review is closed).
        [[nodiscard]] int CurrentReviewPage() const noexcept {
            return _reviewPage;
        }

        /// The seats the panel shows and `MahjongStart` would begin a match with.
        [[nodiscard]] const SeatSetup& PendingSeats() const noexcept {
            return _pending;
        }

        /// The level of each seat the panel shows and `MahjongStart` would begin a match with (a person's seat keeps its entry).
        [[nodiscard]] const SeatLevels& PendingLevels() const noexcept {
            return _pendingLevels;
        }

        /// The number of hands the panel shows and `MahjongStart` would begin a match with.
        [[nodiscard]] int PendingHands() const noexcept {
            return _pendingHands;
        }

        /// The name of the rule preset the panel shows and `MahjongStart` would begin a match with; while the panel is not shown, that of
        /// the game's settings.
        [[nodiscard]] StringView PendingRules() const noexcept;

        static MahjongHudComponent* GetActive() noexcept {
            return s_active;
        }

    private:
        void OnAction(const InputEvents::ActionEvent& event);
        /// Escape (a held one once) is `TakeEscape()`.
        void OnKeyDown(const SDLEvents::KeyDownEvent& event);
        /// Escape or Back (the class comment, "Escape and Back"). True when one of its screens took the press, whether or not anything changed.
        /// False, with nothing changed, when none of them is up and while the online panel is: the press is
        /// `MahjongOnlineComponent`'s then.
        bool TakeEscape();
        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        void PublishNumbers(const MahjongGame* game);
        /// Sets `newGameWord`, the caption of the HUD button and of the standings' button: "New game", in a room "Leave room".
        void PublishNewGameWord(const MahjongGame* game);
        /// What the line under the discards says in a room instead of the last move: the lost connection, else the countdown of a hand being
        /// played, else the client's latest word while the table has not moved, else that a computer moved in the hand being played; empty if none.
        String RoomLine(const MahjongGame& game, const UIStrings& strings);
        /// "Ready for the next hand: 2 of 4"; empty while nobody has sent `next_hand`.
        static String ReadyText(const UIStrings& strings, const OnlineTable& table);
        /// The tally row of a room: `ReadyText` and the countdown of the own turn time, else the word that a computer moved.
        static String RoomTallyText(const UIStrings& strings, const OnlineClient& client);
        /// The client is in the game and the server lists `next_hand` for it now.
        static bool CanSendNextHand(const OnlineClient& client);
        /// Disables (or enables) the button `NextHand`: in a room after the own `next_hand`, while the link is down.
        void SetNextHandDisabled(bool disabled);
        /// What the button `NewGame` does: opens Home, in a room leaves the room.
        void PressNewGame(MahjongGame& game);
        /// What the button `NextHand` does: closes the review, then shows the next winner while one is left; else in a room sends the
        /// server's `next_hand`, else settles the hand and deals on.
        void PressNextHand(MahjongGame& game);
        /// Turns the score table to the next of `WinnersOf`; false when none is left or the hand is not over.
        bool ShowNextWinner(const MahjongGame& game);
        /// The place in `WinnersOf` of the winner the score table shows: 0 for a hand it has not been turned on.
        [[nodiscard]] size_t WinnerPageOf(const TableSession& session) const;
        /// The settlement the score table shows: the server's in a room, else that of the hand on the table.
        [[nodiscard]] static HandSettlement ShownSettlement(const MahjongGame& game);
        void LeaveRoom(MahjongGame& game);
        void SendNextHand(MahjongGame& game);
        /// Shows `Home` exactly while the root menu is on its page Home, and `Continue` (with the small `Play`, instead of the large one) while a saved match is on offer.
        void PublishHome(const MahjongGame* game);
        /// What the button `Play` of Home does: a match now with the game's seats, levels, hands and the chosen rules.
        void PressPlay(MahjongGame& game);
        /// Takes the setup of the game into the pending choices when the form opens.
        void PublishSetup(const MahjongGame* game);
        void PublishOptions(const MahjongGame* game);
        /// Takes @p facts as those of the table and notes a change for `AnnounceFacts`.
        void SetFacts(const HudFacts& facts);
        /// Emits `HudFactsChangedEvent` once when the facts moved since the last call.
        void AnnounceFacts();
        void PublishSeatKinds();
        /// `SeatLevel<n>` is shown exactly for the pending computer seats.
        void PublishSeatLevels();
        /// The rules of the preset the panel shows, those of the game's settings for a name no shipped preset has.
        [[nodiscard]] const RuleSet& PendingRuleSet(const MahjongGame& game) const noexcept;
        void PublishHandsChoice(const MahjongGame& game) const;
        /// `setupRules` and `setupRulesLine`, in the current language.
        void PublishRulesChoice();
        /// What `MahjongSetupRules` does: the rules screen over the panel, on the pending preset.
        void ReadPendingRules(MahjongGame& game);
        void PublishLanguage(const MahjongGame& game) const;
        void PublishSpeedChoice(const MahjongGame& game) const;
        void PublishSoundChoice(const MahjongGame& game) const;
        void PublishThemeChoice(const MahjongGame& game) const;
        void PublishEndScreens(const MahjongGame* game);
        void PublishHandOver(const MahjongGame& game);
        /// The tally row of a room's score table, under a key of its own: a second of the countdown must not rebuild the table.
        void PublishRoomTally(const MahjongGame& game);
        /// `handOverCoach` and its row, which shows while there is a text.
        void PublishTallyRow(const String& tally);
        void PublishWinningTiles(const Vector<Tile>& tiles);
        /// The dora indicators of the plate for the shown winner `shown`, after `PublishWinningTiles`: the row of the tiles is up for them too.
        void PublishIndicators(const HandModel& hand, Seat shown);
        void PublishMatchOver(const MahjongGame& game);
        /// @p buttons: whether `HandOverAction` is up with the plate.
        void ShowHandOver(bool shown, bool buttons);
        void ShowScoreLines(int count);
        void PublishRules(const MahjongGame* game);
        void PublishRulesPage();
        void PublishReview(const MahjongGame* game);
        void PublishReviewPage(const MahjongGame& game, const HandReview& review);
        /// `HudMenu` (New game, Options) is shown exactly while neither the score table nor the rules are up and no review, practice or tutorial is open.
        void ShowHudMenu();
        /// Shows or hides `HudMenu` when the practice or the tutorial opened or closed.
        void PublishOwnTables(const MahjongGame* game);

        SeatSetup _pending = kDefaultSeatSetup;
        SeatLevels _pendingLevels = UniformLevels(kDefaultLevel);
        int _pendingHands = kFullMatchHands;
        PoolString _pendingRules;                 // the preset's name; empty: the classic, as `MahjongSettings::rulesName`
        uint64_t _setupRulesStrings = 0;          // the version of the string table `setupRulesLine` is worded in
        Optional<MahjongSettings> _rulesPreview;  // what the rules screen opened from `Setup` shows; none while it shows the table's
        bool _setupShown = false;
        bool _homeShown = false;
        bool _homeContinueShown = false;           // the buttons `HomeContinue` and `HomePlaySmall` shown, `HomePlay` hidden
        bool _optionsShown = false;                // the canvas `Options`
        bool _practiceButtonHidden = false;        // `OptionsPractice`, as the file has it: shown
        bool _ownTableShown = false;               // the practice or the tutorial as `HudMenu` last saw them
        bool _continueShown = false;               // the button `Continue` of the panel
        const TableSession* _numbersOf = nullptr;  // the session (the local one or a room's display copy) and the version the variables show
        uint64_t _numbersVersion = 0;
        uint64_t _numbersStrings = 0;  // the version of the string table the variables are worded in
        uint64_t _numbersClock = 0;    // the version of the room's turn clock the move line shows; 0 outside a room
        bool _numbersPublished = false;
        HudFacts _facts;
        bool _factsMoved = false;        // not yet announced
        PanelSourceHandle _factsSource;  // the binding source over `_facts`
        bool _handOverShown = false;
        bool _handOverButtonsShown = false;
        int _shownLines = 0;                         // the labels `ScoreLine0` .. that are visible
        const TableSession* _endScreenOf = nullptr;  // the session and the version the variables of the end screens show
        uint64_t _endScreenVersion = 0;
        uint64_t _endScreenStrings = 0;
        bool _endScreenCoach = false;  // the mode the tally line was published for
        bool _endScreenPublished = false;
        size_t _winnerPage = 0;  // of the hand the two below name: not by `Version()`, which a room's view moves while the same hand is up
        const TableSession* _winnerPageOf = nullptr;
        MoveContext _winnerPageHand;
        const TableSession* _roomTallyOf = nullptr;  // the display session and the versions the tally row of a room shows
        uint64_t _roomTallyVersion = 0;
        uint64_t _roomTallyStrings = 0;
        uint64_t _roomTallyClock = 0;
        bool _roomTallyPublished = false;
        int _rulesPage = 0;  // the page the rules show; 0 whenever they are closed
        bool _rulesShown = false;
        int _rulesPublishedPage = -1;  // the page, the language and the rules the elements show
        uint64_t _rulesStrings = 0;
        MahjongSettings _rulesSettings;  // a copy: the table's match may be replaced
        int _reviewPage = 0;             // the decision the review shows; 0 whenever it is closed
        bool _reviewShown = false;
        int _reviewPublishedPage = -1;  // the page, the language and the review the elements show
        uint64_t _reviewStrings = 0;
        uint64_t _reviewBuilt = 0;           // `MahjongGame::ReviewsBuilt()` of the review shown
        bool _newGameWordPublished = false;  // `newGameWord` is for this state: a room or not, this language
        bool _newGameWordRoom = false;
        uint64_t _newGameWordStrings = 0;
        bool _roomLineSeen = false;  // the word of the client at the table's start is not new
        uint32_t _noticeSeen = 0;
        StringView _noteKey;  // the word of the client that came while the table is up, and the version of the table it came at
        String _noteArg;
        uint64_t _noteTable = 0;
        bool _leaveSent = false;
        ScreenBackHandler _back;
        static MahjongHudComponent* s_active;
    };

}  // namespace BECore::Mahjong
