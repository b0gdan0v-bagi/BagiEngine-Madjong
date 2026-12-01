#include "ComputerThinking.h"

#include <BECore/GameManager/CoreManager.h>
#include <TaskSystem/Awaitables.h>
#include <TaskSystem/Task.h>
#include <TaskSystem/TaskManager.h>
#include <chrono>
#include <thread>

namespace BECore::Mahjong {

    namespace {

        /// For the tests only (`ComputerThinking::TasksAlive`): nothing of the game reads it.
        std::atomic<int> g_tasksAlive{0};
        /// `ComputerThinking::SetHeld`: read once per round of a task, relaxed because it orders nothing.
        std::atomic<bool> g_held{false};

        /// What a held task waits between two rounds on a threaded build, so a parked search does not spin a pool thread.
        constexpr auto kHeldPause = std::chrono::milliseconds(1);

    }  // namespace

    /// What the owner and the task share: the only thing the coroutine captures besides its copy of the job.
    struct ComputerThinkingState : RefCountedAtomic {
        explicit ComputerThinkingState(bool hasTask) : _hasTask(hasTask) {
            if (_hasTask) {
                g_tasksAlive.fetch_add(1, std::memory_order_relaxed);
            }
        }
        ~ComputerThinkingState() override {
            if (_hasTask) {
                g_tasksAlive.fetch_sub(1, std::memory_order_relaxed);
            }
        }
        ComputerThinkingState(const ComputerThinkingState&) = delete;
        ComputerThinkingState& operator=(const ComputerThinkingState&) = delete;

        CancellationToken token = CancellationToken::Create();
        /// Written by the task before `done` is stored with release (or by `Start` for a ready job), read after an acquire load.
        Optional<ComputerStepJob> result;
        std::atomic<bool> done{false};

    private:
        bool _hasTask;
    };

    namespace {

        /// The loop of the background task: the token before the yield, the yield before the rollout. The yield keeps the page drawing in
        /// the single-thread build (`engine/src/Modules/TaskSystem/CLAUDE.md`, "Frame budget"). While held (`SetHeld`) a round is a real
        /// `Yield()` with no rollout, and the token is looked at again.
        Task<void> Think(IntrusivePtr<ComputerThinkingState> state, ComputerStepJob job) {
            while (!job.Done()) {
                if (state->token.IsCancelled()) {
                    co_return;
                }
                if (ComputerThinking::IsHeld()) {
#if !BE_SINGLE_THREAD
                    std::this_thread::sleep_for(kHeldPause);
#endif
                    co_await Yield();
                    continue;
                }
                co_await YieldIfNeeded();
                job.Step();
            }
            if (state->token.IsCancelled()) {
                co_return;
            }
            state->result = eastl::move(job);
            state->done.store(true, std::memory_order_release);
        }

    }  // namespace

    ComputerThinking::ComputerThinking() = default;

    ComputerThinking::~ComputerThinking() {
        Drop();
    }

    bool ComputerThinking::Start(ComputerStepJob job) {
        Drop();
        if (job.Empty()) {
            return false;
        }
        const bool ready = job.Done();
        _state = New<ComputerThinkingState>(!ready);
        if (ready) {
            _state->result = eastl::move(job);
            _state->done.store(true, std::memory_order_release);
            return false;
        }
        CoreManager::GetTaskManager().Run(Think(_state, eastl::move(job)));
        return true;
    }

    bool ComputerThinking::Running() const {
        return _state && !_state->done.load(std::memory_order_acquire);
    }

    Optional<ComputerStepJob> ComputerThinking::TakeFinished() {
        if (!_state || !_state->done.load(std::memory_order_acquire)) {
            return std::nullopt;
        }
        Optional<ComputerStepJob> finished = eastl::move(_state->result);
        _state.Reset();
        return finished;
    }

    void ComputerThinking::SetHeld(bool held) {
        g_held.store(held, std::memory_order_relaxed);
    }

    bool ComputerThinking::IsHeld() {
        return g_held.load(std::memory_order_relaxed);
    }

    int ComputerThinking::TasksAlive() {
        return g_tasksAlive.load(std::memory_order_relaxed);
    }

    void ComputerThinking::Drop() {
        if (_state) {
            _state->token.Cancel();
            _state.Reset();
        }
    }

}  // namespace BECore::Mahjong
