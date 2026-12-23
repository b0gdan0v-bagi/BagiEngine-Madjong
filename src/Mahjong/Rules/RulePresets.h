#pragma once

#include <Mahjong/Game/MahjongSettings.h>
#include <expected>

namespace BECore::Mahjong {

    /*
     * Rule presets: a `RuleSet` under a name, with the hash of its values. The shipped ones are the XML files of `config/rules/`, compiled
     * into the program, so every binary knows them with no content root (the tools have none) and nothing here needs a `CoreManager`. The
     * file format: `src/Mahjong/Rules/CLAUDE.md`. `Game/` stays free of XML, so reading lives here.
     */

    /// A name is made of `a-z`, `0-9` and `-` and is not longer than this: it goes into a log, a room's options and a command line.
    inline constexpr size_t kMaxRulePresetNameLength = 32;

    struct RulePreset {
        PoolString name;
        RuleSet rules;
        /// `RulesHash(rules)`
        uint64_t hash = 0;
    };

    /// A rules hash as the log, the table state and a room's view write it: 16 lower-case hex digits (a JSON number does not carry 64
    /// bits). The one formatter, with no allocation, so `ResolvePresetIdentity` compares the text without making a string.
    struct RulesHashDigits {
        static constexpr size_t kCount = 16;
        char text[kCount];

        [[nodiscard]] StringView View() const noexcept {
            return StringView(text, kCount);
        }
    };

    [[nodiscard]] RulesHashDigits FormatRulesHash(uint64_t hash) noexcept;

    struct RulePresetFile {
        /// Names the file in an error
        StringView fileName;
        StringView text;
    };

    /// The files of `config/rules/` as they were when the project was configured.
    [[nodiscard]] Span<const RulePresetFile> ShippedRulePresetFiles() noexcept;

    /**
     * @brief The rules of the file of @p files that is named `classic`: `ClassicRules()` is this over the shipped files.
     *
     * The file is read over the empty rules (`kEmptyRules`), as strictly as `ParseRulePreset` reads a value, so what it does not list
     * stays 0. Its `table` element is passed over (`ClassicScoreTable` reads the shipped one) and a `base` is refused. No such file,
     * anything the reader finds odd and rules that are not playable give the empty rules, with an error in the log. It never asks for
     * the classic rules, so neither may anything it calls: no default `RuleSet` or `MahjongSettings` on its way.
     */
    [[nodiscard]] RuleSet ReadClassicRules(Span<const RulePresetFile> files);

    /**
     * @brief The preset of one file, or what is wrong with it, naming the preset and the key.
     *
     * The `base` of the file is looked up in @p known; a file with none is read over the classic rules. A name of @p known is accepted
     * only with the same values, so that one name means one rule set. Anything the reader finds odd is an error (an unknown key, a bad
     * value, a name used twice in one element), and so are rules that no match could start with at the default settings and a rounding
     * above the default limit, under which every score is 0.
     */
    [[nodiscard]] std::expected<RulePreset, String> ParseRulePreset(StringView text, Span<const RulePreset> known);

    /// The presets of a set of files, whose bases are files of the set in any order. A name twice, an unknown base and a cycle of bases
    /// are errors; so is everything `ParseRulePreset` refuses. The error begins with the file's name.
    [[nodiscard]] std::expected<Vector<RulePreset>, String> LoadRulePresets(Span<const RulePresetFile> files);

    /// The shipped presets, read at the first call (safe from several threads). Empty, with an error in the log, if a file is wrong.
    [[nodiscard]] Span<const RulePreset> ShippedRulePresets();

    /// The shipped preset of that name, or null. Allocates nothing after the first call.
    [[nodiscard]] const RulePreset* FindRulePreset(StringView name);

    /// Which half of a preset's name and hash is wrong.
    CORE_ENUM(PresetIdentityErrorKind, uint8_t, UnknownName, WrongHash)

    /// Why a name and a hash text name no shipped preset.
    struct PresetIdentityError {
        using Kind = PresetIdentityErrorKind;
        Kind kind = Kind::UnknownName;
        /// The preset of the name for `WrongHash` (so the caller can say what its hash is), null for `UnknownName`.
        const RulePreset* preset = nullptr;
    };

    /// The shipped preset a log, a save or a room's view names by `name` and the 16 lower-case hex digits of its hash (`FormatRulesHash`),
    /// so a preset whose values changed since is refused. Allocates nothing after the first call, nor on a refusal; the words of the
    /// refusal are the caller's.
    [[nodiscard]] std::expected<const RulePreset*, PresetIdentityError> ResolvePresetIdentity(StringView name, StringView hashText);

    /// The names of the shipped presets as an error lists them, separated by commas.
    [[nodiscard]] String ShippedRulePresetNames();

    /// Puts the preset's rules and name into @p settings (the classic's name as empty) and sets `flowers` to the preset's tile set:
    /// flowers turned on beside rules without them stay, flowers the earlier rules brought go with them. So do the limit, the starting
    /// score and the length the rules bring (`RuleSet`): rules with none give the default back, for the first two only while the setting
    /// still is the earlier preset's own. The other options stay. A caller that reads any of these beside the rules assigns it afterwards.
    void ApplyPreset(MahjongSettings& settings, const RulePreset& preset) noexcept;

    /// `ApplyPreset` for a length the player asked for: a full or a short match stays one, in the hands of the new rules
    /// (`MatchHandsOf`). A number of hands that is neither is left to `ApplyPreset`.
    void ApplyPresetKeepingLength(MahjongSettings& settings, const RulePreset& preset) noexcept;

}  // namespace BECore::Mahjong
