#include "MahjongTableGroundComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Resource/ResourceManager.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/UI/UIColor.h>
#include <BECore/UI/UIThemes.h>
#include <Events/ApplicationEvents.h>
#include <Events/RenderEvents.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongTableGroundComponent.gen.hpp>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/EmblemAtlas.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableLook.h>
#include <Mahjong/Table/TablePalette.h>
#include <Mahjong/Table/TableRegions.h>
#include <Mahjong/Table/UiPalette.h>

namespace BECore::Mahjong {

    namespace {

        /// The names of the node file: the elements and the regions of its own (the zones of the panels are `TableRegions.h`).
        struct Ids {
            static constexpr auto Felt = "Felt"_intern;
            static constexpr auto FeltFlat = "FeltFlat"_intern;
            static constexpr auto Match = "Match"_intern;
            static constexpr auto Turn = "Turn"_intern;
            static constexpr auto Dealer = "Dealer"_intern;
            static constexpr auto Emblem = "Emblem"_intern;
            static constexpr auto TurnRing = "TurnRing"_intern;
            static constexpr auto CallingRing = "CallingRing"_intern;
            static constexpr auto CallingBox = "CallingBox"_intern;
            static constexpr auto Blink = "Blink"_intern;
            static constexpr auto Lost = "Lost"_intern;
            static constexpr auto panelLight = "ground.panelLight"_intern;
            static constexpr auto panelDealer = "ground.panelDealer"_intern;
            static constexpr auto rack = "ground.rack"_intern;
            static constexpr auto acting = "ground.acting"_intern;
            static constexpr auto newSet = "ground.newSet"_intern;
            static constexpr auto calling0 = "ground.calling0"_intern;
            static constexpr auto calling1 = "ground.calling1"_intern;
            static constexpr auto calling2 = "ground.calling2"_intern;
            static constexpr auto calling3 = "ground.calling3"_intern;
        };

        constexpr StringView kPlateElements[kSeatCount] = {"Plate0", "Plate1", "Plate2", "Plate3"};

        /// `bar`, a bar along an edge of a rounded panel, shortened by `inset` at both ends along its length, so it stays on the straight part of the edge.
        Rect InsetAlong(const Rect& bar, float inset) {
            if (bar.w >= bar.h) {
                return bar.w > 2.0f * inset ? Rect(bar.x + inset, bar.y, bar.w - 2.0f * inset, bar.h) : bar;
            }
            return bar.h > 2.0f * inset ? Rect(bar.x, bar.y + inset, bar.w, bar.h - 2.0f * inset) : bar;
        }

        /// The blink of `kClaimHighlight`: on for the first half of each period `blinkSeconds` of the `elapsed` time of a mark.
        bool BlinkIsOn(float elapsed, float blinkSeconds) {
            return std::fmod(elapsed, blinkSeconds) < blinkSeconds * 0.5f;
        }

        /// `rect` grown by `margin` on every side; empty for the empty bounds of tiles that are not there.
        Rect Around(const Rect& rect, float margin) {
            return rect.w > 0.0f ? Rect(rect.x - margin, rect.y - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin) : Rect();
        }

    }  // namespace

    MahjongTableGroundComponent::~MahjongTableGroundComponent() {
        ReleaseFelt();
    }

    void MahjongTableGroundComponent::OnAttached() {
        _emblems = CoreManager::GetResourceManager().Load<ITexture>(kEmblemAtlasPath);
        if (!_emblems) {
            LOG_WARNING("MahjongTableGroundComponent: the emblem atlas '{}' did not load, the seat plates have no emblems", kEmblemAtlasPath);
        }
        _panelRegion = PoolString::Intern(kCenterPanelRegionName);
        for (int position = 0; position < kSeatCount; ++position) {
            _plates[position].region = PoolString::Intern(kPlateRegionNames[position]);
        }
        Subscribe<ApplicationEvents::ApplicationCleanUpEvent, &MahjongTableGroundComponent::OnApplicationCleanUp>(this);
        Subscribe<RenderEvents::DeviceResetEvent, &MahjongTableGroundComponent::OnDeviceReset>(this);
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongTableGroundComponent::OnUpdate>(this);
    }

    void MahjongTableGroundComponent::OnApplicationCleanUp() {
        // A GPU object must go before the renderer is destroyed, and components outlive the renderer: the sprites hold the atlas too
        ReleaseFelt();
        for (Plate& plate : _plates) {
            for (const IntrusivePtr<UIImageComponent>& image : {plate.emblemImage, plate.turnRingImage, plate.callingRingImage}) {
                if (image) {
                    image->GetSprite().SetTexture({}, {});
                }
            }
            plate.atlas = nullptr;
        }
        _emblems = {};
    }

