#pragma once

#include <Mahjong/Game/MatchLog.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    /// `events` with the decisions of the window's other seats put in: after the decision that settles a claim window early, a pass of
    /// every seat that was still asked (`by` is the kind they are logged with). `withPasses` gets the result; returns how many passes were
    /// put in.
    inline int WithSettledWindowPasses(const Vector<MatchLogEvent>& events, Vector<MatchLogEvent>& withPasses, SeatKind by = SeatKind::Computer) {
        Match scratch;
        int added = 0;
        for (const MatchLogEvent& event : events) {
            withPasses.push_back(event);
            if (event.kind == MatchLogKind::Start) {
                EXPECT_TRUE(scratch.Start(event.settings, event.seed).has_value());
            } else if (event.kind == MatchLogKind::Settlement) {
                EXPECT_TRUE(scratch.EndHand().has_value());
            } else if (event.kind == MatchLogKind::Action) {
                const Vector<Seat> waiting = scratch.Hand().PendingClaimSeats();
                EXPECT_TRUE(scratch.Hand().Apply(event.seat, event.action).has_value());
                if (waiting.empty() || !IsDecisionOfASettledWindow(scratch, HandAction::MakePass())) {
                    continue;
                }
                for (const Seat seat : waiting) {
                    if (seat != event.seat) {
                        MatchLogEvent pass = event;
                        pass.seat = seat;
                        pass.by = by;
                        pass.action = HandAction::MakePass();
                        withPasses.push_back(pass);
                        ++added;
                    }
                }
            }
        }
        return added;
    }

}  // namespace BECore::Mahjong::Tests
