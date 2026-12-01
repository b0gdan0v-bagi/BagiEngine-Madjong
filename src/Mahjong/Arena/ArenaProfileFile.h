#pragma once

#include <BECore/RefCounted/IntrusivePtr.h>
#include <BECore/RefCounted/RefCounted.h>
#include <Mahjong/Game/BotRating.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <expected>

namespace BECore::Mahjong::Arena {

    /// How the path of a bot profile file ends.
    inline constexpr StringView kProfileFileExtension = ".xml";

    /// The rating of a bot profile file. Every player made of the file shares it and none writes it, so the seed threads read it
    /// with no lock.
    struct ArenaRating : RefCountedAtomic {
        BotRating rating;
    };

    /// What a bot profile file gives over a level. `profile.rating` points into `rating`, so whoever keeps the one keeps the other.
    struct ArenaProfile {
        LevelProfile profile;
        IntrusivePtr<const ArenaRating> rating;
    };

    /**
     * @brief The profile of the text of a bot profile file: `base`, the knobs of the file over it and the orders of the file.
     *
     * The format is `docs/bot-arena.md`, "A bot profile in data". It is strict: whatever the reader does not know, a repeated or
     * an empty element, a formula that does not compile and a knob `SetProfileKnob` refuses are errors that name the element.
     * An order the file does not have stays the C++ one.
     */
    [[nodiscard]] std::expected<ArenaProfile, String> ParseArenaProfile(StringView text, const LevelProfile& base);

    /// `ParseArenaProfile` of the file at `path` (relative to the working directory); every error names the path.
    [[nodiscard]] std::expected<ArenaProfile, String> ReadArenaProfile(StringView path, const LevelProfile& base);

}  // namespace BECore::Mahjong::Arena
