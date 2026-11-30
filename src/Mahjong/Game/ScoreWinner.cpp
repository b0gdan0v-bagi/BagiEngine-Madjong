#include "ScoreWinner.h"

#include <Mahjong/Game/HandShape.h>

namespace BECore::Mahjong {

    namespace {

        bool HoldsTerminalOrHonour(const ReadingSet& set) noexcept {
            if (set.kind != MeldKind::Chow) {
                return set.first.IsTerminal() || set.first.IsHonour();
            }
            return set.first.Rank() == 1 || set.first.Rank() == kLastChowStartRank;
        }

        int SumPoints(const ScoreBreakdown& breakdown) noexcept {
            int points = 0;
            for (const ScoreLine& line : breakdown.lines) {
                points += line.points;
            }
            return points;
        }

        // ----- the shape doubles; each reads a reading of four sets and a pair -----

        void AddOnlyPungs(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            if (CountSets(reading, IsGroupSet) == kSetsInHand) {
                AddLine(breakdown, ScoreKind::OnlyPungs, Tile{}, 0, rules.doubles.onlyPungs);
            }
        }

        /// Nothing scores but the win itself: no wall tile, no only winning tile, no flower, no pung, kong or scoring pair.
        void AddNoPoints(const RuleSet& rules, ScoreBreakdown& breakdown) {
            if (SumPoints(breakdown) == rules.points.win) {
                AddLine(breakdown, ScoreKind::NoPoints, Tile{}, 0, rules.doubles.noPoints);
            }
        }

        void AddLittleFourWinds(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            if (CountSets(reading, IsWindGroup) == kLittleFourWindsSets && reading.pair.IsWind()) {
                AddLine(breakdown, ScoreKind::LittleFourWinds, reading.pair, 0, rules.doubles.littleFourWinds);
            }
        }

        void AddLittleThreeDragons(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            if (CountSets(reading, IsDragonGroup) == kLittleThreeDragonsSets && reading.pair.IsDragon()) {
                AddLine(breakdown, ScoreKind::LittleThreeDragons, reading.pair, 0, rules.doubles.littleThreeDragons);
            }
        }

        /// Every set and the pair holds a terminal or an honour (a chow `1 2 3` or `7 8 9` does).
        void AddTerminalsOrHonoursEverywhere(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            const bool setsOk = CountSets(reading, HoldsTerminalOrHonour) == kSetsInHand;
            if (setsOk && (reading.pair.IsTerminal() || reading.pair.IsHonour())) {
                AddLine(breakdown, ScoreKind::TerminalsOrHonoursEverywhere, Tile{}, 0, rules.doubles.terminalsOrHonoursEverywhere);
            }
        }

        /// No open set. A set completed by a winning discard or a robbed kong is open, which the reading says.
        void AddFullyConcealed(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            const bool open = eastl::any_of(reading.sets.begin(), reading.sets.end(), [](const ReadingSet& set) { return !set.concealed; });
            if (!open) {
                AddLine(breakdown, ScoreKind::FullyConcealed, Tile{}, 0, rules.doubles.fullyConcealed);
            }
        }

        void AddSeveralKongs(const Reading& reading, const RuleSet& rules, ScoreBreakdown& breakdown) {
            const int kongs = CountSets(reading, IsKong);
            if (kongs >= rules.severalKongsCount && kongs < kSetsInHand) {
                AddLine(breakdown, ScoreKind::SeveralKongs, Tile{}, 0, rules.doubles.severalKongs);
            }
        }

        // ----- the doubles that do not read the shape -----

        void AddHandCircumstances(const ScoreInput& input, ScoreBreakdown& breakdown) {
            const ScoreDoubles& doubles = input.rules.doubles;
            if (input.result.loose) {
                AddLine(breakdown, ScoreKind::LooseTile, input.result.winningTile, 0, doubles.looseTile);
            }
            if (input.result.lastLiveTile) {
                AddLine(breakdown, ScoreKind::LastTile, input.result.winningTile, 0, doubles.lastTile);
            }
            if (input.result.source == WinSource::RobbedKong) {
                AddLine(breakdown, ScoreKind::RobbedKong, input.result.winningTile, 0, doubles.robbedKong);
            }
            if (input.visibleWinningTileCopies >= input.rules.obviousCopies) {
                AddLine(breakdown, ScoreKind::ObviouslyLast, input.result.winningTile, 0, doubles.obviouslyLast);
            }
            if (input.hand.callingDeclared && input.hand.callingAtDiscardCount == 0) {
                AddLine(breakdown, ScoreKind::CallingFirstHand, Tile{}, 0, doubles.callingFirstHand);
            }
        }

    }  // namespace

    bool WaitsOnlyForTheWinningTile(const ScoreInput& input) {
        PlayerHand before = input.hand;
        const Tile winning = input.result.winningTile;
        if (!winning.IsValid() || !before.RemoveConcealed(winning)) {
            return false;
        }
        const Vector<Tile> waits = WinningTiles(before);
        return waits.size() == 1 && waits[0] == winning;
    }

    void AddWinnerPoints(const ScoreInput& input, bool onlyWinning, ScoreBreakdown& breakdown) {
        const ScorePoints& points = input.rules.points;
        AddLine(breakdown, ScoreKind::Win, Tile{}, points.win, 0);
        if (input.result.source == WinSource::SelfDraw) {
            AddLine(breakdown, ScoreKind::WinTileFromWall, input.result.winningTile, points.winTileFromWall, 0);
        }
        if (onlyWinning) {
            AddLine(breakdown, ScoreKind::OnlyWinningTile, input.result.winningTile, points.onlyWinningTile, 0);
        }
    }

    void AddWinnerDoubles(const Reading& reading, const ScoreInput& input, ScoreBreakdown& breakdown) {
        if (IsCompleteReading(reading)) {
            AddOnlyPungs(reading, input.rules, breakdown);
            AddNoPoints(input.rules, breakdown);
            AddLittleFourWinds(reading, input.rules, breakdown);
            AddLittleThreeDragons(reading, input.rules, breakdown);
            AddTerminalsOrHonoursEverywhere(reading, input.rules, breakdown);
            AddFullyConcealed(reading, input.rules, breakdown);
            AddSeveralKongs(reading, input.rules, breakdown);
        }
        AddHandCircumstances(input, breakdown);
    }

}  // namespace BECore::Mahjong
