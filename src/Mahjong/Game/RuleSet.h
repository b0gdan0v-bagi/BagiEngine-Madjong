#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>

namespace BECore::Mahjong {

    /*
     * The rules of play that are data: `RuleSet`, a member of `MahjongSettings`. The classic rules are its defaults, the constants
     * below. What a scoring pattern is lives in the score table (`ScoreTable.h`, a row of the preset's `<table>`); what a set is and
     * which shapes win stay code.
     *
     * Plain numbers, switches and one pointer to the shared score table (no string, no list): the rules are copied with the settings of
     * every hand.
     */

    struct ScoreRuleTable;

    // ----- the classic points -----

    /// For winning, and for the winning tile drawn from the wall (a loose tile too), and for the only possible winning tile.
    inline constexpr int kWinPoints = 20;
    inline constexpr int kWinTileFromWallPoints = 2;
    inline constexpr int kOnlyWinningTilePoints = 2;
    /// A pung of simples (2..8) laid open; every other pung is this times a factor below.
    inline constexpr int kOpenSimplePungPoints = 2;
    /// A pung of terminals, winds or dragons is worth this times more than a pung of simples.
    inline constexpr int kHonourPointsFactor = 2;
    /// A concealed pung or kong is worth this times more than an open one.
    inline constexpr int kConcealedPointsFactor = 2;
    /// A kong is worth this times more than the pung of the same tile.
    inline constexpr int kKongPointsFactor = 4;
    /// A pair of dragons, of the own wind and of the round wind is worth this each (the sum when one pair is several).
    inline constexpr int kPairPoints = 2;
    inline constexpr int kBonusPoints = 4;

    // ----- the classic doubles of every seat (each is x2) -----

    inline constexpr int kDragonSetDoubles = 1;
    inline constexpr int kOwnWindSetDoubles = 1;
    inline constexpr int kRoundWindSetDoubles = 1;
    inline constexpr int kOneSuitWithHonoursDoubles = 1;
    inline constexpr int kOneSuitNoHonoursDoubles = 3;
    /// A bonus tile of the own wind's number, and one of the round wind's (a tile that is both doubles twice).
    inline constexpr int kOwnBonusDoubles = 1;
    inline constexpr int kRoundBonusDoubles = 1;

    // ----- the classic doubles of the winner (a line each) -----

    inline constexpr int kOnlyPungsDoubles = 1;
    inline constexpr int kNoPointsDoubles = 1;
    inline constexpr int kLooseTileDoubles = 1;
    inline constexpr int kLastTileDoubles = 1;
    inline constexpr int kRobbedKongDoubles = 1;
    inline constexpr int kLittleFourWindsDoubles = 2;
    inline constexpr int kLittleThreeDragonsDoubles = 1;
    inline constexpr int kTerminalsOrHonoursEverywhereDoubles = 1;
    inline constexpr int kFullyConcealedDoubles = 1;
    inline constexpr int kSeveralKongsDoubles = 1;
    inline constexpr int kObviouslyLastDoubles = 1;
    inline constexpr int kCallingFirstHandDoubles = 1;

    // ----- the rest of the classic -----

    /// A score is a multiple of this.
    inline constexpr int kScoreRounding = 10;
    /// A hand with at least this many kongs doubles (all four is a limit hand).
    inline constexpr int kSeveralKongsCount = 2;
    /// The winning tile is obviously the last of its four when at least this many other copies lie open.
    inline constexpr int kObviouslyLastCopies = 3;
    /// Every payment between two seats of which one is East is this times larger: East pays and receives double.
    inline constexpr int kEastPaymentFactor = 2;

    // ----- the bounds of a playable rule set (`IsPlayable`) -----

    /// With the largest factors the sets of a hand come to tens of millions of points, far inside an `int`.
    inline constexpr int kMaxRulePoints = 1000;
    inline constexpr int kMaxRuleFactor = 16;
    /// With this many doubles one point is already past the largest `int`.
    inline constexpr int kMaxRuleDoubles = 31;
    inline constexpr int kMaxScoreRounding = 1000;
    /// What the bound of a seat's points is proved with (`Match.cpp`).
    inline constexpr int kMaxEastPaymentFactor = 8;

    /// The points of the score lines, and the factors of a set's points.
    struct ScorePoints {
        BE_CLASS(ScorePoints)

        BE_REFLECT_FIELD int win = kWinPoints;
        BE_REFLECT_FIELD int winTileFromWall = kWinTileFromWallPoints;
        BE_REFLECT_FIELD int onlyWinningTile = kOnlyWinningTilePoints;
        BE_REFLECT_FIELD int openSimplePung = kOpenSimplePungPoints;
        BE_REFLECT_FIELD int honourFactor = kHonourPointsFactor;
        BE_REFLECT_FIELD int concealedFactor = kConcealedPointsFactor;
        BE_REFLECT_FIELD int kongFactor = kKongPointsFactor;
        BE_REFLECT_FIELD int pair = kPairPoints;
        BE_REFLECT_FIELD int bonus = kBonusPoints;

        bool operator==(const ScorePoints&) const = default;
    };

    /// The doubles of each score line, named after its `ScoreKind`; 0 switches the double off.
    struct ScoreDoubles {
        BE_CLASS(ScoreDoubles)

