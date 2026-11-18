#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <chrono>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kThreadCounts[] = {1, 2, 8, 64};

        /// A worker that counts the indexes it plays into the shared per-index counters and fails the indexes in `failing`.
        struct Probe {
            explicit Probe(int count) : played(static_cast<size_t>(count)), workers(0) {}

            Vector<std::atomic<int>> played;  //-NoStd: one counter per index, touched from every thread
            std::atomic<int> workers;         //-NoStd: the workers made, counted from every thread
            Vector<int> failing;
            /// A failing index at or below this one waits before it reports, so a higher index fails first.
            int slowFailure = -1;

            String Play(int index) {
                played[static_cast<size_t>(index)].fetch_add(1);
                for (const int failed : failing) {
                    if (failed == index) {
                        if (index == slowFailure) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(60));  //-NoStd: holds the lowest failure back
                        }
                        return Format("seed {} failed", index);
                    }
                }
                return {};
            }

            String Run(int count, int threads) {
                return Tools::PlaySeeds(count, threads, [this] {
                    workers.fetch_add(1);
                    return [this](int index) { return Play(index); };
                });
            }
        };

    }  // namespace

    TEST(PlaySeedsTest, EveryIndexIsPlayedExactlyOnceAtAnyNumberOfThreads) {
        for (const int count : {0, 1, 5}) {
            for (const int threads : kThreadCounts) {
                Probe probe(count);
                EXPECT_TRUE(probe.Run(count, threads).empty());
                for (int index = 0; index < count; ++index) {
                    EXPECT_EQ(probe.played[static_cast<size_t>(index)].load(), 1) << "count " << count << " threads " << threads << " index " << index;
                }
            }
        }
    }

    TEST(PlaySeedsTest, AWorkerIsMadeOncePerStartedThreadAndNeverForNothingToPlay) {
        for (const int threads : kThreadCounts) {
            Probe none(0);
            EXPECT_TRUE(none.Run(0, threads).empty());
            EXPECT_EQ(none.workers.load(), 0);
            Probe negative(1);
            EXPECT_TRUE(negative.Run(-3, threads).empty());
            EXPECT_EQ(negative.workers.load(), 0);

            // min(threads, count) threads, each with its own worker, even when one of them finds nothing left to take.
            Probe five(5);
            EXPECT_TRUE(five.Run(5, threads).empty());
            EXPECT_EQ(five.workers.load(), std::min(threads, 5)) << "threads " << threads;
        }
    }

    TEST(PlaySeedsTest, ThreadsBelowOneIsOneThread) {
        Probe probe(4);
        EXPECT_TRUE(probe.Run(4, 0).empty());
        EXPECT_EQ(probe.workers.load(), 1);
        Probe negative(4);
        EXPECT_TRUE(negative.Run(4, -2).empty());
        EXPECT_EQ(negative.workers.load(), 1);
    }

    TEST(PlaySeedsTest, TheErrorIsThatOfTheLowestFailedIndexAtAnyNumberOfThreads) {
        for (const int threads : kThreadCounts) {
            Probe probe(40);
            probe.failing = {31, 7, 19, 38};
            EXPECT_EQ(probe.Run(40, threads), "seed 7 failed") << "threads " << threads;
        }
    }

    TEST(PlaySeedsTest, TheLowestFailureWinsWhenAHigherIndexFailsFirst) {
        for (const int threads : {2, 8, 64}) {
            Probe probe(8);
            probe.failing = {1, 6};
            probe.slowFailure = 1;
            EXPECT_EQ(probe.Run(8, threads), "seed 1 failed") << "threads " << threads;
        }
    }

    TEST(PlaySeedsTest, NoFailureIsTheEmptyText) {
        Probe probe(10);
        EXPECT_TRUE(probe.Run(10, 4).empty());
    }

    TEST(PlaySeedsTest, AFailureAtIndexZeroWithMoreThreadsThanIndexes) {
        for (const int threads : kThreadCounts) {
            Probe probe(3);
            probe.failing = {0};
            EXPECT_EQ(probe.Run(3, threads), "seed 0 failed") << "threads " << threads;
            // Index 0 is taken first, so the others are taken by at most the threads that were already running.
            EXPECT_EQ(probe.played[0].load(), 1);
        }
    }

    TEST(PlaySeedsTest, AWorkerThatOwnsANonMovableStateIsBuiltInPlace) {
        struct Pinned {
            Pinned() = default;
            Pinned(const Pinned&) = delete;
            Pinned& operator=(const Pinned&) = delete;
            String operator()(int) {
                return state == 7 ? String() : String("moved");
            }
            int state = 7;
        };
        EXPECT_TRUE(Tools::PlaySeeds(6, 3, [] { return Pinned(); }).empty());
    }

}  // namespace BECore::Mahjong::Tests
