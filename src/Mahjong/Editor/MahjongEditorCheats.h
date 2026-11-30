#pragma once

#if BE_WITH_EDITOR

#include <BECore/Control/ControlTypes.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/MahjongStateJson.h>

/**
 * The cheats of the editor (`Editor/CLAUDE.md`). Each acts on the game's local match, answers with the refusals of the control API and
 * changes nothing when it refuses: `no_active_model` in an online room or with no match, `invalid_params` for a bad value,
 * `illegal_action` for a state that does not take it. A cheat that went through closes the screens over the table.
 */
namespace BECore::Mahjong {

    class MahjongGame;

    /// How a cheat names who plays a seat, as the state of the control API does.
    inline constexpr NamedValue<SeatKind> kSeatKindNames[] = {{"person", SeatKind::Person}, {"computer", SeatKind::Computer}};

    /// The tiles of the text of a cheat's parameter `name`, or the `invalid_params` that names it.
    [[nodiscard]] std::expected<Vector<Tile>, ControlError> ParseCheatTiles(StringView name, StringView text);

    /// What `CheatDeal` lays: the 13 tiles of one seat, which becomes East, and the tiles drawn after the deal.
    struct DealCheat {
        Vector<Tile> hand;
        /// Unset: the first person seat, seat 0 when there is none.
        Optional<Seat> seat;
        /// In the order drawn, East's first.
        Vector<Tile> draws;
        /// Of every tile not named and of the hands that follow. Unset: `TableSession::Seed()`.
        Optional<uint32_t> seed;
    };

    /// Deals the current hand again with the chosen tiles; the match keeps its settings, scores, hands counted, seats and levels. The
    /// computers play up to the first person, so a computer East has moved already.
    [[nodiscard]] std::expected<void, ControlError> CheatDeal(MahjongGame& game, const DealCheat& deal);

    /// Deals the hand `number` (1..`Match::HandsTotal()`) of the match, East and the scores as they are; `seed` as in `DealCheat`.
    [[nodiscard]] std::expected<void, ControlError> CheatHand(MahjongGame& game, int number, Optional<uint32_t> seed);

    /// Plays the hand in progress to its end, the seats of people too.
    [[nodiscard]] std::expected<void, ControlError> CheatFinishHand(MahjongGame& game);

    /// The control's `next_hand`.
    [[nodiscard]] std::expected<void, ControlError> CheatNextHand(MahjongGame& game);

    /// Plays and settles hands until the match is over.
    [[nodiscard]] std::expected<void, ControlError> CheatFinishMatch(MahjongGame& game);

    /// Gives `seat` to a person or a computer: the recorded match is replayed with that seat changed, so an unrecorded one is refused.
    /// The kind the seat has already is accepted and nothing happens.
    [[nodiscard]] std::expected<void, ControlError> CheatSeatKind(MahjongGame& game, Seat seat, SeatKind kind);

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
