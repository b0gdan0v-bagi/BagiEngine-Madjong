#include <Common/EngineEnvironment.h>
#include <Mahjong/ComputerThinking.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/Match.h>
#include <chrono>
#include <gtest/gtest.h>
#include <memory>
#include <tests/ComputerThinkingHold.h>
#include <thread>

/// Under `BE_SINGLE_THREAD` the job is done inside `Start` (no frame has begun, so `YieldIfNeeded()` never parks), so the cases that need
/// a parked task are skipped there. A wait is a poll with a limit.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::EngineEnvironment;

    namespace {

        constexpr uint32_t kSeed = 31;
        constexpr int kStepLimit = 600;
        /// A passing test never waits this long.
        constexpr auto kWaitLimit = std::chrono::seconds(30);
        constexpr auto kPollPause = std::chrono::milliseconds(1);
        /// A held search is watched for this many times what the same job costs when it is run at once, plus the margin: a negative
        /// check, so a loaded machine only weakens it, and no bet on the speed of the machine.
        constexpr int kHeldWatchFactor = 3;
        constexpr auto kHeldWatchMargin = std::chrono::milliseconds(20);

        template <class Condition>
        bool WaitUntil(Condition condition, std::chrono::steady_clock::duration limit = kWaitLimit) {
            const auto end = std::chrono::steady_clock::now() + limit;
            while (!condition()) {
                if (std::chrono::steady_clock::now() > end) {
                    return false;
                }
                std::this_thread::sleep_for(kPollPause);
            }
            return true;
        }

        LevelProfile SearchProfile(int worlds) {
            LevelProfile profile = kNormalProfile;
            profile.searchWorlds = worlds;
            profile.searchCandidates = 2;
            return profile;
        }

        /// The first step of a table of computers that is a search (the ready ones are applied on the way), begun and handed over: the
        /// session and the match that made it are destroyed on return. With `ready` the first step that needs no search instead. Empty
        /// after an `ADD_FAILURE`: a default `ComputerStepJob` is never `Done`, so no caller may be handed one.
        Optional<ComputerStepJob> FirstJob(const LevelProfile& profile, uint32_t seed, bool ready = false) {
            Match match;
            TableSession session(match);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            const SeatSetup seats{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
            EXPECT_TRUE(session.StartMatch(settings, seed, seats, profile).has_value());
            for (int step = 0; step < kStepLimit; ++step) {
                Optional<ComputerStepJob> job = session.BeginComputerStep();
                if (!job) {
                    break;
                }
                if (job->Ready() == ready) {
                    return *job;
                }
                job->Run();
                EXPECT_TRUE(session.FinishComputerStep(*job).has_value());
            }
            ADD_FAILURE() << "no step of the wanted kind";
            return std::nullopt;
        }

        /// What the job's action is when it is run at once, on a copy.
        HandAction AtOnce(const ComputerStepJob& job) {
            ComputerStepJob copy = job;
            copy.Run();
            return copy.Action();
        }

        Optional<ComputerStepJob> Poll(ComputerThinking& thinking) {
            Optional<ComputerStepJob> finished;
            EXPECT_TRUE(WaitUntil([&] {
                finished = thinking.TakeFinished();
                return finished.has_value();
            })) << "the job never finished";
            return finished;
        }

        class ComputerThinkingTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void TearDown() override {
                ComputerThinking::SetHeld(false);
                EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "a task of this case did not end";
            }
        };

    }  // namespace

    TEST_F(ComputerThinkingTest, ASearchJobGivesInTheBackgroundTheActionOfTheSameJobRunAtOnce) {
        for (uint32_t seed = kSeed; seed < kSeed + 3; ++seed) {
            const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), seed);
            ASSERT_TRUE(job.has_value());
            ASSERT_FALSE(job->Ready());
            ComputerThinking thinking;
            EXPECT_TRUE(thinking.Start(*job));
#if BE_SINGLE_THREAD
            EXPECT_FALSE(thinking.Running()) << "the first slice runs inside Start and nothing parks before the first frame";
