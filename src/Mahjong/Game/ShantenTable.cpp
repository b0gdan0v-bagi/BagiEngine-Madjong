#include "ShantenTable.h"

#include <bit>

namespace BECore::Mahjong {

    namespace {

        using Profile = uint64_t;
        using GroupCounts = Array<uint8_t, kRanksPerSuit>;

        // A profile is a row of fields without the pair and a row with it, a field per least number of sets. A field holds the most
        // blocks of such a reading as that many plus one set low bits, and is empty when there is none: the better of two profiles
        // is their bitwise or, and equal profiles are equal bits.
        constexpr int kRows = 2;
        constexpr int kColumns = kSetsInHand + 1;
        constexpr int kFieldBits = kSetsInHand + 1;
        constexpr int kRowBits = kColumns * kFieldBits;
        static_assert(kRows * kRowBits < 8 * static_cast<int>(sizeof(Profile)));

        constexpr Profile kFieldMask = (Profile{1} << kFieldBits) - 1;
        constexpr Profile kRowMask = (Profile{1} << kRowBits) - 1;
        constexpr Profile kAllFields = (Profile{1} << (kRows * kRowBits)) - 1;
        /// The fields of "at least no set", one in each row.
        constexpr Profile kFirstColumn = kFieldMask | (kFieldMask << kRowBits);

        constexpr Profile LowestBitOfEachField() noexcept {
            Profile bits = 0;
            for (int field = 0; field < kRows * kColumns; ++field) {
                bits |= Profile{1} << (field * kFieldBits);
            }
            return bits;
        }

        constexpr Profile kFieldLowBits = LowestBitOfEachField();
        /// The profile of no tiles: the one reading has no pair, no set and no block.
        constexpr Profile kEmptyProfile = 1;

        constexpr int ShiftOf(int pair, int sets) noexcept {
            return pair * kRowBits + sets * kFieldBits;
        }

        /// The blocks a field says, -1 for an empty one.
        constexpr int BlocksOf(Profile profile, int pair, int sets) noexcept {
            return std::popcount((profile >> ShiftOf(pair, sets)) & kFieldMask) - 1;
        }

        /// Every reading with one block more, as far as the cap.
        constexpr Profile WithOneMoreBlock(Profile profile) noexcept {
            return (((profile << 1) & ~kFieldLowBits) | (profile & kFieldLowBits)) & kAllFields;
        }

        /// What a piece of a reading counts as.
        CORE_ENUM(PieceUse, uint8_t, Nothing, Set, Pair, Partial)

        constexpr Profile WithPiece(PieceUse use, Profile rest) noexcept {
            if (use == PieceUse::Set) {
                // "At least s sets" is now what "at least s - 1" was; "at least none" stays.
                const Profile moved = ((rest << kFieldBits) & ~kFirstColumn & kAllFields) | (rest & kFirstColumn);
                return WithOneMoreBlock(moved);
            }
            if (use == PieceUse::Partial) {
                return WithOneMoreBlock(rest);
            }
            if (use == PieceUse::Pair) {
                // Only a reading with no pair yet can take it.
                return (rest & kRowMask) << kRowBits;
            }
            return rest;
        }

        /// The options of two sets of tiles held together: the pair from one of them at most, sets and blocks added up.
        Profile CombineProfiles(Profile first, Profile second) noexcept {
            Profile both = 0;
            for (int firstPair = 0; firstPair < kRows; ++firstPair) {
                for (int secondPair = 0; firstPair + secondPair < kRows; ++secondPair) {
                    for (int firstSets = 0; firstSets < kColumns; ++firstSets) {
                        const int firstBlocks = BlocksOf(first, firstPair, firstSets);
                        for (int secondSets = 0; firstBlocks >= 0 && secondSets < kColumns; ++secondSets) {
                            const int secondBlocks = BlocksOf(second, secondPair, secondSets);
                            if (secondBlocks < 0) {
                                continue;
                            }
                            const int blocks = eastl::min(firstBlocks + secondBlocks, kSetsInHand);
                            const int sets = eastl::min(firstSets + secondSets, kSetsInHand);
                            both |= ((Profile{1} << (blocks + 1)) - 1) << ShiftOf(firstPair + secondPair, sets);
                        }
                    }
                }
            }
            return both;
        }

