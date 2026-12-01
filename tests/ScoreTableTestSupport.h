#pragma once

#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Rules/ScoreTableReader.h>
#include <gtest/gtest.h>

/// Score tables from the text of a `<table>` element, and the shipped classic one.
namespace BECore::Mahjong::Tests {

    /// The table of the element that `text` is, read over `base`, under the preset name `test`.
    inline std::expected<const ScoreRuleTable*, String> ReadTable(StringView text, const ScoreRuleTable* base = nullptr) {
        pugi::xml_document document;
        const pugi::xml_parse_result parsed = document.load_buffer(text.data(), text.size());
        EXPECT_TRUE(parsed) << parsed.description();
        return ReadScoreTable(document.document_element(), "test", base);
    }

    /// As `ReadTable` for a table that has to read; null with a failed expectation when it does not.
    inline const ScoreRuleTable* TableOf(StringView text, const ScoreRuleTable* base = nullptr) {
        const auto table = ReadTable(text, base);
        if (!table) {
            ADD_FAILURE() << table.error().c_str();
            return nullptr;
        }
        return *table;
    }

    /// The rules of a preset over the classic whose `table` element holds `elements`; the classic's with a failed expectation when
    /// it does not read.
    inline RuleSet ClassicWithTable(StringView elements) {
        const auto preset = ParseRulePreset(Format(R"(<rules name="test" base="classic"><table>{}</table></rules>)", elements), ShippedRulePresets());
        if (!preset) {
            ADD_FAILURE() << preset.error().c_str();
            return {};
        }
        return preset->rules;
    }

    /// The table of the compiled-in classic preset file.
    inline const ScoreRuleTable* ShippedClassicTable() {
        for (const RulePresetFile& file : ShippedRulePresetFiles()) {
            if (file.fileName == "MahjongRulesClassic.xml") {
                pugi::xml_document document;
                EXPECT_TRUE(document.load_buffer(file.text.data(), file.text.size()));
                const auto table = ReadScoreTable(document.document_element().child("table"), "classic", nullptr);
                if (!table) {
                    ADD_FAILURE() << table.error().c_str();
                    return nullptr;
                }
                return *table;
            }
        }
        ADD_FAILURE() << "no classic preset file";
        return nullptr;
    }

}  // namespace BECore::Mahjong::Tests
