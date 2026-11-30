#pragma once

#include <Mahjong/Rules/RulePresets.h>

namespace BECore::Mahjong::Tools {

    /*
     * `--rules` of the command-line tools: how the option is read and how a report names what it was given. One place, so that every
     * tool takes the same values and prints the same words.
     */

    /// The end of a value that names a preset file.
    inline constexpr StringView kRulesFileExtension = ".xml";

    /**
     * @brief The preset a value of `--rules` names: a shipped preset's name, else the path of a preset file (it ends in `.xml`), read
     *        from the disk over the shipped presets (`ParseRulePreset`, so its base is a shipped one and it cannot give a shipped name
     *        to other values).
     *
     * The error names the value and says why; the caller puts the option's name before it.
     */
    [[nodiscard]] std::expected<RulePreset, String> ResolveRulesOption(StringView value);

    /// Whether a report names the rules of @p settings: not for the classic, whose reports keep their bytes.
    [[nodiscard]] bool ReportsRules(const MahjongSettings& settings) noexcept;

    /// The line of a text report, `rules: <name> (hash <hash>)` with the hash as a log writes it, without the newline.
    [[nodiscard]] String RulesReportLine(const MahjongSettings& settings);

}  // namespace BECore::Mahjong::Tools
