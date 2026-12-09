#pragma once

#include <BECore/Math/Vec2.h>
#include <BECore/Scene/IComponent.h>
#include <Mahjong/Table/TableBursts.h>

namespace BECore {

    class ParticleEmitterComponent;

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    class MahjongTableComponent;

    /**
     * @brief The particle bursts of the table (the node `Bursts`, `config/nodes/MahjongBursts.xml`): fires the emitters of its child nodes
     *        for what the table saw happen (`MahjongTableComponent::GetEventBatch()`, mapped by `Table/TableBursts.h`). It only reads
     *        the game. When a burst fires and what removes one: `src/Mahjong/Components/CLAUDE.md`, "The bursts
     *        (`MahjongBurstsComponent`)".
     *
     * Its node comes after the table's in the draw order, so a frame's batch and layout are there when it draws. It takes no pointer,
     * and a frame with nothing waiting allocates nothing.
     */
    class MahjongBurstsComponent : public IComponent {
        BE_CLASS(MahjongBurstsComponent)
    public:
        MahjongBurstsComponent() = default;
        ~MahjongBurstsComponent() override = default;

        void OnAttached() override;
        void OnDraw() override;

    private:
        /// One emitter for each kind before `Confetti`, which is the last and has one for each colour.
        static constexpr size_t kFirstConfetti = static_cast<size_t>(BurstKind::Confetti);
        static constexpr size_t kConfettiColours = 4;
        static constexpr size_t kEmitterCount = kFirstConfetti + kConfettiColours;

        /// What the places of the live particles hold for.
        struct LayoutKey {
            Seat viewer = 0;
            TableShape shape = TableShape::Landscape;
            float viewWidth = 0.0f;
            float viewHeight = 0.0f;
            TableProfile profile;

            bool operator==(const LayoutKey&) const = default;
        };

        void FindEmitters();
        void ClearEmitters();
        /// Removes the live particles when the layout moved under them.
        void FollowLayout(const TableLayout& layout);
        /// Takes a batch not taken before: another table voids what is alive and what waits, and each event with a burst waits.
        void TakeBatch(const TableEventBatch& batch);
        void Fire(const MahjongGame& game, const TableLayout& layout, const TableEvent& event);
        void FireEmitter(size_t index, Vec2 at, float strength);

        Array<IntrusivePtr<ParticleEmitterComponent>, kEmitterCount> _emitters;  // by `BurstKind`, then the confetti; null for a node the scene lacks
        bool _emittersSought = false;
        bool _underStage = false;     // Home's 3D table is up: nothing bursts, nothing waits
        Optional<float> _salute;      // the strength of a won hand's burst that has fired, until the salute over its score table
        Vector<TableEvent> _waiting;  // in the order of the table's events
        uint64_t _batchTaken = 0;     // `TableEventBatch::serial`, 0 for none yet
        Optional<LayoutKey> _layoutKey;
    };

}  // namespace BECore::Mahjong
