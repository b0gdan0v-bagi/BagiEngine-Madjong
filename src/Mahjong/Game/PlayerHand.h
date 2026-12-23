#pragma once

#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    CORE_ENUM(MeldKind, uint8_t, Chow, Pung, Kong)

    /**
     * @brief A set laid beside the hand: a chow, a pung or a kong.
     *
     * `first` is the lowest tile of a chow and the tile of a pung or kong, always the plain tile: `red` tells that one of the meld's
     * tiles is the red five of that rank (`MeldFaces`, `HandShape.h`). `claimed` is the face taken from the discarder. A kong declared from four tiles of the hand is `concealed`
     * (`fromDiscard` false); every other meld is open. `from` and `claimed` are the discarder and the tile of an open meld, unused for
     * a concealed kong. An upgraded kong is the pung's own meld turned into a `Kong`: `from` and `claimed` stay those of the pung.
     */
    struct Meld {
        MeldKind kind = MeldKind::Pung;
        bool concealed = false;
        Tile first;
        Seat from = 0;
        bool fromDiscard = false;
        Tile claimed;
        bool red = false;

        bool operator==(const Meld&) const = default;
    };

    /// A concealed kong as the others see it: it lies face down, so only that it is a kong is known.
    [[nodiscard]] inline Meld MakeHiddenKong() {
        Meld meld;
        meld.kind = MeldKind::Kong;
        meld.concealed = true;
        return meld;
    }

    /**
     * @brief What one seat holds in a hand.
     *
     * `concealed` is kept sorted (`AddConcealed`). Four equal tiles in it are not a kong: a kong exists only as a `Meld`.
     * `callingAtDiscardCount` is the number of discards the seat had made when it declared (0 on the first discard).
     */
    struct PlayerHand {
        Vector<Tile> concealed;
        Vector<Meld> melds;
        Vector<Tile> bonus;
        bool callingDeclared = false;
        int callingAtDiscardCount = 0;
        int discardCount = 0;
        /// Per kind, the copies the seat has discarded in this hand, the claimed ones too. With `passedWin` the record of furiten
        /// (`IsFuriten`): both are kept under `RuleSet::furiten` alone and stay empty without it.
        TileCounts discardedKinds{};
        /// A tile that completes the hand has gone by without the seat winning it.
        bool passedWin = false;

        bool operator==(const PlayerHand&) const = default;

        void AddConcealed(Tile tile) {
            concealed.insert(eastl::upper_bound(concealed.begin(), concealed.end(), tile), tile);
        }

        /// Takes one copy of `tile` out of `concealed`; false (and nothing changes) when there is none. The model only removes tiles it
        /// has checked (`CountConcealed`) or knows are there (the tiles of a claim, a kong or a discard), so a false is a defect of the
        /// caller, not an input to answer.
        bool RemoveConcealed(Tile tile) {
            const auto found = eastl::find(concealed.begin(), concealed.end(), tile);
            if (found == concealed.end()) {
                return false;
            }
            concealed.erase(found);
            return true;
        }

        /// The copies of this face: a red five and a plain one are counted apart.
        [[nodiscard]] int CountConcealed(Tile tile) const noexcept {
            return static_cast<int>(eastl::count(concealed.begin(), concealed.end(), tile));
        }
        /// The copies of this kind, whatever their face.
        [[nodiscard]] int CountKind(Tile tile) const noexcept {
            return static_cast<int>(eastl::count_if(concealed.begin(), concealed.end(), [tile](Tile held) { return SameKind(held, tile); }));
        }
    };

}  // namespace BECore::Mahjong
