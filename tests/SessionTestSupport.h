#pragma once

#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/TableSession.h>
#include <gtest/gtest.h>

/// Who sits at a table session and a small one to drive; no scene, so the pure tests and the scene tests share it.
namespace BECore::Mahjong::Tests {

    inline constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
    inline constexpr SeatSetup kAllPeople{SeatKind::Person, SeatKind::Person, SeatKind::Person, SeatKind::Person};
    /// Not `kSeed` / `kActionLimit`: the scene fixtures have their own under those names.
    inline constexpr uint32_t kSessionSeed = 31;
    /// Far more actions than a loop over a session table takes; a loop fails fast.
    inline constexpr int kSessionActionLimit = 4000;

    /// A person at `seat`, computers at the others.
    inline SeatSetup PersonAt(Seat seat) {
        SeatSetup setup = kAllComputers;
        setup[static_cast<size_t>(seat)] = SeatKind::Person;
        return setup;
    }

    inline MahjongSettings ShortMatch() {
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        return settings;
    }

    /// One step of a hand in progress: a computer's own, or a person's chosen by @p standIn.
    inline void PlayStepWithStandIn(TableSession& session, const Match& match, ComputerPlayer& standIn) {
        if (session.ActorIsPerson()) {
            ASSERT_TRUE(session.PerformPerson(standIn.Choose(MakeTableView(match.Hand(), session.Actor()))).has_value());
        } else {
            ASSERT_TRUE(session.StepComputer().has_value());
        }
    }

    /// `PlayStepWithStandIn` until the hand is over.
    inline void PlayHandWithStandIn(TableSession& session, const Match& match, ComputerPlayer& standIn) {
        for (int step = 0; session.GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_LT(step, kSessionActionLimit) << "the hand does not end";
            ASSERT_NO_FATAL_FAILURE(PlayStepWithStandIn(session, match, standIn));
        }
    }

    /// A match and its session. The calls assert: wrap them in `ASSERT_NO_FATAL_FAILURE`.
    struct SessionTable {
        Match match;
        TableSession session{match};

        void Start(const SeatSetup& seats, uint32_t seed = kSessionSeed, int hands = kFullMatchHands, bool replay = true) {
            MahjongSettings settings;
            settings.handsPerMatch = hands;
            settings.replayDrawnHand = replay;
            ASSERT_TRUE(session.StartMatch(settings, seed, seats).has_value());
        }

        void StartShort(const SeatSetup& seats, uint32_t seed = kSessionSeed) {
            Start(seats, seed, kShortMatchHands);
        }

        void StartShort(const SeatSetup& seats, const SeatLevels& levels) {
            ASSERT_TRUE(session.StartMatch(ShortMatch(), kSessionSeed, seats, levels).has_value());
        }

        /// Ends the hand in progress by a settlement that nobody played.
        void Settle(ResultKind kind, Seat winner) {
            HandSettlement settlement;
            settlement.kind = kind;
            settlement.winner = winner;
            settlement.east = match.East();
            settlement.roundWind = match.RoundWind();
            ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        }
    };

}  // namespace BECore::Mahjong::Tests
