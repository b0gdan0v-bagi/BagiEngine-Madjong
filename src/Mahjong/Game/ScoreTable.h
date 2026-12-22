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

    /// What the doubles of a table's lines count. A table in `Fan` has no points of its own: `totals.raw` is the table of fan to points.
    /// No formula reads it; it says how a line and a hand are written (`Table/`).
    CORE_ENUM(ScoreUnit, uint8_t,
              Points,  // the lines carry points and doubles
              Fan,     // the doubles of a line are fan
              Han)     // the doubles of a line are han, beside points that are fu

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

    /// When a seat may win and what its win has to come to, in the order they are asked (`RuleQuestions.h`).
    struct ScoreWinFormulas {
        /// Whether the seat may win this way at all
        ScoreFormula<bool> may;
        /// Whether a win has to be scored to be allowed
        ScoreFormula<bool> minimumAsked;
        /// Whether the scored win is enough; asked only where `minimumAsked` holds
        ScoreFormula<bool> minimumMet;
    };

    /// Who may take another seat's tile.
    struct ScoreClaimFormulas {
        /// A discard, for a chow
        ScoreFormula<bool> chow;
        /// The tile added to a kong, to win with it
        ScoreFormula<bool> robKong;
    };

    /**
     * @brief The score table of a rule set: when a seat may win and claim, which lines a hand has, what each is worth, what they come
     *        to and what the seats then pay each other.
     *
     * Data compiled against the facts of `ScoreFacts.h` (`Rules/` reads and compiles it; `Game/` knows no file). A table is never
     * changed once it is made and is shared by pointer. Its formulas are asked for any input and what they answer is not bounded:
     * whoever asks clamps it.
     */
    struct ScoreRuleTable {
        /// The rows of each group, in line order
        Array<Vector<ScoreLineRow>, kScoreGroupCount> groups;
        /// In priority order: a winner scores the first row that holds, or every one under `limitsStack`
        Vector<ScoreLimitRow> limits;
        /// The scores of the limit rows that hold add up. Part of the canonical text only when on
        bool limitsStack = false;
        ScoreTotalFormulas totals;
        /// Part of the canonical text only when it is not `Points`, so a table in points has the digest it had before the unit existed
        ScoreUnit unit = ScoreUnit::Points;
        /// What one seat gives another after a won hand, asked of every ordered pair of seats (`Settle`)
        ScoreFormula<int32_t> payment;
        ScoreWinFormulas win;
        ScoreClaimFormulas claim;
        /// Every row, limit row and formula of its own in one text, which does not depend on how the data was laid out: tables with other rows give
        /// other texts
        String canonicalText;
        /// `StringUtils::GetHash` of `canonicalText`
        uint64_t digest = 0;

        [[nodiscard]] const Vector<ScoreLineRow>& Rows(ScoreGroup group) const noexcept {
            return groups[static_cast<size_t>(group)];
        }
    };

    /// The digest of the score table that the rule hashes logs carry were made with: `RulesHash` leaves a table that has it out. It
    /// is changed only when the text of the classic table changes and what it decides does not; a classic table that decides
    /// otherwise has to move the hashes.
    inline constexpr uint64_t kClassicScoreTableDigest = 0x4d54055b823c2cb7;

    /// The table of the classic rules, read from the compiled-in classic preset file at the first call (safe from several threads; not
    /// for static initializers). Null, with an error in the log, if it does not read. Defined in `Rules/`.
    [[nodiscard]] const ScoreRuleTable* ClassicScoreTable() noexcept;

    /// The table `rules` score by: their own, else the classic's. Null only when the classic's does not read, and such rules are not
    /// playable. Defined in `Rules/`.
    [[nodiscard]] const ScoreRuleTable* ScoreTableOf(const RuleSet& rules) noexcept;

    /// What the doubles of the lines of `rules` count; `Points` for rules with no table of their own that says otherwise.
    [[nodiscard]] inline ScoreUnit ScoreUnitOf(const RuleSet& rules) noexcept {
        const ScoreRuleTable* const table = ScoreTableOf(rules);
        return table != nullptr ? table->unit : ScoreUnit::Points;
    }

    /// The scope the formulas of the rows of `group` are compiled against.
    [[nodiscard]] ScoreScope ScoreScopeOf(ScoreGroup group) noexcept;

    /// The rows of `group` are asked about a winning hand only.
    [[nodiscard]] bool IsWinnerGroup(ScoreGroup group) noexcept;

    /// Whether the scope of `group` has the tile `source` names.
    [[nodiscard]] bool OffersTileSource(ScoreGroup group, ScoreTileSource source) noexcept;

}  // namespace BECore::Mahjong
