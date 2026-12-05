#pragma once

#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Rules/RulePresets.h>

/// Whole matches of computers as a rated room plays them: what the measurements of the ratings share.
namespace BECore::Mahjong::Tests {

    /// The settings a room of this preset and length starts its match with
    [[nodiscard]] inline MahjongSettings RoomSettings(const RulePreset& preset, int hands) {
        MahjongSettings settings;
        ApplyPreset(settings, preset);
        settings.handsPerMatch = hands;
        return settings;
    }

    /// Starts `match` from `seed` and plays it to its end at `table`; an error text, empty when done
    [[nodiscard]] inline String PlayRatedMatch(const MahjongSettings& settings, uint32_t seed, ComputerTable& table, Match& match) {
        if (const MatchStatus started = match.Start(settings, seed); !started) {
            return Format("seed {}: the match did not start", seed);
        }
        if (const HandStatus played = table.PlayMatch(match); !played) {
            return Format("seed {}: a computer's action was refused", seed);
        }
        return {};
    }

    /// A whole match of four computers of `levels`, the table seeded as the match is, to its final scores
    [[nodiscard]] inline String PlayRatedMatch(const MahjongSettings& settings, uint32_t seed, const SeatLevels& levels, SeatScores& scores) {
        ComputerTable table(seed, levels);
        Match match;
        String error = PlayRatedMatch(settings, seed, table, match);
        if (error.empty()) {
            scores = match.Scores();
        }
        return error;
    }

}  // namespace BECore::Mahjong::Tests
