#pragma once

#include <Mahjong/Arena/ArenaRun.h>

namespace BECore::Mahjong::Arena {

    /// The baseline and a player to compare with it.
    inline constexpr size_t kMinMatrixPlayers = 2;

    /// The matrix rules x player: the players of `arena` over its seeds, under each of `rules`.
    struct MatrixConfig {
        /// Its `settings` are not read, each of `rules` is played instead. The first focus player is the baseline.
        ArenaConfig arena;
        /// The rows of the matrix in order; the name of the rules (`RulesNameOf`) stands once.
        Vector<MahjongSettings> rules;
    };

    struct MatrixResult {
        /// One result per rules, in the order of `MatrixConfig::rules`, each with its settings; all over the same seeds, focus players
        /// and others.
        Vector<ArenaResult> rows;
    };

    /// Empty when `config` can be played, else the reason: at least one rules, no name twice, at least `kMinMatrixPlayers` focus
    /// players, the bounds of `ValidateArenaConfig` under every rules, and rules x seeds x focus players at most `kMaxSeeds`.
    [[nodiscard]] String ValidateMatrixConfig(const MatrixConfig& config);

    /**
     * @brief `RunArena` once per rules, in order, so a row is what the arena reports under those rules.
     *
     * The config is validated before any hand. A failed run stops the matrix, and its error is that of `RunArena` with the name of
     * the rules before it.
     */
    [[nodiscard]] std::expected<MatrixResult, String> RunMatrix(const MatrixConfig& config);

    /// `ArenaHandPlayer` that is also told the rules of the row; the same contract.
    using MatrixHandPlayer = MoveOnlyFunction<std::expected<HandRecord, String>(const MahjongSettings& rules, uint32_t seed, const ArenaPlayers& players, bool timing, const WorldLoop& worlds)>;

    /// The seam for a test that makes a hand fail under chosen rules.
    [[nodiscard]] std::expected<MatrixResult, String> RunMatrix(const MatrixConfig& config, const MatrixHandPlayer& playHand);

}  // namespace BECore::Mahjong::Arena
