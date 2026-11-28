#pragma once

#include <Mahjong/Game/ComputerSearch.h>

namespace BECore::Mahjong::Tools {

    /// The most threads of any tool's `--jobs`; the front ends map `--jobs=0` to the hardware concurrency, capped by this.
    inline constexpr int kMaxJobs = 256;

    /// A `WorldLoop` that plays the indexes on the calling thread, in order.
    void SerialWorldLoop(int count, WorldBody body);

    /**
     * @brief A pool that plays the indexes of one loop on several threads: the `WorldLoop` of `SearchRun::RunWorlds` for the tools.
     *
     * `WorldThreads(n)` starts `n - 1` threads and counts the caller as the n-th; they live until the destructor, because a hand has
     * hundreds of search decisions and a thread per decision would cost more than it saves. `ForEach(count, body)` runs `body(i)`
     * once for each index on any of the threads and returns when all are done; what `body` wrote is visible to the caller after it
     * returns. With one thread it is a plain loop and nothing is started.
     *
     * One `ForEach` at a time: the pool belongs to one caller (a seed thread of `RunArena`) and is not safe to call from two threads
     * at once, nor from inside a `body`. The body must not throw (the engine builds without exceptions, so nothing escapes a worker).
     */
    class WorldThreads {
    public:
        /// `threads` below 1 is 1.
        explicit WorldThreads(int threads);
        ~WorldThreads();

        WorldThreads(const WorldThreads&) = delete;
        WorldThreads& operator=(const WorldThreads&) = delete;

        [[nodiscard]] int Threads() const noexcept;

        /// The callable behind `body` stays the caller's: no thread of the pool reads it after the return.
        void ForEach(int count, WorldBody body);

        /// Valid while this pool lives.
        [[nodiscard]] WorldLoop AsLoop();

    private:
        void Helper();
        void TakeIndexes(WorldBody body, int count);

        Vector<Thread> _helpers;
        Mutex _mutex{BE_LOCK_SITE("World threads")};
        ConditionVariable _wake;
        ConditionVariable _finished;
        /// Written by `ForEach` under the mutex, read by the helpers after they wake. It points at the parameter of `ForEach`, which
        /// lives long enough because `ForEach` returns only after every helper finished.
        const WorldBody* _body = nullptr;
        int _count = 0;
        std::atomic<int> _next{0};
        uint64_t _generation = 0;
        /// Each helper takes part in every generation.
        int _busy = 0;
        bool _stop = false;
    };

}  // namespace BECore::Mahjong::Tools
