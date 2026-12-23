#pragma once

#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/Arena/ArenaStats.h>

namespace BECore::Mahjong::Arena {

    /// One kind of line in one seat's score; the lines of a kind (a pung per set) are one holding.
    struct HeldLine {
        ScoreKind kind = ScoreKind::Win;
        int points = 0;
        int doubles = 0;
        /// The seat's score minus what the same reading comes to without the lines of this kind, under the same limit and rules, so 0
        /// where the limit swallows them. Another reading of the hand is not looked for. 0 for a limit hand, which nothing adds to.
        int addedScore = 0;
        /// The line is the seat's limit hand; `limitScore` is then its score.
        bool limitHand = false;
        int limitScore = 0;
    };

    /// The holdings of a score, each kind once, in the order of the breakdown. `limit` and `rules` are those it was scored with.
    [[nodiscard]] Vector<HeldLine> HeldLines(const ScoreBreakdown& breakdown, int limit, const RuleSet& rules);

    /// The sums of one kind over the seat-hands that held it.
    struct LineCounts {
        int64_t holdings = 0;
        int64_t points = 0;
        int64_t doubles = 0;
        int64_t addedScore = 0;
        /// A limit hand that was held: it has no added score, and `limitScore` sums its scores.
        bool limitHand = false;
        int64_t limitScore = 0;
    };

    /// One place per kind of score line.
    using ScoreLineCounts = Array<LineCounts, kScoreKindCount>;

    void AddHeldLine(ScoreLineCounts& counts, const HeldLine& line);

    /// The hand of one seed under one of the two rules.
    struct RuleHandRow {
        uint32_t seed = 0;
        bool drawn = true;
        /// The discards of the hand: its length.
        int discards = 0;
        /// The seats that declared the calling hand.
        int declared = 0;
        /// The winner's score; none for a drawn hand.
        Optional<int> winScore;
        bool selfDraw = false;
        /// What the seats that gained points gained together.
        int pointsMoved = 0;
        /// The change of each seat's points.
        SeatScores deltas{};
        /// The scores of the seats that did not win, in seat order; zeros for a drawn hand.
        Array<int, kOthersSeats> losingScores{};
        /// Whether the winner's breakdown has a line of the kind.
        Array<bool, kScoreKindCount> winnerKinds{};
    };

    /// What is compared between the two rules, one value per seed. `WinScore` and `LosingScore` (the mean of the seats that did not
    /// win) have no value for a drawn hand.
    CORE_ENUM(RuleMetric, uint8_t, DrawnPercent, Discards, DeclaredPercent, WinScore, PointsMoved, LosingScore)

    inline constexpr size_t kRuleMetricCount = EnumUtils<RuleMetric>::Count();

    /// One number under both rules, each over the seeds that have a value for it.
    struct RuleComparison {
        MeanInterval a;
        MeanInterval b;
        /// B - A. Paired: over the seeds with a value on both sides, so it need not be `b.mean - a.mean`. Unpaired: `b.mean - a.mean`
        /// with the half-width `sqrt(a.half^2 + b.half^2)` and an interval only when both sides have one; `n` is the smaller of the
        /// two. `n` 0: there is no difference.
        MeanInterval difference;
    };

    /// How the numbers of one rules spread; zeros without a sample. The median and the 90th percentile are nearest-rank.
    struct RuleSpread {
        double winScoreSd = 0.0;
        int winScoreMedian = 0;
        int winScoreP90 = 0;
        int winScoreMax = 0;
        /// Of a seat's change of points, over all seat-hands.
        double pointsSd = 0.0;
    };

    /// Everything about one of the two rules.
    struct RuleSideResult {
        MahjongSettings settings;
        /// One row per seed, in seed order.
        Vector<RuleHandRow> rows;
        int64_t won = 0;
        int64_t selfDraws = 0;
        /// The lines of the winners.
        ScoreLineCounts winners{};
        /// The lines of the seats that did not win a won hand, counted per seat-hand.
        ScoreLineCounts losers{};
        RuleSpread spread;
    };

    struct RuleEffectsResult {
        uint32_t first = 0;
        int count = 0;
        String player;
        /// Both rules take the same tiles, so the two hands of a seed share a wall and the differences are paired.
        bool paired = false;
        RuleSideResult a;
        RuleSideResult b;
        /// By `RuleMetric`.
        Array<RuleComparison, kRuleMetricCount> metrics{};
        /// By `ScoreKind`: the hands whose winner holds the kind, per 100 hands.
        Array<RuleComparison, kScoreKindCount> winnersHolding{};
    };

    /// The seeds `first .. first + count - 1`, one hand each under `settingsA` and one under `settingsB`, with `player` on all four
    /// seats (four equal seats make the four rotations of `RunArena` one game).
    struct RuleEffectsConfig {
        uint32_t first = kDefaultFirstSeed;
        int count = kDefaultSeedCount;
        ArenaPlayer player;
        MahjongSettings settingsA;
        MahjongSettings settingsB;
        int jobs = kDefaultJobs;
    };

    /// Whether one seed makes the same wall under both: `MakeWall` reads `flowers` for the tiles and `doraWall` for where the ring is
    /// cut. A setting that changes the tiles or the cut in another way has to be compared here too; `redFives` turns one five of each
    /// suit red and moves no tile.
    [[nodiscard]] bool SameTileSet(const MahjongSettings& a, const MahjongSettings& b) noexcept;

    /// Empty when `config` can be played, else the reason; the bounds are those of `ValidateArenaConfig`, for both settings.
    [[nodiscard]] String ValidateRuleEffectsConfig(const RuleEffectsConfig& config);

    /// The same result at any `jobs`. The error is that of the lowest seed that failed, or a bad config.
    [[nodiscard]] std::expected<RuleEffectsResult, String> RunRuleEffects(const RuleEffectsConfig& config);

}  // namespace BECore::Mahjong::Arena
