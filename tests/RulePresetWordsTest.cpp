#include <EASTL/algorithm.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    TEST(RulePresetWordsTest, TheOfferedPresetsAreTheShippedOnesEachOnce) {
        const Span<const RulePresetWords> offered = OfferedRulePresets();
        for (const RulePreset& preset : ShippedRulePresets()) {
            const auto rows = eastl::count_if(offered.begin(), offered.end(), [&](const RulePresetWords& words) { return words.preset == preset.name.ToStringView(); });
            EXPECT_EQ(rows, 1) << preset.name.ToStringView().data();
        }
        for (const RulePresetWords& words : offered) {
            EXPECT_NE(FindRulePreset(words.preset), nullptr) << String(words.preset).c_str();
            EXPECT_EQ(FindRulePresetWords(words.preset), &words);
        }
    }

    TEST(RulePresetWordsTest, BothLanguagesHaveTheNameAndTheLineOfEveryPreset) {
        for (const LanguageEntries& language : ReadShippedEntries()) {
            Set<String> keys;
            for (const StringEntry& entry : language.entries) {
                keys.insert(entry.key);
            }
            for (const RulePresetWords& words : OfferedRulePresets()) {
                EXPECT_TRUE(keys.contains(String(words.nameKey))) << language.id.c_str() << ": " << String(words.nameKey).c_str();
                EXPECT_TRUE(keys.contains(String(words.lineKey))) << language.id.c_str() << ": " << String(words.lineKey).c_str();
            }
        }
    }

    TEST(RulePresetWordsTest, TheScreensNameAPresetByItsWord) {
        const RulePreset* preset = FindRulePreset("hong-kong");
        ASSERT_NE(preset, nullptr);
        MahjongSettings settings;
        ApplyPreset(settings, *preset);
        const auto matchPage = [&](const UIStrings& strings) { return FormatRulesPage(strings, settings, RulesPageCount(settings) - 1).lines; };

        const UIStrings& english = ShippedWords();
        EXPECT_EQ(FormatRulesInForce(english, settings), "Rules: Hong Kong");
        EXPECT_EQ(FormatRulesInForce(english, MahjongSettings{}), "Rules: Classic");
        const Vector<String> lines = matchPage(english);
        EXPECT_NE(eastl::find(lines.begin(), lines.end(), String("These rules are the preset Hong Kong.")), lines.end()) << JoinedLines(lines).c_str();

        const UIStrings& russian = ShippedWords("ru"_intern);
        EXPECT_EQ(FormatRulesInForce(russian, settings), "Правила: Гонконг");
    }

    TEST(RulePresetWordsTest, ANameWithNoRowIsShownAsItselfAndHasNoLine) {
        const UIStrings& strings = ShippedWords();
        EXPECT_EQ(FindRulePresetWords("my-house"), nullptr);
        EXPECT_EQ(RulePresetName(strings, "my-house"), "my-house");
        EXPECT_EQ(RulePresetLine(strings, "my-house"), "");
        EXPECT_NE(RulePresetLine(strings, "hong-kong"), "");
    }

}  // namespace BECore::Mahjong::Tests
