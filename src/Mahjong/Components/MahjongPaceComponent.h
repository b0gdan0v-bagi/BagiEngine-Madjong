#pragma once

#include <BECore/Scene/IComponent.h>
#include <BECore/Utils/EnumUtils.h>
#include <Mahjong/Components/MahjongTableState.h>
#include <Mahjong/ComputerThinking.h>
#include <Mahjong/Table/UiPalette.h>

namespace BECore::Mahjong {

    class MahjongGame;
    class TableSession;

    /// What of a pause that began in a claim window is still to be played with no further pause.
    CORE_ENUM(ComputerBurst, uint8_t, None, Window, Discard)

    /// The pause before a computer seat plays at `Normal` speed; `MahjongGame::GetAnimationSpeed()` scales it, and the flights and the
    /// claim marks with it (`Table/AnimationSpeed.h`).
    inline constexpr float kComputerStepSeconds = 1.0f;

    /**
     * @brief The table's time that shows nothing by itself (node `Table`, draws nothing): the computers' pace and the hold of the score
     * table.
     *
     * **It subscribes to nothing.** `MahjongTableComponent` calls it from its own update, before the item board is given the table
     * (`PlayFrame`) and after it (`FinishFrame`), so a computer's action is on the board in the update that makes it, and a hold is let
     * go only once the board has the winning tile. That order must not rest on the order of subscriptions.
     *
     * **Pace.** While a computer has to act it plays one step every `kComputerStepSeconds` of `SceneUpdateEvent` time, and nothing while
     * a person acts, the cover is up, the table is paused, the tutorial's table is held or the hand is over. A claim window and the
     * discard after it are one pause, so between computers the time from a discard to the next is the same whether or not a window
     * opened; a person who acts next gets the turn at once when no window opened and after the pause when one did.
     *
     * **The hold.** The score table waits (`HandOverHeld`) so that it does not cover what the end of a hand shows; the table component
     * tells what it saw (`HoldWonHand`) and did (`HoldScoreTableIfBeaten`). Its time counts from the landing of the winning tile.
     */
    class MahjongPaceComponent : public IComponent {
        BE_CLASS(MahjongPaceComponent)
    public:
        MahjongPaceComponent() = default;
        ~MahjongPaceComponent() override;

        void OnAttached() override;

        [[nodiscard]] bool HasOnDraw() const override {
            return false;
        }

        /// The part of the table's update before the board is given the table: counts the hold down and plays the computers. A step
        /// begins at the start of its pause and is applied at the pause end (when a running search is slower, when it arrives, never
        /// earlier); the rest of a claim window and the discard after it follow with no pause. Drops the step in progress when it can no
        /// longer be applied, and everything of the pace when another session is shown. After a refused action nothing is begun until the
        /// table moves.
        void PlayFrame(MahjongGame& game, float deltaTime);
        /// The part after it: lets the hold count once the winning tile is down, and asks for frames while something of the pace runs
        /// (`game` runs on demand, and both clocks add up the time of the frames).
        void FinishFrame(const MahjongGame& game, bool winningTileFlies);
        /// Forgets the step in progress: the task is cancelled and nothing is applied. The pause already spent stays when `Version()` or
        /// `StartCount()` moved, so the next frame begins the step again without waiting twice.
        void DropComputerStep();

        /// The table saw a hand being won, whoever won it: holds the score table for `kWinHoldSeconds` (not in the tutorial).
        void HoldWonHand(const MahjongGame& game);
        /// Holds the score table for `kClaimLostSeconds` when the claim window settled since `serialBefore` ended the hand with a mahjong
        /// that beat the claim of a person; called only after an action the table carried out itself.
        void HoldScoreTableIfBeaten(const MahjongGame& game, int serialBefore);

        /// A computer seat's decision is being computed in the background (only a search seat; a decision with no search is never "thinking").
        [[nodiscard]] bool ComputerThinks() const {
            return _thinking.Running();
        }

        /// Whether the score table is held back. Two reasons, one time of the table, the longer of the two: a hand the table saw being
        /// won, and a mahjong on a discard that beat the claim of a person in a window the table settled itself (never one a control
        /// client settled). The HUD shows `HandOver` only when this is false.
        [[nodiscard]] bool HandOverHeld() const;

        /// The hold behind a won hand at `Normal` speed (the game's speed scales it); 0 or less holds nothing.
        void SetWinHoldSeconds(float seconds) noexcept {
            _winHoldSeconds = seconds;
        }

        /// The attached one, if any; the game assumes a single one.
        static MahjongPaceComponent* GetActive() noexcept {
            return s_active;
        }

    private:
        /// Holds the score table of the hand shown for `baseSeconds` at the game's speed, or for what is left of its hold if longer.
        void HoldScoreTable(const MahjongGame& game, float baseSeconds);
        /// Whether a computer's action was refused on the very table `session` shows
        [[nodiscard]] bool IsRefused(const TableSession& session) const;
        /// Begins the next step of the actor and hands it to `_thinking`; false when there is none.
        bool BeginComputerStep(TableSession& session, const HandModel& hand);

        float _computerClock = 0.0f;                  // seconds a computer has been waiting to play
        const TableSession* _pacedSession = nullptr;  // the table the clock, the step, the burst and the refusal belong to
        /// A step of a computer: the session `Version()` and `StartCount()` it was begun at.
        struct StepInProgress {
            uint64_t version = 0;
            uint64_t starts = 0;
        };
        Optional<StepInProgress> _step;     // begun and not applied yet
        Optional<StepInProgress> _refused;  // the last step the session refused: while the table is still at it, none is begun
        ComputerThinking _thinking;         // runs the search of `_step`; ends with the component
        /// After the first step of a pause that was in a claim window: the other computers of the window and the discard after it go
        /// without another pause. `_burstSerial` is the window serial before the first step (for `HoldScoreTableIfBeaten`).
        using Burst = ComputerBurst;
        Burst _burst = Burst::None;
        bool _firstInWindow = false;  // the step in progress is the first of its pause and began in a claim window
        int _burstSerial = 0;

        float _handOverHoldLeft = 0.0f;   // seconds the score table is still held back, 0 for none
        SeenHand _handOverHoldOf;         // the hand it is held for: a hold is void in any other
        bool _handOverHoldWaits = false;  // the winning tile may still be in the air, and the hold does not count down
        float _winHoldSeconds = kWinHoldSeconds;

        static MahjongPaceComponent* s_active;
    };

}  // namespace BECore::Mahjong
