#pragma once

#include <Mahjong/Game/RuleSet.h>

namespace BECore::Mahjong {

    /// Hands in a full match and in a short one under rules that bring no length (a match is played over `handsPerMatch` hands).
    inline constexpr int kFullMatchHands = 16;
    inline constexpr int kShortMatchHands = 8;
    /// The length of a match as a player asks for it; its number of hands is the rules' (`MatchHandsOf`).
    CORE_ENUM(MatchLength, uint8_t, Full, Short);

    /// The hands of a match of that length under rules that bring none: the numbers the prefs and the `Setup` form name the choice by.
    [[nodiscard]] constexpr int DefaultHandsOf(MatchLength length) noexcept {
        return length == MatchLength::Short ? kShortMatchHands : kFullMatchHands;
    }

    /// The hands of a match of that length under `rules`: of rules that bring a length (`RuleSet::handsPerMatch`), that or half of it.
    [[nodiscard]] constexpr int MatchHandsOf(const RuleSet& rules, MatchLength length) noexcept {
        if (rules.handsPerMatch <= 0) {
            return DefaultHandsOf(length);
        }
        return length == MatchLength::Short ? rules.handsPerMatch / 2 : rules.handsPerMatch;
    }

    /// The length `hands` stands for under `rules`; none for another number.
    [[nodiscard]] inline Optional<MatchLength> MatchLengthOf(const RuleSet& rules, int64_t hands) noexcept {
        for (const MatchLength length : {MatchLength::Full, MatchLength::Short}) {
            if (MatchHandsOf(rules, length) == hands) {
                return length;
            }
        }
        return {};
    }

    /// The rounds of a match, one per wind: the round wind of the hand number `n` is `Wind(n / HandsPerRound(settings))` (`Match.h`).
    inline constexpr int kRoundsPerMatch = 4;
    /// The default limit of a hand in points.
    inline constexpr int kDefaultLimit = 500;
    /// The points each seat starts a match with.
    inline constexpr int kStartingScore = 2000;
    /// The name of the classic rules, the preset of settings that name none (`RulesNameOf`).
    inline constexpr StringView kClassicRulesName = "classic";

    /// The bounds of a playable match (`IsPlayable`, `Match::Start`): what a seat's points can reach is then below the largest `int`
    /// whatever the settings are (the proof is a `static_assert` in `Match.cpp`), so the arithmetic of a settlement never saturates.
    /// No reader of a save, a log or a request needs a copy of them: all reach `Match::Start`.
    inline constexpr int kMaxHandsPerMatch = kFullMatchHands;
    inline constexpr int kMaxLimit = 1'000'000;
    inline constexpr int kMaxScore = 100'000'000;
    /// Under `RuleSet::dealerRepeats` the deal of this number ends the match, so that repeats cannot go on for ever.
    inline constexpr int kMaxDealsPerMatch = 100;

    /**
     * @brief The options of a game. A hand uses `flowers` and `rules` (and its scoring `limit`); the match (`Match.h`) uses
     *        `handsPerMatch`, `replayDrawnHand` and `startingScore`.
     */
    struct MahjongSettings {
        /// A positive multiple of 4 up to `kMaxHandsPerMatch` (the game offers `kFullMatchHands` or `kShortMatchHands`).
        int handsPerMatch = kFullMatchHands;
        /// Play with the flower and season tiles: the one switch of the tile set a hand reads. Has to be on under rules that have them
        /// (`RuleSet::flowers`); other rules may have it turned on too.
        bool flowers = false;
        /// A drawn hand is replayed by the same East instead of counting towards handsPerMatch.
        bool replayDrawnHand = true;
        /// The most a hand can pay, in points (scoring uses it rounded down by `RuleSet::rounding`, `LimitCap`); `0..kMaxLimit`.
        int limit = kDefaultLimit;
        /// The points of each seat when the match starts; within `+-kMaxScore`.
        int startingScore = kStartingScore;
        /// The numbers and switches of the play; the classic rules by default.
        RuleSet rules;
        /// The preset `rules` come from (`src/Mahjong/Rules`), the name a log and a save carry; **the classic is stored as empty**.
        /// Whoever changes `rules` keeps it true: a log whose rules are not those of the name is refused when it is read.
        PoolString rulesName;
    };

    [[nodiscard]] constexpr StringView RulesNameOf(const MahjongSettings& settings) noexcept {
        return settings.rulesName.Empty() ? kClassicRulesName : settings.rulesName.ToStringView();
    }

}  // namespace BECore::Mahjong
