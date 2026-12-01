#include "SeatPlates.h"

#include <Mahjong/Table/SeatName.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    Seat BottomSeat(const TableSession& session) {
        if (IsSeat(session.Viewer())) {
            return session.Viewer();
        }
        if (session.GetPhase() == SessionPhase::Playing && session.ActorIsPerson()) {
            return session.Actor();
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (session.KindOf(seat) == SeatKind::Person) {
                return seat;
            }
        }
        return 0;
    }

    Seat TurnSeat(const TableSession& session, const HandModel& hand) {
        return session.GetPhase() == SessionPhase::Playing ? hand.CurrentSeat() : kNoSeat;
    }

    Rect EmblemBox(const Rect& plate, float unit) noexcept {
        const float size = kEmblemBoxSize * unit;
        return Rect(plate.x + (plate.w - size) * 0.5f, plate.y + kEmblemBoxTop * unit, size, size);
    }

    Rect NameBox(const Rect& plate, float unit) noexcept {
        const float width = kNameBoxWidth * unit;
        return Rect(plate.x + (plate.w - width) * 0.5f, plate.y + kNameBoxTop * unit, width, kNameBoxHeight * unit);
    }

    Array<SeatPlateFacts, kSeatCount> MakeSeatPlateFacts(const TableSession& session, const HandModel& hand) {
        Array<SeatPlateFacts, kSeatCount> facts;
        const Seat turn = TurnSeat(session, hand);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            SeatPlateFacts& fact = facts[seat];
            fact.kind = session.KindOf(seat);
            fact.level = session.LevelOf(seat);
            fact.turn = turn == seat;
            fact.calling = hand.GetHand(seat).callingDeclared;
            fact.dealer = hand.SeatWind(seat) == Wind::East;
        }
        return facts;
    }

    Array<SeatPlateText, kSeatCount> MakeSeatPlates(const UIStrings& strings, const TableSession& session) {
        Array<SeatPlateText, kSeatCount> plates;
        const Seat bottom = BottomSeat(session);
        for (int position = 0; position < kSeatCount; ++position) {
            plates[position].name = SeatLabel(strings, SeatAtPosition(bottom, position), SeatWho(session));
        }
        return plates;
    }

}  // namespace BECore::Mahjong
