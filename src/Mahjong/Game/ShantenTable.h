#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// The groups of kinds no set and no partial set reaches across: the three suits, then the honours.
    inline constexpr int kShantenGroupCount = kSuitCount + 1;
    inline constexpr int kHonourGroup = kSuitCount;
    inline constexpr int kHonourKindCount = kKindCount - kSuitTileCount;
    static_assert(kHonourKindCount <= kRanksPerSuit, "the group of a kind is its id divided by the size of a suit");

    [[nodiscard]] constexpr int GroupOfKind(uint8_t id) noexcept {
        return id / kRanksPerSuit;
    }

    /// The place of a kind in its group, from 0.
    [[nodiscard]] constexpr int PlaceInGroup(uint8_t id) noexcept {
        return id % kRanksPerSuit;
    }

    [[nodiscard]] constexpr int KindsInGroup(int group) noexcept {
        return group == kHonourGroup ? kHonourKindCount : kRanksPerSuit;
    }

    /// A group's index is its counts read as a number with one digit per place, so a count has to be at most `kCopiesPerTile`.
    inline constexpr uint32_t kShantenIndexBase = kCopiesPerTile + 1;

    [[nodiscard]] constexpr Array<uint32_t, kRanksPerSuit + 1> ShantenIndexPowers() noexcept {
        Array<uint32_t, kRanksPerSuit + 1> powers{};
        uint32_t power = 1;
        for (uint32_t& slot : powers) {
            slot = power;
            power *= kShantenIndexBase;
        }
        return powers;
    }

    /// What one tile at a place adds to the index of its group; the entry after the last place of a group is its number of indices.
    inline constexpr Array<uint32_t, kRanksPerSuit + 1> kShantenIndexWeights = ShantenIndexPowers();

    /**
     * @brief The tables `Shanten` answers from.
     *
     * The profile of a group is everything its tiles offer a hand: for the pair taken from it or not, and for each least number of
     * sets, the most blocks (sets and partial sets, no more than a hand has room for) of a reading of the group, or none. The
     * profiles of two groups combine into the profile of both, and the number of a hand follows from the profile of all four. The
     * tables hold the id of the profile of every group with at most `kCopiesPerTile` of a kind, the id of every combination of two
     * ids and the number of each id.
     *
     * The constructor builds everything, with no heap allocation, and nothing is written after it, so any thread may read. An object
     * takes megabytes: it belongs in static storage or on the heap, never on a stack.
     */
    class ShantenTables {
    public:
        using ProfileId = uint8_t;

        ShantenTables();
        ShantenTables(const ShantenTables&) = delete;
        ShantenTables& operator=(const ShantenTables&) = delete;

        /// The shared object, built in static storage by the first call (of any thread).
        [[nodiscard]] static const ShantenTables& Get();

        /// `index` has to be below `kShantenIndexWeights[KindsInGroup(group)]`.
        [[nodiscard]] ProfileId IdOf(int group, uint32_t index) const noexcept {
            return group == kHonourGroup ? _honours[index] : _suits[index];
        }

        /// The id of two profiles held together (of different groups, or of groups already combined).
        [[nodiscard]] ProfileId Combine(ProfileId first, ProfileId second) const noexcept {
            return _combined[first][second];
        }

        /// The number of `Shanten` for a hand whose four groups combine to `id`, with `needed` sets (0..`kSetsInHand`).
        [[nodiscard]] int Number(ProfileId id, int needed) const noexcept {
            return _numbers[id][needed];
        }

        /// The number for any counts, also with a kind held more than `kCopiesPerTile` times, which no index holds: much slower than a
        /// lookup.
        [[nodiscard]] int NumberOfOverFull(const TileCounts& counts, int needed) const;

        /// The ids in use.
        [[nodiscard]] int ProfileCount() const noexcept {
            return _profileCount;
        }

    private:
        /// A profile in bits; the layout is `ShantenTable.cpp`'s.
        using Profile = uint64_t;
        using GroupCounts = Array<uint8_t, kRanksPerSuit>;

        static constexpr int kProfileCapacity = 1 << (8 * sizeof(ProfileId));
        static constexpr int kInternSlotBits = 10;
        /// The hash table of the build, from a profile to its id plus one (0: free).
        using InternSlots = Array<uint16_t, 1 << kInternSlotBits>;
        static_assert((1 << kInternSlotBits) > kProfileCapacity, "a free slot always ends a probe");

        [[nodiscard]] ProfileId Intern(Profile profile, InternSlots& slots);
        void BuildGroup(int group, Span<ProfileId> ids, InternSlots& slots);
        /// The profile of a group with any counts. `firstOption` skips the readings of the lowest over-full place already tried.
        [[nodiscard]] Profile ProfileOfHeld(int group, GroupCounts& held, int firstOption) const;

        Array<ProfileId, kShantenIndexWeights[kRanksPerSuit]> _suits{};
        Array<ProfileId, kShantenIndexWeights[kHonourKindCount]> _honours{};
        Array<Array<ProfileId, kProfileCapacity>, kProfileCapacity> _combined{};
        Array<Array<int8_t, kSetsInHand + 1>, kProfileCapacity> _numbers{};
        Array<Profile, kProfileCapacity> _profiles{};
        int _profileCount = 0;
    };

}  // namespace BECore::Mahjong