    void MahjongTableGroundComponent::OnDeviceReset(const RenderEvents::DeviceResetEvent& event) {
        if (event.targetsOnly) {
            return;  // only what was drawn into render targets is lost, the felt is made from pixels
        }
        // Phase 1 of the engine's two-phase reset: every handle of IRenderer::CreateTexture() goes now and none is made, whichever listener
        // runs first. The felt is not made again in phase 2 (DeviceRestoredEvent): the next draw's RefreshFelt() does it, once, from the
        // key it keeps, so a steady frame has nothing to do and no second handler has to agree with it
        ReleaseFelt();
    }

    void MahjongTableGroundComponent::RefreshFelt(IRenderer& renderer) {
        BE_PROFILE_SCOPE("MahjongTableGround::RefreshFelt");
        const UIThemes& themes = CoreManager::GetUIThemes();
        if (themes.GetVersion() != _themeVersion) {
            _themeFelt = MakeTablePalette(themes).felt;
            _themeVersion = themes.GetVersion();
        }
        if (_feltRenderer != 0 && !ColorsEqual(_feltColor, _themeFelt)) {
            ReleaseFelt();  // the frame before may still read the old texture
        }
        if (renderer.GetId() == _feltRenderer) {
            return;
        }
        // A felt of another renderer is just dropped: that renderer has its own way of freeing it
        UISprite& sprite = _feltImage->GetSprite();
        sprite.SetTexture({});
        _feltRenderer = renderer.GetId();
        _feltColor = _themeFelt;
        // A failure is not retried until the renderer, the colour or the device changes (the flat felt is shown then)
        const FeltPixels pixels = MakeFeltPixels(kFeltTextureWidth, kFeltTextureHeight, _feltColor);
        IntrusivePtr<ITexture> felt = renderer.CreateTexture(pixels.rgba.data(), pixels.width, pixels.height);
        Show(*_feltFlat, !felt);
        sprite.SetTexture(std::move(felt));
    }

    void MahjongTableGroundComponent::ReleaseFelt() {
        // The sprite holds the only reference; it answers with a texture given to it, whatever the name
        if (_feltImage && _feltImage->GetSprite().Resolve(PoolString()) != nullptr) {
            // A frame in flight may still read the texture: the GPU has to be idle before it is freed, unless another renderer made it
            const auto& renderer = CoreManager::GetRenderer();
            if (renderer && renderer->GetId() == _feltRenderer) {
                renderer->WaitIdle();
            }
            _feltImage->GetSprite().SetTexture({});
        }
        _feltRenderer = 0;
    }

    void MahjongTableGroundComponent::SetEmblemTexture(IntrusivePtr<ITexture> texture) {
        _emblems = ResourceHandle<ITexture>(std::move(texture));
    }

