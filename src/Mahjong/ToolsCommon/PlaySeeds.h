#pragma once

#include <algorithm>
#include <atomic>  //-NoStd: the seeds are taken by an atomic counter
#include <thread>  //-NoStd: the seed threads are plain std::thread, as in every tool

namespace BECore::Mahjong::Tools {

    /**
     * @brief The one engine of seeds of the tools: `min(threads, count)` threads (the caller is one of them) take the indexes
     * `0 .. count - 1` in order and play each once.
     *
     * Each thread calls `makeWorker()` once, for its own state (a pool of world threads, a scratch buffer), and gets back a callable
     * `String(int index)`: it plays the index, writes its result into a slot of its own (a thread writes only the slots of the indexes it
     * took) and returns an error text, empty when done. `makeWorker()` must return the callable as a prvalue, so a worker that owns
     * a pool does not have to be movable.
     *
     * Returns the error of the **lowest** index that failed, whatever the number of threads, or an empty text. The indexes are taken in
     * order, so every index below a failed one is already taken and will finish; a thread that takes a higher one stops, because it
     * has nothing to add. `count <= 0` starts nothing and calls `makeWorker` never; `threads` below 1 is 1.
     */
    template <typename MakeWorker>
    [[nodiscard]] String PlaySeeds(int count, int threads, const MakeWorker& makeWorker) {
        if (count <= 0) {
            return {};
        }
        Vector<String> errors(static_cast<size_t>(count));
        std::atomic<int> nextIndex{0};         //-NoStd: see above
        std::atomic<int> lowestFailed{count};  //-NoStd: see above
        const auto work = [&] {
            auto play = makeWorker();
            for (;;) {
                const int index = nextIndex.fetch_add(1);
                if (index >= count || index > lowestFailed.load()) {
                    return;
                }
                String& error = errors[static_cast<size_t>(index)];
                error = play(index);
                if (!error.empty()) {
                    int seen = lowestFailed.load();
                    while (index < seen && !lowestFailed.compare_exchange_weak(seen, index)) {
                    }
                }
            }
        };
        const int threadCount = std::clamp(threads, 1, count);
        Vector<std::thread> pool;  //-NoStd: the seed threads
        for (int thread = 1; thread < threadCount; ++thread) {
            pool.emplace_back(work);
        }
        work();
        for (std::thread& thread : pool) {  //-NoStd: the seed threads
            thread.join();
        }
        for (const String& error : errors) {
            if (!error.empty()) {
                return error;
            }
        }
        return {};
    }

}  // namespace BECore::Mahjong::Tools
