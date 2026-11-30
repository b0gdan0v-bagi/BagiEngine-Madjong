#include "RulesOption.h"

#include <BECore/File/File.h>
#include <BECore/Reflection/ReaderLimits.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong::Tools {

    std::expected<RulePreset, String> ResolveRulesOption(StringView value) {
        if (const RulePreset* shipped = FindRulePreset(value)) {
            return *shipped;
        }
        if (!value.ends_with(kRulesFileExtension)) {
            return std::unexpected(Format("'{}' is no shipped preset ({}) and no path of a preset file ending in {}", value, ShippedRulePresetNames(), kRulesFileExtension));
        }
        const std::expected<String, String> text = ReadTextFile(value, ReaderLimits::kMaxXmlDocumentBytes);
        if (!text) {
            return std::unexpected(Format("'{}': {}", value, text.error()));
        }
        std::expected<RulePreset, String> preset = ParseRulePreset(*text, ShippedRulePresets());
        if (!preset) {
            return std::unexpected(Format("'{}': {}", value, preset.error()));
        }
        return preset;
    }

    bool ReportsRules(const MahjongSettings& settings) noexcept {
        return !settings.rulesName.Empty();
    }

    String RulesReportLine(const MahjongSettings& settings) {
        return Format("rules: {} (hash {})", RulesNameOf(settings), RulesHashText(RulesHash(settings.rules)));
    }

}  // namespace BECore::Mahjong::Tools
