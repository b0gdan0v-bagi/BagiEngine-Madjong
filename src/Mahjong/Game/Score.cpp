#include "Score.h"

#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreLimit.h>
#include <Mahjong/Game/ScoreReading.h>
#include <Mahjong/Game/ScoreWinner.h>

namespace BECore::Mahjong {

    namespace {

        /// 0..3, the number of the wind that a bonus tile matches.
        int BonusNumber(Tile bonus) noexcept {
            static_assert(kFlowerCount == kSeasonCount && kFlowerCount == kWindCount, "a bonus tile is numbered like a wind");
            return bonus.Id() < kFirstSeasonId ? bonus.Id() - kFirstFlowerId : bonus.Id() - kFirstSeasonId;
        }

        // ----- points -----

        int SetPoints(const ReadingSet& set, const ScorePoints& rules) noexcept {
            int points = rules.openSimplePung;
            points *= set.first.IsSimple() ? 1 : rules.honourFactor;
            points *= set.concealed ? rules.concealedFactor : 1;
            points *= set.kind == MeldKind::Kong ? rules.kongFactor : 1;
            return points;
        }

        void AddSetPoints(const Reading& reading, const ScoreInput& input, ScoreBreakdown& breakdown) {
            for (const ReadingSet& set : reading.sets) {
                if (set.kind != MeldKind::Chow) {
                    AddLine(breakdown, set.kind == MeldKind::Kong ? ScoreKind::Kong : ScoreKind::Pung, set.first, SetPoints(set, input.rules.points), 0);
                }
            }
        }

        void AddPairPoints(const Reading& reading, const ScoreInput& input, ScoreBreakdown& breakdown) {
            AddLine(breakdown, ScoreKind::Pair, reading.pair, PairPoints(reading.pair, input.seatWind, input.roundWind, input.rules.points.pair), 0);
        }

        void AddBonusPoints(const ScoreInput& input, ScoreBreakdown& breakdown) {
            for (const Tile bonus : input.hand.bonus) {
                AddLine(breakdown, ScoreKind::Bonus, bonus, input.rules.points.bonus, 0);
            }
        }

        // ----- doubles for everyone -----

        /// A line per set and per reason (a set of the East wind of an East seat in the East round has two).
        void AddSetDoubles(const Reading& reading, const ScoreInput& input, ScoreBreakdown& breakdown) {
            for (const ReadingSet& set : reading.sets) {
                if (set.kind == MeldKind::Chow) {
                    continue;
                }
                if (set.first.IsDragon()) {
                    AddLine(breakdown, ScoreKind::DragonSet, set.first, 0, input.rules.doubles.dragonSet);
                }
                if (set.first == WindTile(input.seatWind)) {
                    AddLine(breakdown, ScoreKind::OwnWindSet, set.first, 0, input.rules.doubles.ownWindSet);
                }
                if (set.first == WindTile(input.roundWind)) {
                    AddLine(breakdown, ScoreKind::RoundWindSet, set.first, 0, input.rules.doubles.roundWindSet);
                }
            }
        }

        /// Read on every tile the seat holds, the melds' too.
        void AddOneSuitDoubles(const ScoreInput& input, ScoreBreakdown& breakdown) {
            const SuitSummary suits = SummariseSuits(input.hand);
            if (!suits.IsOneSuit()) {
                return;
            }
            if (suits.honours) {
                AddLine(breakdown, ScoreKind::OneSuitWithHonours, Tile{}, 0, input.rules.doubles.oneSuitWithHonours);
            } else {
                AddLine(breakdown, ScoreKind::OneSuitNoHonours, Tile{}, 0, input.rules.doubles.oneSuitNoHonours);
            }
        }

        /// A line per tile and per reason.
        void AddBonusDoubles(const ScoreInput& input, ScoreBreakdown& breakdown) {
            for (const Tile bonus : input.hand.bonus) {
                if (BonusNumber(bonus) == static_cast<int>(input.seatWind)) {
                    AddLine(breakdown, ScoreKind::OwnBonus, bonus, 0, input.rules.doubles.ownBonus);
                }
                if (BonusNumber(bonus) == static_cast<int>(input.roundWind)) {
                    AddLine(breakdown, ScoreKind::RoundBonus, bonus, 0, input.rules.doubles.roundBonus);
                }
            }
        }

        // ----- totals -----

        /// 64-bit inside, cut off at the largest `int`.
        int ShiftSaturating(int points, int doubles) noexcept {
            constexpr int64_t kMax = std::numeric_limits<int>::max();
            int64_t value = points;
            for (int step = 0; step < doubles && value < kMax; ++step) {
                value *= 2;
            }
            return static_cast<int>(value < kMax ? value : kMax);
        }

        void Total(const ScoreInput& input, ScoreBreakdown& breakdown) {
            for (const ScoreLine& line : breakdown.lines) {
                breakdown.points += line.points;
                breakdown.doubles += line.doubles;
            }
            const ScoreTotals totals = TotalsOf(breakdown.points, breakdown.doubles, input.limit, input.rules.rounding);
            breakdown.raw = totals.raw;
            breakdown.score = totals.score;
        }

        /// `onlyWinningTile` is read from the hand, not from the reading, so `ScoreSeat` finds it once.
        ScoreBreakdown ScoreReading(const ScoreInput& input, const Reading& reading, bool onlyWinningTile) {
            ScoreBreakdown breakdown;
            breakdown.won = input.won;
            if (input.won) {
                AddWinnerPoints(input, onlyWinningTile, breakdown);
            }
            AddSetPoints(reading, input, breakdown);
            AddPairPoints(reading, input, breakdown);
            AddBonusPoints(input, breakdown);
            AddSetDoubles(reading, input, breakdown);
            AddOneSuitDoubles(input, breakdown);
            AddBonusDoubles(input, breakdown);
            if (input.won) {
                AddWinnerDoubles(reading, input, breakdown);
            }
            Total(input, breakdown);
            return breakdown;
        }

        /// The score of a limit hand: its one line and the limit, nothing else is read from the hand.
        ScoreBreakdown LimitHandBreakdown(const ScoreInput& input, ScoreKind limitHand) {
            ScoreBreakdown breakdown;
            breakdown.won = true;
            // Not through `AddLine`: this line carries neither points nor doubles.
            breakdown.lines.push_back({limitHand, Tile{}, 0, 0});
            breakdown.limitHand = limitHand;
            breakdown.raw = LimitCap(input.limit, input.rules.rounding);
            breakdown.score = breakdown.raw;
            return breakdown;
        }

    }  // namespace

    ScoreTotals TotalsOf(int points, int doubles, int limit, int rounding) noexcept {
        ScoreTotals totals;
        totals.raw = ShiftSaturating(points, doubles);
        const int cap = LimitCap(limit, rounding);
        totals.score = RoundUpTo(totals.raw < cap ? totals.raw : cap, rounding);
        return totals;
    }

    ScoreBreakdown ScoreSeat(const ScoreInput& input) {
        const Vector<Reading> readings = BuildReadings(input);
        if (const Optional<ScoreKind> limitHand = FindLimitHand(readings, input)) {
            return LimitHandBreakdown(input, *limitHand);
        }
        ScoreBreakdown best;
        bool first = true;
        const bool onlyWinningTile = input.won && WaitsOnlyForTheWinningTile(input);
        for (const Reading& reading : readings) {
            ScoreBreakdown breakdown = ScoreReading(input, reading, onlyWinningTile);
            if (first || breakdown.raw > best.raw) {
                best = eastl::move(breakdown);
                first = false;
            }
        }
        return best;
    }

}  // namespace BECore::Mahjong