        /// The least `2 * needed - sets - min(blocks, needed) - pair` over the readings of `profile`.
        int NumberOf(Profile profile, int needed) noexcept {
            int best = 2 * needed;
            for (int pair = 0; pair < kRows; ++pair) {
                for (int sets = 0; sets <= needed; ++sets) {
                    const int blocks = BlocksOf(profile, pair, sets);
                    if (blocks >= 0) {
                        best = eastl::min(best, 2 * needed - sets - eastl::min(blocks, needed) - pair);
                    }
                }
            }
            return best;
        }

        /// A way to read one or more tiles of a group.
        struct Piece {
            PieceUse use;
            int tiles;
            /// The places of the tiles counted from the lowest one, ascending; the first `tiles` entries.
            Array<int, kTilesPerSet> reach;
        };

        constexpr Array<Piece, 7> kPieces = {{
            {PieceUse::Nothing, 1, {0, 0, 0}},
            // A pung and a chow.
            {PieceUse::Set, kTilesPerSet, {0, 0, 0}},
            {PieceUse::Set, kTilesPerSet, {0, 1, kChowReachRanks}},
            // Two of a kind as the pair of the hand, or as a partial set.
            {PieceUse::Pair, kTilesInPair, {0, 0, 0}},
            {PieceUse::Partial, kTilesInPair, {0, 0, 0}},
            // Neighbours, and two tiles with a gap.
            {PieceUse::Partial, kTilesInPair, {0, 1, 0}},
            {PieceUse::Partial, kTilesInPair, {0, kChowReachRanks, 0}},
        }};

        /**
         * Takes `piece`, its lowest tile at `start`, out of `held` and joins to `options` what the rest offers with the piece added:
         * `restOf(weight)` is the profile of what is left, `weight` the part of the index the taken tiles were. Nothing is joined when
         * the group does not hold the piece. `held` comes back as it was.
         */
        template <typename RestFn>
        void JoinPiece(Profile& options, GroupCounts& held, int group, const Piece& piece, int start, RestFn&& restOf) {
            const int end = start + piece.reach[piece.tiles - 1];
            if (start < 0 || end >= KindsInGroup(group) || (group == kHonourGroup && end != start)) {
                return;
            }
            uint32_t weight = 0;
            int taken = 0;
            for (; taken < piece.tiles; ++taken) {
                const int place = start + piece.reach[taken];
                if (held[place] == 0) {
                    break;
                }
                --held[place];
                weight += kShantenIndexWeights[place];
            }
            if (taken == piece.tiles) {
                options |= WithPiece(piece.use, restOf(weight));
            }
            while (taken > 0) {
                --taken;
                ++held[start + piece.reach[taken]];
            }
        }

        /// The counts of the next index.
        void CountUp(GroupCounts& held) noexcept {
            for (uint8_t& count : held) {
                if (count < kCopiesPerTile) {
                    ++count;
                    return;
                }
                count = 0;
            }
        }

    }  // namespace

    ShantenTables::ShantenTables() {
        InternSlots slots{};
        // The three suits share one table.
        BuildGroup(0, {_suits.data(), _suits.size()}, slots);
        BuildGroup(kHonourGroup, {_honours.data(), _honours.size()}, slots);
        // Every combination of two ids, the new ones included: the loop runs until no combination is new.
        for (int first = 0; first < _profileCount; ++first) {
            for (int second = 0; second <= first; ++second) {
                const ProfileId both = Intern(CombineProfiles(_profiles[first], _profiles[second]), slots);
                _combined[first][second] = both;
                _combined[second][first] = both;
            }
        }
        for (int id = 0; id < _profileCount; ++id) {
            for (int needed = 0; needed <= kSetsInHand; ++needed) {
                _numbers[id][needed] = static_cast<int8_t>(NumberOf(_profiles[id], needed));
            }
        }
    }

