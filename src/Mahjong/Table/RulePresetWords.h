#pragma once

#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /// The keys of the words of a rule preset a player is offered.
    struct RulePresetWords {
        /// The preset's name (`Rules/RulePresets.h`)
        StringView preset;
        StringView nameKey;
        /// One line of what differs
        StringView lineKey;
    };

    /// The presets a player is offered, in the order a list on screen shows them. Every shipped preset has a row.
    [[nodiscard]] Span<const RulePresetWords> OfferedRulePresets() noexcept;

    /// The row of that preset, null for a name with none. Allocates nothing.
    [[nodiscard]] const RulePresetWords* FindRulePresetWords(StringView preset) noexcept;

    /// The name of a preset in the current language; a name with no row (a preset only another build ships) as itself.
    [[nodiscard]] String RulePresetName(const UIStrings& strings, StringView preset);

    /// The line of what differs in a preset, in the current language; empty for a name with no row.
    [[nodiscard]] String RulePresetLine(const UIStrings& strings, StringView preset);

}  // namespace BECore::Mahjong
