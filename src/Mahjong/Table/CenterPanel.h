#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /// The number of the hand inside its round, from 1 (a round is `HandsPerRound` counted hands). It follows `Match::HandsBeforeTableHand()`,
    /// so a hand that does not count keeps the number, and once the match is over it stays on the last hand's.
    [[nodiscard]] int HandNumberInRound(const Match& match);

    /// The words of one side of the centre panel, about the seat that sits there; its dealer mark and light are `MakeSeatPlateFacts`'.
    struct CenterPanelSeat {
        /// The seat's wind in the hand shown, one letter ("E"; the last hand once the match is over).
        String wind;
        /// The seat's points in `Match::Scores()`.
        int score = 0;
    };

    /// The words of the centre panel inside the wall ring. Public data only, so they are the same under the hot-seat cover, for a
    /// spectator and at the end of a hand.
    struct CenterPanelText {
        /// The round wind and the number of the hand in it ("East 1", `HandNumberInRound`).
        String round;
        /// The sentence with the tiles left in the live wall ("Wall 83").
        String wallText;
        /// By screen position (0 bottom, 1 right, 2 top, 3 left; `SeatAtPosition(BottomSeat(session), position)` is the seat at each).
        Array<CenterPanelSeat, kSeatCount> seats;
    };

    [[nodiscard]] CenterPanelText MakeCenterPanel(const UIStrings& strings, const TableSession& session, const Match& match);

    /// The cells of the panel as shares of its rectangle (the node `CenterPanel`: the top and bottom cells span the width, a side cell lies
    /// between them), so they follow the view fit.
    inline constexpr float kPanelRowShare = 32.0f / 140.0f;
    inline constexpr float kPanelSideShare = 108.0f / 336.0f;

    /// The light of the turn: the bar `width` thick along the whole edge of `panel` that faces the screen `position` (0 bottom, 1 right,
    /// 2 top, 3 left).
    [[nodiscard]] Rect PanelTurnLight(const Rect& panel, int position, float width);

    /// The mark of the dealer: the bar `thickness` thick on the inner boundary of the cell at the screen `position`, so it covers no word
    /// of the cell.
    [[nodiscard]] Rect PanelDealerMark(const Rect& panel, int position, float thickness);

    /// Whether `seat` has a riichi stick on the table: under a stake, a declared seat whose declaration is not void (`IsStakeVoided`).
    [[nodiscard]] bool HasRiichiStick(const HandModel& hand, Seat seat);

    /// The stick of the seat at the screen `position`: a bar `length` long and `thickness` thick along its side, in the middle of the band
    /// of the wall ring `wall` outside `panel`, so it lies between that seat's discards and the panel.
    [[nodiscard]] Rect PanelRiichiStick(const Rect& panel, const Rect& wall, int position, float length, float thickness);

    /// The honba and the stakes that earlier hands left ("Honba 1, bets 2"; the stakes of this hand lie on the table as sticks). Empty
    /// while both are zero and under rules that pay neither.
    [[nodiscard]] String TableCountersText(const UIStrings& strings, const HandModel& hand);

    /// Whether the table tells the person who looks at it that they are in furiten: under `RuleSet::furiten`, while the hand runs and
    /// their tiles are face up (not under the cover, not for a spectator). Only that seat's hand is read, so the display hand of a room answers
    /// with what the server told of it.
    [[nodiscard]] bool ShowsFuriten(const TableSession& session, const HandModel& hand);

}  // namespace BECore::Mahjong
