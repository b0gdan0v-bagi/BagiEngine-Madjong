#pragma once

#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Shanten.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MatchTestSupport.h>

/**
 * What the two files of the search cases share (`ComputerSearchTest.cpp` and `ComputerSearchHeavyTest.cpp`). The budgets are a few
 * worlds and a few candidates, so a Debug run stays short.
 */
namespace BECore::Mahjong::Tests {

    inline constexpr uint32_t kRngSeed = 17;
    inline constexpr int kWorlds = 2;
    inline constexpr int kCandidates = 3;
    /// Far above any margin the arena accepts: no paired difference is that many tenths of its error.
    inline constexpr int kHugeMargin = 1000000;
    inline constexpr int kStatesPerPhase = 12;
    inline constexpr uint32_t kFirstStateSeed = 5000;

    inline LevelProfile SearchProfile(int worlds = kWorlds, int candidates = kCandidates, int margin = 0) {
        LevelProfile profile = kNormalProfile;
        profile.searchWorlds = worlds;
        profile.searchCandidates = candidates;
        profile.searchMargin = margin;
        return profile;
    }

    /// The first decision of the wanted kind from `seed` on, after `skip` earlier ones, that a search would look at: a turn with no
    /// win, or a window with no mahjong claim, a hand that does not wait and at least two actions. Normal plays up to it.
    inline Optional<TableView> FindDecision(uint32_t seed, bool turn, int skip) {
        Match match;
        EXPECT_TRUE(match.Start(SettingsOf(static_cast<int>(seed % 2)), seed).has_value());
        HandModel& hand = match.Hand();
        ComputerTable table(seed);
        for (int step = 0; hand.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
            const Seat actor = ComputerTable::NextActor(hand);
            const TableView view = MakeTableView(hand, actor);
            const bool wanted =
                turn ? view.phase == Phase::Discard && FindAction(view, ActionKind::DeclareWin) == nullptr
                     : view.phase == Phase::Claim && FindMahjong(view) == nullptr && view.legal.size() > 1 && Shanten(CountTiles(view.own.concealed), MeldCountOf(view)) > kWaitingShanten;
            if (wanted && skip-- <= 0) {
                return view;
            }
            if (!table.Step(hand).has_value()) {
                break;
            }
        }
        return std::nullopt;
    }

    inline Vector<TableView> FindDecisions(bool turn) {
        Vector<TableView> views;
        for (int i = 0; i < kStatesPerPhase; ++i) {
            if (const Optional<TableView> view = FindDecision(kFirstStateSeed + static_cast<uint32_t>(i), turn, i % 4)) {
                views.push_back(*view);
            }
        }
        return views;
    }

    inline HandAction Normal(const TableView& view, MahjongRng rng) {
        return view.phase == Phase::Discard ? ChooseTurnAction(view, rng, kNormalProfile) : ChooseClaimAction(view, rng, kNormalProfile);
    }

    inline Optional<SearchRun> Begin(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        return view.phase == Phase::Discard ? BeginTurnSearch(view, rng, profile) : BeginClaimSearch(view, rng, profile);
    }

    inline Optional<HandAction> AtOnce(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        return view.phase == Phase::Discard ? SearchTurnAction(view, rng, profile) : SearchClaimAction(view, rng, profile);
    }

    /// Steps `run` one `Step()` at a time to its end, checking the counters on the way; returns the number of steps taken.
    inline int StepToEnd(SearchRun& run, const String& where) {
        int steps = 0;
        int done = run.StepsDone();
        while (!run.Done()) {
            run.Step();
            ++steps;
            EXPECT_GE(run.StepsDone(), done) << where;
            done = run.StepsDone();
            EXPECT_LE(steps, run.StepsTotal()) << where;
            if (steps > run.StepsTotal()) {
                break;
            }
        }
        EXPECT_EQ(run.StepsDone(), run.StepsTotal()) << where;
        return steps;
    }

    inline HandAction Searching(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        return view.phase == Phase::Discard ? ChooseTurnAction(view, rng, profile) : ChooseClaimAction(view, rng, profile);
    }

    /// A loop of `RunWorlds` on real threads (the caller and `threads - 1` more, taking the next index from an atomic counter, as the
    /// arena's pool does).
    inline WorldLoop ThreadLoop(int threads) {
        return [threads](int count, WorldBody body) {
            std::atomic<int> next{0};
            const auto work = [&] {
                for (int i = next.fetch_add(1); i < count; i = next.fetch_add(1)) {
                    body(i);
                }
            };
            Vector<Thread> helpers;
            for (int t = 1; t < threads; ++t) {
                helpers.emplace_back("Search helper", work);
            }
            work();
            for (Thread& helper : helpers) {
                helper.join();
            }
        };
    }

}  // namespace BECore::Mahjong::Tests