    void MahjongTableGroundComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& event) {
        const MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || !TableIsLive(*game)) {
            return;
        }
        if (_lostLeft > 0.0f) {
            _lostLeft = eastl::max(0.0f, _lostLeft - event.deltaTime);
        }
        if (_highlightLeft > 0.0f && !_highlightWaits) {
            _highlightLeft = eastl::max(0.0f, _highlightLeft - event.deltaTime);
        }
        if (_lostLeft > 0.0f || _highlightLeft > 0.0f) {
            // The clocks add up the time of the frames, so a loop on demand has to run them all
            CoreManager::GetFrameDemand().Need(AnimationFrameClass::FiniteEffect);
        }
    }

    bool MahjongTableGroundComponent::FindElements() {
        if (_match) {
            return true;
        }
        _canvas = GetNode().GetComponent<UICanvasComponent>();
        UIElement* match = _canvas ? _canvas->GetRoot().FindByName(Ids::Match) : nullptr;
        UIElement* flat = _canvas ? _canvas->GetRoot().FindByName(Ids::FeltFlat) : nullptr;
        UIElement* felt = _canvas ? _canvas->GetRoot().FindByName(Ids::Felt) : nullptr;
        IntrusivePtr<UIImageComponent> feltImage(felt != nullptr ? felt->GetComponent<UIImageComponent>() : nullptr);
        bool found = match != nullptr && flat != nullptr && feltImage;
        for (int position = 0; found && position < kSeatCount; ++position) {
            found = FindPlate(*match, position);
        }
        if (found) {
            _match = IntrusivePtr<UIElement>(match);
            _feltFlat = IntrusivePtr<UIElement>(flat);
            _feltImage = std::move(feltImage);
        } else if (!_noElementsLogged) {
            // A wiring mistake the player would otherwise see only as a table without panels and marks
            _noElementsLogged = true;
            LOG_ERROR("MahjongTableGroundComponent: the node has no canvas with the elements of the table, there is no felt, no panel and no mark under the tiles");
        }
        return found;
    }

    bool MahjongTableGroundComponent::FindPlate(UIElement& root, int position) {
        UIElement* element = root.FindByName(PoolString::Intern(kPlateElements[position]));
        if (element == nullptr) {
            return false;
        }
        Plate& plate = _plates[position];
        const auto find = [&](PoolString name, IntrusivePtr<UIElement>& part) {
            part = IntrusivePtr<UIElement>(element->FindByName(name));
            return static_cast<bool>(part);
        };
        const auto findImage = [&](PoolString name, IntrusivePtr<UIElement>& part, IntrusivePtr<UIImageComponent>& image) {
            if (!find(name, part)) {
                return false;
            }
            image = IntrusivePtr<UIImageComponent>(part->GetComponent<UIImageComponent>());
            return static_cast<bool>(image);
        };
        if (!find(Ids::Turn, plate.turn) || !find(Ids::Dealer, plate.dealer) || !find(Ids::CallingBox, plate.callingBox) || !find(Ids::Blink, plate.blink) || !find(Ids::Lost, plate.lost) ||
            !findImage(Ids::Emblem, plate.emblem, plate.emblemImage) || !findImage(Ids::TurnRing, plate.turnRing, plate.turnRingImage) ||
            !findImage(Ids::CallingRing, plate.callingRing, plate.callingRingImage)) {
            return false;
        }
        // The rings of the atlas are white
        plate.turnRingImage->tint = kSeatTurnFrame;
        plate.callingRingImage->tint = kCallingFrame;
        return true;
    }

    void MahjongTableGroundComponent::Show(UIElement& element, bool visible) {
        if (element.style.visible != visible) {
            element.style.visible = visible;
            _canvas->Invalidate();
        }
    }

    bool MahjongTableGroundComponent::FollowMoves(const MahjongGame& game) {
        const HandModel& hand = game.GetMatch().Hand();
        const Vector<HandMove>& moves = hand.Moves();
        const SeenHand now = SeenHandOf(game);
        const bool restarted = now != _seenHand || moves.size() < _movesSeen;
        const size_t first = restarted ? moves.size() : _movesSeen;
        _seenHand = now;
        _movesSeen = moves.size();
        if (restarted) {
            // What is on the table now is not news
            _highlightLeft = 0.0f;
            _highlightWaits = false;
            _lostLeft = 0.0f;
            _windowSeen = WindowSerial(hand);
            return false;
        }
        FollowClaimWindow(hand);
        for (size_t i = moves.size(); i > first; --i) {
            if (moves[i - 1].meld >= 0) {
                _highlightSeat = moves[i - 1].seat;
                _highlightMeld = moves[i - 1].meld;
                _highlightLeft = Seconds(kClaimHighlightSeconds);
                return true;
            }
        }
        return false;
    }

    void MahjongTableGroundComponent::FollowClaimWindow(const HandModel& hand) {
        // A pass is no claim: a window that nobody claimed in marks nothing
        const Optional<ClaimWindowResult>& window = hand.LastClaimWindow();
        if (!window || window->serial == _windowSeen) {
            return;
        }
        _windowSeen = window->serial;
        _lostLeft = 0.0f;
        if (window->beaten.empty()) {
            return;
        }
        _lostWinner = window->winner;
        _lostSeats.fill(false);
        for (const LostClaim& lost : window->beaten) {
            _lostSeats[lost.seat] = true;
        }
        _lostLeft = Seconds(kClaimLostSeconds);
    }

    void MahjongTableGroundComponent::PublishPanels(const MahjongGame& game, const TableLayout& layout) {
        const TableSession& session = game.GetSession();
        const Array<SeatPlateFacts, kSeatCount> facts = MakeSeatPlateFacts(session, game.GetMatch().Hand());
        const float unit = LayoutScale(layout.viewWidth, layout.viewHeight);
        const float corner = kSeatPlateCorner * unit;
        const Seat bottom = BottomSeat(session);
        const Rect& panel = layout.zones.centerPanel;
        _canvas->SetRegion(_panelRegion, panel);

        Rect light;
        Rect dealer;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (facts[seat].turn) {
                light = InsetAlong(PanelTurnLight(panel, SeatPosition(bottom, seat), kPanelTurnLightWidth * unit), corner);
            }
            if (facts[seat].dealer) {
                dealer = PanelDealerMark(panel, SeatPosition(bottom, seat), kDealerMarkHeight * unit);
            }
        }
        _canvas->SetRegion(Ids::panelLight, light);
        _canvas->SetRegion(Ids::panelDealer, dealer);

        const bool blink = _lostLeft > 0.0f && BlinkIsOn(Seconds(kClaimLostSeconds) - _lostLeft, Seconds(kClaimBlinkSeconds));
        for (int position = 0; position < kSeatCount; ++position) {
            Plate& plate = _plates[position];
            const Seat seat = SeatAtPosition(bottom, position);
            _canvas->SetRegion(plate.region, layout.zones.seatPlates[seat]);
            Show(*plate.turn, facts[seat].turn);
            Show(*plate.dealer, facts[seat].dealer);
            PublishEmblem(plate, facts[seat]);
            Show(*plate.blink, blink && seat == _lostWinner);
            Show(*plate.lost, _lostLeft > 0.0f && _lostSeats[seat]);
        }
    }

    void MahjongTableGroundComponent::PublishEmblem(Plate& plate, const SeatPlateFacts& facts) {
        const bool atlas = static_cast<bool>(_emblems);
        const int cell = facts.kind == SeatKind::Computer ? ComputerCell(facts.level) : PersonCell();
        if (atlas && (plate.atlas != _emblems.Get() || plate.cell != cell)) {
            plate.atlas = _emblems.Get();
            plate.cell = cell;
            const auto give = [&](UIImageComponent& image, int shown) { image.GetSprite().SetTexture(IntrusivePtr<ITexture>(_emblems.Get()), EmblemRect(shown)); };
            give(*plate.emblemImage, cell);
            give(*plate.turnRingImage, kTurnRingCell);
            give(*plate.callingRingImage, kCallingRingCell);
        }
        // Both rings can show together. Without the atlas the calling mark is a box; the turn is the plate's own tint and frame then
        Show(*plate.emblem, atlas);
        Show(*plate.turnRing, atlas && facts.turn);
        Show(*plate.callingRing, atlas && facts.calling);
        Show(*plate.callingBox, !atlas && facts.calling);
    }

    void MahjongTableGroundComponent::PublishMarks(const MahjongGame& game, const TableLayout& layout) {
        const TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        const float unit = LayoutScale(layout.viewWidth, layout.viewHeight);
        const float margin = kActingMargin * unit;

        // The rack under the bottom seat's hand is public, face up or not; it ends at the rim, which the hand's own padding would reach
        Rect rack;
        if (const Seat bottom = BottomSeat(session); IsSeat(bottom)) {
            rack = Around(BoundsOf(layout, SlotRole::HandTile, bottom), kRackPadding * unit);
            if (!rack.IsEmpty()) {
                rack.h = eastl::min(rack.h, layout.viewHeight - kRimWidth * unit - rack.y);
            }
        }
        _canvas->SetRegion(Ids::rack, rack);

        const Seat turnSeat = TurnSeat(session, hand);
        _canvas->SetRegion(Ids::acting, IsSeat(turnSeat) ? Around(BoundsOf(layout, SlotRole::HandTile, turnSeat), margin) : Rect());

        // Nothing while a tile of the set is in the air
        const bool lit = _highlightLeft > 0.0f && !_highlightWaits && BlinkIsOn(Seconds(kClaimHighlightSeconds) - _highlightLeft, Seconds(kClaimBlinkSeconds));
        _canvas->SetRegion(Ids::newSet, lit ? Around(BoundsOfMeld(layout, _highlightSeat, _highlightMeld), margin) : Rect());

        // Public: reads the flag only, so it shows under the cover and at the end of the hand too
        const PoolString calling[kSeatCount] = {Ids::calling0, Ids::calling1, Ids::calling2, Ids::calling3};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            _canvas->SetRegion(calling[seat], hand.GetHand(seat).callingDeclared ? Around(BoundsOf(layout, SlotRole::HandTile, seat), margin) : Rect());
        }
    }

    void MahjongTableGroundComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongTableGround::OnDraw");
        const MahjongTableComponent* table = MahjongTableComponent::GetActive();
        if (table == nullptr || !FindElements()) {
            return;
        }
        const MahjongGame* game = MahjongGame::GetActive();
        // Under Home's 3D table nothing of the 2D one is drawn
        const bool underStage = HomeStageOn(game);
        _canvas->_visible = !underStage;
        if (!underStage) {
            RefreshFelt(*CoreManager::GetRenderer());
        }
        const bool shown = game != nullptr && !underStage && game->GetMatch().GetPhase() != MatchPhase::NotStarted;
        Show(*_match, shown);
        if (!shown) {
            _highlightWaits = false;
            return;
        }
        _speed = game->GetAnimationSpeed();
        // The table has planned the flights of this draw: a set waits for its tiles to land
        if (FollowMoves(*game) || _highlightWaits) {
            _highlightWaits = table->FliesTo(SlotRole::MeldTile, _highlightSeat, _highlightMeld);
        }
        PublishPanels(*game, table->GetLayout());
        PublishMarks(*game, table->GetLayout());
    }

}  // namespace BECore::Mahjong
