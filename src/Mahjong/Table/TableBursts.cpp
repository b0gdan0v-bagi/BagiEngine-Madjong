#include "TableBursts.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreTable.h>
#include <cmath>

namespace BECore::Mahjong {

    namespace {

        /// The height of the confetti's starting points, as a fraction of the view's.
        constexpr float kConfettiHeight = 0.2f;
        /// Likewise of the salute.
        constexpr float kSaluteHeight = 0.35f;

        /// `kCount` points at one height, each in the middle of its own stripe of the width.
        template <size_t kCount>
        Array<Vec2, kCount> PointsAcross(float viewWidth, float y) noexcept {
            Array<Vec2, kCount> points{};
            const float stripe = viewWidth / static_cast<float>(kCount);
            for (size_t i = 0; i < points.size(); ++i) {
                points[i] = Vec2{stripe * (static_cast<float>(i) + 0.5f), y};
            }
            return points;
        }

        BurstKind DragonBurst(Tile dragon) noexcept {
            if (dragon == Tile::FromDragon(0)) {
                return BurstKind::DragonRed;
            }
            return dragon == Tile::FromDragon(1) ? BurstKind::DragonWhite : BurstKind::DragonGreen;
        }

        bool IsLimitWin(const ScoreBreakdown& winner, const MahjongSettings& settings, int cap) {
            if (winner.limitHand || (cap > 0 && winner.score >= cap)) {
                return true;
            }
            if (ScoreUnitOf(settings.rules) != ScoreUnit::Fan) {
                return false;
            }
            const int capFan = CapFanOf(settings.rules, settings.limit);
            return capFan > 0 && FanOfScore(settings.rules, settings.limit, winner.score) >= capFan;
        }

        Optional<TableBurst> UnscaledBurstOf(const TableEvent& event, float winStrength) noexcept {
            switch (event.kind) {
                case TableEventKind::Chow:
                    break;
                case TableEventKind::Pung:
                    if (event.dragon.IsValid()) {
                        return TableBurst{DragonBurst(event.dragon), 1.0f};
                    }
                    break;
                case TableEventKind::Kong:
                    if (event.dragon.IsValid()) {
                        return TableBurst{DragonBurst(event.dragon), kDragonKongStrength};
                    }
                    return TableBurst{BurstKind::Kong, 1.0f};
                case TableEventKind::Win:
                    return TableBurst{BurstKind::Win, winStrength};
                case TableEventKind::MatchWon:
                    return TableBurst{BurstKind::Confetti, 1.0f};
            }
            return std::nullopt;
        }

    }  // namespace

    Optional<TableBurst> BurstOf(const TableEvent& event, Seat viewer, float winStrength) noexcept {
        Optional<TableBurst> burst = UnscaledBurstOf(event, winStrength);
        if (burst && IsSeat(event.seat) && event.seat == viewer) {
            burst->strength *= kViewerBurstFactor;
        }
        return burst;
    }

    float WinBurstStrength(const ScoreBreakdown& winner, const MahjongSettings& settings) {
        const int cap = LimitCap(settings.limit, settings.rules.rounding);
        if (IsLimitWin(winner, settings, cap)) {
            return kLimitBurstStrength;
        }
        const float ratio = cap > 0 ? eastl::clamp(static_cast<float>(winner.score) / static_cast<float>(cap), 0.0f, 1.0f) : 0.0f;
        return kLeastWinStrength + kWinStrengthRange * std::sqrt(ratio);
    }

    int BurstCount(int baseCount, float strength) noexcept {
        return eastl::max(0, static_cast<int>(std::lround(static_cast<float>(baseCount) * strength)));
    }

    int LastCopyIndex(const Vector<Tile>& concealed, Tile tile) noexcept {
        for (int i = static_cast<int>(concealed.size()) - 1; i >= 0; --i) {
            if (concealed[static_cast<size_t>(i)] == tile) {
                return i;
            }
        }
        return -1;
    }

    int WinningTileIndex(const HandModel& hand) noexcept {
        const Optional<HandResult>& result = hand.Result();
        if (!result || result->kind != ResultKind::Win || !IsSeat(result->winner)) {
            return -1;
        }
        return LastCopyIndex(hand.GetHand(result->winner).concealed, result->winningTile);
    }

    Rect BurstPlace(const TableLayout& layout, const HandModel& hand, const TableEvent& event) {
        if (event.kind == TableEventKind::MatchWon || !IsSeat(event.seat)) {
            return Rect();
        }
        if (event.kind != TableEventKind::Win) {
            return BoundsOfMeld(layout, event.seat, event.meld);
        }
        const int index = WinningTileIndex(hand);
        const auto found =
            eastl::find_if(layout.slots.begin(), layout.slots.end(), [&](const TileSlot& slot) { return slot.role == SlotRole::HandTile && slot.seat == event.seat && slot.index == index; });
        return found != layout.slots.end() ? found->rect : BoundsOf(layout, SlotRole::HandTile, event.seat);
    }

    Array<Vec2, kSalutePointCount> SalutePoints(float viewWidth, float viewHeight) noexcept {
        return PointsAcross<kSalutePointCount>(viewWidth, viewHeight * kSaluteHeight);
    }

    Array<Vec2, kConfettiPointCount> ConfettiPoints(float viewWidth, float viewHeight) noexcept {
        return PointsAcross<kConfettiPointCount>(viewWidth, viewHeight * kConfettiHeight);
    }

}  // namespace BECore::Mahjong
