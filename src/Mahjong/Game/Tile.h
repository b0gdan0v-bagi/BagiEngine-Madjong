#pragma once

#include <EASTL/array.h>

namespace BECore::Mahjong {

    /// Tile ids: 0..8 dots 1..9, 9..17 bamboo 1..9, 18..26 characters 1..9, 27..30 winds East South West North,
    /// 31..33 dragons Red White Green, 34..37 flowers 1..4, 38..41 seasons 1..4.
    inline constexpr uint8_t kSuitCount = 3;
    inline constexpr uint8_t kRanksPerSuit = 9;
    inline constexpr uint8_t kSuitTileCount = kSuitCount * kRanksPerSuit;
    inline constexpr uint8_t kWindCount = 4;
    inline constexpr uint8_t kDragonCount = 3;
    inline constexpr uint8_t kFlowerCount = 4;
    inline constexpr uint8_t kSeasonCount = 4;

    inline constexpr uint8_t kFirstWindId = kSuitTileCount;
    inline constexpr uint8_t kFirstDragonId = kFirstWindId + kWindCount;
    inline constexpr uint8_t kFirstFlowerId = kFirstDragonId + kDragonCount;
    inline constexpr uint8_t kFirstSeasonId = kFirstFlowerId + kFlowerCount;

    /// Playable kinds (dots, bamboo, characters, winds, dragons): the size of a counting array.
    inline constexpr uint8_t kKindCount = kFirstFlowerId;
    /// Flowers and seasons: laid open when drawn, never part of a hand.
    inline constexpr uint8_t kBonusCount = kFlowerCount + kSeasonCount;
    inline constexpr uint8_t kTileIdCount = kKindCount + kBonusCount;
    /// Copies of each playable kind in the set (a bonus tile has one).
    inline constexpr uint8_t kCopiesPerTile = 4;

    /// counts[tile.Id()] is how many copies of the kind are held.
    using TileCounts = Array<uint8_t, kKindCount>;

    /// `None` for honours and bonus tiles.
    CORE_ENUM(TileSuit, uint8_t, None, Dots, Bamboo, Characters)

    /// The place of a suit in an array of `kSuitCount` (dots first); `suit` is not `None`.
    [[nodiscard]] constexpr size_t SuitIndex(TileSuit suit) noexcept {
        return static_cast<size_t>(suit) - 1;
    }

    /**
     * @brief One tile, a value type: its kind (the id, layout above) and whether it is the red five of its suit.
     *
     * A default constructed tile is invalid (every predicate is false); it stands for "no tile". `==` and `<` compare the **face**
     * (the kind, then red, so a red five orders right after the plain copies of its kind: the order a hand is kept sorted in).
     * A rule that means "the same kind" asks `SameKind`; an array of counts is indexed by `Id()`.
     */
    class Tile {
    public:
        static constexpr uint8_t kInvalidId = 0xFF;
        /// The rank of the suit tile that has a red face.
        static constexpr int kRedRank = 5;

        constexpr Tile() noexcept = default;
        explicit constexpr Tile(uint8_t id) noexcept : _id(id < kTileIdCount ? id : kInvalidId) {}

        /// A suit tile; rank is 1..9. An invalid suit or rank gives an invalid tile.
        [[nodiscard]] static constexpr Tile Suited(TileSuit suit, int rank) noexcept {
            if (suit == TileSuit::None || suit > TileSuit::Characters || rank < 1 || rank > kRanksPerSuit) {
                return Tile{};
            }
            return Tile{static_cast<uint8_t>(static_cast<int>(SuitIndex(suit)) * kRanksPerSuit + rank - 1)};
        }

        /// The red five of a suit; an invalid suit gives an invalid tile.
        [[nodiscard]] static constexpr Tile RedFive(TileSuit suit) noexcept {
            Tile tile = Suited(suit, kRedRank);
            tile._red = tile.IsValid();
            return tile;
        }

        /// By index inside the group (winds in the order of `Wind`); an index out of range gives an invalid tile.
        [[nodiscard]] static constexpr Tile FromWind(int index) noexcept {
            return index >= 0 && index < kWindCount ? Tile{static_cast<uint8_t>(kFirstWindId + index)} : Tile{};
        }
        [[nodiscard]] static constexpr Tile FromDragon(int index) noexcept {
            return index >= 0 && index < kDragonCount ? Tile{static_cast<uint8_t>(kFirstDragonId + index)} : Tile{};
        }
        [[nodiscard]] static constexpr Tile FromFlower(int index) noexcept {
            return index >= 0 && index < kFlowerCount ? Tile{static_cast<uint8_t>(kFirstFlowerId + index)} : Tile{};
        }
        [[nodiscard]] static constexpr Tile FromSeason(int index) noexcept {
            return index >= 0 && index < kSeasonCount ? Tile{static_cast<uint8_t>(kFirstSeasonId + index)} : Tile{};
        }

