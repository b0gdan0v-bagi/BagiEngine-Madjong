#include "ArenaMatrix.h"

namespace BECore::Mahjong::Arena {

    namespace {

        ArenaConfig RowConfig(const MatrixConfig& config, const MahjongSettings& rules) {
            ArenaConfig row = config.arena;
            row.settings = rules;
            return row;
        }

    }  // namespace

    String ValidateMatrixConfig(const MatrixConfig& config) {
        if (config.rules.empty()) {
            return "no rules to play the matrix under";
        }
        for (size_t index = 0; index < config.rules.size(); ++index) {
            for (size_t earlier = 0; earlier < index; ++earlier) {
                if (RulesNameOf(config.rules[index]) == RulesNameOf(config.rules[earlier])) {
                    return Format("the rules '{}' are named twice", RulesNameOf(config.rules[index]));
                }
            }
        }
        const size_t players = config.arena.focus.size();
        if (players < kMinMatrixPlayers) {
            return Format("a matrix compares the focus players with the first one, so it needs at least {}, not {}", kMinMatrixPlayers, players);
        }
        for (const MahjongSettings& rules : config.rules) {
            if (String problem = ValidateArenaConfig(RowConfig(config, rules)); !problem.empty()) {
                return problem;
            }
        }
        const int64_t results = static_cast<int64_t>(config.rules.size()) * static_cast<int64_t>(config.arena.count) * static_cast<int64_t>(players);
        if (results > kMaxSeeds) {
            return Format("{} rules of {} seeds for {} focus players are {} results to keep, at most {} (the rules times the seeds times the focus players)", config.rules.size(), config.arena.count,
                          players, results, kMaxSeeds);
        }
        return {};
    }

    std::expected<MatrixResult, String> RunMatrix(const MatrixConfig& config) {
        return RunMatrix(config, [](const MahjongSettings& rules, uint32_t seed, const ArenaPlayers& players, bool timing, const WorldLoop& worlds) {
            return PlayArenaHand(seed, rules, players, timing, &worlds);
        });
    }

    std::expected<MatrixResult, String> RunMatrix(const MatrixConfig& config, const MatrixHandPlayer& playHand) {
        const String problem = ValidateMatrixConfig(config);
        if (!problem.empty()) {
            return std::unexpected(problem);
        }
        MatrixResult result;
        result.rows.reserve(config.rules.size());
        for (const MahjongSettings& rules : config.rules) {
            std::expected<ArenaResult, String> row =
                RunArena(RowConfig(config, rules), [&](uint32_t seed, const ArenaPlayers& players, bool timing, const WorldLoop& worlds) { return playHand(rules, seed, players, timing, worlds); });
            if (!row.has_value()) {
                return std::unexpected(Format("rules {}: {}", RulesNameOf(rules), row.error().c_str()));
            }
            result.rows.push_back(eastl::move(*row));
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
