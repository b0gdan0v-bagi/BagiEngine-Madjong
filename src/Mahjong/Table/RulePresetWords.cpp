#include "RulePresetWords.h"

#include <Mahjong/Game/MahjongSettings.h>

namespace BECore::Mahjong {

    namespace {

        // The keys are written out, so that the strings test finds who uses them
        constexpr RulePresetWords kOfferedPresets[] = {
            {kClassicRulesName, "preset.classic.name", "preset.classic.line"},
            {"classic-flowers", "preset.classicFlowers.name", "preset.classicFlowers.line"},
            {"hong-kong", "preset.hongKong.name", "preset.hongKong.line"},
            {"no-one-suit", "preset.noOneSuit.name", "preset.noOneSuit.line"},
            {"no-east-factor", "preset.noEastFactor.name", "preset.noEastFactor.line"},
            {"no-calling", "preset.noCalling.name", "preset.noCalling.line"},
            {"riichi", "preset.riichi.name", "preset.riichi.line"},
        };

    }  // namespace

    Span<const RulePresetWords> OfferedRulePresets() noexcept {
        return Span<const RulePresetWords>(kOfferedPresets, std::size(kOfferedPresets));
    }

    const RulePresetWords* FindRulePresetWords(StringView preset) noexcept {
        for (const RulePresetWords& words : kOfferedPresets) {
            if (words.preset == preset) {
                return &words;
            }
        }
        return nullptr;
    }

    String RulePresetName(const UIStrings& strings, StringView preset) {
        const RulePresetWords* words = FindRulePresetWords(preset);
        return words != nullptr ? Tr(strings, words->nameKey) : String(preset.data(), preset.size());
    }

    String RulePresetLine(const UIStrings& strings, StringView preset) {
        const RulePresetWords* words = FindRulePresetWords(preset);
        return words != nullptr ? Tr(strings, words->lineKey) : String();
    }

}  // namespace BECore::Mahjong
