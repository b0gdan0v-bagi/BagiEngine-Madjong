#pragma once

#include <BECore/File/Path.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    /// The file of the shipped preset `riichi` in the source tree, for a tool that is given a path.
    inline Path RiichiPresetPath() {
        return Path(__FILE__).Parent().Parent() / "config" / "rules" / "MahjongRulesRiichi.xml";
    }

    /// The shipped preset `riichi`; the classic's values with a failed expectation when it is not there.
    inline const RulePreset& RiichiPreset() {
        const RulePreset* preset = FindRulePreset("riichi");
        if (preset == nullptr) {
            ADD_FAILURE() << "no shipped preset riichi";
            static const RulePreset none;
            return none;
        }
        return *preset;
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
