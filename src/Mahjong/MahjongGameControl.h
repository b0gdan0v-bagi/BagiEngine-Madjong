#pragma once

#include <Games/IControllableGame.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong {

    class MahjongGame;

    /// The seed of a `reset` that names none until a `reset` names one.
    inline constexpr uint32_t kFirstResetSeed = 1;

    /**
     * @brief The external control API of Mahjong: the state of the table, the actions of the person seats, and a way to act.
     *
     * A client plays the **person seats** of the game's `TableSession`; after each action the adapter calls `RunComputers()`. With no
     * person seat a `reset` and a `next_hand` play the hand to its end and the client is a spectator.
     *
     * `WriteState` is `WriteTableState` (`MahjongStateJson.h`) over `MakeTableView`: the view of the person who has to act, else of the
     * first person seat, so a client never sees what a computer player could not, plus the `theme` of the game. Only in `hand_over` and
     * `match_over` are all four hands public (`result`: the outcome `kind`, `winner`, `winningTile`, `source`, `from`, `loose`,
     * `lastLiveTile`, then every seat's tiles and `breakdown`, the `scores` and `deltas`). With no person seat (a spectator) `seat`,
     * `seatWind` and `hand` are null, null, [] and `yourTurn` is false; `yourTurn` says that "seat" has actions to choose from, `turn.phase`
     * only what the hand waits for. `WriteActions` writes `WriteAction` of each `LegalActions` entry of the person seat that has to act,
     * `next_hand` in `hand_over`, `[]` otherwise; `PerformAction` accepts each as listed and writes `applied`, `phase`, `version` and, for
     * `next_hand`, `settlement` (`kind`, `winner`, `scores`, `deltas` of the hand that ended).
     *
     * **The bytes are the protocol:** each answer is one object written by hand with its keys in byte order, a member with no value is a
     * written `null` (not left out), and an error is returned before anything is written. `illegal_action` is a well-formed action that is
     * not listed now, `invalid_params` a malformed one (the message names the key). `Reset` takes the options of `src/Mahjong/CLAUDE.md`
     * "Control API", all optional; anything invalid changes nothing. `SetState` starts a match from a position or the prefix of a match
     * log (`MahjongSetState.h`): the same rules for the errors, and the match is saved but never uploaded. `no_active_model` before the
     * first match and while the game plays in an online room (`MahjongGame::IsOnlineTable()`: the adapter drives the local match only).
     * The game is not replayable: `IsReplayable` and `WriteReplayStart` are the defaults.
     */
    class MahjongGameControl : public IControllableGame {
    public:
        explicit MahjongGameControl(MahjongGame& game) : _game(game) {}

        [[nodiscard]] std::expected<void, ControlError> WriteState(JsonWriter& writer) const override;
        [[nodiscard]] std::expected<void, ControlError> WriteActions(JsonWriter& writer) const override;
        std::expected<void, ControlError> PerformAction(JsonView action, JsonWriter& outcome) override;
        std::expected<void, ControlError> Reset(JsonView options) override;
        std::expected<void, ControlError> SetState(JsonView state) override;
        [[nodiscard]] uint64_t GetStateVersion() const override;

    private:
        MahjongGame& _game;
        uint32_t _lastSeed = kFirstResetSeed;
    };

}  // namespace BECore::Mahjong
