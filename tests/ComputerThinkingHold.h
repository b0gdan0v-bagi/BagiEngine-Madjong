#pragma once

#include <Mahjong/ComputerThinking.h>

namespace BECore::Mahjong::Tests {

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
