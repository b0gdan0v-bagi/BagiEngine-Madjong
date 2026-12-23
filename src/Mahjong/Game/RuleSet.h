#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>

namespace BECore::Mahjong {

    /*
     * The rules of play that are data: `RuleSet`, a member of `MahjongSettings`. What a scoring pattern is lives in the score table
     * (`ScoreTable.h`, a row of the preset's `<table>`); what a set is and which shapes win stay code.
     *
     * No value of a rule set is written here: the classic ones are those of its preset file (`ClassicRules`), a default `RuleSet` is
     * a copy of them, and each of its four structs made on its own holds nothing (0, off).
     *
     * Plain numbers, switches and one pointer to the shared score table (no string, no list): the rules are copied with the settings of
     * every hand.
     */

    struct ScoreRuleTable;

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

        BE_REFLECT_FIELD int win = 0;
        /// The winning tile drawn from the wall, a loose tile too
        BE_REFLECT_FIELD int winTileFromWall = 0;
        BE_REFLECT_FIELD int onlyWinningTile = 0;
        /// A pung of simples (2..8) laid open; every other pung is this times a factor below
        BE_REFLECT_FIELD int openSimplePung = 0;
        /// A pung of terminals, winds or dragons is worth this times more than a pung of simples
        BE_REFLECT_FIELD int honourFactor = 0;
        /// A concealed pung or kong is worth this times more than an open one
        BE_REFLECT_FIELD int concealedFactor = 0;
        /// A kong is worth this times more than the pung of the same tile
        BE_REFLECT_FIELD int kongFactor = 0;
        /// A pair of dragons, of the own wind and of the round wind is worth this each (the sum when one pair is several)
        BE_REFLECT_FIELD int pair = 0;
        /// Per flower or season
        BE_REFLECT_FIELD int bonus = 0;