        [[nodiscard]] constexpr uint8_t Id() const noexcept {
            return _id;
        }
        [[nodiscard]] constexpr bool IsValid() const noexcept {
            return _id < kTileIdCount;
        }
        [[nodiscard]] constexpr bool IsRed() const noexcept {
            return _red;
        }
        /// The plain tile of the same kind.
        [[nodiscard]] constexpr Tile Plain() const noexcept {
            return Tile{_id};
        }

        [[nodiscard]] constexpr bool IsSuit() const noexcept {
            return _id < kSuitTileCount;
        }
        [[nodiscard]] constexpr bool IsHonour() const noexcept {
            return _id >= kFirstWindId && _id < kFirstFlowerId;
        }
        [[nodiscard]] constexpr bool IsWind() const noexcept {
            return _id >= kFirstWindId && _id < kFirstDragonId;
        }
        [[nodiscard]] constexpr bool IsDragon() const noexcept {
            return _id >= kFirstDragonId && _id < kFirstFlowerId;
        }
        [[nodiscard]] constexpr bool IsBonus() const noexcept {
            return _id >= kFirstFlowerId && _id < kTileIdCount;
        }
        [[nodiscard]] constexpr bool IsPlayable() const noexcept {
            return _id < kKindCount;
        }
        [[nodiscard]] constexpr bool IsTerminal() const noexcept {
            return IsSuit() && (Rank() == 1 || Rank() == kRanksPerSuit);
        }
        [[nodiscard]] constexpr bool IsSimple() const noexcept {
            return IsSuit() && !IsTerminal();
        }
        /// Bamboo 2, 3, 4, 6, 8 and the green dragon.
        [[nodiscard]] constexpr bool IsGreen() const noexcept {
            if (IsDragon()) {
                return _id == FromDragon(kGreenDragonIndex)._id;
            }
            if (Suit() != TileSuit::Bamboo) {
                return false;
            }
            const int rank = Rank();
            for (const int greenRank : kGreenBambooRanks) {
                if (rank == greenRank) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] constexpr TileSuit Suit() const noexcept {
            return IsSuit() ? static_cast<TileSuit>(_id / kRanksPerSuit + 1) : TileSuit::None;
        }
        /// 1..9 for a suit tile, 0 for any other.
        [[nodiscard]] constexpr int Rank() const noexcept {
            return IsSuit() ? _id % kRanksPerSuit + 1 : 0;
        }

        constexpr bool operator==(const Tile&) const noexcept = default;
        constexpr bool operator<(const Tile& other) const noexcept {
            return _id != other._id ? _id < other._id : _red < other._red;
        }

    private:
        static constexpr int kGreenDragonIndex = 2;
        /// The bamboo ranks printed in green only.
        static constexpr Array<int, 5> kGreenBambooRanks = {2, 3, 4, 6, 8};

        uint8_t _id = kInvalidId;
        bool _red = false;
    };

    /// Whether two tiles are one kind, a red five and a plain one included (two invalid tiles are).
    [[nodiscard]] constexpr bool SameKind(Tile first, Tile second) noexcept {
        return first.Id() == second.Id();
    }

    /// The notation of a tile: 1p..9p dots, 1s..9s bamboo, 1m..9m characters, Ew Sw Ww Nw winds, Rd Wd Gd dragons,
    /// F1..F4 flowers, T1..T4 seasons, 0p 0s 0m the red fives. "??" for an invalid tile.
    [[nodiscard]] StringView ToString(Tile tile) noexcept;

    /// Reads one tile in the notation above (case sensitive); nullopt for anything else.
    [[nodiscard]] Optional<Tile> TryParse(StringView text) noexcept;

    /// Reads tiles separated by spaces ("1p 2p 3p"); an empty text gives an empty list, a bad token or a doubled space gives nullopt.
    [[nodiscard]] Optional<Vector<Tile>> ParseTiles(StringView text);

}  // namespace BECore::Mahjong
