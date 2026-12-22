#include "MahjongTableComponent.h"

#include <BECore/Config/ConfigManager.h>
#include <BECore/Control/ControlService.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Input/PointerId.h>
#include <BECore/Renderer/IRenderer.h>
#include <BECore/Resource/ResourceManager.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/UI/UIBoxMesh.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIColor.h>
#include <BECore/UI/UIEnvironment.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UITextComponent.h>
#include <BECore/UI/UIThemes.h>
#include <BECore/UI/UIVars.h>
#include <Events/ApplicationEvents.h>
#include <Events/ConfigEvents.h>
#include <Events/InputEvents.h>
#include <Events/RenderEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongTableComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongHintsComponent.h>
#include <Mahjong/Components/WindowPointerShape.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Platform.h>
#include <Mahjong/Table/CallingMarks.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/EmblemAtlas.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableBursts.h>
#include <Mahjong/Table/TableLayoutSpecXml.h>
#include <Mahjong/Table/TableLook.h>
#include <Mahjong/Table/TapSelect.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/TileHover.h>
#include <Mahjong/Table/TouchRegime.h>
#include <Mahjong/Table/UiPalette.h>
#include <Mahjong/Table/WindMarks.h>
#include <cstdlib>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto HintsButton = "HintsButton"_intern;
            static constexpr auto TableLayout = "TableLayout"_intern;
            static constexpr auto declareNext = "declareNext"_intern;
            static constexpr auto actionHint = "actionHint"_intern;
            static constexpr auto Hint = "Hint"_intern;
            static constexpr auto handoffSeat = "handoffSeat"_intern;
            static constexpr auto Handoff = "Handoff"_intern;
            static constexpr auto selectedTileText = "selectedTileText"_intern;
            static constexpr auto SelectedTile = "SelectedTile"_intern;
            static constexpr auto tileHoverText = "tileHoverText"_intern;
            static constexpr auto TileHoverPlate = "TileHoverPlate"_intern;
            static constexpr auto tileHoverDanger = "tileHoverDanger"_intern;
            static constexpr auto TileHover = "TileHover"_intern;
            static constexpr auto TileHoverDanger = "TileHoverDanger"_intern;
        };

        constexpr StringView kRevealAction = "MahjongReveal";
        /// The tint of a turned tile: white leaves the atlas as it is (the plain `DrawTexture` has the same default).
        constexpr Color kUntinted{255, 255, 255, 255};
        constexpr Color kPlainFace{238, 230, 205, 255};
        constexpr Color kPlainBack{36, 120, 118, 255};
        constexpr Color kPlainSuit{70, 110, 200, 255};
        constexpr Color kPlainHonour{200, 60, 50, 255};
        constexpr Color kPlainBonus{60, 160, 90, 255};
        /// The inner mark of a tile drawn without the atlas, as a fraction of the tile.
        constexpr float kPlainMarkInset = 0.25f;

        /// Whose concealed tiles are drawn face up: all once the hand is over and while no seat is a person (a watched match), else the
        /// viewer's. `seat` is the viewer alone, whom the marks that follow the viewer are for: a spectator and the cover have none.
        struct Faces {
            bool all = false;
            Seat seat = kNoSeat;

            [[nodiscard]] bool Shows(Seat other) const noexcept {
                return all || other == seat;
            }
        };

        /// The two nodes of the action buttons (the names of the scene file).
        PoolString ActionsNode() {
            return ActionNodes::actions;
        }
        PoolString ActionsCompactNode() {
            return ActionNodes::compact;
        }
        /// The node of the hints' button: shown with `Actions`; `ActionsCompact` holds a `HintButton` of its own.
        PoolString HintsButtonNode() {
            return Ids::HintsButton;
        }

        /// Whether the two lists name the same regions at the same rectangles, in the same order.
        bool SameRegions(const Vector<TableRegion>& a, const Vector<TableRegion>& b) {
            if (a.size() != b.size()) {
                return false;
            }
            for (size_t i = 0; i < a.size(); ++i) {
                const Rect& left = a[i].rect;
                const Rect& right = b[i].rect;
                if (a[i].name != b[i].name || left.x != right.x || left.y != right.y || left.w != right.w || left.h != right.h) {
                    return false;
                }
            }
            return true;
        }

        /// The element `name` of `canvas`; null when there is no canvas or no such element.
        UIElement* FindElementIn(const IntrusivePtr<UICanvasComponent>& canvas, PoolString name) {
            return canvas ? canvas->GetRoot().FindByName(name) : nullptr;
        }

        /// The shown button of `Actions` under the pointer (the canvas sets `UIElement::hovered` from the mouse); none when there is none.
        /// Only the buttons of `Actions` are hovered: a touch screen has no hover, and `ActionsCompact` has no label for the hint.
        Optional<ButtonKind> HoveredButton(const IntrusivePtr<UICanvasComponent>& actions, const ActionButtons& buttons) {
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                if (!buttons[kind].shown) {
                    continue;  // a hidden button may still carry the flag of the last motion
                }
                const UIElement* element = FindElementIn(actions, PoolString::Intern(SpecOf(kind).element));
                if (element != nullptr && element->hovered) {
                    return kind;
                }
            }
            return std::nullopt;
        }

        /// The window as the touch rules see it: the layout context of the main window and the touch minimum of the UI settings. The pixel
        /// density of this context is `TouchDensity`, so the context serves the touch rules only.
        struct WindowNumbers {
            UILayoutContext context;
            float minTouchSize = 0.0f;
        };
        WindowNumbers ReadWindow() {
            const IRenderer& renderer = *CoreManager::GetRenderer();
            const UIEnvironment& environment = CoreManager::GetUIEnvironment();
            UILayoutContext context = environment.MakeContext(CoreManager::GetMainWindow().Get(), renderer.GetOutputWidth(), renderer.GetOutputHeight());
            context.pixelDensity = TouchDensity(kPhoneBuild, context.pixelDensity, context.displayScale);
            return WindowNumbers{context, environment.GetSettings().minTouchSize};
        }

        /// Whether the pointer is a touch screen or a pen: neither rests on a tile, and a click of either turns the tap regime on.
        bool IsTouchOrPen(const PointerEvent& event) {
            return event.touch || IsPenPointer(event.which);
        }

        Faces FacesOf(const TableSession& session) {
            BE_PROFILE_SCOPE("MahjongTable::FacesOf");
            Faces faces;
            faces.all = session.GetPhase() != SessionPhase::Playing || session.PersonCount() == 0;
            faces.seat = session.HandoffPending() ? kNoSeat : session.Viewer();
            return faces;
        }

        /// Whether the table is played now: not while a screen is open over it (`IsTablePaused()`).
        bool TableIsLive(const MahjongGame& game) {
            return !game.IsTablePaused();
        }

        /// In a room the person to act is the viewer, and only while the server lists an action for it (a frozen table in `Reconnecting` lists none).
        bool ServerListsActions(const MahjongGame& game) {
            const OnlineClient* client = game.FindOnline();
            const TableSession& session = game.GetSession();
            return client != nullptr && client->Stage() == OnlineStage::Game && !client->Table().actions.empty() && session.Actor() == session.Viewer();
        }

        /// Whether the tutorial's table is held: its player is reading, and nobody plays.
        bool TutorialHolds(const MahjongGame& game) {
            return game.IsTutorialOpen() && game.GetTutorialTable().Held();
        }

        /// Whether a person is to act and may; in a room, when the server lists an action for the viewer; in the practice, while the
        /// position has no answer; in the tutorial, while its table is not held.
        bool PersonActs(const MahjongGame& game) {
            const TableSession& session = game.GetSession();
            if (!TableIsLive(game) || session.GetPhase() != SessionPhase::Playing || session.HandoffPending()) {
                return false;
            }
            if (game.IsOnlineTable()) {
                return ServerListsActions(game);
            }
            return game.IsPracticeOpen() ? !game.GetPractice().Answered() : session.ActorIsPerson() && !TutorialHolds(game);
        }

        /// Whether a computer is to act and may. Never in a room: the server plays its computers.
        bool ComputerActs(const MahjongGame& game) {
            const TableSession& session = game.GetSession();
            return !game.IsOnlineTable() && TableIsLive(game) && !TutorialHolds(game) && session.GetPhase() == SessionPhase::Playing && !session.ActorIsPerson();
        }

        /// A claim window: a discard or an upgraded kong waits for the other seats to decide.
        bool IsClaimWindow(Phase phase) noexcept {
            return phase == Phase::Claim || phase == Phase::RobKong;
        }

        /// The index, in the concealed tiles of `seat`, of the tile it has just drawn; -1 when it drew none.
        int DrawnIndexOf(const HandModel& hand, Seat seat) {
            const Tile drawn = hand.DrawnTile(seat);
            if (!drawn.IsValid()) {
                return -1;
            }
            const int index = LastCopyIndex(hand.GetHand(seat).concealed, drawn);
            ASSERT(index >= 0, "DrawnIndexOf: the drawn tile of a hand is among its concealed tiles");
            return index;
        }

        /// The entry of the pile that is the last move (a discard nobody has claimed yet); -1 when the last move is something else.
        int LastDiscardEntry(const HandModel& hand) {
            if (hand.Moves().empty() || hand.Discards().empty()) {
                return -1;
            }
            // A discard that took a win left the pile: the entry at the end is an earlier one, even when it has the same seat and tile
            if (hand.Result() && hand.Result()->source == WinSource::Discard) {
                return -1;
            }
            const HandMove& move = hand.Moves().back();
            const DiscardEntry& last = hand.Discards().back();
            if (move.kind != MoveKind::Discard || last.seat != move.seat || last.tile != move.tile) {
                return -1;
            }
            return static_cast<int>(hand.Discards().size()) - 1;
        }

        /// The blink of `kClaimHighlight`: on for the first half of each period `blinkSeconds` of the `elapsed` time of a mark.
        bool BlinkIsOn(float elapsed, float blinkSeconds) {
            return std::fmod(elapsed, blinkSeconds) < blinkSeconds * 0.5f;
        }

        /// The serial of the last claim window of the hand, 0 for none (`ClaimWindowResult::serial`).
        int WindowSerial(const HandModel& hand) {
            return hand.LastClaimWindow() ? hand.LastClaimWindow()->serial : 0;
        }

        /// The bar of `kClaimedEdge` along the edge `edge` of `rect`, inside the tile.
        Rect EdgeBar(const Rect& rect, Edge edge, float width) {
            switch (edge) {
                case Edge::Left:
                    return Rect(rect.x, rect.y, width, rect.h);
                case Edge::Right:
                    return Rect(rect.x + rect.w - width, rect.y, width, rect.h);
                case Edge::Top:
                    return Rect(rect.x, rect.y, rect.w, width);
                case Edge::Bottom:
                    return Rect(rect.x, rect.y + rect.h - width, rect.w, width);
                case Edge::None:
                    break;
            }
            return Rect();
        }

        /// Whether the hand ended with a mahjong on a discard, whose tile then lies among the winner's concealed ones
        bool IsWonOnDiscard(const HandModel& hand) {
            return hand.GetPhase() == Phase::Finished && hand.Result() && hand.Result()->source == WinSource::Discard && IsSeat(hand.Result()->winner);
        }

        /// Whether two layouts are of one view, between whose frames a tile can fly
        bool SameView(const TableLayout& a, const TableLayout& b) {
            return a.viewer == b.viewer && a.shape == b.shape && a.viewWidth == b.viewWidth && a.viewHeight == b.viewHeight && a.profile == b.profile;
        }

        /// The entries of the pile the table marks; -1 for none
        struct PileMarks {
            int pending = -1;  // the discard the viewer may claim
            int last = -1;     // the discard that was the last move
        };

        PileMarks PileMarksOf(const TableSession& session, const HandModel& hand) {
            PileMarks marks;
            marks.last = LastDiscardEntry(hand);
            // Only the viewer who is asked sees the frame: a window that only computers may claim in shows nothing
            const Seat asked = FacesOf(session).seat;
            if (session.GetPhase() == SessionPhase::Playing && hand.GetPhase() == Phase::Claim && !hand.Discards().empty() && IsSeat(asked) && hand.AwaitsClaim(asked)) {
                marks.pending = static_cast<int>(hand.Discards().size()) - 1;
            }
            return marks;
        }

        /// What the flights need besides the layout (`TableSnapshot`): the face-up hands, the pile, the open sets, the wall and the tile just
        /// drawn (for an opponent only that there was one, never which: its slot is the last of its backs).
        void FillSnapshot(TableSnapshot& snapshot, const HandModel& hand, const Faces& faces, Seat bottom) {
            BE_PROFILE_SCOPE("MahjongTable::FillSnapshot");
            for (const DiscardEntry& entry : hand.Discards()) {
                snapshot.pile.push_back(entry.tile);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                snapshot.melds[seat] = hand.GetHand(seat).melds;
                if (faces.Shows(seat)) {
                    snapshot.openHand[seat] = hand.GetHand(seat).concealed;
                }
                if (snapshot.drawSeat == kNoSeat && hand.DrawnTile(seat).IsValid()) {
                    snapshot.drawSeat = seat;
                    snapshot.drawIndex = faces.Shows(seat) ? DrawnIndexOf(hand, seat) : static_cast<int>(hand.GetHand(seat).concealed.size()) - 1;
                }
            }
            snapshot.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
            // A mahjong on a discard: the winning tile joined the winner's concealed tiles, the last copy of it is the one that flew in
            if (IsWonOnDiscard(hand)) {
                snapshot.winSeat = hand.Result()->winner;
                snapshot.winIndex = WinningTileIndex(hand);
            }
        }

        /// The input of the layout of `hand` for `viewer`, written over `input` so that its lists keep their capacity.
        void FillInput(TableInput& input, const HandModel& hand, Seat viewer) {
            BE_PROFILE_SCOPE("MahjongTable::FillInput");
            input.viewer = viewer;
            input.profile = TableProfile{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& held = hand.GetHand(seat);
                input.concealedCount[seat] = static_cast<int>(held.concealed.size());
                input.melds[seat] = held.melds;
                input.bonusCount[seat] = static_cast<int>(held.bonus.size());
            }
            input.discardSeats.clear();
            for (const DiscardEntry& entry : hand.Discards()) {
                input.discardSeats.push_back(entry.seat);
            }
            input.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
        }

        /// `snapshot` emptied for the next draw with the capacity of its lists kept.
        void ClearSnapshot(TableSnapshot& snapshot) {
            TableSnapshot cleared;
            cleared.layout.slots = eastl::move(snapshot.layout.slots);
            cleared.layout.slots.clear();
            cleared.layout.zones.freeRegions = eastl::move(snapshot.layout.zones.freeRegions);
            cleared.layout.zones.freeRegions.clear();
            cleared.pile = eastl::move(snapshot.pile);
            cleared.pile.clear();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                cleared.melds[seat] = eastl::move(snapshot.melds[seat]);
                cleared.melds[seat].clear();
                cleared.openHand[seat] = eastl::move(snapshot.openHand[seat]);
                cleared.openHand[seat].clear();
            }
            snapshot = eastl::move(cleared);
        }

        /// The size of the view the scene draws in now (the active view); the landscape design size before the scene has a view.
        struct ViewSize {
            float width = kViewWidth;
            float height = kViewHeight;
        };
        ViewSize ActiveViewSize(const Scene& scene) {
            const bool known = scene.GetViewWidth() > 0.0f && scene.GetViewHeight() > 0.0f;
            return known ? ViewSize{scene.GetViewWidth(), scene.GetViewHeight()} : ViewSize{};
        }

        /// The profile of the table drawn in `window` (`TableProfileFor`).
        TableProfile ProfileOf(const WindowNumbers& window, const ViewSize& view) {
            const UILayoutContext& context = window.context;
            return TableProfileFor(context.outputWidth, context.outputHeight, context.pixelDensity, window.minTouchSize, view.width, view.height);
        }

        /// The size part of the tap regime: whether a hand tile of `profile` is under the touch minimum in `window`.
        bool HasSmallHandTile(const WindowNumbers& window, const ViewSize& view, const TableProfile& profile) {
            const UILayoutContext& context = window.context;
            return UsesTapToSelect(false, context.outputWidth, context.outputHeight, context.pixelDensity, window.minTouchSize, profile.handTileW, view.width, view.height);
        }

        Color PlainMarkColor(Tile tile) {
            if (tile.IsBonus()) {
                return kPlainBonus;
            }
            return tile.IsHonour() ? kPlainHonour : kPlainSuit;
        }

        Rect Padded(const Rect& rect, float margin) {
            return Rect(rect.x - margin, rect.y - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin);
        }

        /// Four bars of `width` on the border of `rect`, inside it; the two side bars lie between the top and the bottom one, so no
        /// corner is drawn twice (the colour is translucent).
        void DrawFrame(IRenderer& renderer, const Rect& rect, float width, const Color& color) {
            renderer.DrawFilledRect(rect.x, rect.y, rect.w, width, color);
            renderer.DrawFilledRect(rect.x, rect.y + rect.h - width, rect.w, width, color);
            renderer.DrawFilledRect(rect.x, rect.y + width, width, rect.h - 2.0f * width, color);
            renderer.DrawFilledRect(rect.x + rect.w - width, rect.y + width, width, rect.h - 2.0f * width, color);
        }

        /// The first capacity of the scratch lists of a panel: above what a base with its shadow, tint and frame needs (`UIBoxMesh` has the most one call can add).
        constexpr size_t kPanelVertexReserve = 1536;
        constexpr size_t kPanelIndexReserve = 6144;

        UICorners PanelCorners(float unit) {
            return UICorners::Uniform(kSeatPlateCorner * unit);
        }

        /// `bar`, a bar along an edge of a rounded panel, shortened by `inset` at both ends along its length, so it stays on the straight part of the edge.
        Rect InsetAlong(const Rect& bar, float inset) {
            if (bar.w >= bar.h) {
                return bar.w > 2.0f * inset ? Rect(bar.x + inset, bar.y, bar.w - 2.0f * inset, bar.h) : bar;
            }
            return bar.h > 2.0f * inset ? Rect(bar.x, bar.y + inset, bar.w, bar.h - 2.0f * inset) : bar;
        }

        /// The emblem of a seat in its ring box, then the turn ring and the calling ring over it (both can show together). Without the atlas
        /// the calling ring falls back to a frame on the box; the turn is the plate's own frame then.
        void DrawEmblem(IRenderer& renderer, ITexture* atlas, const Rect& box, const SeatPlateFacts& facts, float unit) {
            const auto drawCell = [&](int cell, const Color& tint) {
                const Rect source = EmblemRect(cell);
                renderer.DrawTexture(*atlas, &source, box.x, box.y, box.w, box.h, tint);
            };
            if (atlas == nullptr) {
                if (facts.calling) {
                    DrawFrame(renderer, box, kCallingFrameWidth * unit, kCallingFrame);
                }
                return;
            }
            drawCell(facts.kind == SeatKind::Computer ? ComputerCell(facts.level) : PersonCell(), kUntinted);
            if (facts.turn) {
                drawCell(kTurnRingCell, kSeatTurnFrame);
            }
            if (facts.calling) {
                drawCell(kCallingRingCell, kCallingFrame);
            }
        }

    }  // namespace

    MahjongTableComponent* MahjongTableComponent::s_active = nullptr;

    MahjongTableComponent::~MahjongTableComponent() {
        ReleaseFelt();
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongTableComponent::ReleaseFelt() {
        if (_felt) {
            // A frame in flight may still read the texture: the GPU has to be idle before it is freed, unless another renderer made it
            const auto& renderer = CoreManager::GetRenderer();
            if (renderer && renderer->GetId() == _feltRenderer) {
                renderer->WaitIdle();
            }
            _felt = {};
        }
        _feltRenderer = 0;
    }

    void MahjongTableComponent::OnApplicationCleanUp() {
        // A GPU object must go before the renderer is destroyed, and components outlive the renderer
        ReleaseFelt();
    }

    void MahjongTableComponent::OnDeviceReset(const RenderEvents::DeviceResetEvent& event) {
        if (event.targetsOnly) {
            return;  // only what was drawn into render targets is lost, the felt is made from pixels
        }
        // Phase 1 of the engine's two-phase reset: every handle of IRenderer::CreateTexture() goes now and none is made, whichever listener
        // runs first. The felt is not made again in phase 2 (DeviceRestoredEvent): the next draw's FeltTexture() does it, once, from the
        // key it keeps, so a steady frame has nothing to do and no second handler has to agree with it
        ReleaseFelt();
    }

    void MahjongTableComponent::RefreshPalette() {
        const UIThemes& themes = CoreManager::GetUIThemes();
        if (themes.GetVersion() != _paletteVersion) {
            _palette = MakeTablePalette(themes);
            _backSet = &BackSetOf(themes.GetTheme().ToStringView());
            _paletteVersion = themes.GetVersion();
        }
    }

    ITexture* MahjongTableComponent::FeltTexture(IRenderer& renderer) {
        BE_PROFILE_SCOPE("MahjongTable::FeltTexture");
        if (_feltRenderer != 0 && !ColorsEqual(_feltColor, _palette.felt)) {
            ReleaseFelt();  // the frame before may still read the old texture
        }
        if (renderer.GetId() != _feltRenderer) {
            _felt = {};  // made by another renderer, which has its own way of freeing it
            _feltRenderer = renderer.GetId();
            _feltColor = _palette.felt;
            // A failure is not retried until the renderer, the colour or the device changes (the flat felt is drawn then)
            const FeltPixels pixels = MakeFeltPixels(kFeltTextureWidth, kFeltTextureHeight, _palette.felt);
            _felt = renderer.CreateTexture(pixels.rgba.data(), pixels.width, pixels.height);
        }
        return _felt.Get();
    }

    void MahjongTableComponent::OnTargetAttached() {
        s_active = this;
        _atlas = CoreManager::GetResourceManager().Load<ITexture>(kAtlasPath);
        if (!_atlas) {
            LOG_WARNING("MahjongTableComponent: the tile atlas '{}' did not load, the tiles are drawn as plain rectangles", kAtlasPath);
        }
        _emblems = CoreManager::GetResourceManager().Load<ITexture>(kEmblemAtlasPath);
        if (!_emblems) {
            LOG_WARNING("MahjongTableComponent: the emblem atlas '{}' did not load, the seat plates have no emblems", kEmblemAtlasPath);
        }
        OfferTableLayoutConfig();
        const char* const boardHand = std::getenv(kBoardHandVariable);
        _useBoardHand = boardHand != nullptr && StringView(boardHand) != "0";
        Subscribe<ApplicationEvents::ApplicationCleanUpEvent, &MahjongTableComponent::OnApplicationCleanUp>(this);
        Subscribe<ConfigEvents::ConfigChangedEvent, &MahjongTableComponent::OnConfigChanged>(this);
        Subscribe<RenderEvents::DeviceResetEvent, &MahjongTableComponent::OnDeviceReset>(this);
        SubscribeInScene<InputEvents::ActionEvent, &MahjongTableComponent::OnAction>(this);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongTableComponent::OnUpdate>(this);
    }

    ConfigManager& MahjongTableComponent::Configs() const {
        return _configManager != nullptr ? *_configManager : CoreManager::GetConfigManager();
    }

    void MahjongTableComponent::OnConfigChanged(const ConfigEvents::ConfigChangedEvent& event) {
        if (event.name == Ids::TableLayout) {
            OfferTableLayoutConfig();
        }
    }

    void MahjongTableComponent::OfferTableLayoutConfig() {
        BE_PROFILE_SCOPE("MahjongTable::OfferTableLayoutConfig");
        ConfigManager& configs = Configs();
        const PoolString name = Ids::TableLayout;
        if (!configs.HasConfig(name)) {
            return;
        }
        TableLayoutOfferResult offer = OfferTableLayoutSpec(configs.GetConfig(name).GetPugiNode(), _layoutSpec ? &*_layoutSpec : nullptr);
        if (offer.outcome != TableLayoutOffer::Rejected) {
            _layoutRefused.clear();
            if (offer.outcome == TableLayoutOffer::Applied) {
                _layoutSpec = eastl::move(offer.spec);
                LOG_INFO("MahjongTableComponent: the table layout of 'TableLayout' is in use");
            }
            return;
        }
        String text;
        for (const String& error : offer.errors) {
            AppendFormat(text, "{}\n", error);
        }
        if (text != _layoutRefused) {
            _layoutRefused = text;
            for (const String& error : offer.errors) {
                LOG_ERROR("MahjongTableComponent: the table layout is refused, the last good one stays: {}", error);
            }
        }
    }

    MahjongGame* MahjongTableComponent::PersonToAct() const {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return nullptr;
        }
        return PersonActs(*game) ? game : nullptr;
    }

    MahjongTableComponent::DeclareTurn MahjongTableComponent::TurnOf(const MahjongGame& game) {
        const TableSession& session = game.GetSession();
        return DeclareTurn{&session, session.StartCount(), session.Actor(), game.GetMatch().Hand().Discards().size()};
    }

    const Vector<HandAction>& MahjongTableComponent::LegalFor(const MahjongGame& game, Seat actor) {
        if (game.IsPracticeOpen()) {
            // The question is which tile to discard: nothing else the position would allow is offered
            _legal.clear();
            for (const HandAction& action : game.GetPractice().Current()->view.legal) {
                if (action.kind == ActionKind::Discard && !action.declareCalling) {
                    _legal.push_back(action);
                }
            }
            return _legal;
        }
        if (!game.IsOnlineTable()) {
            _legal = game.GetMatch().Hand().LegalActions(actor);
            if (game.IsTutorialOpen()) {
                game.GetTutorialTable().Offered(_legal);  // the script's one action, no pass
            }
            return _legal;
        }
        if (const OnlineClient* client = game.FindOnline(); client != nullptr && ServerListsActions(game)) {
            ListHandActions(client->Table(), _legal);
        } else {
            _legal.clear();
        }
        return _legal;
    }

    HandStatus MahjongTableComponent::Perform(MahjongGame& game, const HandAction& action) {
        if (game.IsPracticeOpen()) {
            // An answer, never a move: the position stays on the table
            if (action.kind != ActionKind::Discard || action.declareCalling || !game.AnswerPractice(action.tile)) {
                return std::unexpected(HandError::NotYourTurn);
            }
            return {};
        }
        if (game.IsTutorialOpen()) {
            return game.GetTutorialTable().Perform(action);  // refused unless the script's, and the table is held from then on
        }
        if (!game.IsOnlineTable()) {
            return game.GetSession().PerformPerson(action);
        }
        OnlineClient& client = game.GetOnline();
        const Vector<ControlAction>& listed = client.Table().actions;
        // The coach of the room judges the move the player sends, on the view he chose it on (before the table moves on)
        CoachLedger& coach = game.GetCoach();
        Optional<TableView> before;
        if (coach.Enabled()) {
            before = game.ViewerTableView(game.GetSession().Viewer());
        }
        for (size_t i = 0; i < listed.size(); ++i) {
            if (!listed[i].nextHand && listed[i].hand == action && client.Act(i)) {
                if (before.has_value()) {
                    coach.OnPersonMove(*before, action, game.CoachContext());
                }
                return {};
            }
        }
        return std::unexpected(HandError::NotYourTurn);
    }

    ActionButtons MahjongTableComponent::CurrentButtons(const MahjongGame& game) {
        ActionButtons buttons;
        const TableSession& session = game.GetSession();
        if (PersonActs(game)) {
            const ButtonsKey key{&game, &session, session.Version(), session.StartCount(), session.Actor()};
            if (_offeredKey != key) {
                const HandModel& hand = game.GetMatch().Hand();
                // The tile of the window: the discard that waits for a claim, the tile of a kong that waits to be robbed (invalid in a turn)
                const Vector<HandAction>& legal = LegalFor(game, key.actor);
                _offered = MakeActionButtons(legal, hand.PendingTile(), hand.GetSettings().rules);
                _declaring.fill(false);
                for (const HandAction& action : legal) {
                    if (action.kind == ActionKind::Discard && action.declareCalling) {
                        _declaring[action.tile.Id()] = true;
                    }
                }
                _offeredKey = key;
            }
            buttons = _offered;
        }
        // The flag belongs to the turn it was set on: gone when the button goes, and when the turn moved on without the table's discard. A
        // held tutorial shows no button and keeps the flag: the step that asks for the discard follows the one that asked for the flag
        if ((!buttons[ButtonKind::Declare].shown && !TutorialHolds(game)) || TurnOf(game) != _declareTurn) {
            _declareNext = false;
        }
        return buttons;
    }

    void MahjongTableComponent::PublishScreen(const MahjongGame* game, const UILayoutContext& window, float minTouchSize) {
        BE_PROFILE_SCOPE("MahjongTable::PublishScreen");
        const ActionButtons buttons = game != nullptr ? CurrentButtons(*game) : ActionButtons{};
        UIVars& vars = CoreManager::GetUIVars();
        Scene& scene = GetScene();

        const ViewSize view = ActiveViewSize(scene);
        // `ActionsCompact` keeps to the safe area, so the rule takes the inset it is lifted by (an empty safe area is the whole output)
        const float bottomInset = window.safeArea.IsEmpty() ? 0.0f : window.outputHeight - (window.safeArea.y + window.safeArea.h);
        const bool compact = NeedsCompactActions(window.outputWidth, window.outputHeight, window.pixelDensity, minTouchSize, window.userScale, view.width, view.height, bottomInset);
        if (compact != _compactActions) {
            _compactActions = compact;
            UICanvasComponent::SetVisibleByName(scene, ActionsNode(), !compact);
            UICanvasComponent::SetVisibleByName(scene, HintsButtonNode(), !compact);
            UICanvasComponent::SetVisibleByName(scene, ActionsCompactNode(), compact);
        }
        const IntrusivePtr<UICanvasComponent> actionsCanvas = FindCanvasOf(scene, ActionsNode());
        const IntrusivePtr<UICanvasComponent> canvases[] = {actionsCanvas, FindCanvasOf(scene, ActionsCompactNode())};
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonState& now = buttons[kind];
            const ButtonState& before = _published[kind];
            const ButtonSpec& spec = SpecOf(kind);
            if (now.shown != before.shown) {
                UICanvasComponent::SetElementVisibleByName(scene, PoolString::Intern(spec.element), now.shown);
            }
            // The tile pictures of a button are elements hidden in the file, shown exactly while the button shows that tile
            for (int t = 0; t < spec.maxTiles; ++t) {
                const bool showNow = now.shown && t < now.tileCount;
                const bool showBefore = before.shown && t < before.tileCount;
                const bool sameTile = showNow && showBefore && now.tiles[static_cast<size_t>(t)] == before.tiles[static_cast<size_t>(t)];
                if (showNow == showBefore && (!showNow || sameTile)) {
                    continue;
                }
                const PoolString imageName = PoolString::Intern(TileImageName(kind, t));
                if (showNow) {
                    for (const IntrusivePtr<UICanvasComponent>& canvas : canvases) {
                        UIElement* element = FindElementIn(canvas, imageName);
                        if (UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr) {
                            image->sprite = PoolString::Intern(SpriteName(now.tiles[static_cast<size_t>(t)]));
                        }
                    }
                }
                if (showNow != showBefore) {
                    UICanvasComponent::SetElementVisibleByName(scene, imageName, showNow);
                }
            }
        }
        _published = buttons;
        vars.Set(Ids::declareNext, _declareNext ? kDeclareOn : kDeclareOff);

        // The label `Hint` shows exactly while a button is hovered; its sentence is looked up again when the language changes
        const UIStrings& strings = CoreManager::GetUIStrings();
        _hoveredButton = compact ? std::nullopt : HoveredButton(actionsCanvas, buttons);
        const StringView hintKey = _hoveredButton ? buttons[*_hoveredButton].hintKey : StringView{};
        const PoolString actionHint = Ids::actionHint;
        if (hintKey != _hintKey || strings.GetVersion() != _hintStringsVersion || !vars.Has(actionHint)) {
            _hintKey = hintKey;
            _hintStringsVersion = strings.GetVersion();
            const String hint = hintKey.empty() ? String() : Tr(strings, hintKey);
            vars.Set(actionHint, StringView(hint));
            UICanvasComponent::SetElementVisibleByName(scene, Ids::Hint, !hint.empty());
        }

        const bool handoff = game != nullptr && game->GetSession().HandoffPending();
        if (handoff) {
            const Seat actor = game->GetSession().Actor();
            const HandoffKey key{actor, game->GetMatch().Hand().SeatWind(actor), strings.GetVersion()};
            if (key != _handoffKey || !vars.Has(Ids::handoffSeat)) {
                _handoffKey = key;
                vars.Set(Ids::handoffSeat, StringView(SeatName(strings, key.actor, key.wind)));
            }
        }
        if (handoff != _handoffShown) {
            _handoffShown = handoff;
            UICanvasComponent::SetVisibleByName(scene, Ids::Handoff, handoff);
        }
    }

    bool MahjongTableComponent::TapToSelect() const {
        if (_touchSeen) {
            return true;
        }
        // The window of the last draw, not the renderer's output now: in the editor the table is drawn into the viewport's target while an
        // input event sees the whole editor window, so the regime would be on at a click and off a moment later
        if (_drawnSmallHandTile.has_value()) {
            return *_drawnSmallHandTile;
        }
        return SmallHandTileNow();
    }

    bool MahjongTableComponent::SmallHandTileNow() const {
        if (!CoreManager::GetRenderer()) {
            return false;
        }
        const WindowNumbers window = ReadWindow();
        const ViewSize view = ActiveViewSize(GetScene());
        return HasSmallHandTile(window, view, ProfileOf(window, view));
    }

    bool MahjongTableComponent::SelectionHolds(const MahjongGame& game) const {
        const TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        // A selection belongs to one discard turn of one person
        if (!_selected || !PersonActs(game) || hand.GetPhase() != Phase::Discard || session.Version() != _selectedVersion || SeenHandOf(game) != _selectedHand || TurnOf(game) != _selectedTurn) {
            return false;
        }
        const Vector<Tile>& concealed = hand.GetHand(session.Actor()).concealed;
        return *_selected >= 0 && *_selected < static_cast<int>(concealed.size()) && concealed[static_cast<size_t>(*_selected)] == _selectedTile && TapToSelect();
    }

    void MahjongTableComponent::RefreshSelection(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongTable::RefreshSelection");
        if (_selected && (game == nullptr || !SelectionHolds(*game))) {
            _selected.reset();
        }
    }

    void MahjongTableComponent::TapHandTile(MahjongGame& game, const Optional<int>& hit) {
        TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        const TapOutcome outcome = StepTap(_selected, hit, TapToSelect());
        switch (outcome.action) {
            case TapAction::Nothing:
                break;
            case TapAction::Clear:
                _selected.reset();
                break;
            case TapAction::Select:
                // A claim window has no tile to raise
                if (hand.GetPhase() == Phase::Discard) {
                    _selected = outcome.index;
                    _selectedTile = hand.GetHand(session.Actor()).concealed[static_cast<size_t>(outcome.index)];
                    _selectedTurn = TurnOf(game);
                    _selectedVersion = session.Version();
                    _selectedHand = SeenHandOf(game);
                }
                break;
            case TapAction::Discard:
                if (Perform(game, HandAction::MakeDiscard(hand.GetHand(session.Actor()).concealed[static_cast<size_t>(outcome.index)], _declareNext)).has_value()) {
                    _declareNext = false;
                    _selected.reset();
                }  // else the click changes nothing: a tile that cannot declare while the flag is on, or the model moved on since the draw
                break;
        }
    }

    bool MahjongTableComponent::OnPointerPress(const PointerEvent& event) {
        BE_PROFILE_SCOPE("MahjongTable::OnPointerPress");
        if (IsTouchOrPen(event)) {
            _touchSeen = true;
        }
        if (event.button != SDL_BUTTON_LEFT) {
            return false;
        }
        MahjongGame* game = PersonToAct();
        if (game == nullptr) {
            return false;
        }
        RefreshSelection(game);
        const Optional<int> hit = HitHandTile(_shown.layout, event.sceneX, event.sceneY);
        // With the board a tile is the gestures' (`TapFromBoard`): a press that gets here only clears, also a second finger's on the hand
        if (BoardDraws() && hit) {
            return true;
        }
        // A handler of the action this makes may switch the scene and destroy the component: nothing of it is touched after the call
        ClickHand(*game, hit);
        return true;
    }

    void MahjongTableComponent::ClickHand(MahjongGame& game, const Optional<int>& hit) {
        const Seat actor = game.GetSession().Actor();
        const PlayerHand& held = game.GetMatch().Hand().GetHand(actor);
        // The layout is the last frame's: it must be of this hand
        if (hit && (SeenHandOf(game) != _seenHand || _shown.layout.viewer != actor || *hit < 0 || *hit >= static_cast<int>(held.concealed.size()))) {
            return;
        }
        TapHandTile(game, hit);
    }

    void MahjongTableComponent::NoteBoardPress(const PointerEvent& event) {
        if (!BoardDraws()) {
            return;
        }
        if (IsTouchOrPen(event)) {
            _touchSeen = true;
        }
        // While the board holds a press this one is another pointer's, and the tap to come is not its
        if (event.button != SDL_BUTTON_LEFT || (_boardPress && _tableBoard.HoldsPress(_boardPress->which))) {
            return;
        }
        _boardPress.reset();
        if (const MahjongGame* game = MahjongGame::GetActive()) {
            const TableSession& session = game->GetSession();
            _boardPress = BoardPress{event.sceneX, event.sceneY, event.which, &session, session.StartCount(), session.Version()};
        }
    }

    void MahjongTableComponent::NoteBoardMotion(const PointerEvent& event) {
        _boardPointerHovers = !IsTouchOrPen(event);
        // The gestures mark for a pen too, after this: the update takes that mark off again
        _unmarkBoard = !_boardPointerHovers;
    }

    void MahjongTableComponent::DropBoardHover() noexcept {
        if (_boardPointerHovers) {
            _boardPointerHovers = false;
            _unmarkBoard = true;
        }
    }

    void MahjongTableComponent::TapFromBoard() {
        const Optional<BoardPress> press = _boardPress;
        _boardPress.reset();
        MahjongGame* game = PersonToAct();
        if (!press || game == nullptr || !BoardDraws()) {
            return;
        }
        const TableSession& session = game->GetSession();
        if (press->session != &session || press->starts != session.StartCount() || press->version != session.Version()) {
            return;
        }
        RefreshSelection(game);
        ClickHand(*game, HitHandTile(_shown.layout, press->x, press->y));
    }

    void MahjongTableComponent::OnPointerEnter(const PointerEvent& event) {
        // A touch or a pen has no pointer to rest on a tile
        _pointerSeen = !IsTouchOrPen(event);
        _pointerX = event.outputX;
        _pointerY = event.outputY;
    }

    bool MahjongTableComponent::OnPointerMove(const PointerEvent& event) {
        ++_pointerMotions;
        _pointerSeen = !IsTouchOrPen(event);
        _pointerX = event.outputX;
        _pointerY = event.outputY;
        return true;
    }

    void MahjongTableComponent::OnPointerExit(const PointerEvent& /*event*/) {
        _pointerSeen = false;
    }

    void MahjongTableComponent::OnAction(const InputEvents::ActionEvent& event) {
        BE_PROFILE_SCOPE("MahjongTable::OnAction");
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        TableSession& session = game->GetSession();
        if (event.action.ToStringView() == kRevealAction) {
            if (session.HandoffPending()) {
                session.Reveal();
            }
            return;
        }
        if (event.action.ToStringView() == kTapHandAction) {
            TapFromBoard();
            return;
        }
        const Optional<ButtonKind> kind = ButtonOf(event.action.ToStringView(), event.value.ToStringView());
        if (!kind) {
            return;
        }
        // What is offered now, not what the last frame showed
        const ActionButtons buttons = CurrentButtons(*game);
        if (!buttons[*kind].shown) {
            return;
        }
        if (*kind == ButtonKind::Declare) {
            // The toggle emits the state it asks for
            _declareNext = event.value.ToStringView() == kDeclareOn;
            _declareTurn = TurnOf(*game);
            return;
        }
        // A refused action is a button that was out of date; it changes nothing
        const int serialBefore = WindowSerial(game->GetMatch().Hand());
        if (const HandStatus performed = Perform(*game, buttons[*kind].action); !performed.has_value()) {
            if (game->IsOnlineTable()) {
                return;  // the server lists no such action any more: the next view corrects the table, there is nothing to say
            }
            LOG_WARNING("MahjongTableComponent: the button '{}' was refused: {}", SpecOf(*kind).element, EnumUtils<HandError>::ToString(performed.error()));
            return;
        }
        HoldScoreTableIfBeaten(*game, serialBefore);
    }

    bool MahjongTableComponent::HandOverHeld() const {
        const MahjongGame* game = MahjongGame::GetActive();
        return _handOverHoldLeft > 0.0f && game != nullptr && SeenHandOf(*game) == _handOverHoldOf;
    }

    MahjongTableComponent::SeenHand MahjongTableComponent::SeenHandOf(const MahjongGame& game) {
        const Match& match = game.GetMatch();
        const TableSession& session = game.GetSession();
        return SeenHand{&game, &session, match.HandsPlayed(), match.History().size(), session.StartCount()};
    }

    void MahjongTableComponent::HoldScoreTableIfBeaten(const MahjongGame& game, int serialBefore) {
        const HandModel& hand = game.GetMatch().Hand();
        const Optional<ClaimWindowResult>& window = hand.LastClaimWindow();
        if (!window || window->serial == serialBefore || hand.GetPhase() != Phase::Finished || !hand.Result()) {
            return;
        }
        // The window ended the hand: a mahjong on its discard won it, and a claim of a person lost to it
        if (hand.Result()->source != WinSource::Discard || hand.Result()->winner != window->winner) {
            return;
        }
        const bool personBeaten = eastl::any_of(window->beaten.begin(), window->beaten.end(), [&](const LostClaim& lost) { return game.GetSession().KindOf(lost.seat) == SeatKind::Person; });
        if (personBeaten) {
            HoldScoreTable(game, kClaimLostSeconds);
        }
    }

    void MahjongTableComponent::HoldScoreTable(const MahjongGame& game, float baseSeconds) {
        const SeenHand now = SeenHandOf(game);
        const float left = now == _handOverHoldOf ? _handOverHoldLeft : 0.0f;
        _handOverHoldLeft = eastl::max(left, ScaledSeconds(baseSeconds, game.GetAnimationSpeed()));
        _handOverHoldOf = now;
        // With the board the hold counts from the landing of the winning tile
        _handOverHoldWaits = BoardDraws();
    }

    void MahjongTableComponent::FollowEvents(const MahjongGame& game) {
        BE_PROFILE_SCOPE("MahjongTable::FollowEvents");
        const TableEventBatch& batch = _eventWatch.Follow(game.GetMatch(), game.GetSession());
        const bool won = eastl::any_of(batch.events.begin(), batch.events.end(), [](const TableEvent& event) { return event.kind == TableEventKind::Win; });
        // The tutorial keeps the pace of its script, whose step on the score table points at the plate
        if (won && _winHoldSeconds > 0.0f && !game.IsTutorialOpen()) {
            // Counted from the landing: a tile won on a discard still flies to the hand. The hold waits for the board's tiles itself
            // (`_handOverHoldWaits`); without the board its time covers the flight
            const bool flies = !BoardDraws() && game.GetMatch().Hand().Result()->source == WinSource::Discard;
            HoldScoreTable(game, _winHoldSeconds + (flies ? _flightSeconds : 0.0f));
            // This is a draw: the update that asks for the frames of a running clock is already past
            CoreManager::GetFrameDemand().Request();
        }
    }

    bool MahjongTableComponent::FliesTo(SlotRole role, Seat seat, int index) const {
        if (eastl::any_of(_flights.begin(), _flights.end(), [&](const TileFlight& flight) { return flight.key.role == role && flight.key.seat == seat && flight.key.index == index; })) {
            return true;
        }
        // Every tile of a meld
        return BoardDraws() && eastl::any_of(_given.layout.slots.begin(), _given.layout.slots.end(), [&](const TileSlot& slot) {
                   return slot.role == role && slot.seat == seat && slot.index == index && _tableBoard.IsMoving(_given.layout, SlotKey::Of(slot));
               });
    }

    bool MahjongTableComponent::WinningTileFlies(const MahjongGame& game) const {
        const HandModel& hand = game.GetMatch().Hand();
        return hand.Result() && hand.Result()->winner != kNoSeat && FliesTo(SlotRole::HandTile, hand.Result()->winner, WinningTileIndex(hand));
    }

    MahjongTableComponent::NewMoves MahjongTableComponent::FollowMoves(const MahjongGame& game) {
        BE_PROFILE_SCOPE("MahjongTable::FollowMoves");
        const Match& match = game.GetMatch();
        const Vector<HandMove>& moves = match.Hand().Moves();
        const SeenHand now = SeenHandOf(game);
        if (now != _seenHand || moves.size() < _movesSeen) {
            // Another hand, match or game: what is on the table now is not news
            _seenHand = now;
            _movesSeen = moves.size();
            _highlightLeft = 0.0f;
            _highlightWaits = false;
            _lostLeft = 0.0f;
            _windowSeen = WindowSerial(match.Hand());
            _handOverHoldLeft = 0.0f;
            return NewMoves{true, moves.size(), false};
        }
        const size_t first = _movesSeen;
        bool setLaid = false;
        for (size_t i = moves.size(); i > _movesSeen; --i) {
            if (moves[i - 1].meld >= 0) {
                _highlightSeat = moves[i - 1].seat;
                _highlightMeld = moves[i - 1].meld;
                _highlightLeft = Seconds(kClaimHighlightSeconds);
                _highlightWaits = false;  // `PlanBatch` makes it wait when the tiles of the set fly
                setLaid = true;
                break;
            }
        }
        _movesSeen = moves.size();
        // A pass is no claim: a window that nobody claimed in marks nothing
        if (const Optional<ClaimWindowResult>& window = match.Hand().LastClaimWindow(); window && window->serial != _windowSeen) {
            _windowSeen = window->serial;
            _lostLeft = 0.0f;
            if (!window->beaten.empty()) {
                _lostWinner = window->winner;
                _lostSeats.fill(false);
                for (const LostClaim& lost : window->beaten) {
                    _lostSeats[lost.seat] = true;
                }
                _lostLeft = Seconds(kClaimLostSeconds);
            }
        }
        return NewMoves{false, first, setLaid};
    }

    bool MahjongTableComponent::MayFly(const TableSnapshot& before, const HandModel& hand, size_t movesSeen) {
        return hand.Moves().size() > movesSeen || static_cast<int>(hand.GetWall().Remaining()) < before.wallRemaining || (IsWonOnDiscard(hand) && before.winSeat == kNoSeat);
    }

    void MahjongTableComponent::PlanBatch(const TableSnapshot& before, const NewMoves& news, const HandModel& hand) {
        BE_PROFILE_SCOPE("MahjongTable::PlanBatch");
        if (news.restarted || !SameView(before.layout, _shown.layout) || _flightSeconds <= 0.0f) {
            EndFlights();
            return;
        }
        // The common frame: no move since the last draw, no tile drawn from the wall and no win
        if (!MayFly(before, hand, news.first)) {
            return;
        }
        const Vector<HandMove>& moves = hand.Moves();
        // The update before this draw may have given the board this very table, and its items are on their way already
        const bool taken = BoardDraws() && _givenHand == _seenHand && !MayFly(_given, hand, _givenMoves);
        if (Vector<TileFlight> batch = taken ? Vector<TileFlight>{} : PlanFlights(before, _shown, {moves.data() + news.first, moves.size() - news.first}); !batch.empty()) {
            if (!BoardDraws()) {
                EndFlights();  // the running flights end at their targets: their slots are drawn in place from now on
            }
            _flights = eastl::move(batch);
        }
        if (news.setLaid) {
            _highlightWaits = FliesTo(SlotRole::MeldTile, _highlightSeat, _highlightMeld);
        }
    }

    void MahjongTableComponent::EndFlights() {
        _flights.clear();
        _flightElapsed = 0.0f;
        _highlightWaits = false;
    }

    void MahjongTableComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& event) {
        BE_PROFILE_SCOPE("MahjongTable::OnUpdate");
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            DropComputerStep();
            PublishTableBoard(nullptr);
            return;
        }
        _speed = game->GetAnimationSpeed();
        RefreshSelection(game);
        if (_highlightLeft > 0.0f && !_highlightWaits && TableIsLive(*game)) {
            _highlightLeft = eastl::max(0.0f, _highlightLeft - event.deltaTime);
        }
        if (_lostLeft > 0.0f && TableIsLive(*game)) {
            _lostLeft = eastl::max(0.0f, _lostLeft - event.deltaTime);
        }
        if (_handOverHoldLeft > 0.0f && !_handOverHoldWaits && TableIsLive(*game)) {
            _handOverHoldLeft = eastl::max(0.0f, _handOverHoldLeft - event.deltaTime);
        }
        // The board flies on its own clock: what waits here is only the batch it has not been given
        if (!_flights.empty() && !BoardDraws() && TableIsLive(*game)) {
            _flightElapsed += event.deltaTime;
            if (_flightElapsed >= Seconds(_flightSeconds)) {
                EndFlights();  // the set that waited for its tiles blinks from the next draw on, at the start of its time
            }
        }
        PlayComputers(*game, event.deltaTime);
        PublishTableBoard(game);
        if (std::exchange(_unmarkBoard, false)) {
            _tableBoard.DropHover();
        }
        // What waits for a landing on the board is let go once the board has this update's table, and after the clocks above: the frame
        // in which the tiles land takes none of their time
        if (_highlightWaits && BoardDraws() && !FliesTo(SlotRole::MeldTile, _highlightSeat, _highlightMeld)) {
            _highlightWaits = false;
        }
        if (_handOverHoldWaits && !(BoardDraws() && WinningTileFlies(*game))) {
            _handOverHoldWaits = false;
        }
        if (ClockRuns(*game)) {
            CoreManager::GetFrameDemand().Need(AnimationFrameClass::FiniteEffect);
        }
    }

    MahjongTableComponent::ViewerHandLook MahjongTableComponent::LookAtViewerHand(const MahjongGame& game) {
        BE_PROFILE_SCOPE("MahjongTable::LookAtViewerHand");
        ViewerHandLook look;
        const TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        const Faces faces = FacesOf(session);
        const Seat bottom = BottomSeat(session);
        if (!IsSeat(bottom)) {
            return look;
        }
        look.faceUp = faces.Shows(bottom);
        const bool own = faces.seat == bottom;
        const Vector<Tile>& concealed = hand.GetHand(bottom).concealed;

        // The two tiles an offered chow takes are framed only in a face-up hand of the person to act (so not under the cover)
        Array<int, 2> chowIndex{-1, -1};
        const bool acts = own && PersonActs(game) && session.Actor() == bottom;
        if (acts) {
            look.chowTakes = ChowTilesTaken(_published, hand.PendingTile(), _hoveredButton);
            for (int k = 0; k < look.chowTakes.count; ++k) {
                for (size_t i = 0; i < concealed.size(); ++i) {
                    if (concealed[i] == look.chowTakes.tiles[static_cast<size_t>(k)]) {
                        chowIndex[static_cast<size_t>(k)] = static_cast<int>(i);
                        break;  // one copy of each tile of the sequence
                    }
                }
            }
        }
        // The selected tile is the viewer's own and drawn raised, in a face-up hand
        if (_selected && acts) {
            look.selected = _selected;
        }
        // The drawn tile is tinted only in a face-up hand: under the cover and for a spectator nothing marks it
        const int drawnIndex = session.GetPhase() == SessionPhase::Playing && own ? DrawnIndexOf(hand, bottom) : -1;
        // The computer's tile, framed once the position of the practice is answered and not a frame before
        const Tile advised = game.IsPracticeOpen() && game.GetPractice().Answered() ? game.GetPractice().Current()->explained.Action().tile : Tile{};

        // The keeps-waiting bars, not tied to the hints switch: only on the viewer's own turn in a face-up hand, the guard before the
        // view because the view allocates
        Array<bool, kTileIdCount> keepsWaiting{};
        if (session.GetPhase() == SessionPhase::Playing && own && hand.GetPhase() == Phase::Discard && hand.CurrentSeat() == bottom && hand.GetHand(bottom).callingDeclared) {
            // The same key as the buttons: the bars are worked out again only when the session moved
            const ButtonsKey key{&game, &session, session.Version(), session.StartCount(), bottom};
            if (_keepsKey != key) {
                // In a room `legal` is the server's list (a display hand lists nothing): it says what may be discarded
                _keeps = KeepsWaitingDiscards(game.ViewerTableView(bottom));
                _keepsKey = key;
            }
            keepsWaiting = _keeps;
        } else {
            _keepsKey.reset();
        }

        // The wind marks follow the viewer: under the cover and for a spectator nothing marks them, and the winds are read only then
        const bool windMarks = session.GetPhase() == SessionPhase::Playing && own;
        if (windMarks) {
            const ButtonsKey key{&game, &session, session.Version(), session.StartCount(), bottom};
            if (_windKey != key) {
                _windDoubles = WindDoublesOf(hand.GetSettings().rules, hand.SeatWind(bottom), hand.RoundWind());
                _windKey = key;
            }
        }

        if (!look.faceUp) {
            return look;  // a back says nothing about its tile
        }
        for (size_t i = 0; i < concealed.size() && i < look.marks.size(); ++i) {
            const Tile tile = concealed[i];
            HandTileMarks& marks = look.marks[i];
            const int index = static_cast<int>(i);
            marks.drawn = index == drawnIndex;
            marks.chow = index == chowIndex[0] || index == chowIndex[1];
            marks.keepsWaiting = keepsWaiting[tile.Id()];
            marks.wind = windMarks ? WindMarkOf(tile, _windDoubles) : WindMark::None;
            marks.advised = advised.IsValid() && tile == advised;
            marks.veiled = _declareNext && bottom == session.Actor() && !_declaring[tile.Id()];
            marks.raised = look.selected == index;
        }
        return look;
    }

    TableBoardInput MahjongTableComponent::BoardInputOf(const MahjongGame& game, const TableLayout& layout, const ViewerHandLook& look) const {
        const HandModel& hand = game.GetMatch().Hand();
        const PileMarks pile = PileMarksOf(game.GetSession(), hand);
        TableBoardInput input{.layout = layout, .hand = hand, .marks = {look.marks.data(), look.marks.size()}, .backs = _backSet, .pendingDiscard = pile.pending, .lastDiscard = pile.last};
        const Faces faces = FacesOf(game.GetSession());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            input.faceUp[seat] = faces.Shows(seat);
        }
        return input;
    }

    void MahjongTableComponent::PublishTableBoard(const MahjongGame* game) {
        BE_PROFILE_SCOPE("MahjongTable::PublishTableBoard");
        if (!_useBoardHand) {
            _tableBoard.Clear();
            return;
        }
        if (!_tableBoard.Found() && !_tableBoard.Find(GetNode())) {
            return;
        }
        if (game == nullptr || HomeStageOn(game) || game->GetMatch().GetPhase() == MatchPhase::NotStarted || !_layoutSpec || !CoreManager::GetRenderer()) {
            _tableBoard.Clear();
            _flights.clear();
            return;
        }
        RefreshPalette();
        const TableSession& session = game->GetSession();
        const HandModel& hand = game->GetMatch().Hand();
        const bool drawn = !_shown.layout.slots.empty();
        const ViewSize view = drawn ? ViewSize{_shown.layout.viewWidth, _shown.layout.viewHeight} : ActiveViewSize(GetScene());
        const TableProfile profile = drawn ? _shown.layout.profile : ProfileOf(ReadWindow(), view);
        const Seat bottom = BottomSeat(session);
        FillInput(_input, hand, bottom);
        _input.profile = profile;
        ClearSnapshot(_giving);
        RebuildTableLayout(_giving.layout, _input, *_layoutSpec, view.width, view.height);
        FillSnapshot(_giving, hand, FacesOf(session), bottom);

        const Vector<HandMove>& moves = hand.Moves();
        const SeenHand now = SeenHandOf(*game);
        const bool sameHand = now == _givenHand && moves.size() >= _givenMoves;
        // Planned against the table the board shows, so a batch is given to it once: none into an empty board, across hands or views
        Vector<TileFlight> flights;
        if (sameHand && _tableBoard.HasTiles() && _flightSeconds > 0.0f && SameView(_given.layout, _giving.layout) && MayFly(_given, hand, _givenMoves)) {
            flights = PlanFlights(_given, _giving, {moves.data() + _givenMoves, moves.size() - _givenMoves});
        }
        const ViewerHandLook look = LookAtViewerHand(*game);
        TableBoardInput table = BoardInputOf(*game, _giving.layout, look);
        table.flights = {flights.data(), flights.size()};
        table.sources = &_given.layout;
        TableBoardMotion motion{.settle = !sameHand};
        // A table that stands holds the board's moves, as it holds its own clocks
        if (_flightSeconds > 0.0f) {
            motion.durationScale = TableIsLive(*game) ? Seconds(_flightSeconds) / kTileFlightSeconds : kHeldDurationScale;
        }
        _tableBoard.Publish(table, motion);
        _flights.clear();  // the board has this table now, and whatever the last draw saw fly in it

        eastl::swap(_given, _giving);
        _givenHand = now;
        _givenMoves = moves.size();
    }

    bool MahjongTableComponent::ClockRuns(const MahjongGame& game) const {
        if (!TableIsLive(game)) {
            return false;
        }
        if (_highlightLeft > 0.0f || _lostLeft > 0.0f || _handOverHoldLeft > 0.0f || !_flights.empty()) {
            return true;
        }
        return ComputerActs(game) && !IsRefused(game.GetSession());
    }

    bool MahjongTableComponent::IsRefused(const TableSession& session) const {
        return _refused && _refused->version == session.Version() && _refused->starts == session.StartCount();
    }

    void MahjongTableComponent::DropComputerStep() {
        _thinking.Drop();
        _step.reset();
        _burst = Burst::None;
        _firstInWindow = false;
    }

    bool MahjongTableComponent::BeginComputerStep(TableSession& session, const HandModel& hand) {
        BE_PROFILE_SCOPE("MahjongTable::BeginComputerStep");
        Optional<ComputerStepJob> job = session.BeginComputerStep();
        if (!job) {
            return false;
        }
        if (_burst == Burst::None) {
            _firstInWindow = IsClaimWindow(hand.GetPhase());
            _burstSerial = WindowSerial(hand);
        }
        _step = StepInProgress{job->Version(), job->StartCount()};
        if (CoreManager::GetControlService().IsManualClock()) {
            job->Run();  // frames are `step`s of a script there: the answer is computed at once, whatever the clock of the machine says
        }
        _thinking.Start(std::move(*job));
        return true;
    }

    void MahjongTableComponent::PlayComputers(MahjongGame& game, float deltaTime) {
        BE_PROFILE_SCOPE("MahjongTable::PlayComputers");
        TableSession& session = game.GetSession();
        if (&session != _pacedSession) {
            // Another table is shown. The counts of two sessions can agree, so nothing begun on the one before may reach this one
            DropComputerStep();
            _refused.reset();
            _computerClock = 0.0f;
            _pacedSession = &session;
        }
        if (!ComputerActs(game)) {
            DropComputerStep();
            _computerClock = 0.0f;
            return;
        }
        if (IsRefused(session)) {
            return;  // the same table would refuse again, once every frame
        }
        if (_step && (_step->version != session.Version() || _step->starts != session.StartCount())) {
            // A control action, a new match or a person got in between: the answer is for a table that is gone. The pause already spent stays
            _thinking.Drop();
            _step.reset();
            _burst = Burst::None;
        }
        const HandModel& hand = game.GetMatch().Hand();
        const float pause = Seconds(kComputerStepSeconds);
        if (_burst == Burst::None && _computerClock < pause) {
            if (!_step && !BeginComputerStep(session, hand)) {
                return;
            }
            _computerClock += deltaTime;
        }
        // Past the pause the answer is applied when it is there; a search that is still running is not waited for (no blocking)
        while (_burst != Burst::None || _computerClock >= pause) {
            if (!_step && !BeginComputerStep(session, hand)) {
                return;
            }
            Optional<ComputerStepJob> job = _thinking.TakeFinished();
            if (!job) {
                return;
            }
            _step.reset();
            const Optional<StepResult> stepped = session.FinishComputerStep(*job);
            if (!stepped) {
                _burst = Burst::None;
                continue;
            }
            if (!stepped->has_value()) {
                LOG_ERROR("MahjongTableComponent: a computer seat's action was refused");
                _refused = StepInProgress{job->Version(), job->StartCount()};
                DropComputerStep();
                return;
            }
            if (_burst == Burst::None) {
                _computerClock = 0.0f;  // one action a period, whatever the frame took
                if (!_firstInWindow) {
                    return;
                }
                _burst = Burst::Window;
            } else if (_burst == Burst::Discard) {
                _burst = Burst::None;
                HoldScoreTableIfBeaten(game, _burstSerial);
                return;
            }
            // The pause after a discard is one whether or not a window opened (a longer one would tell a person that a computer holds a
            // claim): the computers settle a window within the pause, and a computer that is to discard after it does so in the same pause.
            if (_burst == Burst::Window && !(ComputerActs(game) && IsClaimWindow(hand.GetPhase()))) {
                _burst = Burst::Discard;
            }
            if (_burst == Burst::Discard && !ComputerActs(game)) {
                _burst = Burst::None;
                HoldScoreTableIfBeaten(game, _burstSerial);
                return;
            }
        }
    }

    void MahjongTableComponent::PublishSelectedText(Tile tile) {
        BE_PROFILE_SCOPE("MahjongTable::PublishSelectedText");
        UIVars& vars = CoreManager::GetUIVars();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const PoolString name = Ids::selectedTileText;
        // This component is the only owner of the label `SelectedTile` of the node `Hud`
        if (tile.IsValid() != _selectedLabelShown) {
            _selectedLabelShown = tile.IsValid();
            UICanvasComponent::SetElementVisibleByName(GetScene(), Ids::SelectedTile, _selectedLabelShown);
        }
        if (tile == _textTile && (!tile.IsValid() || strings.GetVersion() == _textStringsVersion) && vars.Has(name)) {
            return;
        }
        _textTile = tile;
        _textStringsVersion = strings.GetVersion();
        const String text = tile.IsValid() ? SelectedTileText(strings, tile) : String();
        vars.Set(name, StringView(text));
    }

    void MahjongTableComponent::PublishHover(const MahjongGame* game, float viewWidth, float viewHeight) {
        BE_PROFILE_SCOPE("MahjongTable::PublishHover");
        Scene& scene = GetScene();
        const bool live = game != nullptr && game->GetMatch().GetPhase() != MatchPhase::NotStarted;
        // A pointer that the table cannot follow any more is forgotten, not kept: the pause and the cover take it without a motion to say so
        // (a canvas that takes the motion ends it through `OnPointerExit`, the board's gestures by taking their mark off)
        if (!live || game->IsTablePaused() || game->GetSession().HandoffPending()) {
            _pointerSeen = false;
            DropBoardHover();
        }
        const TileSlot* slot = nullptr;
        Tile tile;
        if (BoardDraws()) {
            if (const Optional<TableBoardSlot> marked = _boardPointerHovers ? _tableBoard.HoveredSlot() : std::nullopt) {
                slot = TableSlotAt(_shown.layout, marked->zone, marked->index);
            }
        } else if (_pointerSeen) {
            slot = SlotAt(_shown.layout, scene.ScreenToSceneX(_pointerX), scene.ScreenToSceneY(_pointerY));
        }
        if (slot != nullptr) {
            // A tile in the air is not where its slot is; with the board this is a batch it has not been given yet
            const auto flying = [&](const TileFlight& flight) { return flight.key.Matches(*slot); };
            if (eastl::none_of(_flights.begin(), _flights.end(), flying)) {
                const Optional<Tile> shown = TileOfSlot(game->GetMatch().Hand(), *slot, FacesOf(game->GetSession()).Shows(slot->seat));
                tile = shown.value_or(Tile{});
            }
            if (!tile.IsValid()) {
                slot = nullptr;
            }
        }

        UIVars& vars = CoreManager::GetUIVars();
        const UIStrings& strings = CoreManager::GetUIStrings();
        const PoolString name = Ids::tileHoverText;
        if (tile.IsValid() != _hoverShown) {
            _hoverShown = tile.IsValid();
            UICanvasComponent::SetElementVisibleByName(scene, Ids::TileHoverPlate, _hoverShown);
        }
        // A tile of the viewer's own hand says what the bar of the hints on it means (the hints draw it a frame ahead of this word at most)
        DangerMark danger = DangerMark::None;
        if (slot != nullptr && slot->role == SlotRole::HandTile && slot->seat == _shown.layout.viewer) {
            if (const MahjongHintsComponent* hints = MahjongHintsComponent::GetActive()) {
                danger = hints->DangerOf(tile);
            }
        }
        const bool wordsChanged = tile.IsValid() && strings.GetVersion() != _hoverStringsVersion;
        if (tile != _hoverTile || wordsChanged || !vars.Has(name)) {
            _hoverTile = tile;
            const String text = tile.IsValid() ? TileName(strings, tile) : String();
            vars.Set(name, StringView(text));
        }
        const PoolString dangerName = Ids::tileHoverDanger;
        const bool dangerMoved = danger != _hoverDanger;
        if (dangerMoved || wordsChanged || !vars.Has(dangerName)) {
            const String text = danger != DangerMark::None ? Tr(strings, DangerHoverKey(danger)) : String();
            vars.Set(dangerName, StringView(text));
        }
        if (tile.IsValid()) {
            _hoverStringsVersion = strings.GetVersion();
        }
        if (slot == nullptr && !dangerMoved) {
            return;
        }
        // The plate is laid out again each time it moves or grows; it is in place when the canvas of the node draws, later in this frame
        const IntrusivePtr<UICanvasComponent> canvas = FindCanvasOf(scene, Ids::TileHover);
        UIElement* plate = FindElementIn(canvas, Ids::TileHoverPlate);
        if (plate == nullptr) {
            return;
        }
        UIRectSpec& spec = plate->style.rect;
        if (dangerMoved) {
            const bool worded = danger != DangerMark::None;
            if (worded != (_hoverDanger != DangerMark::None)) {
                spec.height = UILength::Px(worded ? kHoverPlateTallHeight : kHoverPlateHeight);
                UICanvasComponent::SetElementVisibleByName(scene, Ids::TileHoverDanger, worded);
            }
            if (UIElement* line = FindElementIn(canvas, Ids::TileHoverDanger); UITextComponent* label = line != nullptr ? line->GetComponent<UITextComponent>() : nullptr) {
                label->textColor = DangerMarkColor(danger);
            }
            _hoverDanger = danger;
            canvas->Invalidate();
        }
        if (slot == nullptr) {
            return;
        }
        const Rect place = HoverPlateRect(slot->rect, spec.width.value, spec.height.value, viewWidth, viewHeight);
        if (spec.x.value != place.x || spec.y.value != place.y) {
            spec.x = UILength::Px(place.x);
            spec.y = UILength::Px(place.y);
            canvas->Invalidate();
        }
    }

    void MahjongTableComponent::PublishRegions(const TableLayout& layout) {
        BE_PROFILE_SCOPE("MahjongTable::PublishRegions");
        RebuildTableRegions(layout, _regions);
        bool publish = !SameRegions(_regions, _publishedRegions);
        // A node the scene lacks is looked for again (the scene of a test may get it later); in the game all are found at the first draw
        Scene& scene = GetScene();
        for (size_t i = 0; i < kRegionNodeCount; ++i) {
            if (!_regionCanvases[i]) {
                _regionCanvases[i] = FindCanvasOf(scene, PoolString::Intern(kRegionNodes[i]));
                publish = publish || _regionCanvases[i];
            }
        }
        if (!publish) {
            return;
        }
        // The names are interned for the new set only; a name that left the spec is withdrawn from every canvas
        Vector<PoolString> names;
        names.reserve(_regions.size());
        for (const TableRegion& region : _regions) {
            names.push_back(PoolString::Intern(region.name));
        }
        for (const PoolString& old : _regionNames) {
            if (eastl::find(names.begin(), names.end(), old) == names.end()) {
                for (const IntrusivePtr<UICanvasComponent>& canvas : _regionCanvases) {
                    if (canvas) {
                        canvas->RemoveRegion(old);
                    }
                }
            }
        }
        for (const IntrusivePtr<UICanvasComponent>& canvas : _regionCanvases) {
            if (!canvas) {
                continue;
            }
            for (size_t i = 0; i < _regions.size(); ++i) {
                canvas->SetRegion(names[i], _regions[i].rect);
            }
        }
        _regionNames = eastl::move(names);
        _publishedRegions = _regions;
    }

    void MahjongTableComponent::SetAtlasTexture(IntrusivePtr<ITexture> texture) {
        _atlas = ResourceHandle<ITexture>(std::move(texture));
    }

    void MahjongTableComponent::SetEmblemTexture(IntrusivePtr<ITexture> texture) {
        _emblems = ResourceHandle<ITexture>(std::move(texture));
    }

    void MahjongTableComponent::BeginPanelMesh() {
        if (_panelVertices.capacity() == 0) {
            _panelVertices.reserve(kPanelVertexReserve);
            _panelIndices.reserve(kPanelIndexReserve);
        }
        _panelVertices.clear();
        _panelIndices.clear();
    }

    void MahjongTableComponent::DrawPanel(IRenderer& renderer, const Rect& rect, float unit, bool turn) {
        BeginPanelMesh();
        const float pixelsPerUnit = renderer.GetViewTransform().scale;
        const UICorners corners = PanelCorners(unit);
        // The order of `UIElement::DrawBoxIn`, with the marks of the turn over it
        const UIShadowSpec shadow{0.0f, kShadowOffsetY * unit, kShadowBlur * unit, 0.0f, _palette.seatPlateShadow};
        UIBoxMesh::AppendShadow(_panelVertices, _panelIndices, rect, corners, shadow, pixelsPerUnit);
        UIBoxMesh::AppendFill(_panelVertices, _panelIndices, rect, corners, _palette.seatPlate, UIGradientSpec{UIGradientDirection::Vertical, _palette.seatPlateDeep}, pixelsPerUnit);
        UIBoxMesh::AppendBorder(_panelVertices, _panelIndices, rect, corners, kSeatPlateBorder * unit, _palette.seatPlateFrame, pixelsPerUnit);
        UIBoxMesh::AppendHighlight(_panelVertices, _panelIndices, rect, corners, _palette.seatPlateHighlight, pixelsPerUnit);
        if (turn) {
            UIBoxMesh::AppendFill(_panelVertices, _panelIndices, rect, corners, kTurnMark, UIGradientSpec{}, pixelsPerUnit);
            UIBoxMesh::AppendBorder(_panelVertices, _panelIndices, rect, corners, kSeatTurnFrameWidth * unit, kSeatTurnFrame, pixelsPerUnit);
        }
        if (!_panelVertices.empty()) {
            renderer.DrawGeometry(nullptr, _panelVertices, _panelIndices, 0.0f, 0.0f);
        }
    }

    void MahjongTableComponent::DrawPanelTint(IRenderer& renderer, const Rect& rect, float unit, const Color& color) {
        BeginPanelMesh();
        UIBoxMesh::AppendFill(_panelVertices, _panelIndices, rect, PanelCorners(unit), color, UIGradientSpec{}, renderer.GetViewTransform().scale);
        if (!_panelVertices.empty()) {
            renderer.DrawGeometry(nullptr, _panelVertices, _panelIndices, 0.0f, 0.0f);
        }
    }

    void MahjongTableComponent::DrawPanelFrame(IRenderer& renderer, const Rect& rect, float unit, float width, const Color& color) {
        BeginPanelMesh();
        UIBoxMesh::AppendBorder(_panelVertices, _panelIndices, rect, PanelCorners(unit), width, color, renderer.GetViewTransform().scale);
        if (!_panelVertices.empty()) {
            renderer.DrawGeometry(nullptr, _panelVertices, _panelIndices, 0.0f, 0.0f);
        }
    }

    void MahjongTableComponent::OnTargetDraw() {
        BE_PROFILE_SCOPE("MahjongTable::OnDraw");
        SetShape(WholeWindowShape(GetScene(), *CoreManager::GetRenderer()));
        RefreshPalette();
        IRenderer& renderer = *CoreManager::GetRenderer();
        const ViewSize view = ActiveViewSize(GetScene());
        const WindowNumbers window = ReadWindow();
        // This node draws first, so every canvas lays out with the floor of this window in the same frame
        _touchFloor.Apply(GetScene(), window.context.pixelDensity);
        const TableProfile profile = ProfileOf(window, view);
        _drawnSmallHandTile = HasSmallHandTile(window, view, profile);
        const float viewWidth = view.width;
        const float viewHeight = view.height;
        // Under Home's 3D table nothing of the 2D one is drawn: it would lie over the 3D (the stage component paints the other canvases away)
        const MahjongGame* game = MahjongGame::GetActive();
        const bool underStage = HomeStageOn(game);
        // The layout is built in design units and scaled to the view: widths measured in units here are scaled the same way
        const float unit = LayoutScale(viewWidth, viewHeight);
        const float rim = kRimWidth * unit;
        if (!underStage) {
            // Stretched over whichever view is active, the vignette and the grain hide the change of aspect (a portrait texture of its own is for
            // a look that asks for it); the flat colour without a texture (the backend refused it, a test renderer)
            if (ITexture* felt = FeltTexture(renderer)) {
                renderer.DrawTexture(*felt, nullptr, 0.0f, 0.0f, viewWidth, viewHeight);
            } else {
                renderer.DrawFilledRect(0.0f, 0.0f, viewWidth, viewHeight, _palette.felt);
            }
            renderer.DrawFilledRect(0.0f, 0.0f, viewWidth, rim, _palette.feltRim);
            renderer.DrawFilledRect(0.0f, viewHeight - rim, viewWidth, rim, _palette.feltRim);
            renderer.DrawFilledRect(0.0f, rim, rim, viewHeight - 2.0f * rim, _palette.feltRim);
            renderer.DrawFilledRect(viewWidth - rim, rim, rim, viewHeight - 2.0f * rim, _palette.feltRim);
            const float lip = kFeltLipWidth * unit;
            renderer.DrawFilledRect(rim, rim, viewWidth - 2.0f * rim, lip, _palette.feltLip);
            renderer.DrawFilledRect(rim, viewHeight - rim - lip, viewWidth - 2.0f * rim, lip, _palette.feltLip);
            renderer.DrawFilledRect(rim, rim + lip, lip, viewHeight - 2.0f * (rim + lip), _palette.feltLip);
            renderer.DrawFilledRect(viewWidth - rim - lip, rim + lip, lip, viewHeight - 2.0f * (rim + lip), _palette.feltLip);
        }

        // The two snapshots trade places and one is refilled in place, so a table at rest draws without the heap
        eastl::swap(_previous, _shown);
        ClearSnapshot(_shown);
        const TableSnapshot& before = _previous;
        _chowTakes = ChowTakes{};
        _drawnSelected.reset();
        if (game != nullptr) {
            _speed = game->GetAnimationSpeed();
        }
        PublishScreen(game, window.context, window.minTouchSize);
        RefreshSelection(game);
        // Under the 3D table the table is as one that has no match: nothing is selected, hovered or in flight, and it starts as a new one when Home closes
        if (game == nullptr || underStage || game->GetMatch().GetPhase() == MatchPhase::NotStarted) {
            if (_useBoardHand && _tableBoard.HasTiles()) {
                CoreManager::GetFrameDemand().Request();  // the next update takes the tiles off the board
            }
            PublishSelectedText(Tile{});
            PublishHover(nullptr, viewWidth, viewHeight);
            EndFlights();
            _eventWatch.Forget();
            return;
        }
        const TableSession& session = game->GetSession();
        const HandModel& hand = game->GetMatch().Hand();
        const NewMoves news = FollowMoves(*game);
        FollowEvents(*game);
        const Faces faces = FacesOf(session);
        const Seat bottom = BottomSeat(session);
        FillInput(_input, hand, bottom);
        TableInput& input = _input;
        input.profile = profile;
        if (!_layoutSpec && !_noLayoutSpecLogged) {
            // A wiring mistake the player would otherwise see only as an empty table
            _noLayoutSpecLogged = true;
            LOG_ERROR("MahjongTableComponent: no table layout spec (the config 'TableLayout'), the table has no tiles");
        }
        static const TableLayoutSpec kNoLayoutSpec;  // describes no shape, so it gives no slots
        RebuildTableLayout(_shown.layout, input, _layoutSpec ? *_layoutSpec : kNoLayoutSpec, viewWidth, viewHeight);
        PublishRegions(_shown.layout);
        FillSnapshot(_shown, hand, faces, bottom);
        PlanBatch(before, news, hand);
        const TableLayout& layout = _shown.layout;
        const ViewerHandLook look = LookAtViewerHand(*game);
        _chowTakes = look.chowTakes;
        _drawnSelected = look.selected;
        PublishSelectedText(_drawnSelected ? _selectedTile : Tile{});
        // The board shows the table of the last update; a change the draw is the first to see needs one more frame
        const bool boardDraws = BoardDraws();
        if (boardDraws && !_tableBoard.Shows(BoardInputOf(*game, layout, look))) {
            CoreManager::GetFrameDemand().Request();
        }

        // A face or the back (nullopt) placed as `place` says, from the atlas else a plain rectangle; `stack` draws the wall stack seen from
        // above instead. A turned tile gets the unturned rectangle and the turn about the pivot; else `place.upright` is the screen rectangle.
        const auto drawFace = [&](const TilePlacement& place, Optional<Tile> face, bool stack = false) {
            const Rect& upright = place.upright;
            const DrawTransform turn{place.rotation, place.pivotX, place.pivotY};
            const bool turned = !turn.IsIdentity();
            if (_atlas) {
                const Rect source = stack ? StackRect(*_backSet) : face ? SourceRect(*face) : BackRect(*_backSet);
                if (turned) {
                    renderer.DrawTransformedTexture(*_atlas, &source, upright.x, upright.y, upright.w, upright.h, kUntinted, turn);
                } else {
                    renderer.DrawTexture(*_atlas, &source, upright.x, upright.y, upright.w, upright.h);
                }
                return;
            }
            const auto fill = [&](const Rect& part, const Color& color) {
                if (turned) {
                    renderer.DrawTransformedRect(part.x, part.y, part.w, part.h, color, turn);
                } else {
                    renderer.DrawFilledRect(part.x, part.y, part.w, part.h, color);
                }
            };
            fill(upright, face ? kPlainFace : kPlainBack);
            if (face) {
                const float insetX = upright.w * kPlainMarkInset;
                const float insetY = upright.h * kPlainMarkInset;
                fill(Rect{upright.x + insetX, upright.y + insetY, upright.w - 2.0f * insetX, upright.h - 2.0f * insetY}, PlainMarkColor(*face));
            }
        };
        // A shadow layer is the atlas's white tinted, not a plain fill, which would end the batch of the faces at every tile
        constexpr Rect white = WhiteRect();
        const auto drawShadowLayer = [&](const Rect& part, const Color& color) {
            if (_atlas) {
                renderer.DrawTexture(*_atlas, &white, part.x, part.y, part.w, part.h, color);
            } else {
                renderer.DrawFilledRect(part.x, part.y, part.w, part.h, color);
            }
        };
        // Two layers, drawn under the marks so the gold frame of a pending discard lies even over both
        const auto drawShadow = [&](const Rect& rect) {
            const float margin = kTileShadowSoftMargin * unit;
            const float offset = kTileShadowOffset * unit;
            drawShadowLayer(Rect(rect.x + offset - margin, rect.y + offset - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin), kTileShadowSoft);
            drawShadowLayer(Rect(rect.x + offset, rect.y + offset, rect.w, rect.h), kTileShadow);
        };
        const auto drawTile = [&](const Rect& rect, const TilePlacement& place, Optional<Tile> face) {
            drawShadow(rect);
            drawFace(place, face);
        };

        // The centre panel and the seat plates show public facts only, so they show under the cover and for a spectator
        const Array<SeatPlateFacts, kSeatCount> facts = MakeSeatPlateFacts(session, hand);
        const Seat turnSeat = TurnSeat(session, hand);
        const Rect& panel = layout.zones.centerPanel;
        DrawPanel(renderer, panel, unit, false);
        const float corner = kSeatPlateCorner * unit;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (facts[seat].turn) {
                const Rect light = InsetAlong(PanelTurnLight(panel, SeatPosition(bottom, seat), kPanelTurnLightWidth * unit), corner);
                renderer.DrawFilledRect(light.x, light.y, light.w, light.h, kPanelTurnLight);
            }
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (facts[seat].dealer) {
                const Rect mark = PanelDealerMark(panel, SeatPosition(bottom, seat), kDealerMarkHeight * unit);
                renderer.DrawFilledRect(mark.x, mark.y, mark.w, mark.h, kPanelDealerMark);
            }
        }

        // The blink and frame of the last claim window go over the plate, its dealer bar and its emblem
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Rect& box = layout.zones.seatPlates[seat];
            DrawPanel(renderer, box, unit, facts[seat].turn);
            if (facts[seat].dealer) {
                const Rect bar = InsetAlong(Rect(box.x, box.y, box.w, kDealerMarkHeight * unit), corner);
                renderer.DrawFilledRect(bar.x, bar.y, bar.w, bar.h, kDealerMark);
            }
            DrawEmblem(renderer, _emblems.Get(), EmblemBox(box, unit), facts[seat], unit);
            if (_lostLeft > 0.0f) {
                if (seat == _lostWinner && BlinkIsOn(Seconds(kClaimLostSeconds) - _lostLeft, Seconds(kClaimBlinkSeconds))) {
                    DrawPanelTint(renderer, box, unit, kClaimHighlight);
                }
                if (_lostSeats[seat]) {
                    DrawPanelFrame(renderer, box, unit, kSeatTurnFrameWidth * unit, kClaimLostFrame);
                }
            }
        }

        // The rack under the bottom seat's hand is public, face up or not; it ends at the rim, which the hand's own padding would reach
        if (IsSeat(bottom)) {
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, bottom);
            if (bounds.w > 0.0f) {
                Rect plate = Padded(bounds, kRackPadding * unit);
                plate.h = eastl::min(plate.h, viewHeight - rim - plate.y);
                const float edge = kHandRackLipWidth * unit;
                renderer.DrawFilledRect(plate.x, plate.y, plate.w, plate.h, _palette.handRackLip);
                renderer.DrawFilledRect(plate.x + edge, plate.y, plate.w - 2.0f * edge, plate.h - edge, _palette.handRack);
            }
        }

        if (IsSeat(turnSeat)) {
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, turnSeat);
            if (bounds.w > 0.0f) {
                const Rect marked = Padded(bounds, kActingMargin * unit);
                renderer.DrawFilledRect(marked.x, marked.y, marked.w, marked.h, kTurnMark);
            }
        }
        // Nothing while a tile of the set is in the air
        if (_highlightLeft > 0.0f && !_highlightWaits) {
            const Rect bounds = BoundsOfMeld(layout, _highlightSeat, _highlightMeld);
            if (bounds.w > 0.0f && BlinkIsOn(Seconds(kClaimHighlightSeconds) - _highlightLeft, Seconds(kClaimBlinkSeconds))) {
                const Rect marked = Padded(bounds, kActingMargin * unit);
                renderer.DrawFilledRect(marked.x, marked.y, marked.w, marked.h, kClaimHighlight);
            }
        }
        // Public: reads the flag only, so it shows under the cover and at the end of the hand too
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (!hand.GetHand(seat).callingDeclared) {
                continue;
            }
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, seat);
            if (bounds.w > 0.0f) {
                DrawFrame(renderer, Padded(bounds, kActingMargin * unit), kCallingFrameWidth * unit, kCallingFrame);
            }
        }
        const PileMarks pileMarks = PileMarksOf(session, hand);

        const auto drawWindMark = [&](const Rect& rect, WindMark mark) {
            if (mark == WindMark::None) {
                return;
            }
            const float bar = kWindMarkBarHeight * unit;
            if (mark == WindMark::Both) {
                const float half = rect.w * 0.5f;
                renderer.DrawFilledRect(rect.x, rect.y, half, bar, kSeatWindMark);
                renderer.DrawFilledRect(rect.x + half, rect.y, rect.w - half, bar, kRoundWindMark);
                return;
            }
            renderer.DrawFilledRect(rect.x, rect.y, rect.w, bar, mark == WindMark::Seat ? kSeatWindMark : kRoundWindMark);
        };

        // The face turns as `place` says, every mark of the slot follows the screen rectangle `rect`
        const auto drawSlot = [&](const TileSlot& slot, const Rect& rect, const TilePlacement& place) {
            const PlayerHand& held = hand.GetHand(slot.seat);
            switch (slot.role) {
                case SlotRole::HandTile:
                    drawTile(rect, place, faces.Shows(slot.seat) ? Optional<Tile>(held.concealed[slot.index]) : std::nullopt);
                    if (slot.seat == bottom) {
                        const HandTileMarks& marks = look.marks[slot.index];
                        if (marks.drawn) {
                            renderer.DrawFilledRect(rect.x, rect.y, rect.w, rect.h, kDrawnTileMark);
                        }
                        if (marks.chow) {
                            DrawFrame(renderer, rect, kPendingMargin * unit, kPendingFrame);
                        }
                        if (marks.keepsWaiting) {
                            const float bar = kKeepsWaitingBarHeight * unit;
                            renderer.DrawFilledRect(rect.x, rect.y + rect.h - bar, rect.w, bar, kKeepsWaitingMark);
                        }
                        drawWindMark(rect, marks.wind);
                        if (marks.advised) {
                            DrawFrame(renderer, rect, kPendingMargin * unit, kAdvisedFrame);
                        }
                        if (marks.veiled) {
                            renderer.DrawFilledRect(rect.x, rect.y, rect.w, rect.h, kVeil);
                        }
                    }
                    break;
                case SlotRole::MeldTile: {
                    const Meld& meld = held.melds[slot.index];
                    // An open set is public; a concealed kong is as hidden as the hand it was made from.
                    const bool shown = !meld.concealed || faces.Shows(slot.seat);
                    drawTile(rect, place, shown ? Optional<Tile>(MeldTileAt(meld, slot.part)) : std::nullopt);
                    if (slot.claimEdge != Edge::None) {
                        const Rect bar = EdgeBar(rect, slot.claimEdge, kClaimedEdgeWidth * unit);
                        renderer.DrawFilledRect(bar.x, bar.y, bar.w, bar.h, kClaimedEdge);
                    }
                    break;
                }
                case SlotRole::BonusTile:
                    drawTile(rect, place, held.bonus[slot.index]);
                    break;
                case SlotRole::DiscardTile:
                    if (slot.index == pileMarks.pending) {
                        drawShadow(rect);
                        const Rect framed = Padded(rect, kPendingMargin * unit);
                        renderer.DrawFilledRect(framed.x, framed.y, framed.w, framed.h, kPendingFrame);
                        drawFace(place, hand.Discards()[slot.index].tile);
                    } else {
                        drawTile(rect, place, hand.Discards()[slot.index].tile);
                    }
                    if (slot.index == pileMarks.last) {
                        renderer.DrawFilledRect(rect.x, rect.y, rect.w, rect.h, kLastDiscardMark);
                    }
                    break;
                case SlotRole::WallStack:
                    drawFace(place, std::nullopt, /*stack=*/true);
                    break;
            }
        };

        // A slot whose tile is in the air is drawn in the second pass; a flight whose slot the layout no longer has is ignored. With the board the
        // table draws no tile, at rest or in the air: its flights only time what waits for a landing
        const auto flightOf = [&](const TileSlot& slot) -> const TileFlight* {
            for (const TileFlight& flight : _flights) {
                if (flight.key.Matches(slot)) {
                    return &flight;
                }
            }
            return nullptr;
        };
        // The raised tile is drawn after the other slots: it rises over the bonus row above the hand, which comes later in the layout
        const TileSlot* raised = nullptr;
        for (const TileSlot& slot : layout.slots) {
            if (boardDraws || flightOf(slot) != nullptr) {
                continue;
            }
            if (_drawnSelected && slot.role == SlotRole::HandTile && slot.seat == bottom && slot.index == *_drawnSelected) {
                raised = &slot;
                continue;
            }
            drawSlot(slot, slot.rect, PlacementOf(slot.rect, slot.rotation));
        }
        if (raised != nullptr) {
            const Rect lifted = RaisedRect(raised->rect);
            drawSlot(*raised, lifted, PlacementOf(lifted, raised->rotation));
        }
        if (!boardDraws && !_flights.empty()) {
            const float progress = Ease(kTileFlightEase, _flightSeconds > 0.0f ? _flightElapsed / Seconds(_flightSeconds) : 1.0f);
            for (const TileSlot& slot : layout.slots) {
                if (const TileFlight* flight = flightOf(slot)) {
                    drawSlot(slot, FlightRect(*flight, slot.rect, progress), FlightPlacement(*flight, slot, progress));
                }
            }
        }
        PublishHover(game, viewWidth, viewHeight);
    }

}  // namespace BECore::Mahjong