        bool operator==(const ScorePoints&) const = default;
    };

    /// The doubles of each score line (each is x2), named after its `ScoreKind`; 0 switches the double off.
    struct ScoreDoubles {
        BE_CLASS(ScoreDoubles)

        BE_REFLECT_FIELD int dragonSet = 0;
        BE_REFLECT_FIELD int ownWindSet = 0;
        BE_REFLECT_FIELD int roundWindSet = 0;
        BE_REFLECT_FIELD int oneSuitWithHonours = 0;
        BE_REFLECT_FIELD int oneSuitNoHonours = 0;
        /// A bonus tile of the own wind's number, and one of the round wind's (a tile that is both doubles twice)
        BE_REFLECT_FIELD int ownBonus = 0;
        BE_REFLECT_FIELD int roundBonus = 0;
        BE_REFLECT_FIELD int onlyPungs = 0;
        BE_REFLECT_FIELD int noPoints = 0;
        BE_REFLECT_FIELD int looseTile = 0;
        BE_REFLECT_FIELD int lastTile = 0;
        BE_REFLECT_FIELD int robbedKong = 0;
        BE_REFLECT_FIELD int littleFourWinds = 0;
        BE_REFLECT_FIELD int littleThreeDragons = 0;
        BE_REFLECT_FIELD int terminalsOrHonoursEverywhere = 0;
        BE_REFLECT_FIELD int fullyConcealed = 0;
        BE_REFLECT_FIELD int severalKongs = 0;
        BE_REFLECT_FIELD int obviouslyLast = 0;
        BE_REFLECT_FIELD int callingFirstHand = 0;

        bool operator==(const ScoreDoubles&) const = default;
    };

    /// A switch per limit hand, named after its `ScoreKind`.
    struct LimitHandRules {
        BE_CLASS(LimitHandRules)

        BE_REFLECT_FIELD bool concealedPungsOneSuit = false;
        BE_REFLECT_FIELD bool honoursOnly = false;
        BE_REFLECT_FIELD bool terminalsOnly = false;
        BE_REFLECT_FIELD bool allGreen = false;
        BE_REFLECT_FIELD bool sevenPairsHonours = false;
        BE_REFLECT_FIELD bool sevenPairsOneSuit = false;
        BE_REFLECT_FIELD bool bigThreeDragons = false;
        BE_REFLECT_FIELD bool bigFourWinds = false;
        BE_REFLECT_FIELD bool fourKongs = false;
        BE_REFLECT_FIELD bool thirteenOrphans = false;
        BE_REFLECT_FIELD bool lastTileOneDot = false;
        BE_REFLECT_FIELD bool looseTileFiveDots = false;

        bool operator==(const LimitHandRules&) const = default;
    };

    /// The procedure of a hand.
    struct PlayRules {
        BE_CLASS(PlayRules)

        /// A self-draw and a claim of mahjong need the calling hand declared.
        BE_REFLECT_FIELD bool callingRequired = false;
        /// The next seat may claim a discard for a chow.
        BE_REFLECT_FIELD bool chowAllowed = false;
        /// A pung upgraded to a kong may be taken for a mahjong.
        BE_REFLECT_FIELD bool robbingKongAllowed = false;
        /// The least score a win must come to; 0: any. A match takes no more than a hand can score (`IsPlayable(MahjongSettings)`).
        BE_REFLECT_FIELD int minimumScore = 0;

        bool operator==(const PlayRules&) const = default;
    };

    /// Chooses the constructor of the empty rule set (`kEmptyRules`).
    struct EmptyRulesTag {
        explicit EmptyRulesTag() = default;
    };
    inline constexpr EmptyRulesTag kEmptyRules{};

    struct RuleSet {
        BE_CLASS(RuleSet)

        /// The classic rules, a copy of `ClassicRules()`.
        RuleSet() noexcept;
        /// Every value 0 or off and `table` null: what the classic preset file is read into. No match starts with it.
        explicit RuleSet(EmptyRulesTag) noexcept {}

        BE_REFLECT_FIELD ScorePoints points;
        BE_REFLECT_FIELD ScoreDoubles doubles;
        BE_REFLECT_FIELD LimitHandRules limitHands;
        BE_REFLECT_FIELD PlayRules play;
        /// A score is rounded up to a multiple of this, the limit down to one.
        BE_REFLECT_FIELD int rounding = 0;
        /// A hand with at least this many kongs doubles (all four is a limit hand)
        BE_REFLECT_FIELD int severalKongsCount = 0;
        /// The winning tile is obviously the last of its four when at least this many other copies lie open
        BE_REFLECT_FIELD int obviousCopies = 0;
        /// Every payment between two seats of which one is East is this times larger
        BE_REFLECT_FIELD int eastPaymentFactor = 0;
        /// The preset plays with the flower and season tiles. A hand reads `MahjongSettings::flowers`, which has to be on with this one.
        BE_REFLECT_FIELD bool flowers = false;
        /// The `MahjongSettings::limit` the preset brings; 0: it brings none.
        BE_REFLECT_FIELD int limit = 0;
        /// Seven pairs win with pairs of any suits and honours mixed (`IsSevenPairs`).
        BE_REFLECT_FIELD bool sevenPairsAnySuits = false;
        /// A reading says which wait the winning tile filled, and a self-draw is read once per place the tile may sit.
        BE_REFLECT_FIELD bool waitShapes = false;
        /// The wall with dora indicators (`WallShapeOf`). It never plays with `flowers`.
        BE_REFLECT_FIELD bool doraWall = false;
        /// A concealed or an added kong is declared only on a turn with a drawn tile, and an added kong takes any held fourth tile,
        /// not only the drawn one.
        BE_REFLECT_FIELD bool heldTileKongs = false;
        /// Thirteen orphans may rob a concealed kong.
        BE_REFLECT_FIELD bool orphansRobConcealedKong = false;
        /// Once the live wall is empty a discard is claimed only for mahjong and no kong is declared.
        BE_REFLECT_FIELD bool quietLastTile = false;
        /// The calling hand is declared only with no open meld (concealed kongs are fine) and while the live wall has a tile.
        BE_REFLECT_FIELD bool closedCalling = false;
        /// A seat with fewer points than this cannot declare the calling hand. A declared seat pays it when the hand is settled.
        BE_REFLECT_FIELD int callingStake = 0;
        /// A seat that declared its calling hand keeps it as it is: it discards what it draws, claims only mahjong and makes a
        /// concealed kong only of the drawn tile and only when the wait stays (`KongKeepsWait`).
        BE_REFLECT_FIELD bool lockedCalling = false;
        /// Furiten: a seat that waits on a kind it has discarded, or that let a winning tile go by, takes no win from another seat's tile
        /// (`IsFuriten`).
        BE_REFLECT_FIELD bool furiten = false;
        /// Kuikae: right after a claimed chow or pung the seat may not discard what `BarredAfter` names, and a claim that would leave
        /// nothing else to discard is not offered.
        BE_REFLECT_FIELD bool noKuikae = false;
        /// What one honba adds to a win, per payer of a self-draw; the giver of a discard or a robbed kong pays it for all three.
        BE_REFLECT_FIELD int honbaPayment = 0;
        /// At a drawn wall the seats that do not wait give this to those that do, when there are some of each (tenpai payments).
        BE_REFLECT_FIELD int drawPool = 0;
        /// Nagashi mangan: at a drawn wall a seat whose discards are all terminals and honours, none claimed, is paid as a self-draw
        /// winner with this score.
        BE_REFLECT_FIELD int nagashiScore = 0;
        /// Pao: the seat whose tile made a winner's third dragon set or fourth wind set pays for the big three dragons or four winds.
        BE_REFLECT_FIELD bool liability = false;
        /// Every mahjong claim of one tile wins, not only the best placed one (`HandResult::alsoWon`).
        BE_REFLECT_FIELD bool allRonWin = false;
        /// The abortive draws end a hand with no winner: nine terminals, four winds, four declarations, four kongs and, with
        /// `allRonWin`, three wins (`DrawnKind`).
        BE_REFLECT_FIELD bool abortiveDraws = false;
        /// East keeps the deal after its win, its wait at a drawn wall or an abortive draw, else the deal passes; only passes count, and
        /// a round wind is a deal per seat (`NextProgress`, `HandsPerRound`). `MahjongSettings::replayDrawnHand` is not read.
        BE_REFLECT_FIELD bool dealerRepeats = false;
        /// Some seat has to hold this many points for the match to end at its scheduled length; else one more wind is played. 0: no
        /// target. Needs `dealerRepeats` (`Match::EndsMatch`).
        BE_REFLECT_FIELD int targetScore = 0;
        /// A score below 0 ends the match.
        BE_REFLECT_FIELD bool bankruptEnds = false;
        /// East keeping the deal on the last scheduled hand ends the match when it leads and holds `targetScore`. Needs
        /// `dealerRepeats`.
        BE_REFLECT_FIELD bool dealerFirstEnds = false;
        /// The `MahjongSettings::startingScore` the preset brings; 0: it brings none.
        BE_REFLECT_FIELD int startingScore = 0;
        /// The `MahjongSettings::handsPerMatch` the preset brings, a multiple of `kRoundsPerMatch`; 0: it brings none.
        BE_REFLECT_FIELD int handsPerMatch = 0;
        /// One copy of each suit five is the red one (`Tile::RedFive`, `BuildTileSet`).
        BE_REFLECT_FIELD bool redFives = false;
        /// A concealed kong lies open: every seat sees its tiles (`PublicSeat::shownKongs`).
        BE_REFLECT_FIELD bool shownConcealedKong = false;
        /// The score table (`ScoreTable.h`), not reflected: **null means the classic's** (`ScoreTableOf`), which is never stored here,
        /// so rules with equal tables are equal. A table is shared and lives as long as the process.
        const ScoreRuleTable* table = nullptr;

        bool operator==(const RuleSet&) const = default;
    };

    /// The classic rules, read from the compiled-in classic preset file at the first call (safe from several threads; not for static
    /// initializers, so no object of namespace scope holds a default `RuleSet`). Empty (`kEmptyRules`), with an error in the log, if
    /// the file does not read. Defined in `Rules/`.
    [[nodiscard]] const RuleSet& ClassicRules() noexcept;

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
