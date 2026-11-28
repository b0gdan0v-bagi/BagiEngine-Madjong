#pragma once

#include <Mahjong/ComputerThinking.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <chrono>

namespace BECore::Mahjong::Tests {

    /// A held search is watched for this many times what the same job costs when it is run at once, plus the margin: a negative
    /// check, so a loaded machine only weakens it, and no bet on the speed of the machine.
    inline constexpr int kHeldWatchFactor = 3;
    inline constexpr auto kHeldWatchMargin = std::chrono::milliseconds(20);

    /// Normal with a search of `worlds` worlds between two candidates: the smallest search there is to run in the background.
    inline LevelProfile TwoCandidateProfile(int worlds) {
        LevelProfile profile = kNormalProfile;
        profile.searchWorlds = worlds;
        profile.searchCandidates = 2;
        return profile;
    }

    /// Holds every search task of the process (`ComputerThinking::SetHeld`) for its lifetime, so a test can make a search that is
    /// running for as long as it wants. A case that holds must release (or end) before its fixture checks that no task is left.
    class ScopedHold {
    public:
        ScopedHold() {
            ComputerThinking::SetHeld(true);
        }
        ~ScopedHold() {
            Release();
        }
        ScopedHold(const ScopedHold&) = delete;
        ScopedHold& operator=(const ScopedHold&) = delete;

        /// The tasks go on at their next round; calling it again does nothing.
        void Release() {
            if (_held) {
                ComputerThinking::SetHeld(false);
                _held = false;
            }
        }

    private:
        bool _held = true;
    };

}  // namespace BECore::Mahjong::Tests
