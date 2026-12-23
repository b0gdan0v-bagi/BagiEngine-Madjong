#pragma once

#include <Mahjong/Game/HandModel.h>

namespace BECore::Mahjong {

    class MahjongGame;
    class TableSession;

    // What the parts of the table on screen read alike from the game, so that they cannot answer it differently.

    /// Whose concealed tiles are drawn face up: all once the hand is over and while no seat is a person (a watched match), else the
    /// viewer's. `seat` is the viewer alone, whom the marks that follow the viewer are for: a spectator and the cover have none.
    struct Faces {
        bool all = false;
        Seat seat = kNoSeat;

        [[nodiscard]] bool Shows(Seat other) const noexcept {
            return all || other == seat;
        }
    };

    [[nodiscard]] Faces FacesOf(const TableSession& session);

    /// The hand on screen: whatever was begun for one (a mark, a hold, a count of its `Moves()`) is void in any other. A new match is not
    /// the old one however many moves it has made.
    struct SeenHand {
        const MahjongGame* game = nullptr;
        const TableSession* session = nullptr;  // the table shown: the local game, a room and the practice count apart
        int handsPlayed = -1;
        size_t settled = 0;
        uint64_t starts = 0;  // `TableSession::StartCount()`

        bool operator==(const SeenHand&) const = default;
    };

    [[nodiscard]] SeenHand SeenHandOf(const MahjongGame& game);

    /// What an answer about a seat of the table was made from: the model moves only through the session, which bumps its version, so
    /// an answer that allocates is kept until the key moves.
    struct TableAnswerKey {
        const MahjongGame* game = nullptr;
        const TableSession* session = nullptr;  // the table shown: the local game, a room and the practice count apart
        uint64_t version = 0;
        uint64_t starts = 0;
        Seat seat = kNoSeat;

        bool operator==(const TableAnswerKey&) const = default;
    };

    /// Whether the table is played now: not while a screen is open over it (`IsTablePaused()`).
    [[nodiscard]] bool TableIsLive(const MahjongGame& game);
    /// Whether the tutorial's table is held: its player is reading, and nobody plays.
    [[nodiscard]] bool TutorialHolds(const MahjongGame& game);
    /// In a room the person to act is the viewer, and only while the server lists an action for it (a frozen table in `Reconnecting` lists none).
    [[nodiscard]] bool ServerListsActions(const MahjongGame& game);
    /// Whether a person is to act and may; in a room, when the server lists an action for the viewer; in the practice, while the
    /// position has no answer; in the tutorial, while its table is not held.
    [[nodiscard]] bool PersonActs(const MahjongGame& game);
    /// Whether a computer is to act and may. Never in a room: the server plays its computers.
    [[nodiscard]] bool ComputerActs(const MahjongGame& game);

    /// The serial of the last claim window of the hand, 0 for none (`ClaimWindowResult::serial`).
    [[nodiscard]] int WindowSerial(const HandModel& hand);
    /// Whether the hand ended with a mahjong on a discard, whose tile then lies among the winner's concealed ones
    [[nodiscard]] bool IsWonOnDiscard(const HandModel& hand);
    /// The index, in the concealed tiles of `seat`, of the tile it has just drawn; -1 when it drew none.
    [[nodiscard]] int DrawnIndexOf(const HandModel& hand, Seat seat);

}  // namespace BECore::Mahjong
