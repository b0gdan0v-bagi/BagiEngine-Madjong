#pragma once

#include <Mahjong/Arena/ArenaPlanClasses.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>

namespace BECore::Mahjong::Arena {

    using Tools::MeanInterval;

    /*
     * The study of the whole-hand plans (`docs/bot-search.md`, "Whole-hand plans: the study"): the focus players play the same
     * seeds on every seat, and their paired differences against the first one are read per class of the seat's hand. One hand is
     * a (seed, focus seat).
     */

    /// The baseline and a player to compare with it.
    inline constexpr size_t kMinPlanStudyPlayers = 2;

    struct PlanStudyConfig {
        /// The seeds, the focus players (the first is the baseline), the others, the rules and the threads, as in the arena. The
        /// threads play whole seeds only, and `timing` is not read.
        ArenaConfig arena;
        /// The classification point: 0 reads the dealt hand, else the focus seat's hand right after its discard of that number.
        int classesAt = 0;
    };

    /// A focus player minus the baseline over the hands of a class.
    struct PlanDifference {
        /// Points a hand.
        MeanInterval points;
        /// Wins, in percent of the hands.
        MeanInterval wins;
    };

    /// The hands of one class.
    struct PlanStudyRow {
        int64_t hands = 0;
        /// The seeds with a hand in the class.
        int seeds = 0;
        int64_t baselineWins = 0;
        int64_t baselinePoints = 0;
        /// One per focus player after the first, in their order.
        Vector<PlanDifference> differences;

        /// Too little to judge: shown, marked, never significant (`kFewRows`, `kFewSeeds`).
        [[nodiscard]] bool IsFew() const noexcept;
    };

    struct PlanStudyResult {
        PlanStudyConfig config;
        /// Every hand that reached the classification point.
        PlanStudyRow all;
        /// One list per table of `PlanClassTables()`, one row per class of it.
        Vector<Vector<PlanStudyRow>> tables;
        /// The hands that ended before the classification point: in no row.
        int64_t unreached = 0;
    };

    /// One seed's part of a class: its hands in it and the sum of their values.
    struct SeedShare {
        int hands = 0;
        double sum = 0.0;
    };

    /**
     * @brief The mean per hand over the seeds and its interval, clustered by seed (the rotations of a seed share a wall).
     *
     * Over the seeds with `hands > 0`, `R = sum(sum_s) / sum(hands_s)` is the mean, and the interval is `MeanCi` over
     * `R + (sum_s - R * hands_s) / mean(hands)`, one value per seed; `n` counts those seeds. With the same number of hands in
     * every seed it is the interval of the per-seed means.
     */
    [[nodiscard]] MeanInterval ClusteredMean(const Vector<SeedShare>& seeds);

    /**
     * @brief Empty when `config` can be played, else the reason.
     *
     * The bounds of `ValidateArenaConfig`; at least `kMinPlanStudyPlayers` focus players, none random or an oracle; `classesAt`
     * within 0..`kPlanFromDiscardMax`. Above 0 the class has to be the same for every player and read before a plan chooses: each
     * focus profile equals the first apart from `handPlan`, `planFromDiscard` and `planByHand`, and one with a plan starts it at `classesAt` or
     * later; none has a plan search (`planSearchWorlds`), which chooses from the first decision on.
     */
    [[nodiscard]] String ValidatePlanStudyConfig(const PlanStudyConfig& config);

    /**
     * @brief Plays the seeds for every focus player on every seat and reads the differences per class.
     *
     * The same config gives the same result at any `jobs`. An invalid config, a refused action of the model, and focus players who
     * disagree on a seat's hand at the classification point are an error text; that of a played seed names the lowest seed that
     * failed.
     */
    [[nodiscard]] std::expected<PlanStudyResult, String> RunPlanStudy(const PlanStudyConfig& config);

}  // namespace BECore::Mahjong::Arena
