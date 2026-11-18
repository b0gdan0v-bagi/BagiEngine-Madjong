#pragma once

#include <cstdint>

namespace BECore::Mahjong::Tests {

    /// The reference of Normal on each seat in turn against three random seats, the seeds `kStrengthFirstSeed` ..: what `ComputerStrengthTest`
    /// plays (through `Arena::PlayArenaHand`) and what the arena's own tests find again (`docs/bot-arena.md`). A change of the player
    /// that moves one of these moves the claim "the old numbers come out", so it is made here, once.
    inline constexpr uint32_t kStrengthFirstSeed = 4000;
    inline constexpr int kStrengthSeeds = 60;
    inline constexpr int kStrengthHands = 240;
    inline constexpr int kStrengthFocusWins = 190;
    inline constexpr int kStrengthRandomWins = 27;
    inline constexpr int kStrengthDrawn = 23;
    inline constexpr int kStrengthFocusPoints = 35270;
    inline constexpr int kStrengthFocusDeclared = 223;

}  // namespace BECore::Mahjong::Tests
