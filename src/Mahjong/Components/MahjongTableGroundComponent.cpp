#include "MahjongTableGroundComponent.h"

#include <BECore/Time/FrameDemand.h>
#include <Events/SceneEvents.h>
#include <Generated/MahjongTableGroundComponent.gen.hpp>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/UiPalette.h>

namespace BECore::Mahjong {

    namespace {

        /// The names of the node file: the group element and the regions of the marks.
        struct Ids {
            static constexpr auto Marks = "Marks"_intern;
            static constexpr auto rack = "ground.rack"_intern;
            static constexpr auto acting = "ground.acting"_intern;
            static constexpr auto newSet = "ground.newSet"_intern;
            static constexpr auto calling0 = "ground.calling0"_intern;
            static constexpr auto calling1 = "ground.calling1"_intern;
            static constexpr auto calling2 = "ground.calling2"_intern;
            static constexpr auto calling3 = "ground.calling3"_intern;
        };

        /// The blink of `kClaimHighlight`: on for the first half of each period `blinkSeconds` of the `elapsed` time of a mark.
        bool BlinkIsOn(float elapsed, float blinkSeconds) {
            return std::fmod(elapsed, blinkSeconds) < blinkSeconds * 0.5f;
        }

        /// `rect` grown by `margin` on every side; empty for the empty bounds of tiles that are not there.
        Rect Around(const Rect& rect, float margin) {
            return rect.w > 0.0f ? Rect(rect.x - margin, rect.y - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin) : Rect();
        }

    }  // namespace

    void MahjongTableGroundComponent::OnAttached() {
        SubscribeInScene<SceneEvents::SceneUpdateEvent, &MahjongTableGroundComponent::OnUpdate>(this);
    }

    void MahjongTableGroundComponent::OnUpdate(const SceneEvents::SceneUpdateEvent& event) {
        const MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || _highlightLeft <= 0.0f || !TableIsLive(*game)) {
            return;
        }
        if (!_highlightWaits) {
            _highlightLeft = eastl::max(0.0f, _highlightLeft - event.deltaTime);
        }
        if (_highlightLeft > 0.0f) {
            // The clock adds up the time of the frames, so a loop on demand has to run them all
            CoreManager::GetFrameDemand().Need(AnimationFrameClass::FiniteEffect);
        }
    }

    bool MahjongTableGroundComponent::FindElements() {
        if (_marks) {
            return true;
        }
        _canvas = GetNode().GetComponent<UICanvasComponent>();
        _marks = IntrusivePtr<UIElement>(_canvas ? _canvas->GetRoot().FindByName(Ids::Marks) : nullptr);
        if (!_marks && !_noElementsLogged) {
            // A wiring mistake the player would otherwise see only as a table without marks
            _noElementsLogged = true;
            LOG_ERROR("MahjongTableGroundComponent: the node has no canvas with the element 'Marks', the table has no marks under its tiles");
        }
        return static_cast<bool>(_marks);
    }

    void MahjongTableGroundComponent::Show(UIElement& element, bool visible) {
        if (element.style.visible != visible) {
            element.style.visible = visible;
            _canvas->Invalidate();
        }
    }

    bool MahjongTableGroundComponent::FollowSets(const MahjongGame& game) {
        const Vector<HandMove>& moves = game.GetMatch().Hand().Moves();
        const SeenHand now = SeenHandOf(game);
        const bool restarted = now != _seenHand || moves.size() < _movesSeen;
        const size_t first = restarted ? moves.size() : _movesSeen;
        _seenHand = now;
        _movesSeen = moves.size();
        if (restarted) {
            // What is on the table now is not news
            _highlightLeft = 0.0f;
            _highlightWaits = false;
            return false;
        }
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
        const bool shown = game != nullptr && !underStage && game->GetMatch().GetPhase() != MatchPhase::NotStarted;
        Show(*_marks, shown);
        if (!shown) {
            _highlightWaits = false;
            return;
        }
        _speed = game->GetAnimationSpeed();
        // The table has planned the flights of this draw: a set waits for its tiles to land
        if (FollowSets(*game) || _highlightWaits) {
            _highlightWaits = table->FliesTo(SlotRole::MeldTile, _highlightSeat, _highlightMeld);
        }
        PublishMarks(*game, table->GetLayout());
    }

}  // namespace BECore::Mahjong
