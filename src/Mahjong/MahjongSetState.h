#pragma once

#include <BECore/Control/ControlTypes.h>
#include <BECore/Control/JsonView.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/FixedWall.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>

namespace BECore::Mahjong {

    class MahjongGame;

    /// What a `set_state` that leaves a member out takes: the game's own choices and the seed of the last `reset`.
    struct SetStateDefaults {
        SeatSetup seats = kDefaultSeatSetup;
        SeatLevels levels = UniformLevels(kDefaultLevel);
        MahjongSettings settings;
        uint32_t seed = 0;
    };

    /// A `set_state` with a fixed deal, read and checked as far as the text goes: everything the match needs to start.
    struct SetStateDeal {
        FixedStart start;
        uint32_t seed = 0;
        SeatSetup seats = kDefaultSeatSetup;
        SeatLevels levels = UniformLevels(kDefaultLevel);
        MahjongSettings settings;
    };

    /// A `set_state` with the prefix of a match log: the events to put the match where they leave it, the first `Start` already
    /// carrying the seats and levels of the call.
    struct SetStateLog {
        Vector<MatchLogEvent> events;
    };

    using SetStateRequest = Variant<SetStateDeal, SetStateLog>;

    /**
     * @brief Reads the `params` of a `set_state` (`src/Mahjong/CLAUDE.md`, "Control API"), one of two forms. A pure function of the
     *        document and the defaults; it touches no game.
     *
     * - `{"deal": {...}, "seed"?, "seats"?, "level"? | "levels"?, "settings"?, "scores"?, "handsPlayed"?, "honba"?, "tableStakes"?}`: a match from a fixed deal (the
     *   last two are refused above 0 by rules that do not pay them).
     *   `deal` is the object `FixedDealFromJson` reads, so a `state` copied out of a match log is a valid `set_state`.
     * - `{"log": "<text of a .jsonl>", "until"?, "seats"?, "level"? | "levels"?}`: the first `until` events of a match log (all when
     *   absent; 0 or more than there are is refused), parsed by `ParseMatchLog`.
     *
     * Client data: read through `ControlParams.h` and the checked reads of `JsonView`; a present `null` is a wrong value, named in the refusal. Anything malformed or impossible (a deal the strict
     * wall refuses, a `handsPlayed` outside the match, a log that does not parse, a key of the other form, `deal` with `log`, neither, `level` with `levels`) is `invalid_params` whose text names the
     * member.
     */
    [[nodiscard]] std::expected<SetStateRequest, ControlError> ParseSetState(JsonView state, const SetStateDefaults& defaults);

    /**
     * @brief Starts the match of `request` on `game` (`MahjongGame::StartFixedMatch`, `StartFromLog`) and runs the computers to the
     *        first person; the seats and levels (and settings, for a deal) are kept for the next match, as after `reset`. A position is
     *        tried on a scratch `Match` and a log by the session's own replay before anything is set: a refusal changes nothing.
     */
    std::expected<void, ControlError> StartSetState(MahjongGame& game, const SetStateRequest& request);

}  // namespace BECore::Mahjong
