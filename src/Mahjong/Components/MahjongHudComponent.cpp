#include "MahjongHudComponent.h"

#include <BECore/Bindings/BindingSources.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/Scene.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIInputClicker.h>
#include <BECore/UI/UIVars.h>
#include <EASTL/algorithm.h>
#include <Events/InputEvents.h>
#include <Events/SDLEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongHudComponent.gen.hpp>
#include <Mahjong/Components/CardPublish.h>
#include <Mahjong/Components/ColorTokens.h>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Components/MahjongTutorialComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/HudFacts.h>
#include <Mahjong/Table/MoveText.h>
#include <Mahjong/Table/ReviewPage.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TileAtlas.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto newGameWord = "newGameWord"_intern;
            static constexpr auto lastMove = "lastMove"_intern;
            static constexpr auto panelRound = "panelRound"_intern;
            static constexpr auto panelWall = "panelWall"_intern;
            static constexpr auto tableCounters = "tableCounters"_intern;
            static constexpr auto Counters = "Counters"_intern;
            static constexpr auto Furiten = "Furiten"_intern;
            static constexpr auto handsChoice = "handsChoice"_intern;
            static constexpr auto setupHandsFull = "setupHandsFull"_intern;
            static constexpr auto setupHandsShort = "setupHandsShort"_intern;
            static constexpr auto setupRules = "setupRules"_intern;
            static constexpr auto setupRulesLine = "setupRulesLine"_intern;
            static constexpr auto language = "language"_intern;
            static constexpr auto soundChoice = "soundChoice"_intern;
            static constexpr auto speedChoice = "speedChoice"_intern;
            static constexpr auto themeChoice = "themeChoice"_intern;
            static constexpr auto Setup = "Setup"_intern;
            static constexpr auto Home = HomeNodes::home;
            static constexpr auto HomeContinue = "HomeContinue"_intern;
            static constexpr auto HomePlay = "HomePlay"_intern;
            static constexpr auto HomePlaySmall = "HomePlaySmall"_intern;
            static constexpr auto Continue = "Continue"_intern;
            static constexpr auto Options = "Options"_intern;
            static constexpr auto OptionsPractice = "OptionsPractice"_intern;
            static constexpr auto HandOver = "HandOver"_intern;
            static constexpr auto WinTiles = "WinTiles"_intern;
            static constexpr auto DoraLead = "DoraLead"_intern;
            static constexpr auto DoraWord = "DoraWord"_intern;
            static constexpr auto DoraCard = "DoraCard"_intern;
            static constexpr auto UraLead = "UraLead"_intern;
            static constexpr auto UraWord = "UraWord"_intern;
            static constexpr auto CardUraLead = "CardUraLead"_intern;
            static constexpr auto CardUraWord = "CardUraWord"_intern;
            static constexpr auto handOverHeadline = "handOverHeadline"_intern;
            static constexpr auto handOverSummary = "handOverSummary"_intern;
            static constexpr auto handOverRules = "handOverRules"_intern;
            static constexpr auto handOverButton = "handOverButton"_intern;
            static constexpr auto handOverCoach = "handOverCoach"_intern;
            static constexpr auto HandCoachRow = "HandCoachRow"_intern;
            static constexpr auto HandOverAction = "HandOverAction"_intern;
            static constexpr auto NextHand = "NextHand"_intern;
            static constexpr auto HudMenu = "HudMenu"_intern;
            static constexpr auto rulesTitle = "rulesTitle"_intern;
            static constexpr auto rulesPager = "rulesPager"_intern;
            static constexpr auto Rules = "Rules"_intern;
            static constexpr auto RulesBack = "RulesBack"_intern;
            static constexpr auto RulesNext = "RulesNext"_intern;
            static constexpr auto RulesAction = "RulesAction"_intern;
            static constexpr auto ReviewHand = "ReviewHand"_intern;
            static constexpr auto reviewTitle = "reviewTitle"_intern;
            static constexpr auto reviewPager = "reviewPager"_intern;
            static constexpr auto reviewVerdict = "reviewVerdict"_intern;
            static constexpr auto Review = "Review"_intern;
            static constexpr auto ReviewAction = "ReviewAction"_intern;
            static constexpr auto ReviewBack = "ReviewBack"_intern;
            static constexpr auto ReviewNext = "ReviewNext"_intern;
            static constexpr auto ReviewVerdict = "ReviewVerdict"_intern;
            static constexpr auto matchOverHeadline = "matchOverHeadline"_intern;
            static constexpr auto matchOverCoach = "matchOverCoach"_intern;
            static constexpr auto matchOverRules = "matchOverRules"_intern;
            static constexpr auto MatchCoachRow = "MatchCoachRow"_intern;
        };

        constexpr StringView kSetSeatPrefix = "MahjongSetSeat";
        constexpr StringView kSetSeatLevelPrefix = "MahjongSetSeatLevel";
        constexpr StringView kSetHandsAction = "MahjongSetHands";
        // The values of the two `Hands` buttons of the scene file: the ids of the choice, whatever hands the rules make of it
        constexpr StringView kFullHandsId = "16";
        constexpr StringView kShortHandsId = "8";
        static_assert(kFullMatchHands == 16 && kShortMatchHands == 8, "the ids and the buttons `Hands16` / `Hands8` of the scene follow these numbers");
        constexpr StringView kPersonId = "person";
        constexpr StringView kComputerId = "computer";
        constexpr StringView kNewGameAction = "MahjongNewGame";
        constexpr StringView kStartAction = "MahjongStart";
        constexpr StringView kContinueAction = "MahjongContinue";
        constexpr StringView kPlayAction = "MahjongPlay";
        constexpr StringView kHomeSetupAction = "MahjongHomeSetup";
        constexpr StringView kNextHandAction = "MahjongNextHand";
        constexpr StringView kSetLanguageAction = "MahjongSetLanguage";
        constexpr StringView kOptionsAction = "MahjongOptions";
        constexpr StringView kPracticeAction = "MahjongPractice";
        constexpr StringView kSetRulesAction = "MahjongSetRules";
        constexpr StringView kSetupRulesAction = "MahjongSetupRules";
        constexpr StringView kSetSpeedAction = "MahjongSetSpeed";
        constexpr StringView kSetSoundAction = "MahjongSetSound";
        constexpr StringView kSetThemeAction = "MahjongSetTheme";
        constexpr StringView kRulesAction = "MahjongRules";
        constexpr StringView kRulesNextAction = "MahjongRulesNext";
        constexpr StringView kRulesBackAction = "MahjongRulesBack";
        constexpr StringView kReviewAction = "MahjongReview";
        constexpr StringView kReviewNextAction = "MahjongReviewNext";
        constexpr StringView kReviewBackAction = "MahjongReviewBack";

        StringView KindId(SeatKind kind) {
            return kind == SeatKind::Person ? kPersonId : kComputerId;
        }

        /// The seat of an action named @p prefix and one digit; none for any other action.
        Optional<Seat> SeatOfAction(StringView action, StringView prefix) {
            if (action.size() != prefix.size() + 1 || action.substr(0, prefix.size()) != prefix) {
                return std::nullopt;
            }
            const int seat = action.back() - '0';
            return IsSeat(seat) ? Optional<Seat>(seat) : std::nullopt;
        }

        Optional<SeatKind> KindOfValue(StringView value) {
            if (value == kPersonId) {
                return SeatKind::Person;
            }
            if (value == kComputerId) {
                return SeatKind::Computer;
            }
            return std::nullopt;
        }

        CORE_ENUM(BackScreen, uint8_t, None, Review, Rules, Stats, Options, Setup, Home, Practice, Tutorial, HandOver, Standings, Cover)

        /// The screen the next Escape or Back goes to, the topmost by the layers of the node files; the online pages are not the HUD's.
        BackScreen TopBackScreen(const MahjongGame& game) {
            if (game.IsReviewOpen()) {
                return BackScreen::Review;
            }
            if (game.IsRulesOpen()) {
                return BackScreen::Rules;
            }
            if (game.IsStatsOpen()) {
                return BackScreen::Stats;
            }
            if (game.IsOptionsOpen()) {
                return BackScreen::Options;
            }
            if (const MahjongTutorialComponent* tutorial = MahjongTutorialComponent::GetActive(); tutorial != nullptr && tutorial->IsOffering()) {
                return BackScreen::Tutorial;  // the offer lies over Home
            }
            if (game.IsSetupOpen()) {
                return game.IsHomeOpen() ? BackScreen::Home : BackScreen::Setup;
            }
            if (game.IsPracticeOpen()) {
                return BackScreen::Practice;  // before the end screens and the cover: those of the local table are not up under it
            }
            if (game.IsTutorialOpen()) {
                return BackScreen::Tutorial;  // before its score table, whose button is hidden
            }
            if (game.GetSession().GetPhase() == SessionPhase::HandOver) {
                return BackScreen::HandOver;
            }
            // The match, not the session: `SessionPhase::MatchOver` is also a match not started
            if (game.GetMatch().GetPhase() == MatchPhase::Finished) {
                return BackScreen::Standings;
            }
            return game.GetSession().HandoffPending() ? BackScreen::Cover : BackScreen::None;
        }

        String TimeLeftText(const UIStrings& strings, int seconds) {
            return Tr(strings, kOnlineTimeLeftKey, {{"n", Format("{}", seconds)}});
        }

        /// Whether the system Back, unlike Escape, is left to the system: the app quits.
        bool LeavesBackToSystem(const MahjongGame& game) {
            const BackScreen top = TopBackScreen(game);
            return (top == BackScreen::Setup || top == BackScreen::Home) && game.NothingToLose();
        }

        /// The game's settings with the player's chosen rules, which no match has played yet.
        MahjongSettings RulesOfTheChoice(const MahjongGame& game) {
            MahjongSettings settings = game.GetSettings();
            if (const RulePreset* preset = FindRulePreset(game.GetChosenRules())) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

    }  // namespace

    MahjongHudComponent* MahjongHudComponent::s_active = nullptr;

    MahjongHudComponent::~MahjongHudComponent() {
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongHudComponent::OnAttached() {
        s_active = this;
        SubscribeInScene<InputEvents::ActionEvent, &MahjongHudComponent::OnAction>(this);
        SubscribeInScene<SDLEvents::KeyDownEvent, &MahjongHudComponent::OnKeyDown>(this);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongHudComponent::OnUpdate>(this);
        // Const: the bindings only read the facts
        _factsSource = GetBindingSources().Register(kHudFactsSourceName, [this] { return TypedRef::Of(std::as_const(_facts)); });
    }

    void MahjongHudComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& /*event*/) {
        BE_PROFILE_SCOPE("MahjongHud::OnUpdate");
        if (MahjongGame* game = MahjongGame::GetActive(); game != nullptr) {
            game->FlushSave();
            _leaveSent = _leaveSent && game->IsOnlineTable();  // the room's table ended: a leave is over
        }
    }

    void MahjongHudComponent::PublishNewGameWord(const MahjongGame* game) {
        const bool room = game != nullptr && game->IsOnlineTable();
        const uint64_t stringsVersion = CoreManager::GetUIStrings().GetVersion();
        if (_newGameWordPublished && _newGameWordRoom == room && _newGameWordStrings == stringsVersion) {
            return;
        }
        _newGameWordPublished = true;
        _newGameWordRoom = room;
        _newGameWordStrings = stringsVersion;
        const String word = Tr(CoreManager::GetUIStrings(), room ? "hud.leaveRoom" : "hud.newGame");
        CoreManager::GetUIVars().Set(Ids::newGameWord, StringView(word));
    }

    String MahjongHudComponent::RoomLine(const MahjongGame& game, const UIStrings& strings) {
        const OnlineClient* client = game.FindOnline();
        if (client == nullptr) {
            return {};
        }
        // A word of the client that comes while the table is up (a view that could not be read) stays until the next view moves the table
        const OnlineNotice& notice = client->Notice();
        if (!_roomLineSeen) {
            _roomLineSeen = true;
            _noticeSeen = notice.serial;
            _noteKey = {};
        } else if (notice.serial != _noticeSeen) {
            _noticeSeen = notice.serial;
            _noteKey = notice.key;
            _noteArg = notice.arg;
            _noteTable = client->Table().version;
        }
        if (!_noteKey.empty() && client->Table().version != _noteTable) {
            _noteKey = {};
        }
        if (client->Stage() == OnlineStage::Reconnecting) {
            return OnlineNoticeText(strings, kOnlineReconnectingKey);
        }
        // The end screens say the turn time in their own row
        const bool playing = game.GetSession().GetPhase() == SessionPhase::Playing;
        const OnlineTurnClock& clock = client->TurnClock();
        if (playing && clock.SecondsLeft()) {
            return TimeLeftText(strings, *clock.SecondsLeft());
        }
        if (!_noteKey.empty()) {
            return OnlineNoticeText(strings, _noteKey, _noteArg);
        }
        return playing && clock.ComputerMoved() ? Tr(strings, kOnlineComputerMovedKey) : String();
    }

    void MahjongHudComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongHud::OnDraw");
        const MahjongGame* game = MahjongGame::GetActive();
        PublishNewGameWord(game);
        PublishNumbers(game);
        PublishHome(game);
        PublishSetup(game);
        PublishOptions(game);
        PublishEndScreens(game);
        PublishRules(game);
        PublishReview(game);
        PublishOwnTables(game);
        AnnounceFacts();  // after every publisher that may set a fact, and before the canvases of this frame are drawn
        const bool wantsBack = game != nullptr && TopBackScreen(*game) != BackScreen::None && !LeavesBackToSystem(*game);
        _back.Sync(wantsBack, [this] {
            // Asked again: the handler is that of the last draw, and the press before this one may have opened such a `Setup`
            const MahjongGame* active = MahjongGame::GetActive();
            return IsEnabled() && IsSceneActive() && active != nullptr && !LeavesBackToSystem(*active) && TakeEscape();
        });
    }

    void MahjongHudComponent::PublishNumbers(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongHud::PublishNumbers");
        const bool started = game != nullptr && game->GetMatch().GetPhase() != MatchPhase::NotStarted;
        if (!started) {
            _numbersOf = nullptr;
            _numbersPublished = false;
            _roomLineSeen = false;
            SetFacts(HudFacts{});
            return;
        }
        const TableSession& session = game->GetSession();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const OnlineClient* room = game->IsOnlineTable() ? game->FindOnline() : nullptr;
        const uint64_t clockVersion = room != nullptr ? room->TurnClock().Version() : 0;
        if (_numbersPublished && _numbersOf == &session && _numbersVersion == session.Version() && _numbersStrings == strings.GetVersion() && _numbersClock == clockVersion) {
            return;
        }
        _numbersOf = &session;
        _numbersVersion = session.Version();
        _numbersStrings = strings.GetVersion();
        _numbersClock = clockVersion;
        _numbersPublished = true;

        const Match& match = game->GetMatch();
        const HandModel& hand = match.Hand();
        UIVars& vars = CoreManager::GetUIVars();
        // In a room the connection or a word of the client comes first; the end screens speak after the last move, so it shows only while a hand is played
        String lastMove;
        if (game->IsOnlineTable()) {
            lastMove = RoomLine(*game, strings);
        } else {
            _roomLineSeen = false;
        }
        const bool roomLineUp = !lastMove.empty();
        if (lastMove.empty() && session.GetPhase() == SessionPhase::Playing && !hand.Moves().empty()) {
            HandMove move = hand.Moves().back();
            if (move.kind == MoveKind::ConcealedKong) {
                move.tile = ShownKongTile(hand, move);
            }
            lastMove = MoveText(strings, move, hand.SeatWind(move.seat), hand.GetSettings().rules);
        }
        vars.Set(Ids::lastMove, StringView(lastMove));
        SetFacts(MakeHudFacts(match, session, roomLineUp));

        const auto plates = MakeSeatPlates(strings, session);
        const CenterPanelText panel = MakeCenterPanel(strings, session, match);
        vars.Set(Ids::panelRound, StringView(panel.round));
        vars.Set(Ids::panelWall, StringView(panel.wallText));
        const String counters = TableCountersText(strings, hand);
        vars.Set(Ids::tableCounters, StringView(counters));
        UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::Counters, !counters.empty());
        UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::Furiten, ShowsFuriten(session, hand));
        for (int position = 0; position < kSeatCount; ++position) {
            const CenterPanelSeat& side = panel.seats[position];
            vars.Set(IndexedName("plateName", position), StringView(plates[position].name));
            vars.Set(IndexedName("panelWind", position), StringView(side.wind));
            vars.Set(IndexedName("panelScore", position), side.score);
        }
    }

    void MahjongHudComponent::SetFacts(const HudFacts& facts) {
        if (facts != _facts) {
            _facts = facts;
            _factsMoved = true;
        }
    }

    void MahjongHudComponent::AnnounceFacts() {
        if (_factsMoved) {
            _factsMoved = false;
            HudFactsChangedEvent::Emit();
        }
    }

    void MahjongHudComponent::PublishSeatKinds() {
        UIVars& vars = CoreManager::GetUIVars();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            vars.Set(IndexedName("seatKind", seat), KindId(_pending[seat]));
        }
        PublishSeatLevels();
    }

    void MahjongHudComponent::PublishSeatLevels() {
        // A person's seat keeps its level, only not shown
        UIVars& vars = CoreManager::GetUIVars();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const StringView text = LevelText(_pendingLevels[seat]);
            vars.Set(IndexedName("seatLevel", seat), text);
            UICanvasComponent::SetElementVisibleByName(GetScene(), IndexedName("SeatLevel", seat), _pending[seat] == SeatKind::Computer);
        }
    }

    const RuleSet& MahjongHudComponent::PendingRuleSet(const MahjongGame& game) const noexcept {
        const RulePreset* preset = FindRulePreset(_pendingRules.Empty() ? kClassicRulesName : _pendingRules.ToStringView());
        return preset != nullptr ? preset->rules : game.GetSettings().rules;
    }

    void MahjongHudComponent::PublishHandsChoice(const MahjongGame& game) const {
        const RuleSet& rules = PendingRuleSet(game);
        UIVars& vars = CoreManager::GetUIVars();
        // A number the panel does not offer selects no segment
        const Optional<MatchLength> length = MatchLengthOf(rules, _pendingHands);
        vars.Set(Ids::handsChoice, length ? DefaultHandsOf(*length) : _pendingHands);
        vars.Set(Ids::setupHandsFull, MatchHandsOf(rules, MatchLength::Full));
        vars.Set(Ids::setupHandsShort, MatchHandsOf(rules, MatchLength::Short));
    }

    StringView MahjongHudComponent::PendingRules() const noexcept {
        const MahjongGame* game = MahjongGame::GetActive();
        if (!_setupShown && game != nullptr) {
            return RulesNameOf(game->GetSettings());
        }
        return _pendingRules.Empty() ? kClassicRulesName : _pendingRules.ToStringView();
    }

    void MahjongHudComponent::PublishRulesChoice() {
        const UIStrings& strings = CoreManager::GetUIStrings();
        _setupRulesStrings = strings.GetVersion();
        const StringView name = _pendingRules.Empty() ? kClassicRulesName : _pendingRules.ToStringView();
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::setupRules, name);
        vars.Set(Ids::setupRulesLine, StringView(RulePresetLine(strings, name)));
    }

    void MahjongHudComponent::ReadPendingRules(MahjongGame& game) {
        // Behind another screen the button cannot be pressed: such an event is out of date
        if (game.IsRulesOpen() || game.IsOptionsOpen() || game.IsOnlineOpen()) {
            return;
        }
        MahjongSettings settings = game.GetSettings();
        if (const RulePreset* preset = FindRulePreset(PendingRules())) {
            ApplyPreset(settings, *preset);
        }
        _rulesPreview = settings;
        _rulesPage = 0;
        game.OpenRules();
    }

    void MahjongHudComponent::PublishLanguage(const MahjongGame& game) const {
        CoreManager::GetUIVars().Set(Ids::language, game.GetLanguage().ToStringView());
    }

    void MahjongHudComponent::PublishSpeedChoice(const MahjongGame& game) const {
        const StringView text = SpeedText(game.GetAnimationSpeed());
        CoreManager::GetUIVars().Set(Ids::speedChoice, text);
    }

    void MahjongHudComponent::PublishSoundChoice(const MahjongGame& game) const {
        CoreManager::GetUIVars().Set(Ids::soundChoice, SoundLevelText(game.GetSoundLevel()));
    }

    void MahjongHudComponent::PublishThemeChoice(const MahjongGame& game) const {
        CoreManager::GetUIVars().Set(Ids::themeChoice, game.GetTheme().ToStringView());
    }

    void MahjongHudComponent::PublishHome(const MahjongGame* game) {
        const bool open = game != nullptr && game->IsSetupOpen() && game->IsHomeOpen();
        if (open != _homeShown) {
            _homeShown = open;
            UICanvasComponent::SetVisibleByName(GetScene(), Ids::Home, open);
        }
        const bool offerContinue = open && game->CanContinue();
        if (offerContinue != _homeContinueShown) {
            _homeContinueShown = offerContinue;
            // One large primary button: `Continue`, with `Play` a small one beside it, or `Play`
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::HomeContinue, offerContinue);
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::HomePlaySmall, offerContinue);
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::HomePlay, !offerContinue);
        }
    }

    void MahjongHudComponent::PublishSetup(const MahjongGame* game) {
        const bool open = game != nullptr && game->IsSetupOpen() && !game->IsHomeOpen();
        if (open && !_setupShown) {
            _pending = game->GetSeats();
            _pendingLevels = game->GetLevels();
            PublishSeatKinds();
            // While the saved match is on offer the panel shows its rules, as it shows its seats and length
            _pendingRules = (game->CanContinue() ? game->GetLocalMatch().GetSettings() : game->GetSettings()).rulesName;
            const MahjongSettings& kept = game->GetSettings();
            const Optional<MatchLength> length = MatchLengthOf(kept.rules, kept.handsPerMatch);
            _pendingHands = length ? MatchHandsOf(PendingRuleSet(*game), *length) : kept.handsPerMatch;
            PublishHandsChoice(*game);
            PublishRulesChoice();
            PublishLanguage(*game);
        } else if (open && _setupRulesStrings != CoreManager::GetUIStrings().GetVersion()) {
            PublishRulesChoice();
        }
        if (open != _setupShown) {
            _setupShown = open;
            UICanvasComponent::SetVisibleByName(GetScene(), Ids::Setup, open);
        }
        const bool offerContinue = open && game->CanContinue();
        if (offerContinue != _continueShown) {
            _continueShown = offerContinue;
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::Continue, offerContinue);
        }
    }

    void MahjongHudComponent::PublishOptions(const MahjongGame* game) {
        const bool open = game != nullptr && game->IsOptionsOpen();
        // A room has no practice, and its table may come or go with the page up; a closing page keeps what it showed
        if (open && game->IsOnlineTable() != _practiceButtonHidden) {
            _practiceButtonHidden = game->IsOnlineTable();
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::OptionsPractice, !_practiceButtonHidden);
        }
        if (open == _optionsShown) {
            return;
        }
        _optionsShown = open;
        if (open) {
            // The rows show what the game has now; the hints row is published by the hints component while the page is open
            PublishLanguage(*game);
            PublishSpeedChoice(*game);
            PublishSoundChoice(*game);
            PublishThemeChoice(*game);
        }
        UICanvasComponent::SetVisibleByName(GetScene(), Ids::Options, open);
    }

    void MahjongHudComponent::ShowScoreLines(int count) {
        Scene& scene = GetScene();
        for (int i = eastl::min(count, _shownLines); i < eastl::max(count, _shownLines); ++i) {
            UICanvasComponent::SetElementVisibleByName(scene, PoolString::Intern(Format("ScoreLine{}", i)), i < count);
        }
        _shownLines = count;
    }

    void MahjongHudComponent::PublishWinningTiles(const Vector<Tile>& tiles) {
        Scene& scene = GetScene();
        const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(scene, Ids::HandOver);
        ASSERT(canvas != nullptr, "PublishWinningTiles: the node HandOver has no canvas");
        const int count = static_cast<int>(tiles.size());
        for (int i = 0; i < kMaxWinningTiles; ++i) {
            const bool has = i < count;
            if (has) {
                UIElement* element = canvas ? canvas->GetRoot().FindByName(IndexedName("WinTile", i)) : nullptr;
                UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
                ASSERT(image != nullptr, "PublishWinningTiles: the scene file has no UIImageComponent on WinTile<N> for a tile of the winning hand");
                if (image != nullptr) {
                    image->sprite = PoolString::Intern(SpriteName(tiles[static_cast<size_t>(i)]));
                }
            }
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("WinTile", i), has);
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("WinTileMark", i), has && i + 1 == count);
        }
        UICanvasComponent::SetElementVisibleByName(scene, Ids::WinTiles, count > 0);
    }

    void MahjongHudComponent::PublishIndicators(const HandModel& hand, Seat shown) {
        Scene& scene = GetScene();
        const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(scene, Ids::HandOver);
        ASSERT(canvas != nullptr, "PublishIndicators: the node HandOver has no canvas");
        const bool doraWall = hand.GetSettings().rules.doraWall;
        const DoraIndicators dora = doraWall ? hand.OpenDoraIndicators() : DoraIndicators{};
        const DoraIndicators ura = IsSeat(shown) && hand.GetHand(shown).callingDeclared ? RevealedUraIndicators(hand) : DoraIndicators{};
        const auto publishRow = [&scene, &canvas](const char* prefix, const DoraIndicators& row) {
            for (int i = 0; i < static_cast<int>(kMostDoraIndicators); ++i) {
                const bool has = i < static_cast<int>(row.size());
                if (has) {
                    UIElement* element = canvas ? canvas->GetRoot().FindByName(IndexedName(prefix, i)) : nullptr;
                    UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
                    ASSERT(image != nullptr, "PublishIndicators: the scene file has no UIImageComponent on an indicator tile");
                    if (image != nullptr) {
                        image->sprite = PoolString::Intern(SpriteName(row[static_cast<size_t>(i)]));
                    }
                }
                UICanvasComponent::SetElementVisibleByName(scene, IndexedName(prefix, i), has);
            }
        };
        // The row of the winning tiles holds them in every view but the portrait one, whose card does; the variants of the node choose
        publishRow("Dora", dora);
        publishRow("Ura", ura);
        publishRow("CardDora", dora);
        publishRow("CardUra", ura);
        for (const PoolString name : {PoolString(Ids::DoraLead), PoolString(Ids::DoraWord), PoolString(Ids::DoraCard)}) {
            UICanvasComponent::SetElementVisibleByName(scene, name, doraWall);
        }
        for (const PoolString name : {PoolString(Ids::UraLead), PoolString(Ids::UraWord), PoolString(Ids::CardUraLead), PoolString(Ids::CardUraWord)}) {
            UICanvasComponent::SetElementVisibleByName(scene, name, !ura.empty());
        }
        if (doraWall) {
            UICanvasComponent::SetElementVisibleByName(scene, Ids::WinTiles, true);
        }
    }

    void MahjongHudComponent::PublishHandOver(const MahjongGame& game) {
        const Match& match = game.GetMatch();
        const TableSession& session = game.GetSession();
        const OnlineClient* room = game.IsOnlineTable() ? game.FindOnline() : nullptr;
        const HandSettlement settlement = ShownSettlement(game);
        const FixedVector<Seat, kSeatCount> winners = WinnersOf(settlement);
        const size_t page = WinnerPageOf(session);
        const Seat shown = page < winners.size() ? winners[page] : settlement.winner;
        const UIStrings& strings = CoreManager::GetUIStrings();
        const ScoreTable table = FormatScoreTable(strings, settlement, match.Hand().Result().value_or(HandResult{}), match.ScoresOnceSettled(settlement), SeatWho(session),
                                                  IsSeat(shown) ? &match.Hand().GetHand(shown) : nullptr, match.GetSettings(), shown);

        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::handOverHeadline, StringView(table.headline));
        vars.Set(Ids::handOverSummary, StringView(table.summary));
        vars.Set(Ids::handOverRules, StringView(FormatRulesInForce(strings, match.GetSettings())));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const ScoreRow& row = table.rows[seat];
            const StringView cells[] = {row.name, row.wind, row.hand, row.change, row.total};
            for (int column = 0; column < static_cast<int>(std::size(cells)); ++column) {
                vars.Set(PoolString::Intern(Format("handOverCell{}_{}", seat, column)), cells[column]);
            }
            UICanvasComponent::SetElementVisibleByName(GetScene(), IndexedName("WinnerRow", seat), seat == table.winner);
        }
        PublishWinningTiles(table.winningTiles);
        PublishIndicators(match.Hand(), shown);
        for (int i = 0; i < kMaxScoreLines; ++i) {
            const bool has = i < static_cast<int>(table.lines.size());
            vars.Set(PoolString::Intern(Format("scoreLine{}", i)), has ? StringView(table.lines[i]) : StringView());
        }
        ShowScoreLines(static_cast<int>(table.lines.size()));
        const StringView button = page + 1 < winners.size() ? "handover.nextWinner" : match.EndsMatch(settlement) ? "handover.finish" : "handover.next";
        vars.Set(Ids::handOverButton, StringView(Tr(strings, button)));
        // The plate has one tally row. In a room it is the ready check (`PublishRoomTally`), so the hand's coach tally is not shown here (the
        // match-over screen shows the match tally in a room too)
        if (room != nullptr) {
            SetNextHandDisabled(page + 1 >= winners.size() && !CanSendNextHand(*room));  // a winner left is turned to with no server
        } else {
            const CoachLedger& coach = game.GetCoach();
            const MoveContext context = game.CoachContext();
            PublishTallyRow(game.CoachActive() ? FormatCoachTally(strings, coach.HandTallyOf(HandKeyOf(context)), coach.MatchTallyOf(context.startCount)) : String());
            SetNextHandDisabled(false);
        }
        UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::ReviewHand, game.ReviewOffered());
    }

    void MahjongHudComponent::PublishRoomTally(const MahjongGame& game) {
        const OnlineClient* room = game.FindOnline();
        if (room == nullptr) {
            return;
        }
        const TableSession& session = game.GetSession();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const uint64_t clockVersion = room->TurnClock().Version();
        if (_roomTallyPublished && _roomTallyOf == &session && _roomTallyVersion == session.Version() && _roomTallyStrings == strings.GetVersion() && _roomTallyClock == clockVersion) {
            return;
        }
        _roomTallyOf = &session;
        _roomTallyVersion = session.Version();
        _roomTallyStrings = strings.GetVersion();
        _roomTallyClock = clockVersion;
        _roomTallyPublished = true;
        PublishTallyRow(RoomTallyText(strings, *room));
    }

    void MahjongHudComponent::PublishTallyRow(const String& tally) {
        CoreManager::GetUIVars().Set(Ids::handOverCoach, StringView(tally));
        UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::HandCoachRow, !tally.empty());
    }

    String MahjongHudComponent::ReadyText(const UIStrings& strings, const OnlineTable& table) {
        int ready = 0;
        for (const bool seat : table.ready) {
            ready += seat ? 1 : 0;
        }
        if (ready == 0) {
            return {};
        }
        return Tr(strings, "online.table.ready", {{"n", Format("{}", ready)}, {"total", Format("{}", kSeatCount)}});
    }

    String MahjongHudComponent::RoomTallyText(const UIStrings& strings, const OnlineClient& client) {
        const OnlineTurnClock& clock = client.TurnClock();
        const String ready = ReadyText(strings, client.Table());
        String turn;
        if (clock.SecondsLeft()) {
            turn = TimeLeftText(strings, *clock.SecondsLeft());
        } else if (clock.ComputerMoved()) {
            turn = Tr(strings, kOnlineComputerMovedKey);
        }
        if (turn.empty()) {
            return ready;
        }
        return ready.empty() ? turn : Tr(strings, kOnlineReadyAndKey, {{"ready", ready}, {"text", turn}});
    }

    bool MahjongHudComponent::CanSendNextHand(const OnlineClient& client) {
        if (client.Stage() != OnlineStage::Game) {
            return false;
        }
        const auto& actions = client.Table().actions;
        return eastl::any_of(actions.begin(), actions.end(), [](const ControlAction& listed) { return listed.nextHand; });
    }

    void MahjongHudComponent::SetNextHandDisabled(bool disabled) {
        const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(GetScene(), Ids::HandOverAction);
        UIElement* button = canvas ? canvas->GetRoot().FindByName(Ids::NextHand) : nullptr;
        if (UIInputClicker* clicker = button != nullptr ? button->GetComponent<UIInputClicker>() : nullptr) {
            clicker->disabled = disabled;
        }
    }

    void MahjongHudComponent::ShowHandOver(bool shown, bool buttons) {
        Scene& scene = GetScene();
        UICanvasComponent::SetVisibleByName(scene, Ids::HandOver, shown);
        UICanvasComponent::SetVisibleByName(scene, Ids::HandOverAction, buttons);
        if (!shown) {
            SetNextHandDisabled(false);  // a room's ready check is over with the plate
        }
        // The score table is a screen of its own (no dim, so the hands stay visible): HudMenu (New game, Options) goes while it is up.
        // The standings (MatchOver) are a Screen canvas whose dim covers the whole window, so they need nothing.
        ShowHudMenu();
    }

    void MahjongHudComponent::ShowHudMenu() {
        const MahjongGame* game = MahjongGame::GetActive();
        const bool covered = game != nullptr && (game->IsReviewOpen() || game->IsPracticeOpen() || game->IsTutorialOpen());
        UICanvasComponent::SetVisibleByName(GetScene(), Ids::HudMenu, !_handOverShown && !_rulesShown && !covered);
    }

    void MahjongHudComponent::PublishOwnTables(const MahjongGame* game) {
        const bool open = game != nullptr && (game->IsPracticeOpen() || game->IsTutorialOpen());
        if (open != _ownTableShown) {
            _ownTableShown = open;
            ShowHudMenu();
        }
    }

    void MahjongHudComponent::PublishRulesPage() {
        Scene& scene = GetScene();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const RulesPage page = FormatRulesPage(strings, _rulesSettings, _rulesPage);
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::rulesTitle, StringView(page.title));
        vars.Set(Ids::rulesPager, StringView(RulesPagerText(strings, _rulesSettings, _rulesPage)));
        for (int i = 0; i < kRulesMaxLines; ++i) {
            const bool has = i < static_cast<int>(page.lines.size());
            vars.Set(IndexedName("rulesLine", i), has ? StringView(page.lines[static_cast<size_t>(i)]) : StringView());
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("RulesLine", i), has);
        }
        for (int i = 0; i < kRulesMaxItems; ++i) {
            const bool has = i < static_cast<int>(page.items.size());
            vars.Set(IndexedName("rulesItem", i), has ? StringView(page.items[static_cast<size_t>(i)]) : StringView());
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("RulesItem", i), has);
        }
        for (int row = 0; row < kRulesMaxItems / kRulesItemColumns; ++row) {
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("RulesItemRow", row), row * kRulesItemColumns < static_cast<int>(page.items.size()));
        }
        const IntrusivePtr<UICanvasComponent> rulesCanvas = FindCanvasOf(scene, Ids::Rules);
        ASSERT(rulesCanvas != nullptr, "PublishRulesPage: the node Rules has no canvas");
        for (int row = 0; row < kRulesMaxTileRows; ++row) {
            const bool hasRow = row < static_cast<int>(page.tileRows.size());
            const int count = hasRow ? static_cast<int>(page.tileRows[static_cast<size_t>(row)].size()) : 0;
            UICanvasComponent::SetElementVisibleByName(scene, IndexedName("RulesTileRow", row), hasRow);
            for (int column = 0; column < kRulesMaxRowTiles; ++column) {
                const PoolString name = IndexedName("RulesTile", row * kRulesMaxRowTiles + column);
                const bool has = column < count;
                if (has) {
                    UIElement* element = rulesCanvas ? rulesCanvas->GetRoot().FindByName(name) : nullptr;
                    UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
                    ASSERT(image != nullptr, "PublishRulesPage: the scene file has no UIImageComponent on RulesTile<N> for a tile of the page");
                    if (image != nullptr) {
                        image->sprite = PoolString::Intern(SpriteName(page.tileRows[static_cast<size_t>(row)][static_cast<size_t>(column)]));
                    }
                }
                UICanvasComponent::SetElementVisibleByName(scene, name, has);
            }
        }
        UICanvasComponent::SetElementVisibleByName(scene, Ids::RulesBack, _rulesPage > 0);
        UICanvasComponent::SetElementVisibleByName(scene, Ids::RulesNext, _rulesPage + 1 < RulesPageCount(_rulesSettings));
    }

    void MahjongHudComponent::PublishRules(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongHud::PublishRules");
        const bool open = game != nullptr && game->IsRulesOpen();
        if (!open) {
            _rulesPage = 0;
            _rulesPreview.reset();
        }
        if (open) {
            const uint64_t stringsVersion = CoreManager::GetUIStrings().GetVersion();
            const Match& match = game->GetMatch();
            const MahjongSettings& table = match.GetPhase() == MatchPhase::NotStarted ? game->GetSettings() : match.GetSettings();
            const MahjongSettings& settings = _rulesPreview ? *_rulesPreview : table;
            // Another table's pages may be fewer than the ones the page number was counted in
            _rulesPage = eastl::min(_rulesPage, RulesPageCount(settings) - 1);
            if (!_rulesShown || _rulesPublishedPage != _rulesPage || _rulesStrings != stringsVersion || !GiveSameRulesPages(_rulesSettings, settings)) {
                _rulesPublishedPage = _rulesPage;
                _rulesStrings = stringsVersion;
                _rulesSettings = settings;
                PublishRulesPage();
            }
        }
        if (open != _rulesShown) {
            _rulesShown = open;
            Scene& scene = GetScene();
            UICanvasComponent::SetVisibleByName(scene, Ids::Rules, open);
            UICanvasComponent::SetVisibleByName(scene, Ids::RulesAction, open);
            ShowHudMenu();
        }
    }

    void MahjongHudComponent::PublishReviewPage(const MahjongGame& game, const HandReview& review) {
        Scene& scene = GetScene();
        const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(scene, Ids::Review);
        ASSERT(canvas != nullptr, "PublishReviewPage: the node Review has no canvas");
        if (canvas == nullptr) {
            return;
        }
        const ReviewPage page = FormatReviewPage(CoreManager::GetUIStrings(), review, _reviewPage, SeatWho(game.GetSession()));
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::reviewTitle, StringView(page.title));
        vars.Set(Ids::reviewPager, StringView(page.pager));
        vars.Set(Ids::reviewVerdict, StringView(page.verdict));
        UIElement& root = canvas->GetRoot();
        if (UIElement* verdict = root.FindByName(Ids::ReviewVerdict)) {
            SetColorToken(*verdict, verdict->color, page.differs ? PoolString(ColorTokenIds::danger) : PoolString(ColorTokenIds::surfaceRaised));
        }
        const auto publishTiles = [&](const char* trayName, const char* tileName, const Vector<Tile>& tiles, int capacity) {
            const int count = static_cast<int>(tiles.size());
            ASSERT(count <= capacity, "PublishReviewPage: more tiles than the scene file has pictures for");
            for (int i = 0; i < capacity; ++i) {
                const PoolString name = IndexedName(tileName, i);
                const bool has = i < count;
                if (has) {
                    UIElement* element = root.FindByName(name);
                    UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
                    ASSERT(image != nullptr, "PublishReviewPage: the scene file has no UIImageComponent on a picture of the tray");
                    if (image != nullptr) {
                        image->sprite = PoolString::Intern(SpriteName(tiles[static_cast<size_t>(i)]));
                    }
                }
                canvas->SetElementVisible(name, has);
            }
            canvas->SetElementVisible(PoolString::Intern(trayName), count > 0);
        };
        publishTiles("ReviewHandTray", "ReviewHand", page.hand, kReviewMaxHandTiles);
        publishTiles("ReviewOpenTray", "ReviewOpen", page.open, kReviewMaxOpenTiles);
        PublishHintCard(*canvas, kReviewCardNames, page.card, !page.card.title.empty());
        UICanvasComponent::SetElementVisibleByName(scene, Ids::ReviewBack, _reviewPage > 0);
        UICanvasComponent::SetElementVisibleByName(scene, Ids::ReviewNext, _reviewPage + 1 < ReviewPageCount(review));
    }

    void MahjongHudComponent::PublishReview(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongHud::PublishReview");
        const HandReview* review = game != nullptr ? game->GetReview() : nullptr;
        const bool open = review != nullptr;
        if (open) {
            _reviewPage = eastl::clamp(_reviewPage, 0, eastl::max(ReviewPageCount(*review) - 1, 0));
            const uint64_t stringsVersion = CoreManager::GetUIStrings().GetVersion();
            if (!_reviewShown || _reviewPublishedPage != _reviewPage || _reviewStrings != stringsVersion || _reviewBuilt != game->ReviewsBuilt()) {
                _reviewPublishedPage = _reviewPage;
                _reviewStrings = stringsVersion;
                _reviewBuilt = game->ReviewsBuilt();
                PublishReviewPage(*game, *review);
            }
        } else {
            _reviewPage = 0;
        }
        if (open != _reviewShown) {
            _reviewShown = open;
            Scene& scene = GetScene();
            UICanvasComponent::SetVisibleByName(scene, Ids::Review, open);
            UICanvasComponent::SetVisibleByName(scene, Ids::ReviewAction, open);
            ShowHudMenu();
        }
    }

    void MahjongHudComponent::PublishMatchOver(const MahjongGame& game) {
        const UIStrings& strings = CoreManager::GetUIStrings();
        const StandingsTable table = FormatStandings(strings, game.GetMatch(), SeatWho(game.GetSession()));
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::matchOverHeadline, StringView(table.headline));
        vars.Set(Ids::matchOverRules, StringView(FormatRulesInForce(strings, game.GetMatch().GetSettings())));
        for (Seat row = 0; row < kSeatCount; ++row) {
            const StandingRow& standing = table.rows[row];
            vars.Set(IndexedName("standingPlace", row), StringView(Format("{}", standing.place)));
            vars.Set(IndexedName("standingName", row), StringView(standing.name));
            vars.Set(IndexedName("standingScore", row), StringView(standing.score));
            UICanvasComponent::SetElementVisibleByName(GetScene(), IndexedName("StandingFirst", row), standing.first);
        }
        const CoachTally coach = game.CoachActive() ? game.GetCoach().MatchTallyOf(game.CoachContext().startCount) : CoachTally{};
        const OnlineClient* room = game.IsOnlineTable() ? game.FindOnline() : nullptr;
        const Optional<RatingRecord> rating = room != nullptr ? room->MatchRating() : std::nullopt;
        // Beside the rating the tally is in its short words: the long ones leave the row no room for both
        const StringView tallyKey = rating ? "coach.tally.short" : "coach.tally.match";
        const String row = OnlineMatchOverLine(strings, rating, CoachTallyText(strings, CoachTally{}, coach, tallyKey, tallyKey));
        vars.Set(Ids::matchOverCoach, StringView(row));
        UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::MatchCoachRow, !row.empty());
    }

    void MahjongHudComponent::PublishEndScreens(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongHud::PublishEndScreens");
        const bool started = game != nullptr && game->GetMatch().GetPhase() != MatchPhase::NotStarted;
        const bool handOver = started && game->GetSession().GetPhase() == SessionPhase::HandOver;
        const bool matchOver = started && game->GetMatch().GetPhase() == MatchPhase::Finished;
        if (handOver || matchOver) {
            const uint64_t stringsVersion = CoreManager::GetUIStrings().GetVersion();
            const bool coachOn = game->CoachActive();
            if (!_endScreenPublished || _endScreenOf != &game->GetSession() || _endScreenVersion != game->GetSession().Version() || _endScreenStrings != stringsVersion || _endScreenCoach != coachOn) {
                _endScreenOf = &game->GetSession();
                _endScreenCoach = coachOn;
                _endScreenVersion = game->GetSession().Version();
                _endScreenStrings = stringsVersion;
                _endScreenPublished = true;
                if (handOver) {
                    PublishHandOver(*game);
                } else {
                    PublishMatchOver(*game);
                }
            }
        } else {
            _endScreenPublished = false;
        }
        if (handOver && game->IsOnlineTable()) {
            PublishRoomTally(*game);
        } else {
            _roomTallyPublished = false;
        }
        // The score table waits while the table holds it back (a person's claim lost to a mahjong and the flight is on screen); the words
        // above are published at once
        const MahjongTableComponent* table = MahjongTableComponent::GetActive();
        const bool handOverShown = handOver && (table == nullptr || !table->HandOverHeld()) && !game->IsReviewOpen();
        const bool buttonsShown = handOverShown && !game->IsTutorialOpen();  // the tutorial's score table is only read
        if (handOverShown != _handOverShown || buttonsShown != _handOverButtonsShown) {
            _handOverShown = handOverShown;
            _handOverButtonsShown = buttonsShown;
            ShowHandOver(handOverShown, buttonsShown);
        }
        if (matchOver != _facts.matchOver) {
            HudFacts facts = _facts;
            facts.matchOver = matchOver;
            SetFacts(facts);
        }
    }

    void MahjongHudComponent::OnKeyDown(const SDLEvents::KeyDownEvent& event) {
        if (event.key == SDLK_ESCAPE && !event.repeat) {
            TakeEscape();
        }
    }

    bool MahjongHudComponent::TakeEscape() {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || game->IsOnlineOpen()) {
            return false;  // the online panel owns the press while it is up (`MahjongOnlineComponent`)
        }
        // The modal of the question covers the buttons of the end screens
        const MahjongUploadComponent* upload = MahjongUploadComponent::GetActive();
        const bool questionUp = upload != nullptr && upload->IsConsentShown();
        switch (TopBackScreen(*game)) {
            case BackScreen::None:
                return false;
            case BackScreen::Review:
                game->CloseReview();
                break;
            case BackScreen::Rules:
                game->CloseRules();
                break;
            case BackScreen::Stats:
                if (!game->GetStatsScreen().CancelReset()) {
                    game->CloseStats();
                }
                break;
            case BackScreen::Options:
                game->CloseOptions();
                break;
            case BackScreen::Setup:
                game->OpenHome();
                break;
            case BackScreen::Home:
                game->CloseSetup();
                break;
            case BackScreen::Practice:
                game->ClosePractice();
                break;
            case BackScreen::Tutorial:
                if (MahjongTutorialComponent* tutorial = MahjongTutorialComponent::GetActive()) {
                    tutorial->RequestSkip();  // applied at its update: the end of a tutorial changes what listens
                }
                break;
            case BackScreen::HandOver: {
                const MahjongTableComponent* table = MahjongTableComponent::GetActive();
                if (!questionUp && (table == nullptr || !table->HandOverHeld())) {
                    PressNextHand(*game);
                }
                break;
            }
            case BackScreen::Standings:
                if (!questionUp) {
                    PressNewGame(*game);
                }
                break;
            case BackScreen::Cover:
                break;  // taken with nothing done: no hand may be shown, and a Back nobody takes quits
        }
        return true;
    }

    void MahjongHudComponent::PressNewGame(MahjongGame& game) {
        if (game.IsOnlineTable()) {
            LeaveRoom(game);  // the end of the table, not the press, opens Home
        } else {
            game.OpenHome();
        }
    }

    void MahjongHudComponent::PressPlay(MahjongGame& game) {
        // The button is Home's, and a page over Home hides it: any other state makes the event out of date
        if (!game.IsSetupOpen() || !game.IsHomeOpen() || game.IsHomeCovered()) {
            return;
        }
        // The chosen preset goes into the settings whole, as `MahjongStart` does with the form's; a refusal puts the old settings back
        const MahjongSettings settingsBefore = game.GetSettings();
        game.ChooseRules(game.GetChosenRules());
        if (!game.StartRandomMatch().has_value()) {
            game.SetSettings(settingsBefore);
            LOG_WARNING("MahjongHudComponent: the match did not start, Home stays open");
        }
    }

    HandSettlement MahjongHudComponent::ShownSettlement(const MahjongGame& game) {
        const OnlineClient* room = game.IsOnlineTable() ? game.FindOnline() : nullptr;
        // A display hand cannot be scored (it lacks the other hands and what the room scored with, `src/Mahjong/Online/CLAUDE.md`): the
        // screen of a room shows the server's settlement whole, so the headline, the lines and the cells are one number
        return room != nullptr && room->Table().result.has_value() ? SettlementOf(room->Table()) : SettleHand(game.GetMatch().Hand());
    }

    size_t MahjongHudComponent::WinnerPageOf(const TableSession& session) const {
        const MoveContext hand = session.Context();
        const bool sameHand =
            _winnerPageOf == &session && _winnerPageHand.startCount == hand.startCount && _winnerPageHand.handsPlayed == hand.handsPlayed && _winnerPageHand.historySize == hand.historySize;
        return sameHand ? _winnerPage : 0;
    }

    bool MahjongHudComponent::ShowNextWinner(const MahjongGame& game) {
        const TableSession& session = game.GetSession();
        if (session.GetPhase() != SessionPhase::HandOver) {
            return false;
        }
        const size_t next = WinnerPageOf(session) + 1;
        if (next >= WinnersOf(ShownSettlement(game)).size()) {
            return false;
        }
        _winnerPage = next;
        _winnerPageOf = &session;
        _winnerPageHand = session.Context();
        _endScreenPublished = false;  // the score table is written again
        return true;
    }

    void MahjongHudComponent::PressNextHand(MahjongGame& game) {
        game.CloseReview();
        if (ShowNextWinner(game)) {
            return;
        }
        if (game.IsOnlineTable()) {
            SendNextHand(game);
            return;
        }
        // Out of date when the hand is no longer over (a control client played on, or a second click)
        if (game.GetSession().GetPhase() == SessionPhase::HandOver && !game.GetSession().NextHand().has_value()) {
            LOG_WARNING("MahjongHudComponent: the finished hand could not be settled");
        }
    }

    void MahjongHudComponent::LeaveRoom(MahjongGame& game) {
        if (_leaveSent) {
            return;  // the server has not answered yet: a second leave would only be refused
        }
        _leaveSent = game.GetOnline().Leave();
    }

    void MahjongHudComponent::SendNextHand(MahjongGame& game) {
        // None listed (already sent, the hand moved on, the link is down) and the click is ignored
        OnlineClient& client = game.GetOnline();
        const auto& actions = client.Table().actions;
        for (size_t i = 0; i < actions.size(); ++i) {
            if (actions[i].nextHand) {
                client.Act(i);
                return;
            }
        }
    }

    void MahjongHudComponent::OnAction(const InputEvents::ActionEvent& event) {
        BE_PROFILE_SCOPE("MahjongHud::OnAction");
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        const StringView action = event.action.ToStringView();
        // The buttons of these are hidden in the tutorial: nothing leads around its script, not even an event of a control client
        if (game->IsTutorialOpen() && (action == kNewGameAction || action == kOptionsAction || action == kNextHandAction || action == kReviewAction)) {
            return;
        }
        if (action == kNewGameAction) {
            PressNewGame(*game);
            return;
        }
        if (action == kOptionsAction) {
            // Under the form `Setup`, behind the rules or the statistics and in the practice the button cannot be pressed: such an event is out
            // of date. Home is the other page of the root menu: its button opens the page over it
            if (!(game->IsSetupOpen() && !game->IsHomeOpen()) && !game->IsRulesOpen() && !game->IsStatsOpen() && !game->IsPracticeOpen()) {
                game->OpenOptions();
            }
            return;
        }
        if (action == kPracticeAction) {
            // A button of `Options` or of Home: out of date while neither is up
            if ((game->IsOptionsOpen() || game->IsHomeOpen()) && game->CanPractice()) {
                game->OpenPractice();
            }
            return;
        }
        if (action == kPlayAction) {
            PressPlay(*game);
            return;
        }
        if (action == kHomeSetupAction) {
            // Out of date once Home is no longer the page, or while a page over it is open
            if (game->IsSetupOpen() && game->IsHomeOpen() && !game->IsHomeCovered()) {
                game->OpenSetup();
            }
            return;
        }
        if (action == kRulesAction) {
            // Under `Setup`, the online panel or the rules the button cannot be pressed: such an event is out of date. Over the score table
            // and the standings it is hidden, but an event of a control client is taken: the rules open over them
            if (game->IsOptionsOpen() || !game->IsTablePaused()) {
                game->CloseOptions();
                if (!game->IsRulesOpen()) {
                    _rulesPage = 0;  // the screen opens on its first page, whatever the order of the events
                    _rulesPreview.reset();
                }
                game->OpenRules();
            } else if (game->IsHomeOpen() && !game->IsHomeCovered()) {
                // Home has no table match of its own to show: the rules of the player's choice, as the form shows its pending ones
                _rulesPage = 0;
                _rulesPreview = RulesOfTheChoice(*game);
                game->OpenRules();
            }
            return;
        }
        if (action == kSetSpeedAction) {
            const StringView text = event.value.ToStringView();
            const Optional<AnimationSpeed> speed = TryParseSpeed(text);
            if (game->IsOptionsOpen() && speed) {
                game->SetAnimationSpeed(*speed);
                PublishSpeedChoice(*game);
            }
            return;
        }
        if (action == kSetSoundAction) {
            const Optional<SoundLevel> level = TryParseSoundLevel(event.value.ToStringView());
            if (game->IsOptionsOpen() && level) {
                game->SetSoundLevel(*level);
                PublishSoundChoice(*game);
            }
            return;
        }
        if (action == kSetThemeAction) {
            // An id the table does not have changes nothing, and `PublishThemeChoice` shows the theme the game really has
            if (game->IsOptionsOpen()) {
                game->SetTheme(event.value);
                PublishThemeChoice(*game);
            }
            return;
        }
        if (action == kSetLanguageAction) {
            // An id the table does not have changes nothing, and `PublishLanguage` shows the language the game really has
            if (game->IsOptionsOpen()) {
                game->SetLanguage(event.value);
                PublishLanguage(*game);
            }
            return;
        }
        if (action == kRulesNextAction || action == kRulesBackAction) {
            // A click after a control action closed the screen is out of date
            if (game->IsRulesOpen()) {
                _rulesPage = eastl::clamp(_rulesPage + (action == kRulesNextAction ? 1 : -1), 0, RulesPageCount(_rulesSettings) - 1);
            }
            return;
        }
        if (action == kReviewAction) {
            // Out of date in a room, with another screen up, in the practice (the local hand over is not on the table), while the plate
            // waits for the flying tile and when the hand has no decision
            const MahjongTableComponent* table = MahjongTableComponent::GetActive();
            if (game->IsTablePaused() || game->IsPracticeOpen() || !game->ReviewOffered() || (table != nullptr && table->HandOverHeld())) {
                return;
            }
            _reviewPage = 0;  // the screen opens on its first decision, whatever the order of the events
            _reviewPublishedPage = -1;
            game->OpenReview();
            return;
        }
        if (action == kReviewNextAction || action == kReviewBackAction) {
            // A click after a control action closed the screen is out of date
            if (game->IsReviewOpen()) {
                _reviewPage = eastl::clamp(_reviewPage + (action == kReviewNextAction ? 1 : -1), 0, ReviewPageCount(*game->GetReview()) - 1);
            }
            return;
        }
        if (action == kNextHandAction) {
            PressNextHand(*game);
            return;
        }
        // The rest belongs to the panel: a click that reached it while it is not open is out of date
        if (!game->IsSetupOpen()) {
            return;
        }
        if (action == kContinueAction) {
            if (game->IsHomeCovered()) {
                return;  // Home's button, out of date behind a page over it
            }
            game->ContinueMatch();
            return;
        }
        // The form's own actions: an event that came after the page went back to Home is out of date
        if (game->IsHomeOpen()) {
            return;
        }
        if (action == kSetRulesAction) {
            if (const RulePreset* preset = FindRulePreset(event.value.ToStringView())) {
                const Optional<MatchLength> length = MatchLengthOf(PendingRuleSet(*game), _pendingHands);
                _pendingRules = preset->name;
                if (length) {
                    _pendingHands = MatchHandsOf(preset->rules, *length);
                }
                PublishHandsChoice(*game);
                PublishRulesChoice();
            }
            return;
        }
        if (action == kSetupRulesAction) {
            ReadPendingRules(*game);
            return;
        }
        if (action == kStartAction) {
            // The pending choices become the game's only when the match began with them; a refusal puts the old ones back
            const SeatSetup seatsBefore = game->GetSeats();
            const SeatLevels levelsBefore = game->GetLevels();
            const MahjongSettings settingsBefore = game->GetSettings();
            MahjongSettings settings = settingsBefore;
            const RulePreset* rules = FindRulePreset(PendingRules());  // none for settings under a name no shipped preset has: they stay
            if (rules != nullptr) {
                ApplyPreset(settings, *rules);
            }
            settings.handsPerMatch = _pendingHands;  // after the preset, which brings the length of a full match
            game->SetSeats(_pending);
            game->SetLevels(_pendingLevels);
            game->SetSettings(settings);
            if (!game->StartRandomMatch().has_value()) {
                game->SetSeats(seatsBefore);
                game->SetLevels(levelsBefore);
                game->SetSettings(settingsBefore);
                LOG_WARNING("MahjongHudComponent: the match did not start, the seat choice stays open");
            } else if (rules != nullptr) {
                game->ChooseRules(rules->name.ToStringView());
            }
            return;
        }
        if (action == kSetHandsAction) {
            // Client text is never parsed into a number the panel does not offer
            const StringView value = event.value.ToStringView();
            if (value == kFullHandsId || value == kShortHandsId) {
                _pendingHands = MatchHandsOf(PendingRuleSet(*game), value == kFullHandsId ? MatchLength::Full : MatchLength::Short);
                PublishHandsChoice(*game);
            }
            return;
        }
        if (const Optional<Seat> levelSeat = SeatOfAction(action, kSetSeatLevelPrefix)) {
            const StringView text = event.value.ToStringView();
            if (const Optional<ComputerLevel> level = TryParseLevel(text)) {
                _pendingLevels[*levelSeat] = *level;
                PublishSeatLevels();
            }
            return;
        }
        const Optional<Seat> seat = SeatOfAction(action, kSetSeatPrefix);
        const Optional<SeatKind> kind = KindOfValue(event.value.ToStringView());
        if (seat && kind) {
            _pending[*seat] = *kind;
            PublishSeatKinds();
        }
    }

}  // namespace BECore::Mahjong
