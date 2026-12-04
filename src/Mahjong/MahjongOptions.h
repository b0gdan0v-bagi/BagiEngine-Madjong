#pragma once

#include <BECore/Control/ControlTypes.h>
#include <BECore/Control/JsonView.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/TableSession.h>

namespace BECore::Mahjong {

    /**
     * @brief The readers of the options a client sends to `reset`, to `set_state` and to the room's `Start`: untrusted JSON, one set of
     *        rules and of error texts for the three. Each reads a member of `object`, leaves its value alone when the key is absent, and
     *        refuses a wrong one (a present `null` included) with `invalid_params` that names it. A caller reads every option first and
     *        changes nothing before the last one is read.
     */

    /// `seed`: an integer 0..4294967295 (a number above INT64_MAX is refused).
    [[nodiscard]] std::expected<uint32_t, ControlError> ReadSeedOption(JsonView object, uint32_t fallback);

    /// `seats`: four letters P and C (`ReadSeats`).
    [[nodiscard]] std::expected<void, ControlError> ReadSeatsOption(JsonView object, SeatSetup& seats);

    /// `levels` (four integers, `ReadResetLevels`) or `level` (one for every seat); both is refused.
    [[nodiscard]] std::expected<void, ControlError> ReadLevelOptions(JsonView object, SeatLevels& levels);

    /// `level`: one integer of the levels (`LevelOf`).
    [[nodiscard]] std::expected<void, ControlError> ReadLevelOption(JsonView object, ComputerLevel& level);

    /// `level` of the options a room keeps from `create_room` until its host starts, read as data written before (`StoredLevelOf`):
    /// an older client may have made the room, and a refusal would leave a room that can never start. The error is
    /// `ReadLevelOption`'s.
    [[nodiscard]] std::expected<void, ControlError> ReadRoomLevelOption(JsonView object, ComputerLevel& level);

    /// The number of hands of the match, `kShortMatchHands` or `kFullMatchHands`, under `key`; `path` names the member in the error.
    [[nodiscard]] std::expected<void, ControlError> ReadHandsOption(JsonView object, StringView key, StringView path, int& hands);

    /// A boolean rule, `true` or `false`, under `key`; `path` names the member in the error.
    [[nodiscard]] std::expected<void, ControlError> ReadBoolOption(JsonView object, StringView key, StringView path, bool& value);

    /// The name of a shipped rule preset (`Rules/RulePresets.h`) under `key`, whose rules and name are put into `settings`; `path` names
    /// the member in the error, which lists the names.
    [[nodiscard]] std::expected<void, ControlError> ReadRulesOption(JsonView object, StringView key, StringView path, MahjongSettings& settings);

    /// `flowers` under `key`, read after the rules: false is refused when the rules of `settings` play with the flower and season tiles.
    /// `path` names the member in the error, which names the preset too.
    [[nodiscard]] std::expected<void, ControlError> ReadFlowersOption(JsonView object, StringView key, StringView path, MahjongSettings& settings);

    /// The `levels` of a `reset` or a `set_state`: an array of four integers, each a level (`LevelOf`); nullopt for anything else (a number above INT64_MAX
    /// included, as `JsonView::AsInt64` refuses it).
    [[nodiscard]] Optional<SeatLevels> ReadResetLevels(JsonView list);

}  // namespace BECore::Mahjong