#endif
            const Optional<ComputerStepJob> finished = Poll(thinking);
            ASSERT_TRUE(finished.has_value());
            EXPECT_TRUE(finished->Done());
            EXPECT_EQ(finished->Actor(), job->Actor());
            EXPECT_EQ(finished->Version(), job->Version());
            EXPECT_EQ(finished->StartCount(), job->StartCount());
            EXPECT_TRUE(finished->Action() == AtOnce(*job)) << "seed " << seed;
            EXPECT_FALSE(thinking.Running());
            EXPECT_FALSE(thinking.TakeFinished().has_value()) << "a finished job is handed out once";
        }
    }

    TEST_F(ComputerThinkingTest, AReadyJobMakesNoTask) {
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed, true);
        ASSERT_TRUE(job.has_value());
        ASSERT_TRUE(job->Ready());
        ComputerThinking thinking;
        const int before = ComputerThinking::TasksAlive();
        EXPECT_FALSE(thinking.Start(*job));
        EXPECT_EQ(ComputerThinking::TasksAlive(), before);
        EXPECT_FALSE(thinking.Running());
        const Optional<ComputerStepJob> finished = thinking.TakeFinished();
        ASSERT_TRUE(finished.has_value());
        EXPECT_TRUE(finished->Action() == job->Action());
    }

    TEST_F(ComputerThinkingTest, AnEmptyJobIsRefusedAndLeavesNoStateBehind) {
        ComputerThinking thinking;
        const int before = ComputerThinking::TasksAlive();
        EXPECT_FALSE(thinking.Start(ComputerStepJob{}));
        EXPECT_EQ(ComputerThinking::TasksAlive(), before);
        EXPECT_FALSE(thinking.Running());
        EXPECT_FALSE(thinking.TakeFinished().has_value());

        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(job.has_value());
        ASSERT_TRUE(thinking.Start(*job));
        EXPECT_FALSE(thinking.Start(ComputerStepJob{})) << "the earlier run is dropped first";
        EXPECT_FALSE(thinking.Running());
        EXPECT_FALSE(thinking.TakeFinished().has_value());

        ASSERT_TRUE(thinking.Start(*job));
        const Optional<ComputerStepJob> finished = Poll(thinking);
        ASSERT_TRUE(finished.has_value());
        EXPECT_TRUE(finished->Action() == AtOnce(*job));
    }

    TEST_F(ComputerThinkingTest, NothingStartedHandsOutNothing) {
        ComputerThinking thinking;
        EXPECT_FALSE(thinking.Running());
        EXPECT_FALSE(thinking.TakeFinished().has_value());
        thinking.Drop();
        EXPECT_FALSE(thinking.TakeFinished().has_value());
    }

    TEST_F(ComputerThinkingTest, ADroppedFinishedJobIsNotHandedOut) {
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(job.has_value());
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*job));
        ASSERT_TRUE(WaitUntil([&] { return !thinking.Running(); })) << "the job never finished";
        thinking.Drop();
        EXPECT_FALSE(thinking.Running());
        EXPECT_FALSE(thinking.TakeFinished().has_value());
    }

    TEST_F(ComputerThinkingTest, ADropBeforeTheEndHandsOutNothingAndTheTaskEndsSoon) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(kSearchMaxWorlds), kSeed);
        ASSERT_TRUE(job.has_value());
        ASSERT_FALSE(job->Ready());
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*job));
        EXPECT_TRUE(thinking.Running());
        EXPECT_EQ(ComputerThinking::TasksAlive(), 1);
        thinking.Drop();
        EXPECT_FALSE(thinking.Running());
        EXPECT_FALSE(thinking.TakeFinished().has_value());
        EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "the dropped task did not end";
    }

    TEST_F(ComputerThinkingTest, StartTwiceHandsOutOnlyTheSecond) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> slow = FirstJob(SearchProfile(kSearchMaxWorlds), kSeed);
        ASSERT_TRUE(slow.has_value());
        const Optional<ComputerStepJob> quick = FirstJob(SearchProfile(1), kSeed + 1);
        ASSERT_TRUE(quick.has_value());
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*slow));
        ASSERT_TRUE(thinking.Start(*quick));
        const Optional<ComputerStepJob> finished = Poll(thinking);
        ASSERT_TRUE(finished.has_value());
        EXPECT_EQ(finished->Actor(), quick->Actor());
        EXPECT_TRUE(finished->Action() == AtOnce(*quick));
        EXPECT_FALSE(thinking.TakeFinished().has_value());
        EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "the replaced task did not end";
    }

    TEST_F(ComputerThinkingTest, ARunnerDestroyedWhileItRunsLeavesNothingBehind) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(kSearchMaxWorlds), kSeed);
        ASSERT_TRUE(job.has_value());
        auto thinking = MakeUnique<ComputerThinking>();
        ASSERT_TRUE(thinking->Start(*job));
        EXPECT_TRUE(thinking->Running());
        thinking.reset();
        EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "the task outlived its runner and did not end";
    }

    TEST_F(ComputerThinkingTest, AHeldSearchStaysRunningUntilTheHoldIsReleased) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(job.has_value());
        const auto began = std::chrono::steady_clock::now();
        static_cast<void>(AtOnce(*job));
        const auto watch = (std::chrono::steady_clock::now() - began) * kHeldWatchFactor + kHeldWatchMargin;
        ScopedHold hold;
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*job));
        const auto end = std::chrono::steady_clock::now() + watch;
        while (std::chrono::steady_clock::now() < end) {
            std::this_thread::sleep_for(kPollPause);
            EXPECT_FALSE(thinking.TakeFinished().has_value());
        }
        EXPECT_TRUE(thinking.Running());
        EXPECT_EQ(ComputerThinking::TasksAlive(), 1);
        hold.Release();
        const Optional<ComputerStepJob> finished = Poll(thinking);
        ASSERT_TRUE(finished.has_value());
        EXPECT_TRUE(finished->Action() == AtOnce(*job));
    }

    TEST_F(ComputerThinkingTest, AHeldSearchThatIsDroppedEndsWithTheHoldStillOn) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(job.has_value());
        ScopedHold hold;
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*job));
        EXPECT_EQ(ComputerThinking::TasksAlive(), 1);
        thinking.Drop();
        EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "the dropped held task did not end";
        EXPECT_TRUE(ComputerThinking::IsHeld());
    }

    TEST_F(ComputerThinkingTest, ARunnerDestroyedWhileItsSearchIsHeldLeavesNothingBehind) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(job.has_value());
        ScopedHold hold;
        auto thinking = MakeUnique<ComputerThinking>();
        ASSERT_TRUE(thinking->Start(*job));
        EXPECT_EQ(ComputerThinking::TasksAlive(), 1);
        thinking.reset();
        EXPECT_TRUE(WaitUntil([] { return ComputerThinking::TasksAlive() == 0; })) << "the held task outlived its runner and did not end";
    }

    TEST_F(ComputerThinkingTest, StartTwiceWhileHeldHandsOutOnlyTheSecondAfterTheRelease) {
#if BE_SINGLE_THREAD
        GTEST_SKIP() << "needs a task that is parked (BE_SINGLE_THREAD runs it inside Start)";
#endif
        const Optional<ComputerStepJob> first = FirstJob(SearchProfile(1), kSeed);
        ASSERT_TRUE(first.has_value());
        const Optional<ComputerStepJob> second = FirstJob(SearchProfile(1), kSeed + 1);
        ASSERT_TRUE(second.has_value());
        ScopedHold hold;
        ComputerThinking thinking;
        ASSERT_TRUE(thinking.Start(*first));
        ASSERT_TRUE(thinking.Start(*second));
        EXPECT_FALSE(thinking.TakeFinished().has_value());
        hold.Release();
        const Optional<ComputerStepJob> finished = Poll(thinking);
        ASSERT_TRUE(finished.has_value());
        EXPECT_EQ(finished->Actor(), second->Actor());
        EXPECT_TRUE(finished->Action() == AtOnce(*second));
        EXPECT_FALSE(thinking.TakeFinished().has_value());
    }

    TEST_F(ComputerThinkingTest, ASecondStartAfterAFinishedOneWorks) {
        ComputerThinking thinking;
        for (uint32_t seed = kSeed; seed < kSeed + 2; ++seed) {
            const Optional<ComputerStepJob> job = FirstJob(SearchProfile(1), seed);
            ASSERT_TRUE(job.has_value());
            ASSERT_TRUE(thinking.Start(*job));
            const Optional<ComputerStepJob> finished = Poll(thinking);
            ASSERT_TRUE(finished.has_value());
            EXPECT_TRUE(finished->Action() == AtOnce(*job));
        }
    }

}  // namespace BECore::Mahjong::Tests
