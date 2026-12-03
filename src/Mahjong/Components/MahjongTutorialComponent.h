#pragma once

#include <BECore/Scene/IComponent.h>
#include <BECore/Tutorial/TutorialData.h>
#include <BECore/Tutorial/TutorialHost.h>
#include <BECore/Tutorial/TutorialRunner.h>
#include <BECore/Utils/EnumUtils.h>
#include <BECore/Values/Context.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/TutorialFacts.h>
#include <Mahjong/Table/TutorialScript.h>

namespace BECore {

    namespace InputEvents {
        struct ActionEvent;
    }

    namespace SceneEvents {
        struct SceneUpdateEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;
    class MahjongTableComponent;
    class TableSession;

    /// Which of the game's tutorials the runner of the screen runs.
    CORE_ENUM(TutorialRun, uint8_t, None, Offer, GuidedHand)

    /**
     * @brief The game side of the tutorial on screen: the node `TutorialScreen` (`config/nodes/MahjongTutorialScreen.xml`) carries this component, the
     *        engine's `TutorialOverlayComponent` and the canvas of its plate. It is the `ITutorialHost` and owns the steps
     *        (`MahjongTutorial`), the hand (`MahjongTutorialHand`) and the runner over the game's progress, attached to the engine. How it
     *        runs the offer and the guided hand: `src/Mahjong/Components/CLAUDE.md`, "The tutorial (`MahjongTutorialComponent`)".
     *
     * It stands before the overlay on its node, so its update comes after the overlay's: the hold of the tutorial's table follows the
     * step the runner is at in this frame. With a config missing or refused there is no runner: nothing is offered and `?` does nothing.
     */
    class MahjongTutorialComponent : public IComponent, public ITutorialHost {
        BE_CLASS(MahjongTutorialComponent)
    public:
        MahjongTutorialComponent() = default;
        ~MahjongTutorialComponent() override;

        void OnAttached() override;

        /// Runs the tutorials of `library` over the hand of `script` instead of what was read from the configs; a run in progress is
        /// dropped unfinished. A test, whose environment does not mount `config/`, hands them in.
        void Use(TutorialLibrary library, TutorialScript script);

        /// Whether the offer is running: it lies over `Setup`.
        [[nodiscard]] bool IsOffering() const {
            return Running() == TutorialRun::Offer;
        }

        /// The player leaves by a key (Escape, Back). Only noted, applied at the next update: a running tutorial ends as skipped; with
        /// none, an open tutorial table is ended.
        void RequestSkip() noexcept {
            _skipAsked = true;
        }

        static MahjongTutorialComponent* GetActive() noexcept {
            return s_active;
        }

        [[nodiscard]] const Context* GetTutorialContext() override;
        [[nodiscard]] bool HasTutorialSituation(PoolString name) const override;
        [[nodiscard]] bool PrepareTutorialSituation(PoolString name, StringView argument) override;
        [[nodiscard]] Optional<Rect> GetTutorialRect(PoolString name) override;

    private:
        /// What the facts were made from: while it is equal, they are not made again.
        struct FactsKey {
            const TableSession* session = nullptr;
            uint64_t starts = 0;
            uint64_t version = 0;
            uint64_t strings = 0;
            bool declaring = false;
            bool tapToSelect = false;

            bool operator==(const FactsKey&) const = default;
        };

        void OnAction(const InputEvents::ActionEvent& event);
        void OnUpdate(const SceneEvents::SceneUpdateEvent& event);
        /// The runner borrows the progress of `game`: another game (or none) drops it, and one is made for a game that has none.
        void BindTo(MahjongGame* game);
        void ApplyRequests(MahjongGame& game);
        /// Stops a run whose screen was taken away, begins the guided hand after an accepted offer and ends the table of a run that
        /// is over.
        void FollowRun(MahjongGame& game);
        void OfferWhenDue(MahjongGame& game);
        /// Starts the guided hand from its first step, whatever is known of it.
        void BeginGuidedHand();
        /// The table is released for a step that is shown and waits for a move or for the others, and held otherwise.
        void HoldTable(MahjongGame& game) const;
        [[nodiscard]] TutorialRun Running() const;
        void RefreshFacts(MahjongGame& game);
        /// The hand tile of the scripted discard (raised once selected) or the button of the scripted claim, kong or win.
        [[nodiscard]] Optional<Rect> MoveRect(MahjongGame& game, const MahjongTableComponent& table);
        /// The button in whichever action canvas shows it, in view units of the scene; none while it is not on screen.
        [[nodiscard]] Optional<Rect> ButtonRect(ButtonKind kind);

        Array<PoolString, kButtonCount> _buttonElements{};  // interned once: a rect is asked every frame
        // On the heap and never moved once made: the context and the runner point into it
        UniquePtr<TutorialLibrary> _library;
        TutorialScript _script;
        TutorialFacts _facts;
        Optional<Context> _context;
        Optional<FactsKey> _factsKey;
        MahjongGame* _game = nullptr;           // whose progress `_runner` borrows
        UniquePtr<TutorialRunner> _runner;      // after what it borrows
        TutorialRun _seen = TutorialRun::None;  // what ran at the end of the last update
        bool _ownsTable = false;                // the open tutorial table is the one a run dealt
        bool _skipAsked = false;
        bool _openAsked = false;     // the button `?`
        bool _offerRefused = false;  // the runner refused the offer once: it is not tried every frame
        static MahjongTutorialComponent* s_active;
    };

}  // namespace BECore::Mahjong