        BE_REFLECT_FIELD int dragonSet = kDragonSetDoubles;
        BE_REFLECT_FIELD int ownWindSet = kOwnWindSetDoubles;
        BE_REFLECT_FIELD int roundWindSet = kRoundWindSetDoubles;
        BE_REFLECT_FIELD int oneSuitWithHonours = kOneSuitWithHonoursDoubles;
        BE_REFLECT_FIELD int oneSuitNoHonours = kOneSuitNoHonoursDoubles;
        BE_REFLECT_FIELD int ownBonus = kOwnBonusDoubles;
        BE_REFLECT_FIELD int roundBonus = kRoundBonusDoubles;
        BE_REFLECT_FIELD int onlyPungs = kOnlyPungsDoubles;
        BE_REFLECT_FIELD int noPoints = kNoPointsDoubles;
        BE_REFLECT_FIELD int looseTile = kLooseTileDoubles;
        BE_REFLECT_FIELD int lastTile = kLastTileDoubles;
        BE_REFLECT_FIELD int robbedKong = kRobbedKongDoubles;
        BE_REFLECT_FIELD int littleFourWinds = kLittleFourWindsDoubles;
        BE_REFLECT_FIELD int littleThreeDragons = kLittleThreeDragonsDoubles;
        BE_REFLECT_FIELD int terminalsOrHonoursEverywhere = kTerminalsOrHonoursEverywhereDoubles;
        BE_REFLECT_FIELD int fullyConcealed = kFullyConcealedDoubles;
        BE_REFLECT_FIELD int severalKongs = kSeveralKongsDoubles;
        BE_REFLECT_FIELD int obviouslyLast = kObviouslyLastDoubles;
        BE_REFLECT_FIELD int callingFirstHand = kCallingFirstHandDoubles;

        bool operator==(const ScoreDoubles&) const = default;
    };

    /// A switch per limit hand, named after its `ScoreKind`.
    struct LimitHandRules {
        BE_CLASS(LimitHandRules)

        BE_REFLECT_FIELD bool concealedPungsOneSuit = true;
        BE_REFLECT_FIELD bool honoursOnly = true;
        BE_REFLECT_FIELD bool terminalsOnly = true;
        BE_REFLECT_FIELD bool allGreen = true;
        BE_REFLECT_FIELD bool sevenPairsHonours = true;
        BE_REFLECT_FIELD bool sevenPairsOneSuit = true;
        BE_REFLECT_FIELD bool bigThreeDragons = true;
        BE_REFLECT_FIELD bool bigFourWinds = true;
        BE_REFLECT_FIELD bool fourKongs = true;
        BE_REFLECT_FIELD bool thirteenOrphans = true;
        BE_REFLECT_FIELD bool lastTileOneDot = true;
        BE_REFLECT_FIELD bool looseTileFiveDots = true;

        bool operator==(const LimitHandRules&) const = default;
    };

    /// The procedure of a hand.
    struct PlayRules {
        BE_CLASS(PlayRules)

        /// A self-draw and a claim of mahjong need the calling hand declared.
        BE_REFLECT_FIELD bool callingRequired = true;
        /// The next seat may claim a discard for a chow.
        BE_REFLECT_FIELD bool chowAllowed = true;
        /// A pung upgraded to a kong may be taken for a mahjong.
        BE_REFLECT_FIELD bool robbingKongAllowed = true;
        /// The least score a win must come to; 0: any. A match takes no more than a hand can score (`IsPlayable(MahjongSettings)`).
        BE_REFLECT_FIELD int minimumScore = 0;

        bool operator==(const PlayRules&) const = default;
    };

    struct RuleSet {
        BE_CLASS(RuleSet)

        BE_REFLECT_FIELD ScorePoints points;
        BE_REFLECT_FIELD ScoreDoubles doubles;
        BE_REFLECT_FIELD LimitHandRules limitHands;
        BE_REFLECT_FIELD PlayRules play;
        /// A score is rounded up to a multiple of this, the limit down to one.
        BE_REFLECT_FIELD int rounding = kScoreRounding;
        BE_REFLECT_FIELD int severalKongsCount = kSeveralKongsCount;
        BE_REFLECT_FIELD int obviousCopies = kObviouslyLastCopies;
        BE_REFLECT_FIELD int eastPaymentFactor = kEastPaymentFactor;
        /// The preset plays with the flower and season tiles. A hand reads `MahjongSettings::flowers`, which has to be on with this one.
        BE_REFLECT_FIELD bool flowers = false;
        /// The score table (`ScoreTable.h`), not reflected: **null means the classic's** (`ScoreTableOf`), which is never stored here,
        /// so rules with equal tables are equal. A table is shared and lives as long as the process.
        const ScoreRuleTable* table = nullptr;

        bool operator==(const RuleSet&) const = default;
    };

    /// Every number of `rules` is inside its bound, so that no score of a hand leaves an `int`, and the rules have a score table. A
    /// match starts with playable rules only (`IsPlayable(MahjongSettings)`).
    [[nodiscard]] bool IsPlayable(const RuleSet& rules) noexcept;

    /**
     * @brief A hash of `rules`, the same on every platform: how a log tells that a preset still means what it meant.
     *
     * FNV-1a over the name and the value of each reflected field in declaration order, so renaming or reordering a field moves every
     * hash. **A field added later is left out of the hash while it holds the value that keeps the old play**, so that the hashes in
     * older logs stay valid. The canonical text of the score table follows, except for a table with `kClassicScoreTableDigest`.
     */
    [[nodiscard]] uint64_t RulesHash(const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
