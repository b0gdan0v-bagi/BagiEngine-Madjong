#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <BECore/Values/Context.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /*
     * The facts of a hand: what a formula of the score table (`ScoreTable.h`) reads. Each is an object at a level of a context
     * and the formulas name its fields (`hand.winning.rank`), so a field renamed here breaks the data that reads it. Every scope
     * (`ScoreScope`) declares only its own levels: a formula that reads another one is refused when it is compiled.
     * **No peeking:** every fact of a hand comes from one seat's `ScoreInput`, a payment's from the seats' scores and the public end
     * of the hand, a condition's from what the asking seat knows; no level holds a model.
     */

    /// One tile as a formula reads it. "No tile" is the default: not valid, an empty notation, no flag set.
    struct ScoreTileFacts {
        BE_CLASS(ScoreTileFacts)

        BE_REFLECT_FIELD bool valid = false;
        /// The notation (`'Rd'`): how a formula names a tile
        BE_REFLECT_FIELD PoolString notation;
        BE_REFLECT_FIELD TileSuit suit = TileSuit::None;
        /// 0 for a tile of no suit
        BE_REFLECT_FIELD int32_t rank = 0;
        BE_REFLECT_FIELD bool suited = false;
        BE_REFLECT_FIELD bool simple = false;
        BE_REFLECT_FIELD bool terminal = false;
        BE_REFLECT_FIELD bool honour = false;
        BE_REFLECT_FIELD bool wind = false;
        BE_REFLECT_FIELD bool dragon = false;
        BE_REFLECT_FIELD bool green = false;
        /// The number of the wind a flower or a season matches (0 East .. 3 North), -1 for any other tile
        BE_REFLECT_FIELD int32_t bonusNumber = -1;
        /// The tile itself, for the line about it: not reflected, a formula names a tile by `notation`
        Tile tile;
    };

    /// One set of a reading: a chow, a pung or a kong. `concealed` says whether it was made without a claim.
    struct ScoreSetFacts {
        BE_CLASS(ScoreSetFacts)

        BE_REFLECT_FIELD MeldKind kind = MeldKind::Pung;
        BE_REFLECT_FIELD bool concealed = false;
        /// The lowest tile of a chow, the tile of a pung or kong
        BE_REFLECT_FIELD ScoreTileFacts first;
    };

    /// Where a reading places the winning tile, and so what the hand waited on.
    CORE_ENUM(WaitShape, uint8_t,
              None,     // the reading places no winning tile
              Ryanmen,  // either end of a chow
              Kanchan,  // the middle of a chow
              Penchan,  // the 3 of 123, the 7 of 789
              Shanpon,  // one of two pairs, into a pung
              Tanki)    // the pair

    /// One way to read the hand as sets and a pair.
    struct ScoreReadingFacts {
        BE_CLASS(ScoreReadingFacts)

        /// A hand a play can reach has no more sets than the inline room; any other input still reads
        BE_REFLECT_FIELD SmallVector<ScoreSetFacts, kSetsInHand> sets;
        /// "No tile" for a reading with no pair
        BE_REFLECT_FIELD ScoreTileFacts pair;
        /// Four sets and a pair
        BE_REFLECT_FIELD bool complete = false;
        /// `None` unless `RuleSet::waitShapes` is on
        BE_REFLECT_FIELD WaitShape wait = WaitShape::None;
    };

    /// The most tiles a seat of a hand holds, melds included: four kongs and the pair.
    inline constexpr int kScoreHeldTiles = kSetsInHand * kTilesPerKong + kTilesInPair;
    /// The readings a hand holds without an allocation; some hands read in more ways.
    inline constexpr int kScoreInlineReadings = 4;

    /// The seat's hand and how it ended: the same for every row asked about it.
    struct ScoreHandFacts {
        BE_CLASS(ScoreHandFacts)

        BE_REFLECT_FIELD bool won = false;
        /// The fields from `source` to `winning` mean something only in a won hand
        BE_REFLECT_FIELD WinSource source = WinSource::SelfDraw;
        BE_REFLECT_FIELD bool loose = false;
        BE_REFLECT_FIELD bool lastLiveTile = false;
        /// No claim, kong or further own discard since the seat declared
        BE_REFLECT_FIELD bool ippatsu = false;
        /// Declared with the first own discard, before any claim or kong
        BE_REFLECT_FIELD bool doubleCalling = false;
        /// A self-draw before the winner's first discard, with no claim or kong made
        BE_REFLECT_FIELD bool firstTurn = false;
        /// Won on a discard when no live tile was left
        BE_REFLECT_FIELD bool lastDiscard = false;
        BE_REFLECT_FIELD ScoreTileFacts winning;
        /// The notations of the wind tiles of the seat and of the round
        BE_REFLECT_FIELD PoolString seatWindTile;
        BE_REFLECT_FIELD PoolString roundWindTile;
        /// What `ScoreTileFacts::bonusNumber` is compared with
        BE_REFLECT_FIELD int32_t seatWindNumber = 0;
        BE_REFLECT_FIELD int32_t roundWindNumber = 0;
        BE_REFLECT_FIELD bool callingDeclared = false;
        /// The discards the seat had made when it declared
        BE_REFLECT_FIELD int32_t callingAtDiscardCount = 0;
        /// The winner waited on one kind alone and won on it
        BE_REFLECT_FIELD bool onlyWinningTile = false;
        /// Copies of the winning kind lying open, the winning tile itself not counted
        BE_REFLECT_FIELD int32_t visibleWinningCopies = 0;
        /// How many suits the held tiles are of
        BE_REFLECT_FIELD int32_t suits = 0;
        /// A wind or a dragon is among the held tiles
        BE_REFLECT_FIELD bool honours = false;
        /// The concealed tiles of a hand with no meld make the shape
        BE_REFLECT_FIELD bool sevenPairs = false;
        BE_REFLECT_FIELD bool thirteenOrphans = false;
        /// The melds the seat made by a claim: a concealed kong is none, and a set the winning discard completes is no meld
        BE_REFLECT_FIELD int32_t openMelds = 0;
        /// The flower and the season tiles of the seat, 0..4 each for a hand of the tile set (the input's own count otherwise)
        BE_REFLECT_FIELD int32_t flowers = 0;
        BE_REFLECT_FIELD int32_t seasons = 0;
        /// The held tiles the indicators point at, counted once per indicator
        BE_REFLECT_FIELD int32_t dora = 0;
        BE_REFLECT_FIELD int32_t uraDora = 0;
        /// The red fives the seat holds, concealed and in its melds; one an indicator points at counts in `dora` too
        BE_REFLECT_FIELD int32_t redDora = 0;
        /// Every tile of the seat's hand and melds, no bonus tile
        BE_REFLECT_FIELD SmallVector<ScoreTileFacts, kScoreHeldTiles> held;
        BE_REFLECT_FIELD SmallVector<ScoreReadingFacts, kScoreInlineReadings> readings;
    };

    /// The lines of the reading being scored, as far as they are written.
    struct ScoreLinesFacts {
        BE_CLASS(ScoreLinesFacts)

        /// The points of the lines before the row asked
        BE_REFLECT_FIELD int32_t points = 0;
    };

    /// What the lines come to. The totals are evaluated in the order of the last three fields, each result stored for the next.
    struct ScoreTotalFacts {
        BE_CLASS(ScoreTotalFacts)

        BE_REFLECT_FIELD int32_t points = 0;
        BE_REFLECT_FIELD int32_t doubles = 0;
        /// How many of `doubles` the dora lines gave: a hand with no more has no yaku
        BE_REFLECT_FIELD int32_t dora = 0;
        /// The setting of the match, as given (not rounded)
        BE_REFLECT_FIELD int32_t limit = 0;
        BE_REFLECT_FIELD int32_t raw = 0;
        BE_REFLECT_FIELD int32_t cap = 0;
    };

    /// One payment of a won hand: what `payer` is asked to give `payee`.
    struct ScorePayFacts {
        BE_CLASS(ScorePayFacts)

        /// The scores of the two seats
        BE_REFLECT_FIELD int32_t payerScore = 0;
        BE_REFLECT_FIELD int32_t payeeScore = 0;
        BE_REFLECT_FIELD bool payerEast = false;
        BE_REFLECT_FIELD bool payeeEast = false;
        BE_REFLECT_FIELD bool payerWins = false;
        BE_REFLECT_FIELD bool payeeWins = false;
        /// The hand was won on this payer's discard or on the tile robbed from its kong
        BE_REFLECT_FIELD bool payerGaveWin = false;
        BE_REFLECT_FIELD bool selfDraw = false;
    };

    /// A seat that is about to win, as far as whether it may is asked.
    struct ScoreCallFacts {
        BE_CLASS(ScoreCallFacts)

        /// The seat has declared its calling hand
        BE_REFLECT_FIELD bool callingDeclared = false;
        BE_REFLECT_FIELD WinSource source = WinSource::SelfDraw;
    };

    /// What the win a minimum is asked of comes to; a limit hand has no points and no doubles.
    struct ScoreScoredFacts {
        BE_CLASS(ScoreScoredFacts)

        BE_REFLECT_FIELD int32_t points = 0;
        BE_REFLECT_FIELD int32_t doubles = 0;
        BE_REFLECT_FIELD int32_t score = 0;
    };

    /// A seat that wants another seat's tile: a discard, or the tile added to a kong.
    struct ScoreClaimFacts {
        BE_CLASS(ScoreClaimFacts)

        /// The claimant is the next seat after the one the tile comes from
        BE_REFLECT_FIELD bool fromPrevious = false;
    };

    /// Where a formula of the table stands, which decides the levels it may read.
    CORE_ENUM(ScoreScope, uint8_t,
              Hand,          // rules, hand, lines
              Set,           // rules, hand, lines, set
              Pair,          // rules, hand, tile; no lines: these rows also choose a standing hand's pair, before there is any line
              Bonus,         // rules, hand, lines, tile
              Shape,         // rules, hand, lines, reading
              Limit,         // rules, hand, total
              Totals,        // rules, total
              Payment,       // rules, pay
              MayWin,        // rules, call
              MinimumAsked,  // rules
              MinimumMet,    // rules, scored
              Claim)         // rules, claim

    /// The levels of `scope`, what its formulas are compiled against. Lives as long as the process; not for static initializers (the
    /// types of the facts register in theirs).
    [[nodiscard]] const ContextDecl& ScoreScopeDecl(ScoreScope scope);

    // The context of each scope, over objects it holds the addresses of: they have to outlive it. One may be filled and changed while
    // the context is in use.

    [[nodiscard]] Context MakeScoreHandContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines);
    [[nodiscard]] Context MakeScoreSetContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreSetFacts& set);
    [[nodiscard]] Context MakeScorePairContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreTileFacts& tile);
    [[nodiscard]] Context MakeScoreBonusContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreTileFacts& tile);
    [[nodiscard]] Context MakeScoreShapeContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreReadingFacts& reading);
    [[nodiscard]] Context MakeScoreLimitContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreTotalFacts& total);
    [[nodiscard]] Context MakeScoreTotalsContext(const RuleSet& rules, const ScoreTotalFacts& total);
    [[nodiscard]] Context MakeScorePaymentContext(const RuleSet& rules, const ScorePayFacts& pay);
    [[nodiscard]] Context MakeScoreMayWinContext(const RuleSet& rules, const ScoreCallFacts& call);
    [[nodiscard]] Context MakeScoreMinimumAskedContext(const RuleSet& rules);
    [[nodiscard]] Context MakeScoreMinimumMetContext(const RuleSet& rules, const ScoreScoredFacts& scored);
    [[nodiscard]] Context MakeScoreClaimContext(const RuleSet& rules, const ScoreClaimFacts& claim);

    /// The facts of a tile, "no tile" for an invalid one. All are made at the first call and live as long as the process, so a later
    /// call neither allocates nor interns.
    [[nodiscard]] const ScoreTileFacts& ScoreTileFactsOf(Tile tile);

    /// Writes the two winds of a seat's hand, as the numbers and the notations a formula compares them by.
    void SetScoreHandWinds(ScoreHandFacts& hand, Wind seatWind, Wind roundWind);

}  // namespace BECore::Mahjong
