#include "MahjongOnlineComponent.h"

#include <BECore/Clipboard/Clipboard.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIVars.h>
#include <CoreSDL/SDLEvents.h>
#include <Events/ClipboardEvents.h>
#include <Events/InputEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongOnlineComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto onlineNotice = "onlineNotice"_intern;
            static constexpr auto onlineStatus = "onlineStatus"_intern;
            static constexpr auto onlineName = "onlineName"_intern;
            static constexpr auto onlineCode = "onlineCode"_intern;
            static constexpr auto onlineEntryValue = "onlineEntryValue"_intern;
            static constexpr auto onlineEntryNote = "onlineEntryNote"_intern;
            static constexpr auto onlineCopy = "onlineCopy"_intern;
            static constexpr auto onlineHands = "onlineHands"_intern;
            static constexpr auto onlineLevel = "onlineLevel"_intern;
            static constexpr auto onlineLevelRating = "onlineLevelRating"_intern;
            static constexpr auto onlineOpen = "onlineOpen"_intern;
            static constexpr auto onlineHints = "onlineHints"_intern;
            static constexpr auto onlineTurn = "onlineTurn"_intern;
            static constexpr auto onlineRules = "onlineRules"_intern;
            static constexpr auto onlineRulesLine = "onlineRulesLine"_intern;
            static constexpr auto onlineHostLine = "onlineHostLine"_intern;
            static constexpr auto onlineWaiting = "onlineWaiting"_intern;
            static constexpr auto onlineRoom = "onlineRoom"_intern;
            static constexpr auto onlineMore = "onlineMore"_intern;
        };

        constexpr StringView kOpenAction = "MahjongOnline";
        constexpr StringView kCloseAction = "MahjongOnlineClose";
        constexpr StringView kHostAction = "MahjongOnlineHost";
        constexpr StringView kJoinAction = "MahjongOnlineJoin";
        constexpr StringView kResumeAction = "MahjongOnlineResume";
        constexpr StringView kFieldAction = "MahjongOnlineField";
        constexpr StringView kKeyAction = "MahjongOnlineKey";
        constexpr StringView kBackspaceAction = "MahjongOnlineBackspace";
        constexpr StringView kDoneAction = "MahjongOnlineDone";
        constexpr StringView kHandsAction = "MahjongOnlineHands";
        constexpr StringView kLevelAction = "MahjongOnlineLevel";
        constexpr StringView kHintsAction = "MahjongOnlineHints";
        constexpr StringView kTurnAction = "MahjongOnlineTurn";
        constexpr StringView kRulesAction = "MahjongOnlineRules";
        constexpr StringView kCreateAction = "MahjongOnlineCreate";
        constexpr StringView kEnterAction = "MahjongOnlineEnter";
        constexpr StringView kSitAction = "MahjongOnlineSit";
        constexpr StringView kStartAction = "MahjongOnlineStart";
        constexpr StringView kLeaveAction = "MahjongOnlineLeave";
        constexpr StringView kCopyAction = "MahjongOnlineCopy";
        constexpr StringView kPasteAction = "MahjongOnlinePaste";
        constexpr StringView kRoomsAction = "MahjongOnlineRooms";
        constexpr StringView kVisibilityAction = "MahjongOnlineOpen";
        constexpr StringView kJoinListedAction = "MahjongOnlineJoinListed";
        constexpr StringView kRefreshAction = "MahjongOnlineRefresh";
        constexpr StringView kMoreAction = "MahjongOnlineMore";
        constexpr StringView kRoomsHostAction = "MahjongOnlineRoomsHost";
        constexpr StringView kBackAction = "MahjongOnlineBack";
        /// A key held with one of these is a shortcut and types nothing.
        constexpr SDL_Keymod kShortcutMods = SDL_KMOD_CTRL | SDL_KMOD_GUI;
        constexpr StringView kNameValue = "name";
        constexpr StringView kCodeValue = "code";
        constexpr StringView kHintsAllowedValue = "allowed";
        constexpr StringView kHintsOffValue = "off";
        constexpr StringView kOpenValue = "open";
        /// Between the facts of a listed room; a list of facts, not a sentence.
        constexpr StringView kFactSeparator = ", ";
        constexpr StringView kRoomRowKey = "online.rooms.row";
        constexpr StringView kRoomFreeKey = "online.rooms.free";
        constexpr StringView kRoomTurnLimitKey = "online.rooms.turnLimit";
        constexpr StringView kRoomHandsKey = "online.rooms.hands";
        constexpr StringView kRoomLevelKey = "online.rooms.level";
        constexpr StringView kRoomHintsKey = "online.rooms.hints";
        constexpr StringView kRoomsPageKey = "online.rooms.page";

        /// The elements of the canvas `Online` the pages show and hide among themselves, in the order of `kItemNames`.
        enum Item : size_t {
            TitleMenu,
            TitleHost,
            TitleJoin,
            TitleLobby,
            Notice,
            Status,
            Waiting,
            HostLine,
            MenuHost,
            MenuJoin,
            MenuReturn,
            NameRow,
            CodeRow,
            HandsRow,
            LevelRow,
            HintsRow,
            SeatRow0,
            SeatRow1,
            SeatRow2,
            SeatRow3,
            Sit0,
            Sit1,
            Sit2,
            Sit3,
            Gap,
            Buttons,
            Create,
            Enter,
            Start,
            Leave,
            EntryCaptionName,
            EntryCaptionCode,
            EntryCaptionNickname,
            Copy,
            EntryPaste,
            EntryNote,
            TitleRooms,
            MenuRooms,
            OpenRow,
            RoomRow0,
            RoomRow1,
            RoomRow2,
            Refresh,
            More,
            RoomsHost,
            RoomsBack,
            Rules,
            RulesLine,
            TurnRow,
            LevelRatingLine,
            ItemCount
        };

        constexpr const char* kItemNames[] = {
            "OnlineTitleMenu",  "OnlineTitleHost",  "OnlineTitleJoin",      "OnlineTitleLobby", "OnlineNotice",
            "OnlineStatus",     "OnlineWaiting",    "OnlineHostLine",       "OnlineMenuHost",   "OnlineMenuJoin",
            "OnlineMenuReturn", "OnlineNameRow",    "OnlineCodeRow",        "OnlineHandsRow",   "OnlineLevelRow",
            "OnlineHintsRow",   "OnlineSeatRow0",   "OnlineSeatRow1",       "OnlineSeatRow2",   "OnlineSeatRow3",
            "OnlineSit0",       "OnlineSit1",       "OnlineSit2",           "OnlineSit3",       "OnlineGap",
            "OnlineButtons",    "OnlineCreate",     "OnlineEnter",          "OnlineStart",      "OnlineLeave",
            "EntryCaptionName", "EntryCaptionCode", "EntryCaptionNickname", "OnlineCopy",       "EntryPaste",
            "EntryNote",        "OnlineTitleRooms", "OnlineMenuRooms",      "OnlineOpenRow",    "OnlineRoomRow0",
            "OnlineRoomRow1",   "OnlineRoomRow2",   "OnlineRefresh",        "OnlineMore",       "OnlineRoomsHost",
            "OnlineRoomsBack",  "OnlineRules",      "OnlineRulesLine",      "OnlineTurnRow",    "OnlineLevelRatingLine",
        };
        static_assert(sizeof(kItemNames) / sizeof(kItemNames[0]) == ItemCount, "one name per item");

        constexpr StringView kOnlineCanvas = "Online";
        constexpr StringView kEntryCanvas = "OnlineEntry";
        /// The buttons that open the panel: the form's and Home's.
        constexpr StringView kOnlineButtons[] = {"SetupOnline", "HomeOnline"};

        Optional<size_t> ParseIndex(StringView text) {
            size_t number = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
            if (error != std::errc() || end != text.data() + text.size()) {
                return std::nullopt;
            }
            return number;
        }

        StringView CopyKeyOf(OnlineCopyState state) {
            switch (state) {
                case OnlineCopyState::Copied:
                    return kOnlineCopiedKey;
                case OnlineCopyState::Failed:
                    return kOnlineCopyFailedKey;
                case OnlineCopyState::None:
                    break;
            }
            return kOnlineCopyKey;
        }

        /// The text of a row of the `Rooms` page: the host's name (the player's text, put in as a value) and the facts the listing carried, a missing one left out.
        String RoomRowText(const UIStrings& strings, const OnlineListedRoom& room) {
            String facts = Tr(strings, kRoomFreeKey, {{"n", Format("{}", room.free)}});
            const auto add = [&](StringView text) {
                facts.append(kFactSeparator.data(), kFactSeparator.size());
                facts.append(text.data(), text.size());
            };
            // Early in the row, so that a long one is cut after the rules and the turn time
            if (!room.rules.empty()) {
                add(RulePresetName(strings, room.rules));
            }
            if (room.turnLimitSeconds > 0) {
                add(Tr(strings, kRoomTurnLimitKey, {{"n", Format("{}", room.turnLimitSeconds)}}));
            }
            if (room.hands) {
                add(Tr(strings, kRoomHandsKey, {{"n", Format("{}", *room.hands)}}));
            }
            if (room.level) {
                add(Tr(strings, kRoomLevelKey, {{"n", Format("{}", *room.level)}}));
            }
            if (room.hintsAllowed.value_or(false)) {
                add(Tr(strings, kRoomHintsKey));
            }
            return Tr(strings, kRoomRowKey, {{"host", StringView(room.host)}, {"facts", StringView(facts)}});
        }

        /// The rules the `Host` form starts from: what `Setup` shows, the game's own with no HUD.
        StringView ShownRules(const MahjongGame& game) {
            const MahjongHudComponent* hud = MahjongHudComponent::GetActive();
            return hud != nullptr ? hud->PendingRules() : RulesNameOf(game.GetSettings());
        }

        /// The kept room of this run, else the one an earlier run stored: what `Return` enters.
        const RoomSession& SessionToReturnTo(const MahjongGame& game, const OnlineClient& client) {
            const RoomSession& kept = client.SessionToKeep();
            return kept.IsValid() ? kept : game.StoredOnline().session;
        }

    }  // namespace

    MahjongOnlineComponent* MahjongOnlineComponent::s_active = nullptr;

    MahjongOnlineComponent::~MahjongOnlineComponent() {
        if (s_active == this) {
            s_active = nullptr;
        }
        if (_alive != nullptr) {
            _alive->alive = false;
        }
        _alive = nullptr;
    }

    void MahjongOnlineComponent::OnAttached() {
        static_assert(kItemCount == ItemCount, "the header sizes its arrays by the items");
        s_active = this;
        _alive = New<AliveToken>();
        for (size_t i = 0; i < kItemCount; ++i) {
            _itemNames[i] = PoolString::Intern(kItemNames[i]);
            _items[i] = -1;
        }
        for (size_t i = 0; i < kSeatCount; ++i) {
            _seatVars[i] = IndexedName("onlineSeat", i);
        }
        for (size_t i = 0; i < kListRowCount; ++i) {
            _listVars[i] = IndexedName("onlineListRow", i);
        }
        for (size_t i = 0; i < TextEntry::kPadMaxKeys; ++i) {
            _padVars[i] = IndexedName("padKey", i);
            _padKeyNames[i] = IndexedName("PadKey", i);
            _padKeys[i] = -1;
        }
        for (size_t i = 0; i < TextEntry::kPadRowCount; ++i) {
            _padRowNames[i] = IndexedName("PadRow", i);
            _padRows[i] = -1;
        }
        SubscribeInScene<InputEvents::ActionEvent, &MahjongOnlineComponent::OnAction>(this);
        SubscribeInScene<SDLEvents::KeyDownEvent, &MahjongOnlineComponent::OnKeyDown>(this);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongOnlineComponent::OnUpdate>(this);
        SubscribeInScene<ClipboardEvents::PasteEvent, &MahjongOnlineComponent::OnPaste>(this);
    }

    // ---- Frame -------------------------------------------------------------------------------------------------------------------

    void MahjongOnlineComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& /*event*/) {
        BE_PROFILE_SCOPE("MahjongOnline::OnUpdate");
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        OnlineClient& client = game->GetOnline();
        client.Update();
        if (const Optional<RoomTime> next = client.TurnClock().NextChange()) {
            CoreManager::GetFrameDemand().WakeAt(*next);  // the loop forgets it with each frame
        }
        game->SyncOnlineTable();  // before Follow: a table that goes live closes the panel
        Follow(*game);
        _screens.Sync(client);
        _screens.Refresh(CoreManager::GetUIStrings());
    }

    void MahjongOnlineComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongOnline::OnDraw");
        MahjongGame* game = MahjongGame::GetActive();
        if (!_setupButtonChecked) {
            _setupButtonChecked = true;
            if (OnlineServerUrl().empty()) {
                // No server address (a browser build without `webServer` in `MahjongOnlineConfig`, or a phone): the buttons are not offered
                for (const StringView button : kOnlineButtons) {
                    UICanvasComponent::SetElementVisibleByName(GetScene(), PoolString::Intern(button), false);
                }
            }
        }
        if (game != nullptr) {
            Follow(*game);
        }
        Publish(game);
        const bool closable = game != nullptr && (_nicknameActive || game->IsOnlineOpen());
        _back.Sync(closable, [this] { return IsEnabled() && IsSceneActive() && TakeEscape(); });
    }

    void MahjongOnlineComponent::Follow(MahjongGame& game) {
        if (_nicknameActive && (_nicknameClosing || !game.IsOptionsOpen())) {
            // After `Done` or Escape (the HUD heard that Escape in the same frame and needs the pad still up), or `Options` went away under it
            _nicknameActive = false;
            _nicknameClosing = false;
        }
        if (_closeRequested) {
            _closeRequested = false;
            game.CloseOnline();
        }
        if (game.IsOnlineOpen() && !_screens.IsOpen()) {
            OpenPages(game);
        } else if (!game.IsOnlineOpen() && _screens.IsOpen()) {
            _screens.Close();
        }
    }

    void MahjongOnlineComponent::OpenPages(MahjongGame& game) {
        const UIStrings& strings = CoreManager::GetUIStrings();
        const OnlineValues& stored = game.StoredOnline();
        _screens.Refresh(strings);
        _screens.Sync(game.GetOnline());  // the revision of this client is known before a stored room is offered
        if (!stored.name.empty()) {
            _screens.SetStoredName(stored.name);
        }
        _screens.SetStoredRoom(stored.session.IsValid() ? StringView(stored.session.room) : StringView());
        _screens.SetStoredTurnLimit(stored.turnLimitSeconds);
        _screens.SetDefaultRules(ShownRules(game));
        _screens.Open(game.GetOnline(), game.TakeRoomEndNotice());
        _screens.Refresh(strings);
    }

    void MahjongOnlineComponent::StoreName(MahjongGame& game) const {
        if (_screens.NameIsOwn()) {
            game.SetOnlineName(_screens.Name().Text());
        }
    }

    // ---- Input -------------------------------------------------------------------------------------------------------------------

    void MahjongOnlineComponent::OnKeyDown(const SDLEvents::KeyDownEvent& event) {
        if (event.key == SDLK_ESCAPE) {
            if (!event.repeat) {
                TakeEscape();
            }
            return;
        }
        MahjongGame* game = MahjongGame::GetActive();
        if (game != nullptr && _nicknameActive) {
            OnNicknameKey(*game, event);
            return;
        }
        if (game == nullptr || !game->IsOnlineOpen() || !_screens.IsOpen()) {
            return;
        }
        if (_screens.Page() == OnlinePage::Entry) {
            if ((event.mod & kShortcutMods) != 0) {
                // Ctrl+V and its kind: the shortcut is the clipboard's (`PasteEvent`), not a letter of the code
            } else if (event.key == SDLK_BACKSPACE) {
                _screens.Backspace();
            } else if (event.repeat) {
                // A held key types once; Enter does not repeat
            } else if (event.key == SDLK_RETURN || event.key == SDLK_KP_ENTER) {
                if (_screens.Done()) {
                    StoreName(*game);
                }
            } else if (const Optional<char> typed = TextEntry::CharFromKeycode(static_cast<uint32_t>(event.key), (event.mod & SDL_KMOD_SHIFT) != 0)) {
                const char character = *typed;
                _screens.Type(StringView(&character, 1));
            }
        }
        _screens.Refresh(CoreManager::GetUIStrings());
    }

    bool MahjongOnlineComponent::TakeEscape() {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return false;
        }
        if (_nicknameActive) {
            if (!_nicknameClosing) {
                FinishNickname();
            }
            return true;
        }
        if (!game->IsOnlineOpen()) {
            return false;
        }
        if (_screens.IsOpen()) {
            // The Menu was the last page: the game's flag goes at the next `Follow`, so the HUD, which hears the Escape key too, does not take it for its own
            if (_screens.Back(game->GetOnline()) && !_screens.IsOpen()) {
                _closeRequested = true;
            }
            _screens.Refresh(CoreManager::GetUIStrings());
        }
        return true;
    }

    void MahjongOnlineComponent::OnPaste(const ClipboardEvents::PasteEvent& event) {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || !game->IsOnlineOpen() || !_screens.IsOpen()) {
            return;
        }
        _screens.PasteCode(event.text);
        _screens.Refresh(CoreManager::GetUIStrings());
    }

    void MahjongOnlineComponent::RequestPaste() {
        // The answer comes from a later `Update()` and the request cannot be withdrawn: the callback holds no pointer to this, only a token that dies with the component
        CoreManager::GetClipboard().RequestText([alive = _alive](const ClipboardText& answer) {
            if (alive == nullptr || !alive->alive) {
                return;
            }
            if (MahjongOnlineComponent* component = MahjongOnlineComponent::GetActive()) {
                component->OnClipboardAnswer(answer);
            }
        });
    }

    void MahjongOnlineComponent::OnClipboardAnswer(const ClipboardText& answer) {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || !game->IsOnlineOpen() || !_screens.IsOpen()) {
            return;
        }
        if (answer.status == ClipboardStatus::Ok) {
            _screens.PasteCode(answer.text);
        } else {
            _screens.NoteNothingToPaste(answer.status);
        }
        _screens.Refresh(CoreManager::GetUIStrings());
    }

    void MahjongOnlineComponent::OnAction(const InputEvents::ActionEvent& event) {
        BE_PROFILE_SCOPE("MahjongOnline::OnAction");
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        const StringView action = event.action.ToStringView();
        if (action == kOpenAction) {
            // Such an event is out of date under the panel, without `Home` or `Setup`, behind a page over Home or with no server address
            const bool covered = game->IsOptionsOpen() || game->IsRulesOpen() || game->IsStatsOpen();
            if (game->IsSetupOpen() && !covered && !game->IsOnlineOpen() && !OnlineServerUrl().empty()) {
                game->OpenOnline();
                Follow(*game);
            }
            return;
        }
        if (_nicknameActive) {
            OnNicknameAction(*game, action, event.value.ToStringView());
            return;
        }
        if (!game->IsOnlineOpen() || !_screens.IsOpen()) {
            return;
        }
        OnlineClient& client = game->GetOnline();
        const StringView value = event.value.ToStringView();
        if (action == kCloseAction) {
            game->CloseOnline();
            _screens.Close();
        } else if (action == kHostAction) {
            _screens.ShowHost();
        } else if (action == kJoinAction) {
            _screens.ShowJoin();
        } else if (action == kResumeAction) {
            const RoomSession& session = SessionToReturnTo(*game, client);
            if (session.IsValid()) {
                _screens.Resume(client, session);
            }
        } else if (action == kFieldAction) {
            if (value == kNameValue || value == kCodeValue) {
                _screens.FocusField(value == kNameValue ? OnlineField::Name : OnlineField::Code);
            }
        } else if (action == kKeyAction) {
            if (const Optional<size_t> index = ParseIndex(value)) {
                _screens.PressKey(*index);
            }
        } else if (action == kBackspaceAction) {
            _screens.Backspace();
        } else if (action == kDoneAction) {
            if (_screens.Done()) {
                StoreName(*game);
            }
        } else if (action == kHandsAction) {
            // Client text is never parsed into a number the panel does not offer
            if (const Optional<size_t> hands = ParseIndex(value); hands && (*hands == kFullMatchHands || *hands == kShortMatchHands)) {
                _screens.SetHands(static_cast<int>(*hands));
            }
        } else if (action == kLevelAction) {
            if (const Optional<ComputerLevel> level = TryParseLevel(value)) {
                _screens.SetLevel(LevelNumber(*level));
            }
        } else if (action == kHintsAction) {
            if (value == kHintsAllowedValue || value == kHintsOffValue) {
                _screens.SetHintsAllowed(value == kHintsAllowedValue);
            }
        } else if (action == kTurnAction) {
            // The screens take a choice on the `Host` page only, and only what they took is remembered
            if (const Optional<size_t> seconds = ParseIndex(value); seconds && std::in_range<int>(*seconds) && _screens.SetTurnLimit(static_cast<int>(*seconds))) {
                game->SetOnlineTurnLimit(static_cast<int>(*seconds));
            }
        } else if (action == kRulesAction) {
            _screens.SetRules(value);
        } else if (action == kCreateAction) {
            _screens.Create(client, OnlineServerUrl());
            StoreName(*game);
        } else if (action == kEnterAction) {
            _screens.Enter(client, OnlineServerUrl());
            StoreName(*game);
        } else if (action == kSitAction) {
            if (const Optional<size_t> seat = ParseIndex(value); seat && *seat < kSeatCount) {
                _screens.Sit(client, static_cast<int>(*seat));
            }
        } else if (action == kStartAction) {
            _screens.Start(client);
        } else if (action == kLeaveAction) {
            _screens.Leave(client);
        } else if (action == kCopyAction) {
            const StringView room = _screens.RoomCodeToCopy(client);
            if (!room.empty()) {
                _screens.NoteCopy(CoreManager::GetClipboard().SetText(room));
            }
        } else if (action == kPasteAction) {
            if (_screens.Page() == OnlinePage::Entry && _screens.Focus() == OnlineField::Code) {
                RequestPaste();
            }
        } else if (action == kRoomsAction) {
            _screens.ShowRooms(client, OnlineServerUrl());
        } else if (action == kVisibilityAction) {
            if (value == kCodeValue || value == kOpenValue) {
                _screens.SetPublic(value == kOpenValue);
            }
        } else if (action == kJoinListedAction) {
            if (const Optional<size_t> row = ParseIndex(value); row && *row < static_cast<size_t>(OnlineScreens::kRoomsPerPage)) {
                _screens.JoinRoom(client, OnlineServerUrl(), static_cast<int>(*row));
                StoreName(*game);
            }
        } else if (action == kRefreshAction) {
            _screens.RefreshRooms(client, OnlineServerUrl());
        } else if (action == kMoreAction) {
            _screens.NextRoomsPage();
        } else if (action == kRoomsHostAction) {
            _screens.HostFromRooms(client);
        } else if (action == kBackAction) {
            // The button of the `Rooms` page; a stale click elsewhere must not walk the player back through the pages
            if (_screens.Page() == OnlinePage::Rooms) {
                _screens.Back(client);
            }
        }
        _screens.Refresh(CoreManager::GetUIStrings());
    }

    // ---- The nickname of the tester ---------------------------------------------------------------------------------------------

    bool MahjongOnlineComponent::OpenNicknameEntry(StringView current) {
        const MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || !game->IsOptionsOpen() || _nicknameActive) {
            return false;
        }
        if (!_nicknameEntry.Replace(current)) {
            _nicknameEntry.Clear();
        }
        _nicknameActive = true;
        _nicknameClosing = false;
        _nicknameDirty = true;
        return true;
    }

    void MahjongOnlineComponent::FinishNickname() {
        if (MahjongUploadComponent* upload = MahjongUploadComponent::GetActive()) {
            upload->SetNickname(_nicknameEntry.Text());
        }
        // The pad goes at the next `Follow`, not now: the HUD hears the same Escape and must find the pad still up
        _nicknameClosing = true;
        _nicknameDirty = true;
    }

    void MahjongOnlineComponent::OnNicknameKey(MahjongGame& /*game*/, const SDLEvents::KeyDownEvent& event) {
        if (_nicknameClosing) {
            return;
        }
        if ((event.mod & kShortcutMods) != 0) {
            // A shortcut types nothing
        } else if (event.key == SDLK_BACKSPACE) {
            _nicknameDirty = _nicknameEntry.Backspace() || _nicknameDirty;
        } else if (event.repeat) {
            // A held key types once; Enter does not repeat
        } else if (event.key == SDLK_RETURN || event.key == SDLK_KP_ENTER) {
            FinishNickname();
        } else if (const Optional<char> typed = TextEntry::CharFromKeycode(static_cast<uint32_t>(event.key), (event.mod & SDL_KMOD_SHIFT) != 0)) {
            const char character = *typed;
            _nicknameDirty = _nicknameEntry.Append(StringView(&character, 1)) || _nicknameDirty;
        }
    }

    void MahjongOnlineComponent::OnNicknameAction(MahjongGame& /*game*/, StringView action, StringView value) {
        if (_nicknameClosing) {
            return;
        }
        if (action == kKeyAction) {
            if (const Optional<size_t> index = ParseIndex(value); index && *index < _nicknamePad.size()) {
                _nicknameDirty = _nicknameEntry.Append(_nicknamePad[*index]) || _nicknameDirty;
            }
        } else if (action == kBackspaceAction) {
            _nicknameDirty = _nicknameEntry.Backspace() || _nicknameDirty;
        } else if (action == kDoneAction) {
            FinishNickname();
        }
    }

    // ---- Publishing --------------------------------------------------------------------------------------------------------------

    void MahjongOnlineComponent::SetItem(size_t item, bool visible) {
        if (_items[item] != static_cast<int8_t>(visible)) {
            _items[item] = static_cast<int8_t>(visible);
            UICanvasComponent::SetElementVisibleByName(GetScene(), _itemNames[item], visible);
        }
    }

    void MahjongOnlineComponent::SetPadKey(size_t key, bool visible) {
        if (_padKeys[key] != static_cast<int8_t>(visible)) {
            _padKeys[key] = static_cast<int8_t>(visible);
            UICanvasComponent::SetElementVisibleByName(GetScene(), _padKeyNames[key], visible);
        }
    }

    void MahjongOnlineComponent::SetPadRow(size_t row, bool visible) {
        if (_padRows[row] != static_cast<int8_t>(visible)) {
            _padRows[row] = static_cast<int8_t>(visible);
            UICanvasComponent::SetElementVisibleByName(GetScene(), _padRowNames[row], visible);
        }
    }

    void MahjongOnlineComponent::Publish(MahjongGame* game) {
        const bool open = game != nullptr && game->IsOnlineOpen() && _screens.IsOpen();
        const bool nickname = game != nullptr && _nicknameActive;
        const OnlinePage page = open ? _screens.Page() : OnlinePage::Closed;
        const bool onlineShown = open && page != OnlinePage::Entry;
        const bool entryShown = nickname || (open && page == OnlinePage::Entry);
        Scene& scene = GetScene();
        if (onlineShown != _onlineShown) {
            _onlineShown = onlineShown;
            UICanvasComponent::SetVisibleByName(scene, PoolString::Intern(kOnlineCanvas), onlineShown);
        }
        if (entryShown != _entryShown) {
            _entryShown = entryShown;
            UICanvasComponent::SetVisibleByName(scene, PoolString::Intern(kEntryCanvas), entryShown);
        }
        if (!nickname) {
            _nicknamePublished = false;
        }
        if (!open || nickname) {
            _published = false;
            _padPublished = false;
            if (nickname) {
                PublishNickname(CoreManager::GetUIStrings());
            }
            return;
        }

        const OnlineClient& client = game->GetOnline();
        const UIStrings& strings = CoreManager::GetUIStrings();
        if (_published && _publishedFor == game && _publishedScreens == _screens.Version() && _publishedClient == client.Version() && _publishedStrings == strings.GetVersion()) {
            return;
        }
        _published = true;
        _publishedFor = game;
        _publishedScreens = _screens.Version();
        _publishedClient = client.Version();
        _publishedStrings = strings.GetVersion();

        PublishVariables(client, strings);
        PublishRooms(client, strings);
        if (page == OnlinePage::Entry) {
            PublishPad(strings);
        } else {
            _padPublished = false;
            PublishPages(client);
        }
    }

    void MahjongOnlineComponent::PublishVariables(const OnlineClient& client, const UIStrings& strings) {
        UIVars& vars = CoreManager::GetUIVars();
        const OnlineLobby& lobby = client.Lobby();
        vars.Set(Ids::onlineNotice, StringView(_screens.NoticeKey().empty() ? String() : OnlineNoticeText(strings, _screens.NoticeKey(), _screens.NoticeArg())));
        vars.Set(Ids::onlineStatus, StringView(_screens.StatusKey().empty() ? String() : Tr(strings, _screens.StatusKey())));
        vars.Set(Ids::onlineName, StringView(_screens.Name().Text()));
        vars.Set(Ids::onlineCode, StringView(_screens.Code().Text()));
        vars.Set(Ids::onlineEntryValue, StringView(_screens.Focused().Text()));
        vars.Set(Ids::onlineEntryNote, StringView(_screens.PasteNoteKey().empty() ? String() : Tr(strings, _screens.PasteNoteKey())));
        vars.Set(Ids::onlineCopy, StringView(Tr(strings, CopyKeyOf(_screens.CopyState()))));
        vars.Set(Ids::onlineHands, _screens.Options().hands);
        vars.Set(Ids::onlineLevel, _screens.Options().level);
        vars.Set(Ids::onlineLevelRating, StringView(OnlineLevelRatingText(strings, _screens.Options().level)));
        vars.Set(Ids::onlineOpen, _screens.Options().isPublic ? kOpenValue : kCodeValue);
        vars.Set(Ids::onlineHints, _screens.Options().hintsAllowed ? kHintsAllowedValue : kHintsOffValue);
        vars.Set(Ids::onlineTurn, _screens.Options().turnLimitSeconds);
        const StringView formRules = _screens.Options().rules.Empty() ? kClassicRulesName : _screens.Options().rules.ToStringView();
        vars.Set(Ids::onlineRules, formRules);
        vars.Set(Ids::onlineRulesLine, StringView(RulePresetLine(strings, formRules)));
        // A host who did not make the room (the role passed to him) has only what the lobby says
        const OnlineRoomOptions* hosted = client.HostedOptions();
        const Optional<bool> hostHints = hosted != nullptr ? Optional<bool>(hosted->hintsAllowed) : lobby.hintsAllowed;
        const String hostText = !hostHints ? String() : Tr(strings, *hostHints ? kOnlineLobbyHintsAllowedKey : kOnlineLobbyHintsOffKey);
        vars.Set(Ids::onlineHostLine, StringView(OnlineLobbyLine(strings, lobby.rules, lobby.turnLimitSeconds, hostText)));
        const Optional<bool> guestHints = lobby.hintsAllowed;
        const String guestText = Tr(strings, !guestHints ? kOnlineWaitHostKey : (*guestHints ? kOnlineWaitHostHintsAllowedKey : kOnlineWaitHostHintsOffKey));
        vars.Set(Ids::onlineWaiting, StringView(OnlineLobbyLine(strings, lobby.rules, lobby.turnLimitSeconds, guestText)));
        const String& room = _screens.Page() == OnlinePage::Lobby ? (lobby.room.empty() ? client.Room() : lobby.room) : _screens.ReturnRoom();
        vars.Set(Ids::onlineRoom, StringView(room));
        for (size_t seat = 0; seat < kSeatCount; ++seat) {
            const OnlineLobbySeat& at = lobby.seats[seat];
            vars.Set(_seatVars[seat], StringView(OnlineSeatText(strings, at.kind, at.name, at.mine, at.connected, at.rating, at.mine && client.PlaysUnrated())));
        }
    }

    void MahjongOnlineComponent::PublishPages(const OnlineClient& client) {
        const OnlinePage page = _screens.Page();
        const OnlineLobby& lobby = client.Lobby();
        const bool menu = page == OnlinePage::Menu;
        const bool host = page == OnlinePage::Host;
        const bool join = page == OnlinePage::Join;
        const bool inLobby = page == OnlinePage::Lobby;
        const bool rooms = page == OnlinePage::Rooms;
        SetItem(TitleMenu, menu);
        SetItem(TitleHost, host);
        SetItem(TitleJoin, join);
        SetItem(TitleLobby, inLobby);
        SetItem(MenuHost, menu);
        SetItem(MenuJoin, menu);
        SetItem(MenuRooms, menu);
        SetItem(MenuReturn, menu && _screens.CanReturn());
        SetItem(NameRow, host || join || rooms);
        SetItem(CodeRow, join);
        SetItem(HandsRow, host);
        SetItem(LevelRow, host);
        SetItem(LevelRatingLine, host);
        SetItem(HintsRow, host);
        SetItem(OpenRow, host);
        SetItem(TurnRow, host);

        const bool notice = !_screens.NoticeKey().empty();
        const bool status = !notice && !_screens.StatusKey().empty();
        const OnlineStage stage = client.Stage();
        const bool lobbyLine = !notice && !status && inLobby;
        SetItem(Notice, notice);
        SetItem(Status, status);
        SetItem(Waiting, lobbyLine && stage == OnlineStage::Lobby && !client.IsHost());
        // The slot of "Waiting for the host" is free for the host: it says what the room plays and what he decided about hints
        const OnlineLobby& room = client.Lobby();
        SetItem(HostLine, lobbyLine && stage == OnlineStage::Lobby && client.IsHost() && (client.HostedOptions() != nullptr || !room.rules.empty() || room.turnLimitSeconds > 0));
        SetItem(Rules, host);
        // What the picked rules differ in, where a form has no other line to show
        SetItem(RulesLine, host && !notice && !status);

        const bool seats = inLobby && !lobby.room.empty();
        for (size_t seat = 0; seat < kSeatCount; ++seat) {
            SetItem(SeatRow0 + seat, seats);
            SetItem(Sit0 + seat, seats && client.CanChoose(static_cast<int>(seat)));
        }
        SetItem(Gap, !menu);
        SetItem(Buttons, !menu);
        SetItem(Create, host);
        SetItem(Enter, join);
        SetItem(Start, inLobby && lobby.canStart && stage == OnlineStage::Lobby);
        SetItem(Leave, inLobby);
        SetItem(Copy, inLobby && !lobby.room.empty());

        SetItem(TitleRooms, rooms);
        for (size_t row = 0; row < static_cast<size_t>(OnlineScreens::kRoomsPerPage); ++row) {
            SetItem(RoomRow0 + row, rooms && row < static_cast<size_t>(_screens.RoomsOnPage()));
        }
        SetItem(Refresh, rooms);
        SetItem(More, rooms && _screens.RoomsPageCount() > 1);
        SetItem(RoomsHost, rooms && _screens.RoomsEmpty());
        SetItem(RoomsBack, rooms);
    }

    void MahjongOnlineComponent::PublishRooms(const OnlineClient& client, const UIStrings& strings) {
        UIVars& vars = CoreManager::GetUIVars();
        const Vector<OnlineListedRoom>& listed = client.Rooms().rooms;
        for (size_t row = 0; row < static_cast<size_t>(OnlineScreens::kRoomsPerPage); ++row) {
            const bool has = row < static_cast<size_t>(_screens.RoomsOnPage()) && _screens.RoomIndex(static_cast<int>(row)) < listed.size();
            vars.Set(_listVars[row], has ? StringView(RoomRowText(strings, listed[_screens.RoomIndex(static_cast<int>(row))])) : StringView());
        }
        vars.Set(Ids::onlineMore, StringView(Tr(strings, kRoomsPageKey, {{"n", Format("{}", _screens.RoomsPage() + 1)}, {"m", Format("{}", _screens.RoomsPageCount())}})));
    }

    void MahjongOnlineComponent::PublishNickname(const UIStrings& strings) {
        SetItem(EntryCaptionName, false);
        SetItem(EntryCaptionCode, false);
        SetItem(EntryCaptionNickname, true);
        SetItem(EntryPaste, false);
        SetItem(EntryNote, false);
        const bool padMoved = !_nicknamePublished || _nicknameStrings != strings.GetVersion();
        if (!padMoved && !_nicknameDirty) {
            return;
        }
        _nicknameDirty = false;
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::onlineEntryValue, StringView(_nicknameEntry.Text()));
        vars.Set(Ids::onlineEntryNote, StringView());
        if (!padMoved) {
            return;
        }
        _nicknamePublished = true;
        _nicknameStrings = strings.GetVersion();
        _nicknamePad = _nicknameEntry.Pad(strings);
        PublishPadKeys(_nicknamePad);
    }

    void MahjongOnlineComponent::PublishPad(const UIStrings& strings) {
        const OnlineField field = _screens.Focus();
        SetItem(EntryCaptionName, field == OnlineField::Name);
        SetItem(EntryCaptionCode, field == OnlineField::Code);
        SetItem(EntryCaptionNickname, false);
        SetItem(EntryPaste, field == OnlineField::Code);
        SetItem(EntryNote, !_screens.PasteNoteKey().empty());
        if (_padPublished && _padField == field && _padStrings == strings.GetVersion()) {
            return;
        }
        _padPublished = true;
        _padField = field;
        _padStrings = strings.GetVersion();
        PublishPadKeys(_screens.Pad());
    }

    void MahjongOnlineComponent::PublishPadKeys(const Vector<String>& pad) {
        UIVars& vars = CoreManager::GetUIVars();
        for (size_t key = 0; key < TextEntry::kPadMaxKeys; ++key) {
            const bool has = key < pad.size();
            vars.Set(_padVars[key], has ? StringView(pad[key]) : StringView());
            SetPadKey(key, has);
        }
        for (size_t row = 0; row < TextEntry::kPadRowCount; ++row) {
            SetPadRow(row, row * TextEntry::kPadKeysPerRow < pad.size());
        }
    }

}  // namespace BECore::Mahjong
