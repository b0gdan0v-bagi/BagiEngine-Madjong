#pragma once

#include <BECore/Values/Value.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/ScoreFacts.h>

namespace BECore::Mahjong {

    /// The families of score lines, in the order a score holds them; a table has the rows of each.
    CORE_ENUM(ScoreGroup, uint8_t,
              Winner,         // the winner's points
              SetPoints,      // asked once per set of a reading
              Pair,           // asked about the pair
              BonusPoints,    // asked once per flower or season
              SetDoubles,     // asked once per set of a reading
              Suits,          // about the suits of the hand
              BonusDoubles,   // asked once per flower or season
              Shape,          // the winner's doubles about the reading
              Circumstances)  // the winner's doubles about how the hand ended

    inline constexpr size_t kScoreGroupCount = EnumUtils<ScoreGroup>::Count();

    /// The tile a line is about, named by its row.
    CORE_ENUM(ScoreTileSource, uint8_t,
              None,     // the line is about the whole hand
              Set,      // the first tile of the set asked about
              Tile,     // the pair or bonus tile asked about
              Pair,     // the pair of the reading asked about
              Winning)  // the winning tile

    /// A formula of a table: what it computes and the text it was compiled from (empty when the data gave none).
    template <typename T>
    struct ScoreFormula {
        String text;
        Value<T> value;
    };

    /// One row of a group: the line of `kind` is written where `when` holds and the line is worth something.
    struct ScoreLineRow {
        ScoreKind kind = ScoreKind::Win;
        ScoreTileSource tile = ScoreTileSource::None;
        /// True with no text
        ScoreFormula<bool> when{.value = true};
        /// 0 with no text, as `doubles`
        ScoreFormula<int32_t> points;
        ScoreFormula<int32_t> doubles;
    };

    /// A hand that scores its own number instead of its lines.
    struct ScoreLimitRow {
        ScoreKind kind = ScoreKind::Win;
        /// True with no text
        ScoreFormula<bool> when{.value = true};
        ScoreFormula<int32_t> score;
    };

    /// What the points and doubles of a reading come to, in the order of evaluation (`ScoreTotalFacts`).
    struct ScoreTotalFormulas {
        ScoreFormula<int32_t> raw;
        ScoreFormula<int32_t> cap;
        ScoreFormula<int32_t> score;
    };

    /**
     * @brief The score table of a rule set: which lines a hand has, what each is worth and what they come to.
     *
     * Data compiled against the facts of `ScoreFacts.h` (`Rules/` reads and compiles it; `Game/` knows no file). A table is never
     * changed once it is made and is shared by pointer. Its formulas are asked for any input and what they answer is not bounded:
     * the scorer clamps it.
     */
    struct ScoreRuleTable {
        /// The rows of each group, in line order
        Array<Vector<ScoreLineRow>, kScoreGroupCount> groups;
        /// In priority order: a winner scores the first row that holds
        Vector<ScoreLimitRow> limits;
        ScoreTotalFormulas totals;
        /// Every row, limit row and total in one text, which does not depend on how the data was laid out: tables with other rows give
        /// other texts
        String canonicalText;
        /// `StringUtils::GetHash` of `canonicalText`
        uint64_t digest = 0;

        [[nodiscard]] const Vector<ScoreLineRow>& Rows(ScoreGroup group) const noexcept {
            return groups[static_cast<size_t>(group)];
        }
    };

    /// The scope the formulas of the rows of `group` are compiled against.
    [[nodiscard]] ScoreScope ScoreScopeOf(ScoreGroup group) noexcept;

    /// The rows of `group` are asked about a winning hand only.
    [[nodiscard]] bool IsWinnerGroup(ScoreGroup group) noexcept;

    /// Whether the scope of `group` has the tile `source` names.
    [[nodiscard]] bool OffersTileSource(ScoreGroup group, ScoreTileSource source) noexcept;

}  // namespace BECore::Mahjong
