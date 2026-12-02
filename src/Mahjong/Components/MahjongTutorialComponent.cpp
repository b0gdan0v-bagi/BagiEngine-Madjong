#include "MahjongTutorialComponent.h"

#include <BECore/Config/ConfigManager.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Reflection/OpenDeserializer.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Tutorial/TutorialHub.h>
#include <BECore/Tutorial/TutorialLibrary.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIStrings.h>
#include <Events/InputEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongTutorialComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/TapSelect.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto view = "view"_intern;  // the level of the context of the steps
        };

        /// The button `?` of `Setup`
        constexpr StringView kTutorialAction = "MahjongTutorial";

        /// The question of the tester upload is not up, nor about to be: its component has read the tester's choice
        bool NoQuestionPending() {
            const MahjongUploadComponent* upload = MahjongUploadComponent::GetActive();
            return upload == nullptr || (upload->HasReadChoice() && !upload->IsConsentShown());
        }

        /// The box around the discard blocks of the four seats
        Rect DiscardGround(const TableLayout& layout) {
            Rect box = layout.zones.discards[0];
            for (const Rect& block : layout.zones.discards) {
                const float right = eastl::max(box.x + box.w, block.x + block.w);
                const float bottom = eastl::max(box.y + box.h, block.y + block.h);
                box.x = eastl::min(box.x, block.x);
                box.y = eastl::min(box.y, block.y);
                box.w = right - box.x;
                box.h = bottom - box.y;
            }
            return box;
        }

    }  // namespace

    MahjongTutorialComponent* MahjongTutorialComponent::s_active = nullptr;

    MahjongTutorialComponent::~MahjongTutorialComponent() {
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongTutorialComponent::OnAttached() {
        s_active = this;
        for (int i = 0; i < kButtonCount; ++i) {
            _buttonElements[static_cast<size_t>(i)] = PoolString::Intern(SpecOf(static_cast<ButtonKind>(i)).element);
        }
        SubscribeInScene<InputEvents::ActionEvent, &MahjongTutorialComponent::OnAction>(this);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongTutorialComponent::OnUpdate>(this);

        ConfigManager& configs = CoreManager::GetConfigManager();
        if (!configs.HasConfig(kTutorialStepsName) || !configs.HasConfig(kTutorialScriptName)) {
            LOG_WARNING("MahjongTutorialComponent: no configs '{}' and '{}', there is no tutorial", kTutorialStepsName, kTutorialScriptName);
            return;
        }
        auto library = LoadTutorialLibrary(kTutorialStepsName);  // which logs why it refuses
        const auto reader = configs.CreateDeserializer(kTutorialScriptName);
        if (!library || !reader) {
            LOG_ERROR("MahjongTutorialComponent: the tutorial cannot be read, there is none");
            return;
        }
        TutorialScriptParse parse = ParseTutorialScript(*reader, kTutorialScriptName);
        if (!parse.Ok()) {
            for (const String& error : parse.errors) {
                LOG_ERROR("MahjongTutorialComponent: the hand of the tutorial is refused, there is no tutorial: {}", error);
            }
            return;
        }
        Use(std::move(*library), std::move(parse.script));
    }

    void MahjongTutorialComponent::Use(TutorialLibrary library, TutorialScript script) {
        _runner.reset();
        _context.reset();
        _game = nullptr;  // the next update makes the runner
        _library = MakeUnique<TutorialLibrary>(std::move(library));
        _script = std::move(script);
        _context.emplace(_library->context);
        if (const auto level = _library->context.IndexOf(PoolString(Ids::view).ToStringView())) {
            _context->Set(*level, _facts);
        }
    }

    void MahjongTutorialComponent::OnAction(const InputEvents::ActionEvent& event) {
        // Only noted: a start and the end of a run connect and disconnect event subscriptions, which no handler of an event may do
        if (event.action.ToStringView() == kTutorialAction) {
            _openAsked = true;
        }
    }

    void MahjongTutorialComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& /*event*/) {
        BE_PROFILE_SCOPE("MahjongTutorial::OnUpdate");
        MahjongGame* game = MahjongGame::GetActive();
        BindTo(game);
        if (game == nullptr) {
            _skipAsked = false;
            _openAsked = false;
            return;
        }
        ApplyRequests(*game);
        if (_runner) {
            FollowRun(*game);
            OfferWhenDue(*game);
            HoldTable(*game);
        }
    }

    void MahjongTutorialComponent::BindTo(MahjongGame* game) {
        if (game == _game) {
            return;
        }
        _runner.reset();
        _game = game;
        _factsKey.reset();
        _seen = TutorialRun::None;
        _ownsTable = false;
        _offerRefused = false;
        if (game != nullptr && _library) {
            _runner = MakeUnique<TutorialRunner>(*_library, *this, game->GetTutorialProgress(), CoreManager::GetUIStrings());
            _runner->AttachTo(CoreManager::GetTutorials());
        }
    }

    void MahjongTutorialComponent::ApplyRequests(MahjongGame& game) {
        if (_skipAsked) {
            _skipAsked = false;
            // With a run, `FollowRun` ends its table
            if (!_runner || !_runner->Skip()) {
                game.EndTutorial();
            }
        }
        if (!_openAsked) {
            return;
        }
        _openAsked = false;
        if (!_runner || !game.IsSetupOpen() || game.IsOnlineOpen()) {
            return;  // out of date: the button is not on screen
        }
        if (Running() == TutorialRun::Offer) {
            _runner->Advance();  // the offer is accepted: `FollowRun` begins the hand
            _seen = TutorialRun::Offer;
        } else {
            _runner->Stop();
            BeginGuidedHand();
        }
    }

    void MahjongTutorialComponent::FollowRun(MahjongGame& game) {
        TutorialRun running = Running();
        const bool offerGone = running == TutorialRun::Offer && (!game.IsSetupOpen() || game.IsOnlineOpen() || !game.IsTutorialOfferDue());
        const bool handGone = running == TutorialRun::GuidedHand && !game.IsTutorialOpen();
        if (offerGone || handGone) {
            _runner->Stop();
            _seen = TutorialRun::None;
            running = TutorialRun::None;
        }
        if (_seen == TutorialRun::Offer && running == TutorialRun::None) {
            // Over by itself: a skip declines, and only a completed offer is a yes
            const TutorialRecord* offer = _runner->GetProgress().Find(TutorialStepNames::offer);
            if (offer != nullptr && offer->state == TutorialRecordState::Completed) {
                BeginGuidedHand();
                running = Running();
            }
        }
        if (_ownsTable && (running != TutorialRun::GuidedHand || !game.IsTutorialOpen())) {
            _ownsTable = false;
            game.EndTutorial();  // nothing when something else has closed the table
        }
        _seen = running;
    }

    void MahjongTutorialComponent::OfferWhenDue(MahjongGame& game) {
        if (_offerRefused || Running() != TutorialRun::None || !game.IsTutorialOfferDue() || !game.IsSetupOpen() || game.IsOnlineOpen() || !NoQuestionPending()) {
            return;
        }
        // A replay: an offer left unanswered by an earlier visit has its step marked as shown, and a start would pass it over
        if (const auto started = _runner->Replay(TutorialStepNames::offer); !started.has_value()) {
            _offerRefused = true;
            LOG_WARNING("MahjongTutorialComponent: the tutorial is not offered: {}", started.error().message);
            return;
        }
        _seen = TutorialRun::Offer;
    }

    void MahjongTutorialComponent::BeginGuidedHand() {
        if (const auto started = _runner->Replay(TutorialStepNames::firstHand); !started.has_value()) {
            LOG_WARNING("MahjongTutorialComponent: the guided hand does not start: {}", started.error().message);
        }
    }

    void MahjongTutorialComponent::HoldTable(MahjongGame& game) const {
        if (Running() != TutorialRun::GuidedHand || !game.IsTutorialOpen()) {
            return;
        }
        const bool released = _runner->GetPhase() == TutorialPhase::Active && !_runner->GetStep()->confirm;
        game.GetTutorialTable().SetHeld(!released);
    }

    TutorialRun MahjongTutorialComponent::Running() const {
        const TutorialDefinition* tutorial = _runner ? _runner->GetTutorial() : nullptr;
        if (tutorial == nullptr) {
            return TutorialRun::None;
        }
        return tutorial->id.ToStringView() == TutorialStepNames::offer ? TutorialRun::Offer : TutorialRun::GuidedHand;
    }

    const Context* MahjongTutorialComponent::GetTutorialContext() {
        MahjongGame* game = MahjongGame::GetActive();
        if (!_context.has_value() || game == nullptr || game != _game || !game->IsTutorialOpen()) {
            return nullptr;
        }
        RefreshFacts(*game);
        return &*_context;
    }

    void MahjongTutorialComponent::RefreshFacts(MahjongGame& game) {
        const MahjongTableComponent* table = MahjongTableComponent::GetActive();
        const TutorialTable& tutorial = game.GetTutorialTable();
        const TableSession& session = tutorial.GetSession();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const FactsKey key{&session, session.StartCount(), session.Version(), strings.GetVersion(), table != nullptr && table->DeclareNext(), table != nullptr && table->TapToSelect()};
        if (_factsKey == key) {
            return;
        }
        _factsKey = key;
        const HandModel& hand = tutorial.GetMatch().Hand();
        const TableView view = MakeTableView(hand, kTutorialPerson);
        HandSettlement settlement;
        const ScoreBreakdown* winner = nullptr;
        if (hand.GetPhase() == Phase::Finished) {
            settlement = SettleHand(hand);  // every hand lies open now
            winner = IsSeat(settlement.winner) ? &settlement.breakdowns[settlement.winner] : nullptr;
        }
        _facts =
            MakeTutorialFacts({.view = view, .counts = tutorial.Counts(), .next = tutorial.NextPersonMove(), .winner = winner, .declaring = key.declaring, .tapToSelect = key.tapToSelect}, strings);
    }

    bool MahjongTutorialComponent::HasTutorialSituation(PoolString name) const {
        return name == TutorialStepNames::deal || name == TutorialStepNames::at;
    }

    bool MahjongTutorialComponent::PrepareTutorialSituation(PoolString name, StringView argument) {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || game != _game) {
            return false;
        }
        if (name == TutorialStepNames::deal) {
            if (!game->OpenTutorial(_script)) {
                return false;
            }
            game->GetTutorialTable().SetHeld(true);  // the first step is read
            _ownsTable = true;
            return true;
        }
        return name == TutorialStepNames::at && game->GetTutorialTable().FastForward(argument);
    }

    Optional<Rect> MahjongTutorialComponent::GetTutorialRect(PoolString name) {
        MahjongGame* game = MahjongGame::GetActive();
        const MahjongTableComponent* table = MahjongTableComponent::GetActive();
        if (game == nullptr || table == nullptr || !game->IsTutorialOpen() || game->IsTablePaused()) {
            return {};
        }
        const TableLayout& layout = table->GetLayout();
        if (layout.slots.empty()) {
            return {};
        }
        if (name == TutorialStepNames::move) {
            return MoveRect(*game, *table);
        }
        if (name == TutorialStepNames::declare) {
            return ButtonRect(ButtonKind::Declare);
        }
        if (name == TutorialStepNames::hand) {
            return BoundsOf(layout, SlotRole::HandTile, layout.viewer);
        }
        if (name == TutorialStepNames::discards) {
            return DiscardGround(layout);
        }
        if (name == TutorialStepNames::centre) {
            return layout.zones.centerPanel;
        }
        return {};
    }

    Optional<Rect> MahjongTutorialComponent::MoveRect(MahjongGame& game, const MahjongTableComponent& table) {
        const Optional<HandAction> next = game.GetTutorialTable().NextPersonMove();
        if (!next.has_value()) {
            return {};
        }
        if (next->kind != ActionKind::Discard) {
            const ActionButtons& buttons = table.GetButtons();
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                if (kind != ButtonKind::Declare && buttons[kind].shown && buttons[kind].action == *next) {
                    return ButtonRect(kind);
                }
            }
            return {};
        }
        const Vector<Tile>& concealed = game.GetTutorialTable().GetMatch().Hand().GetHand(kTutorialPerson).concealed;
        // Of two equal tiles the selected one is the one the second tap discards
        Optional<int> index = table.SelectedHandIndex();
        if (index.has_value() && (*index < 0 || *index >= static_cast<int>(concealed.size()) || concealed[static_cast<size_t>(*index)] != next->tile)) {
            index.reset();
        }
        const bool raised = index.has_value();
        for (int i = 0; !index.has_value() && i < static_cast<int>(concealed.size()); ++i) {
            if (concealed[static_cast<size_t>(i)] == next->tile) {
                index = i;
            }
        }
        const TableLayout& layout = table.GetLayout();
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::HandTile && slot.seat == kTutorialPerson && index == slot.index) {
                return raised ? RaisedRect(slot.rect) : slot.rect;
            }
        }
        return {};
    }

    Optional<Rect> MahjongTutorialComponent::ButtonRect(ButtonKind kind) {
        Scene& scene = GetScene();
        for (const PoolString node : {PoolString(ActionNodes::actions), PoolString(ActionNodes::compact)}) {
            const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(scene, node);
            if (!canvas || !canvas->IsEnabled() || !canvas->_visible || !canvas->GetLayout().HasLayout()) {
                continue;
            }
            const UIElement* element = canvas->GetRoot().FindByName(_buttonElements[static_cast<size_t>(kind)]);
            if (element == nullptr || element->rect.IsEmpty()) {
                continue;
            }
            const Rect& rect = element->rect;
            const Rect output = canvas->GetLayout().GetResolved().transform.ToOutput(rect.x, rect.y, rect.w, rect.h);
            const ViewTransform& view = scene.GetViewTransform();
            return Rect{view.ToViewX(output.x), view.ToViewY(output.y), output.w / view.scale, output.h / view.scale};
        }
        return {};
    }

}  // namespace BECore::Mahjong
