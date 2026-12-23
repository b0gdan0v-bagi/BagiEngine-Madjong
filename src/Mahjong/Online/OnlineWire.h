#pragma once

#include <Mahjong/Game/MahjongSettings.h>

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

    /// An option of `Start`, the name of a rule preset. `Info()` does not list it: the lobby carries booleans and integers only, so who has
    /// not started learns the rules from `kRulesCodeKey`.
    inline constexpr StringView kRulesOptionKey = "rules";

    /// The turn limits a host of this game can ask for its room (`create_room.turnLimitMs`, a member of the room protocol and no option of
    /// `Start`), in seconds; 0 is none.
    inline constexpr int kTurnLimitChoices[] = {0, 30, 60};

    /// What a new room offers.
    inline constexpr int kDefaultTurnLimitSeconds = 60;

    [[nodiscard]] constexpr bool IsTurnLimitChoice(int seconds) noexcept {
        for (const int choice : kTurnLimitChoices) {
            if (choice == seconds) {
                return true;
            }
        }
        return false;
    }

    /// The public option of `Start` that says the preset of `kRulesOptionKey` as a number. Additive: a `Start` without it is accepted and a
    /// lobby without it does not say.
    inline constexpr StringView kRulesCodeKey = "rulesCode";

    /// The preset of each code, the index being the code. The codes are the wire's: append only.
    inline constexpr StringView kRulesByCode[] = {kClassicRulesName, "classic-flowers", "hong-kong", "no-one-suit", "no-east-factor", "no-calling", "riichi"};

    /// The code of that preset; none for a name that has none.
    [[nodiscard]] inline Optional<int> RulesCodeOf(StringView preset) noexcept {
        for (size_t code = 0; code < std::size(kRulesByCode); ++code) {
            if (kRulesByCode[code] == preset) {
                return static_cast<int>(code);
            }
        }
        return std::nullopt;
    }

    /// Whether a room plays that preset. One with a code that no room plays is known to a log and a lobby line and is refused at `Start`:
    /// riichi, whose table the view and the screens of a room do not carry yet. The one place of this question
    [[nodiscard]] constexpr bool IsPlayedInRooms(StringView preset) noexcept {
        return preset != StringView("riichi");
    }

    /// The preset of that code, a static text; empty for a number that is no code. Any number a client sent may be asked.
    [[nodiscard]] constexpr StringView RulesNameOfCode(int64_t code) noexcept {
        return code >= 0 && static_cast<uint64_t>(code) < std::size(kRulesByCode) ? kRulesByCode[code] : StringView();
    }

}  // namespace BECore::Mahjong
