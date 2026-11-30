#pragma once

namespace BECore::Mahjong {

    /// The name a room server registers the game under (`create_room {game}`).
    inline constexpr StringView kSeatedGameName = "mahjong";

    /// The `format` in every view of a started game: a client reads exactly its own number and refuses another in words. Bump it with every
    /// change of the keys or the meaning of a view that an old client cannot read (also one made in `MahjongStateJson`).
    inline constexpr int kOnlineViewFormat = 2;

    /// An option of `Start` and a boolean in every view. Additive, so it did not bump `kOnlineViewFormat`: a reader that does not know the
    /// key reads "not allowed".
    inline constexpr StringView kHintsAllowedKey = "hintsAllowed";

    /// The other options of `Start`, which `Info()` lists and the client of the room sends.
    inline constexpr StringView kHandsOptionKey = "hands";
    inline constexpr StringView kLevelOptionKey = "level";

    /// An option of `Start`, the name of a rule preset. `Info()` does not list it: the lobby carries booleans and integers only.
    inline constexpr StringView kRulesOptionKey = "rules";

}  // namespace BECore::Mahjong
