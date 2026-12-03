#pragma once

#include <BECore/Math/Vec2.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Table/TableEvents.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    /**
     * Which particle burst an event of the table gets, how strong and where. Pure: the effects themselves (colours, sizes, the count at
     * strength 1) are data of the scene. Strength is the one number that varies, and it scales the count of particles only.
     */
    CORE_ENUM(BurstKind, uint8_t, Win, DragonRed, DragonGreen, DragonWhite, Kong, Salute, Confetti)

    /// A dragon kong is more of the same colour than a dragon pung.
    inline constexpr float kDragonKongStrength = 1.75f;
    /// A win grows from this by `kWinStrengthRange` as its score nears the table's limit.
    inline constexpr float kLeastWinStrength = 1.0f;
    inline constexpr float kWinStrengthRange = 1.5f;
    /// A limit hand stands apart from every other.
    inline constexpr float kLimitBurstStrength = 4.0f;
    /// What happens to the seat whose tiles are on show is louder.
    inline constexpr float kViewerBurstFactor = 2.0f;

    struct TableBurst {
        BurstKind kind = BurstKind::Kong;
        float strength = 1.0f;

        bool operator==(const TableBurst&) const = default;
    };

    /// The burst of `event`; none for a chow and a pung of anything but dragons. `viewer` is `TableSession::Viewer()`: `kNoSeat` (a
    /// spectator, a covered screen) makes nobody's event louder. `winStrength` (`WinBurstStrength`) is read for a `Win` only.
    [[nodiscard]] Optional<TableBurst> BurstOf(const TableEvent& event, Seat viewer, float winStrength) noexcept;

    /// The strength of the burst of a won hand, from its settled score under the match's settings: it never falls as the score grows,
    /// and a limit hand (a limit row, a score at the limit, or all the fan the table counts) is above every other.
    [[nodiscard]] float WinBurstStrength(const ScoreBreakdown& winner, const MahjongSettings& settings);

    /// The particles of a burst whose effect has `baseCount` of them at strength 1.
    [[nodiscard]] int BurstCount(int baseCount, float strength) noexcept;

    /// The index of the last copy of `tile` among sorted `concealed` tiles, which is where a tile added last lies, equal tiles being
    /// sorted together. -1 when the tile is not there.
    [[nodiscard]] int LastCopyIndex(const Vector<Tile>& concealed, Tile tile) noexcept;

    /// Where the winning tile lies among the concealed tiles of the winner (`LastCopyIndex`). -1 for a hand that nobody won, and when
    /// the tile is not there (a room's result is data).
    [[nodiscard]] int WinningTileIndex(const HandModel& hand) noexcept;

    /// The rectangle `event` of `hand` happened at in `layout`: the set, or the winning tile (all of the winner's hand when it has no
    /// slot). Empty when the layout holds neither, and for `MatchWon`, which has no place on the table (`ConfettiPoints`).
    [[nodiscard]] Rect BurstPlace(const TableLayout& layout, const HandModel& hand, const TableEvent& event);

    inline constexpr size_t kSalutePointCount = 3;

    /// The points the salute of a won hand starts from, over the score table: spread over the width of a view of this size. No event maps to
    /// `BurstKind::Salute`: it follows the burst of a `Win`, as strong, when the score table opens.
    [[nodiscard]] Array<Vec2, kSalutePointCount> SalutePoints(float viewWidth, float viewHeight) noexcept;

    inline constexpr size_t kConfettiPointCount = 5;

    /// The points the confetti of a won match starts from: spread over the width in the upper part of a view of this size.
    [[nodiscard]] Array<Vec2, kConfettiPointCount> ConfettiPoints(float viewWidth, float viewHeight) noexcept;

}  // namespace BECore::Mahjong
