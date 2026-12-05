#pragma once

#include <BECore/Utils/FunctionRef.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/Game/ComputerNetInput.h>

/**
 * The decisions of played hands as rows of bytes, what the network learns from (`docs/bot-net.md`, "The rows"; the reader is
 * `tools/net/rows.py`). Every number is little endian.
 */
namespace BECore::Mahjong::Arena {

    /// The first bytes of a file: the magic, then as `uint32_t` the version of the input, the planes, the kinds, the scalars, the actions
    /// and the bytes of a row.
    inline constexpr StringView kNetRowsMagic = "BMNR";
    inline constexpr size_t kNetRowsHeaderSize = 4 + 6 * sizeof(uint32_t);

    inline constexpr size_t kNetMaskSize = (static_cast<size_t>(kNetActionCount) + 7) / 8;
    /// The planes, the scalars, the mask of the listed actions (bit `i % 8` of byte `i / 8`), the action of the teacher, the action played
    /// and the seat (a byte each), then the logarithm of the chance the played action had (`float`), the points of the seat in the hand
    /// (`int32_t`) and the seed (`uint32_t`).
    inline constexpr size_t kNetRowNumbers = kNetPlaneCount * kKindCount + kNetScalarCount + kNetMaskSize + 3;
    inline constexpr size_t kNetRowSize = kNetRowNumbers + sizeof(float) + sizeof(int32_t) + sizeof(uint32_t);

    /// What a row says of a teacher when none was asked.
    inline constexpr uint8_t kNetNoTeacher = 0xFF;

    struct NetRowsConfig {
        uint32_t first = kDefaultFirstSeed;
        int count = kDefaultSeedCount;
        /// Whose decisions are written.
        ArenaPlayer player;
        ArenaPlayer others;
        /// Answers every decision of `player` too, from the same view, without playing: a player of its own per seat, so one that remembers
        /// the hand does.
        Optional<ArenaPlayer> teacher;
        /// `player` sits on every seat and a seed is one hand; else it is a hand per seat against `others`.
        bool allSeats = false;
        /// A network draws its action by its chances instead of taking the best one.
        bool sample = false;
        MahjongSettings settings;
        int jobs = kDefaultJobs;
    };

    /// Empty when `config` can be played, else the reason.
    [[nodiscard]] String ValidateNetRowsConfig(const NetRowsConfig& config);

    struct NetRowsResult {
        int64_t hands = 0;
        int64_t rows = 0;
        /// The points of the written seats, summed over their hands.
        int64_t points = 0;
    };

    /// Takes the next bytes of the rows; an error text stops the run.
    using NetRowsSink = FunctionRef<String(Span<const uint8_t> bytes)>;

    /**
     * @brief Plays the seeds and gives the header and a row per decision of `player` with more than one listed action to `sink`, in the order
     *        of seed, seat and decision.
     *
     * The walls, the seeds of the seats and East are `PlayArenaHand`'s. The bytes do not depend on `jobs`.
     */
    [[nodiscard]] std::expected<NetRowsResult, String> WriteNetRows(const NetRowsConfig& config, NetRowsSink sink);

}  // namespace BECore::Mahjong::Arena
