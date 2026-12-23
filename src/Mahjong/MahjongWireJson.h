#pragma once

#include <BECore/Control/ControlTypes.h>
#include <BECore/Control/JsonView.h>
#include <BECore/Control/JsonWriter.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /**
     * What a client sends to `perform_action`: a seat's action in the hand, or `next_hand` (the settlement of a finished hand).
     */
    struct ControlAction {
        bool nextHand = false;
        HandAction hand;
    };

    /// The refusal of a client's value: `invalid_params` with `message`, which names the member.
    [[nodiscard]] inline std::unexpected<ControlError> InvalidParams(String message) {
        return std::unexpected(MakeControlError(ControlErrors::kInvalidParams, std::move(message)));
    }

    /**
     * The writers below append one value to @p writer and leave no container open. Every object writes its keys in byte order (`doubles`,
     * `kind`, `points`, `tile`; a shorter key before a longer one with the same prefix) because the bytes are a contract: the match log, the
     * save, the upload and the room's wire read and write the same text, and the old files were written with sorted keys. A member that is
     * empty is written as an explicit `null`, never left out, where a writer says so: a reader tells "no value" from "no member".
     */

    /// A tile as text in the notation of `Tile.h` ("5p", "Ew", "F1", a red five "0p"); `null` for an invalid tile.
    void WriteTile(JsonWriter& writer, Tile tile);

    /// A seat as a number; `null` for `kNoSeat` (or any number that is no seat).
    void WriteSeatOrNull(JsonWriter& writer, Seat seat);

    /// A list of tiles in the notation of `Tile.h`.
    void WriteTiles(JsonWriter& writer, const Vector<Tile>& tiles);

    /// One number per seat (points, scores, changes).
    void WriteSeatScores(JsonWriter& writer, const SeatScores& scores);

    /// The breakdown of one seat in `result` of the state; `limitHand` is `null` when the hand is no limit hand. The members are the
    /// table's, in no unit of their own: under a preset whose score table counts fan (`ScoreUnitOf`, `hong-kong`) a line's `doubles` is
    /// its fan and `score` the points of the table's value, which `rules` (name and hash) of the state tells.
    void WriteBreakdown(JsonWriter& writer, const ScoreBreakdown& breakdown);

    /// A rule set's hash as the log and the table state write it: 16 lower-case hex digits (a JSON number does not carry 64 bits); the digits are `FormatRulesHash`.
    [[nodiscard]] String RulesHashText(uint64_t hash);

    /// The `rules` of a log's settings and of the table state: the preset's name (`RulesNameOf`) and the hash of the rules the settings
    /// hold, so that a reader can tell that its preset of that name means the same.
    void WriteRules(JsonWriter& writer, const MahjongSettings& settings);

    /// An action as the object `list_actions` gives (`type` and the fields of its kind: `src/Mahjong/CLAUDE.md` "Control API").
    void WriteAction(JsonWriter& writer, const HandAction& action);

    /// An action as every seat of a room may see it: the same object, but a concealed kong names no tile (the others do not hold it).
    void WritePublicAction(JsonWriter& writer, const HandAction& action);

    /// {"type": "next_hand"}.
    void WriteNextHandAction(JsonWriter& writer);

    /**
     * @brief Reads an action object from a client.
     *
     * `invalid_params` for anything malformed (`declareCalling` absent is false, and so is a claim's `red`, which is written only
     * when true: `HandAction::takesRed`). A well-formed action is not yet a legal one: the
     * adapter checks it against `LegalActions`. The fields a kind ignores are ignored, so the result equals what `LegalActions` lists.
     */
    [[nodiscard]] std::expected<ControlAction, ControlError> ActionFromJson(JsonView json);

}  // namespace BECore::Mahjong
