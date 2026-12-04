#pragma once

#include <Mahjong/Game/ComputerView.h>

namespace BECore::Mahjong::Arena {

    /// The planes of the network's input: one number per playable kind each. The order is a contract: `docs/bot-net.md` describes every
    /// plane, a model file and a file of rows name the count, so a change here makes the old files unreadable (`kNetInputVersion`).
    CORE_ENUM(NetPlane, uint8_t,
              OwnConcealed,                                           // copies in the hand
              OwnSets,                                                // 1 a pung, 2 an open kong, 3 a concealed kong
              OwnChows,                                               // chows that start at the kind
              OwnDiscards,                                            // copies the seat discarded, the claimed ones too
              Other1Sets, Other1Chows, Other1Discards, Other1Passed,  // the next seat; `Passed` is `PublicSeat::passedKinds`
              Other2Sets, Other2Chows, Other2Discards, Other2Passed,  // the seat across
              Other3Sets, Other3Chows, Other3Discards, Other3Passed,  // the seat before
              Unseen,                                                 // copies the seat cannot see
              Pending,                                                // 1 at the tile of the window
              ValueTile,                                              // 1 for a kind whose pung doubles
              DiscardShanten,                                         // own turn, kinds held: 1 leaves the best shanten, 2 one more, 3 worse
              DiscardCopies,                                          // own turn, kinds held: the copies that bring the hand left nearer
              DiscardDanger,                                          // own turn, kinds held: the grade of `DiscardDanger.h`
              DeclareCopies,                                          // own turn, declaring discards: the copies the hand would win on and one more, so 1 is a dead wait
              KongShanten,                                            // own turn, listed kongs: the shanten after it and two more
              Improving                                               // a window: the kinds that bring the hand nearer
    )

    /// The numbers of the input that belong to no kind.
    CORE_ENUM(NetScalar, uint8_t,
              Phase,  // `Phase`
              Live,   // tiles left to draw
              OwnMelds,
              Shanten,                                                                                // of the hand, after the best discard on the own turn
              Other1Declared, Other2Declared, Other3Declared, Other1Melds, Other2Melds, Other3Melds,  // concealed kongs too
              Other1HiddenKongs, Other2HiddenKongs, Other3HiddenKongs, OwnDiscardCount, Other1DiscardCount, Other2DiscardCount, Other3DiscardCount, SeatWind,
              From,                                                                                       // whose tile the window is about, 1..3 seats after this one; 0 on the own turn
              OwnDeclared, ChowLowShanten, ChowMiddleShanten, ChowHighShanten, PungShanten, KongShanten,  // listed claims: the shanten after it and one more, 0 not listed
              ChowLowCopies, ChowMiddleCopies, ChowHighCopies, PungCopies, KongCopies,                    // and the copies that bring that hand nearer
              DotsShanten, BambooShanten, CharactersShanten                                               // of the tiles of one suit and the honours alone
    )

    inline constexpr size_t kNetPlaneCount = EnumUtils<NetPlane>::Count();
    inline constexpr size_t kNetScalarCount = EnumUtils<NetScalar>::Count();
    inline constexpr uint32_t kNetInputVersion = 1;

    /// The first action index of each kind of action (`NetActionIndex`).
    inline constexpr int kNetDiscard = 0;
    inline constexpr int kNetDeclare = kNetDiscard + kKindCount;
    inline constexpr int kNetConcealedKong = kNetDeclare + kKindCount;
    inline constexpr int kNetUpgradeKong = kNetConcealedKong + kKindCount;
    inline constexpr int kNetWin = kNetUpgradeKong + kKindCount;
    inline constexpr int kNetPass = kNetWin + 1;
    inline constexpr int kNetMahjong = kNetPass + 1;
    inline constexpr int kNetPung = kNetMahjong + 1;
    inline constexpr int kNetKong = kNetPung + 1;
    /// The pending tile is the lowest, the middle or the highest of the chow.
    inline constexpr int kNetChow = kNetKong + 1;
    inline constexpr int kNetActionCount = kNetChow + kMostChowStarts;

    /// What the network is told: a pure function of the view, so nothing a computer player may not see can be in it.
    struct NetInput {
        Array<uint8_t, kNetPlaneCount * kKindCount> planes{};
        Array<uint8_t, kNetScalarCount> scalars{};

        bool operator==(const NetInput&) const = default;

        [[nodiscard]] uint8_t At(NetPlane plane, Tile tile) const noexcept {
            return planes[static_cast<size_t>(plane) * kKindCount + tile.Id()];
        }
        [[nodiscard]] uint8_t At(NetScalar scalar) const noexcept {
            return scalars[static_cast<size_t>(scalar)];
        }
    };

    [[nodiscard]] NetInput MakeNetInput(const TableView& view);

    /// The output of the network that stands for `action`, an element of `view.legal`: every two listed actions differ in it.
    [[nodiscard]] int NetActionIndex(const TableView& view, const HandAction& action) noexcept;

}  // namespace BECore::Mahjong::Arena
