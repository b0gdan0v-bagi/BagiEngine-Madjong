#pragma once

#include <BECore/Types/Types.h>
#include <BECore/Utils/EnumUtils.h>

namespace BECore::Mahjong {

    /// How loud the game is, the player's one setting of the sound (the page `Options`): the master level of the engine's audio, which
    /// `MahjongSoundComponent` writes. No rule: the control API's `reset` does not know it.
    CORE_ENUM(SoundLevel, uint8_t, Off, Quiet, Full)

    inline constexpr SoundLevel kDefaultSoundLevel = SoundLevel::Full;

    /// Slider positions of the engine's master level, which is heard as the cube of it (`BECore/Audio/CLAUDE.md`, "Gain").
    inline constexpr float kQuietVolume = 0.6f;
    inline constexpr float kFullVolume = 1.0f;

    /// The master position of `level`. `Off` is the mute and not a volume, so it has the position of `Full`.
    [[nodiscard]] constexpr float VolumeOf(SoundLevel level) noexcept {
        return level == SoundLevel::Quiet ? kQuietVolume : kFullVolume;
    }

    /// The id of a level in the saved settings, the variable `soundChoice` and the values of the buttons of the page.
    [[nodiscard]] constexpr StringView SoundLevelText(SoundLevel level) noexcept {
        switch (level) {
            case SoundLevel::Off:
                return "off";
            case SoundLevel::Quiet:
                return "quiet";
            case SoundLevel::Full:
                break;
        }
        return "full";
    }

    /// The level of an id, or nothing for any other text (client text, a damaged save).
    [[nodiscard]] constexpr Optional<SoundLevel> TryParseSoundLevel(StringView text) noexcept {
        for (const SoundLevel level : EnumUtils<SoundLevel>::Values()) {
            if (SoundLevelText(level) == text) {
                return level;
            }
        }
        return std::nullopt;
    }

}  // namespace BECore::Mahjong
