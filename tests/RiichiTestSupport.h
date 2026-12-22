#pragma once

#include <BECore/File/File.h>
#include <BECore/File/Path.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ScoreTestSupport.h>

// The draft preset `riichi` is no shipped one, so its file is read from the source tree.
namespace BECore::Mahjong::Tests {

    inline Path RiichiPresetPath() {
        return Path(__FILE__).Parent().Parent() / "tools" / "rules" / "MahjongRulesRiichi.xml";
    }

    /// The preset of the file over the shipped ones, read at the first call; the classic's values with a failed expectation when it
    /// does not read.
    inline const RulePreset& RiichiPreset() {
        static const RulePreset preset = [] {
            const auto text = ReadTextFile(RiichiPresetPath().View());
            if (!text) {
                ADD_FAILURE() << text.error().c_str();
                return RulePreset{};
            }
            const auto parsed = ParseRulePreset(*text, ShippedRulePresets());
            if (!parsed) {
                ADD_FAILURE() << parsed.error().c_str();
                return RulePreset{};
            }
            return *parsed;
        }();
        return preset;
    }

    inline MahjongSettings RiichiSettings() {
        MahjongSettings settings;
        ApplyPreset(settings, RiichiPreset());
        return settings;
    }

    /// `input` scored under riichi.
    inline ScoreInput UnderRiichi(ScoreInput input) {
        input.rules = RiichiPreset().rules;
        input.limit = RiichiPreset().rules.limit;
        return input;
    }

}  // namespace BECore::Mahjong::Tests
