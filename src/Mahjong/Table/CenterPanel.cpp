#include "CenterPanel.h"

#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    int HandNumberInRound(const Match& match) {
        return match.HandsBeforeTableHand() % eastl::max(1, HandsPerRound(match.GetSettings())) + 1;
    }

    CenterPanelText MakeCenterPanel(const UIStrings& strings, const TableSession& session, const Match& match) {
        CenterPanelText panel;
        const HandModel& hand = match.Hand();
        const String number = Format("{}", HandNumberInRound(match));
        const String roundWind = WindName(strings, RoundWindOf(match.HandsBeforeTableHand(), match.GetSettings()));
        panel.round = Tr(strings, "panel.round", {{"wind", roundWind}, {"n", number}});
        const String wall = Format("{}", hand.GetWall().LiveCount());
        panel.wallText = Tr(strings, "panel.wall", {{"wall", wall}});
        const Seat bottom = BottomSeat(session);
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(bottom, position);
            CenterPanelSeat& side = panel.seats[position];
            side.wind = WindLetter(strings, hand.SeatWind(seat));
            side.score = match.Scores()[seat];
        }
        return panel;
    }

    Rect PanelTurnLight(const Rect& panel, int position, float width) {
        switch (position) {
            case 1:
                return Rect(panel.x + panel.w - width, panel.y, width, panel.h);
            case 2:
                return Rect(panel.x, panel.y, panel.w, width);
            case 3:
                return Rect(panel.x, panel.y, width, panel.h);
            default:
                return Rect(panel.x, panel.y + panel.h - width, panel.w, width);
        }
    }

    Rect PanelDealerMark(const Rect& panel, int position, float thickness) {
        const float row = panel.h * kPanelRowShare;
        const float side = panel.w * kPanelSideShare;
        const float sideHeight = panel.h - 2.0f * row;
        switch (position) {
            case 1:
                return Rect(panel.x + panel.w - side - thickness, panel.y + row, thickness, sideHeight);
            case 2:
                return Rect(panel.x, panel.y + row, panel.w, thickness);
            case 3:
                return Rect(panel.x + side, panel.y + row, thickness, sideHeight);
            default:
                return Rect(panel.x, panel.y + panel.h - row - thickness, panel.w, thickness);
        }
    }

    bool HasRiichiStick(const HandModel& hand, Seat seat) {
        return hand.GetSettings().rules.callingStake > 0 && hand.GetHand(seat).callingDeclared && !IsStakeVoided(hand, seat);
    }

    Rect PanelRiichiStick(const Rect& panel, const Rect& wall, int position, float length, float thickness) {
        const float midX = panel.x + panel.w * 0.5f;
        const float midY = panel.y + panel.h * 0.5f;
        switch (position) {
            case 1:
                return Rect((panel.x + panel.w + wall.x + wall.w - thickness) * 0.5f, midY - length * 0.5f, thickness, length);
            case 2:
                return Rect(midX - length * 0.5f, (wall.y + panel.y - thickness) * 0.5f, length, thickness);
            case 3:
                return Rect((wall.x + panel.x - thickness) * 0.5f, midY - length * 0.5f, thickness, length);
            default:
                return Rect(midX - length * 0.5f, (panel.y + panel.h + wall.y + wall.h - thickness) * 0.5f, length, thickness);
        }
    }

    String TableCountersText(const UIStrings& strings, const HandModel& hand) {
        const RuleSet& rules = hand.GetSettings().rules;
        if ((rules.honbaPayment <= 0 && rules.callingStake <= 0) || (hand.Honba() == 0 && hand.TableStakes() == 0)) {
            return {};
        }
        const String honba = Format("{}", hand.Honba());
        const String bets = Format("{}", hand.TableStakes());
        return Tr(strings, "hud.counters", {{"honba", honba}, {"bets", bets}});
    }

    bool ShowsFuriten(const TableSession& session, const HandModel& hand) {
        const RuleSet& rules = hand.GetSettings().rules;
        if (!rules.furiten || session.GetPhase() != SessionPhase::Playing || session.PersonCount() == 0 || session.HandoffPending()) {
            return false;
        }
        const Seat seat = session.Viewer();
        return IsSeat(seat) && IsFuriten(hand.GetHand(seat), rules.sevenPairsAnySuits, hand.DrawnTile(seat));
    }

}  // namespace BECore::Mahjong
