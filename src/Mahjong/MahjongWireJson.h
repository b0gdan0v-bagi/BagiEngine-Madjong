#pragma once

#include <BECore/Control/ControlTypes.h>
#include <BECore/Control/JsonFwd.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// An int of a JSON array item (a client's list, a saved list, a log line): nullopt unless the item is an integer that fits `int64_t`;
    /// a number above INT64_MAX is refused, as `GetJsonInt` refuses it for a member. An engine `GetJsonIntItem` next to `GetJsonInt`
    /// would replace this.
    [[nodiscard]] Optional<int64_t> ReadJsonIntItem(const Json& item);

    /// What a client sent to `perform_action`: a seat's action in the hand, or `next_hand` (the settlement of a finished hand).
    struct ControlAction {
        bool nextHand = false;
        HandAction hand;
    };

    /// A tile as text in the notation of `Tile.h` ("5p", "Ew", "F1"); JSON null for an invalid tile.
    [[nodiscard]] Json TileToJson(Tile tile);

    /// A seat as a number; JSON null for `kNoSeat` (or any number that is no seat).
    [[nodiscard]] Json SeatOrNull(Seat seat);

    /// A list of tiles in the notation of `Tile.h`.
    [[nodiscard]] Json TilesToJson(const Vector<Tile>& tiles);

    /// One number per seat (points, scores, changes).
    [[nodiscard]] Json SeatScoresToJson(const SeatScores& scores);

    /// The breakdown of one seat in `result` of the state.
    [[nodiscard]] Json BreakdownToJson(const ScoreBreakdown& breakdown);

    /// An action as the object `list_actions` gives (`type` and the fields of its kind: `src/Mahjong/CLAUDE.md` "Control API").
    [[nodiscard]] Json ActionToJson(const HandAction& action);

    /// {"type": "next_hand"}.
    [[nodiscard]] Json NextHandActionToJson();

    /**
     * @brief Reads an action object from a client with the checked helpers of `BECore/Control/Json.h`.
     *
     * `invalid_params` for anything malformed (`declareCalling` absent is false). A well-formed action is not yet a legal one: the
     * adapter checks it against `LegalActions`. The fields a kind ignores are ignored, so the result equals what `LegalActions` lists.
     */
    [[nodiscard]] std::expected<ControlAction, ControlError> ActionFromJson(const Json& json);

}  // namespace BECore::Mahjong
