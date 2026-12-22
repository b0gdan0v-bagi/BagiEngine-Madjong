#include "MahjongBurstsComponent.h"

#include <BECore/Profiler/Profiler.h>
#include <BECore/Scene/Components/ParticleEmitterComponent.h>
#include <BECore/Scene/SceneNode.h>
#include <Generated/MahjongBurstsComponent.gen.hpp>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongPaceComponent.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Online/OnlineClient.h>
#include <Mahjong/Online/OnlineMirror.h>

namespace BECore::Mahjong {

    namespace {

        /// The child nodes with the emitters (the names of the node file).
        struct EmitterNodes {
            static constexpr auto win = "BurstWin"_intern;
            static constexpr auto dragonRed = "BurstDragonRed"_intern;
            static constexpr auto dragonGreen = "BurstDragonGreen"_intern;
            static constexpr auto dragonWhite = "BurstDragonWhite"_intern;
            static constexpr auto kong = "BurstKong"_intern;
            static constexpr auto salute = "BurstSalute"_intern;
            static constexpr auto confetti0 = "Confetti0"_intern;
            static constexpr auto confetti1 = "Confetti1"_intern;
            static constexpr auto confetti2 = "Confetti2"_intern;
            static constexpr auto confetti3 = "Confetti3"_intern;
        };

        float WinStrengthOf(const MahjongGame& game, Seat winner) {
            const Match& match = game.GetMatch();
            // A display hand of a room cannot be scored: the room has the server's settlement
            const OnlineClient* room = game.IsOnlineTable() ? game.FindOnline() : nullptr;
            const HandSettlement settlement = room != nullptr ? SettlementOf(room->Table()) : SettleHand(match.Hand());
            return WinBurstStrength(settlement.breakdowns[winner], match.GetSettings());
        }

        /// Whether a tile of what `event` happened at is still in the air.
        bool IsInTheAir(const MahjongTableComponent& table, const HandModel& hand, const TableEvent& event) {
            if (event.kind == TableEventKind::MatchWon) {
                return false;
            }
            if (event.kind == TableEventKind::Win) {
                return table.FliesTo(SlotRole::HandTile, event.seat, WinningTileIndex(hand));
            }
            return table.FliesTo(SlotRole::MeldTile, event.seat, event.meld);
        }

    }  // namespace

    void MahjongBurstsComponent::OnAttached() {
        _waiting.reserve(kMostTableEvents);
    }

    void MahjongBurstsComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongBursts::OnDraw");
        const MahjongTableComponent* table = MahjongTableComponent::GetActive();
        if (table == nullptr) {
            return;
        }
        if (!_emittersSought) {
            FindEmitters();
        }
        if (HomeStageOn(MahjongGame::GetActive())) {
            // Particles are 2D and lie over Home's 3D table, and the table draws and tells nothing meanwhile: what is alive or waits goes once
            if (!_underStage) {
                _underStage = true;
                ClearEmitters();
                _waiting.clear();
                _salute.reset();
            }
            return;
        }
        _underStage = false;
        const TableLayout& layout = table->GetLayout();
        FollowLayout(layout);
        TakeBatch(table->GetEventBatch());
        const MahjongGame* game = MahjongGame::GetActive();
        if ((_waiting.empty() && !_salute) || game == nullptr || game->IsTablePaused()) {
            return;
        }
        size_t kept = 0;
        for (const TableEvent& event : _waiting) {
            if (IsInTheAir(*table, game->GetMatch().Hand(), event)) {
                _waiting[kept++] = event;
            } else {
                Fire(*game, layout, event);
            }
        }
        _waiting.resize(kept);
        const MahjongPaceComponent* pace = MahjongPaceComponent::GetActive();
        if (_salute && (pace == nullptr || !pace->HandOverHeld())) {
            for (const Vec2& point : SalutePoints(layout.viewWidth, layout.viewHeight)) {
                FireEmitter(static_cast<size_t>(BurstKind::Salute), point, *_salute);
            }
            _salute.reset();
        }
    }

    void MahjongBurstsComponent::FindEmitters() {
        _emittersSought = true;
        // By `BurstKind` up to `Confetti`, then one for each colour of the confetti
        const PoolString names[] = {EmitterNodes::win,    EmitterNodes::dragonRed, EmitterNodes::dragonGreen, EmitterNodes::dragonWhite, EmitterNodes::kong,
                                    EmitterNodes::salute, EmitterNodes::confetti0, EmitterNodes::confetti1,   EmitterNodes::confetti2,   EmitterNodes::confetti3};
        static_assert(std::size(names) == kEmitterCount);
        for (size_t i = 0; i < kEmitterCount; ++i) {
            for (const auto& child : GetNode().GetChildren()) {
                if (child->GetName() == names[i]) {
                    _emitters[i] = child->GetComponent<ParticleEmitterComponent>();
                    break;
                }
            }
            if (!_emitters[i]) {
                LOG_ERROR("MahjongBurstsComponent: no child node '{}' with a ParticleEmitterComponent, its bursts are not shown", names[i].ToStringView());
            }
        }
    }

    void MahjongBurstsComponent::ClearEmitters() {
        for (const auto& emitter : _emitters) {
            if (emitter) {
                emitter->Clear();
            }
        }
    }

    void MahjongBurstsComponent::FollowLayout(const TableLayout& layout) {
        const LayoutKey key{layout.viewer, layout.shape, layout.viewWidth, layout.viewHeight, layout.profile};
        if (_layoutKey && *_layoutKey != key) {
            ClearEmitters();
        }
        _layoutKey = key;
    }

    void MahjongBurstsComponent::TakeBatch(const TableEventBatch& batch) {
        if (batch.serial == _batchTaken) {
            return;
        }
        _batchTaken = batch.serial;
        if (batch.newTable) {
            ClearEmitters();
            _waiting.clear();
            _salute.reset();
        }
        for (const TableEvent& event : batch.events) {
            // Whether an event has a burst depends on neither the viewer nor the strength: both are asked when it fires
            if (BurstOf(event, kNoSeat, kLeastWinStrength)) {
                _waiting.push_back(event);
            }
        }
    }

    void MahjongBurstsComponent::Fire(const MahjongGame& game, const TableLayout& layout, const TableEvent& event) {
        const float winStrength = event.kind == TableEventKind::Win ? WinStrengthOf(game, event.seat) : kLeastWinStrength;
        const Optional<TableBurst> burst = BurstOf(event, game.GetSession().Viewer(), winStrength);
        if (!burst) {
            return;
        }
        if (burst->kind == BurstKind::Confetti) {
            for (const Vec2& point : ConfettiPoints(layout.viewWidth, layout.viewHeight)) {
                for (size_t i = kFirstConfetti; i < kEmitterCount; ++i) {
                    FireEmitter(i, point, burst->strength);
                }
            }
            return;
        }
        // The tutorial's score table is read step by step
        if (burst->kind == BurstKind::Win && !game.IsTutorialOpen()) {
            _salute = burst->strength;
        }
        const Rect place = BurstPlace(layout, game.GetMatch().Hand(), event);
        if (!place.IsEmpty()) {
            FireEmitter(static_cast<size_t>(burst->kind), Vec2{place.x + place.w * 0.5f, place.y + place.h * 0.5f}, burst->strength);
        }
    }

    void MahjongBurstsComponent::FireEmitter(size_t index, Vec2 at, float strength) {
        if (ParticleEmitterComponent* emitter = _emitters[index].Get()) {
            emitter->Burst(at.x, at.y, BurstCount(emitter->_effect.burstCount, strength));
        }
    }

}  // namespace BECore::Mahjong
