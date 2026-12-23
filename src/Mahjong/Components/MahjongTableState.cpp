#include "MahjongTableState.h"

#include <BECore/Profiler/Profiler.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/TableBursts.h>

namespace BECore::Mahjong {

    Faces FacesOf(const TableSession& session) {
        BE_PROFILE_SCOPE("MahjongTable::FacesOf");
        Faces faces;
        faces.all = session.GetPhase() != SessionPhase::Playing || session.PersonCount() == 0;
        faces.seat = session.HandoffPending() ? kNoSeat : session.Viewer();
        return faces;
    }

    SeenHand SeenHandOf(const MahjongGame& game) {
        const Match& match = game.GetMatch();
        const TableSession& session = game.GetSession();
        return SeenHand{&game, &session, match.HandsPlayed(), match.History().size(), session.StartCount()};
    }

    bool TableIsLive(const MahjongGame& game) {
        return !game.IsTablePaused();
    }

    bool TutorialHolds(const MahjongGame& game) {
        return game.IsTutorialOpen() && game.GetTutorialTable().Held();
    }

    bool ServerListsActions(const MahjongGame& game) {
        const OnlineClient* client = game.FindOnline();
        const TableSession& session = game.GetSession();
        return client != nullptr && client->Stage() == OnlineStage::Game && !client->Table().actions.empty() && session.Actor() == session.Viewer();
    }

    bool PersonActs(const MahjongGame& game) {
        const TableSession& session = game.GetSession();
        if (!TableIsLive(game) || session.GetPhase() != SessionPhase::Playing || session.HandoffPending()) {
            return false;
        }
        if (game.IsOnlineTable()) {
            return ServerListsActions(game);
        }
        return game.IsPracticeOpen() ? !game.GetPractice().Answered() : session.ActorIsPerson() && !TutorialHolds(game);
    }

    bool ComputerActs(const MahjongGame& game) {
        const TableSession& session = game.GetSession();
        return !game.IsOnlineTable() && TableIsLive(game) && !TutorialHolds(game) && session.GetPhase() == SessionPhase::Playing && !session.ActorIsPerson();
    }

    int WindowSerial(const HandModel& hand) {
        return hand.LastClaimWindow() ? hand.LastClaimWindow()->serial : 0;
    }

    bool IsWonOnDiscard(const HandModel& hand) {
        return hand.GetPhase() == Phase::Finished && hand.Result() && hand.Result()->source == WinSource::Discard && IsSeat(hand.Result()->winner);
    }

    int DrawnIndexOf(const HandModel& hand, Seat seat) {
        const Tile drawn = hand.DrawnTile(seat);
        if (!drawn.IsValid()) {
            return -1;
        }
        const int index = LastCopyIndex(hand.GetHand(seat).concealed, drawn);
        ASSERT(index >= 0, "DrawnIndexOf: the drawn tile of a hand is among its concealed tiles");
        return index;
    }

}  // namespace BECore::Mahjong