    const ShantenTables& ShantenTables::Get() {
        static const ShantenTables tables;
        return tables;
    }

    ShantenTables::ProfileId ShantenTables::Intern(Profile profile, InternSlots& slots) {
        constexpr uint64_t kHashMultiplier = 0x9E3779B97F4A7C15ull;
        size_t slot = static_cast<size_t>((profile * kHashMultiplier) >> (64 - kInternSlotBits));
        while (slots[slot] != 0) {
            const int id = slots[slot] - 1;
            if (_profiles[id] == profile) {
                return static_cast<ProfileId>(id);
            }
            slot = (slot + 1) % slots.size();
        }
        ASSERT(_profileCount < kProfileCapacity, "the profiles do not fit a ProfileId");
        _profiles[_profileCount] = profile;
        slots[slot] = static_cast<uint16_t>(++_profileCount);
        return static_cast<ProfileId>(_profileCount - 1);
    }

    void ShantenTables::BuildGroup(int group, Span<ProfileId> ids, InternSlots& slots) {
        GroupCounts held{};
        ids[0] = Intern(kEmptyProfile, slots);
        // Ascending: a group with tiles taken out has a smaller index, so its profile is there already.
        for (uint32_t index = 1; index < ids.size(); ++index) {
            CountUp(held);
            int lowest = 0;
            while (held[lowest] == 0) {
                ++lowest;
            }
            // Every reading does something with a copy of the lowest kind held, and it can only start a piece there.
            Profile options = 0;
            for (const Piece& piece : kPieces) {
                JoinPiece(options, held, group, piece, lowest, [this, ids, index](uint32_t weight) { return _profiles[ids[index - weight]]; });
            }
            ids[index] = Intern(options, slots);
        }
    }

    ShantenTables::Profile ShantenTables::ProfileOfHeld(int group, GroupCounts& held, int firstOption) const {
        int over = 0;
        while (over < KindsInGroup(group) && held[over] <= kCopiesPerTile) {
            ++over;
        }
        if (over == KindsInGroup(group)) {
            uint32_t index = 0;
            for (int place = 0; place < KindsInGroup(group); ++place) {
                index += held[place] * kShantenIndexWeights[place];
            }
            return _profiles[IdOf(group, index)];
        }
        // The same recurrence on the over-full place, where a copy may also be the middle or the top of a piece. The copies of that
        // place take their options in non-decreasing order, so two orders of the same pieces are not walked twice.
        Profile options = 0;
        int option = 0;
        for (const Piece& piece : kPieces) {
            for (int tile = 0; tile < piece.tiles; ++tile) {
                if (tile > 0 && piece.reach[tile] == piece.reach[tile - 1]) {
                    continue;
                }
                if (option >= firstOption) {
                    JoinPiece(options, held, group, piece, over - piece.reach[tile],
                              [this, group, &held, over, option](uint32_t) { return ProfileOfHeld(group, held, held[over] > kCopiesPerTile ? option : 0); });
                }
                ++option;
            }
        }
        return options;
    }

    int ShantenTables::NumberOfOverFull(const TileCounts& counts, int needed) const {
        Profile hand = kEmptyProfile;
        for (int group = 0; group < kShantenGroupCount; ++group) {
            GroupCounts held{};
            for (int place = 0; place < KindsInGroup(group); ++place) {
                // No reading uses more copies of a kind than a winning hand has tiles; the cap bounds the walk of an absurd count.
                held[place] = static_cast<uint8_t>(eastl::min<int>(counts[group * kRanksPerSuit + place], kWinningHandTiles));
            }
            hand = CombineProfiles(hand, ProfileOfHeld(group, held, 0));
        }
        return NumberOf(hand, needed);
    }

}  // namespace BECore::Mahjong
