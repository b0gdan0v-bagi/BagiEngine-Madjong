#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// The number of the level a person or a room starts a table with (`kDefaultLevel`).
    inline constexpr uint8_t kDefaultLevelNumber = 3;

    /// How well a computer seat plays: a whole number from `kMinLevel` (the weakest) to `kMaxLevel` (the strongest). The scale is
    /// in even steps: each level plays 8 points a hand worse than the next one against three level-8 seats (`docs/bot-levels.md`, the
    /// rule and the profiles `kScale1Profile`..`kScale7Profile`; 8 is `kLevel8Profile`, the shipped network under the classic rules).
    /// **Normal (`kNormalProfile`) is no level of it**: the hints, the coach, the analyzer and the tutorial play it, and so does a
    /// computer made with no level (`ComputerPlayer(seed)`). The levels before the scale (`kOldProfiles`) are players of the arena
    /// only. A number outside the scale is a defect; `LevelOf` is the checked way in.
    struct ComputerLevel {
        /// `kMinLevel`..`kMaxLevel`; a level made with no number is the default level
        uint8_t number = kDefaultLevelNumber;

        constexpr bool operator==(const ComputerLevel&) const = default;
    };

    inline constexpr int kMinLevel = 1;
    inline constexpr int kMaxLevel = 8;

    /// The number of levels.
    inline constexpr int kLevelCount = kMaxLevel - kMinLevel + 1;

    /// The level a person or a room starts a table with (a fresh `Setup`, a room with no choice, a table nobody chose a level for).
    /// A computer that has to play as before is pinned to `kNormalProfile` instead.
    inline constexpr ComputerLevel kDefaultLevel{kDefaultLevelNumber};

    /// The number of a level, `kMinLevel`..`kMaxLevel`.
    [[nodiscard]] constexpr int LevelNumber(ComputerLevel level) noexcept {
        return level.number;
    }

    /// The level of `number`, or nothing outside the scale.
    [[nodiscard]] constexpr Optional<ComputerLevel> LevelOf(int64_t number) noexcept {
        if (number < kMinLevel || number > kMaxLevel) {
            return std::nullopt;
        }
        return ComputerLevel{static_cast<uint8_t>(number)};
    }

    /// Every level, weakest first.
    inline constexpr ComputerLevel kAllLevels[kLevelCount] = {{1}, {2}, {3}, {4}, {5}, {6}, {7}, {8}};

    /// The text of a level: its number (the value of the `Options` dropdown and of the saved `Setup` choices). A value outside the
    /// scale asserts in debug and answers the text of the default.
    [[nodiscard]] constexpr StringView LevelText(ComputerLevel level) noexcept {
        constexpr StringView kTexts[kLevelCount] = {"1", "2", "3", "4", "5", "6", "7", "8"};
        const int number = LevelNumber(level);
        if (number < kMinLevel || number > kMaxLevel) {
            ASSERT(false, "a value outside ComputerLevel");
            return kTexts[LevelNumber(kDefaultLevel) - kMinLevel];
        }
        return kTexts[number - kMinLevel];
    }

    /// The level whose `LevelText` is `text`: exactly the number (no sign, no leading zero, no spaces), nothing else.
    [[nodiscard]] constexpr Optional<ComputerLevel> TryParseLevel(StringView text) noexcept {
        for (const ComputerLevel level : kAllLevels) {
            if (text == LevelText(level)) {
                return level;
            }
        }
        return std::nullopt;
    }

    /// The largest level number that data written before the scale of even steps may hold (a save, the `Setup` choices, the
    /// statistics, a match log, the options a room keeps): the numbers of the levels of before, 1..8, and the retired 9 and 10.
    inline constexpr int kRetiredMaxLevel = 10;

    /// The level of the scale that plays as the old level of that number did, by its measured strength (`docs/bot-levels.md`, "The old
    /// number and the new one"): the table of every reader of a number written before the scale; 9 and 10 (retired) are 8. **Read
    /// once**: what is written back is the new number.
    inline constexpr uint8_t kLevelOfOldNumber[kRetiredMaxLevel] = {1, 2, 4, 5, 7, 7, 7, 8, 8, 8};

    /// The level that an old number (`kMinLevel`..`kRetiredMaxLevel`) is converted to; nothing outside.
    [[nodiscard]] constexpr Optional<ComputerLevel> LevelFromOldNumber(int64_t number) noexcept {
        if (number < kMinLevel || number > kRetiredMaxLevel) {
            return std::nullopt;
        }
        return ComputerLevel{kLevelOfOldNumber[number - kMinLevel]};
    }

    /// The level of the old name `easy` (old 1) or `normal` (old 5), lowercase, converted as `LevelFromOldNumber` does. Read where
    /// such names were written (the saved `Setup` choices, a version 2 match log) and accepted by the arena as the old players; never
    /// written.
    [[nodiscard]] constexpr Optional<ComputerLevel> TryParseLevelName(StringView text) noexcept {
        if (text == "easy") {
            return LevelFromOldNumber(1);
        }
        if (text == "normal") {
            return LevelFromOldNumber(5);
        }
        return std::nullopt;
    }

    /// The texts of the stored numbers above `kMaxLevel`.
    inline constexpr StringView kRetiredLevelTexts[] = {"9", "10"};
    static_assert(std::size(kRetiredLevelTexts) == kRetiredMaxLevel - kMaxLevel);

    /// The level of a text of the statistics, which keep the numbers they were written with and are shown as stored (never
    /// converted): a text of `TryParseLevel`, or of `kRetiredLevelTexts` (shown as 8).
    [[nodiscard]] constexpr Optional<ComputerLevel> TryParseStoredLevel(StringView text) noexcept {
        for (const StringView retired : kRetiredLevelTexts) {
            if (text == retired) {
                return LevelOf(kMaxLevel);
            }
        }
        return TryParseLevel(text);
    }

    /// The level that a text written before the scale converts to (`LevelFromOldNumber`, `TryParseLevelName`): the number 1..10 or the
    /// name `easy` / `normal`. Only the readers of data of a version before the scale call it (`ReadPrefs` of such a file).
    [[nodiscard]] constexpr Optional<ComputerLevel> TryParseOldLevel(StringView text) noexcept {
        constexpr StringView kTexts[kRetiredMaxLevel] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
        for (int number = kMinLevel; number <= kRetiredMaxLevel; ++number) {
            if (text == kTexts[number - kMinLevel]) {
                return LevelFromOldNumber(number);
            }
        }
        return TryParseLevelName(text);
    }

    /// The level of each seat of a table, indexed by seat. All four entries are kept, also those of seats a person plays: a seat that
    /// becomes a computer again plays at the level it had. Only the entries of computer seats play.
    using SeatLevels = Array<ComputerLevel, kSeatCount>;

    /// Every seat at `level`.
    [[nodiscard]] constexpr SeatLevels UniformLevels(ComputerLevel level) noexcept {
        return {level, level, level, level};
    }

    inline constexpr char kLevelsSeparator = ',';

    /// Four texts separated by `kLevelsSeparator`, each read by @p parseOne; nothing when one is wrong or the count is not four.
    template <typename ParseOne>
    [[nodiscard]] inline Optional<SeatLevels> ParseSeatLevelTexts(StringView text, ParseOne parseOne) {
        SeatLevels levels = UniformLevels(kDefaultLevel);
        for (size_t seat = 0; seat < levels.size(); ++seat) {
            const bool last = seat + 1 == levels.size();
            const size_t end = text.find(kLevelsSeparator);
            if ((end == StringView::npos) != last) {
                return std::nullopt;
            }
            const Optional<ComputerLevel> level = parseOne(text.substr(0, end));
            if (!level) {
                return std::nullopt;
            }
            levels[seat] = *level;
            text = last ? StringView() : text.substr(end + 1);
        }
        return levels;
    }

    /// The four levels as a save writes them: `LevelText` of each, seat 0 first ("5,2,6,8").
    [[nodiscard]] inline String LevelsText(const SeatLevels& levels) {
        String text;
        for (size_t seat = 0; seat < levels.size(); ++seat) {
            if (seat > 0) {
                text.push_back(kLevelsSeparator);
            }
            const StringView number = LevelText(levels[seat]);
            text.append(number.data(), number.size());
        }
        return text;
    }

    /// The levels of a `LevelsText` of the statistics, shown as stored: four numbers as `TryParseStoredLevel` reads them, or nothing.
    [[nodiscard]] inline Optional<SeatLevels> ParseLevelsText(StringView text) {
        return ParseSeatLevelTexts(text, TryParseStoredLevel);
    }

    /// The levels of a `LevelsText` written before the scale: four texts as `TryParseOldLevel` reads them, converted, or nothing.
    [[nodiscard]] inline Optional<SeatLevels> ParseOldLevelsText(StringView text) {
        return ParseSeatLevelTexts(text, TryParseOldLevel);
    }

    /// The base of a percentage: a roll is one `MahjongRng::Below(kPercentBase)` against the percent.
    inline constexpr int kPercentBase = 100;

    /// The distance from a ready hand from which a seat that plays for a yaku gives way to a declaration, the best measured
    /// (`docs/bot-riichi.md`, "What it measures").
    inline constexpr int kFoldShanten = 1;
    /// No hand is farther from a ready one (`kNoRouteDistance`), so a larger `foldShanten` is the same as this.
    inline constexpr int kFoldShantenMax = 14;
    /// The search knobs of `LevelProfile` (`ComputerSearch.h`; **no level turns the search on**): the default candidate count (neutral
    /// while `searchWorlds` is 0) and the largest value of each knob, which the arena accepts from the command line.
    inline constexpr int kSearchDefaultCandidates = 4;
    inline constexpr int kSearchMaxWorlds = 4096;
    inline constexpr int kSearchMaxCandidates = 12;
    inline constexpr int kSearchMaxMargin = 100;

    /// The budget the search player was measured at (`docs/bot-search.md`, "The budget"). **No level uses it** (the same page,
    /// "Levels"); the arena sets such knobs from the command line, `normal:searchWorlds=2`. The margin is not set by time but by the
    /// arena's rows of that document.
    inline constexpr int kSearchWorlds = 2;
    inline constexpr int kSearchCandidates = 4;
    inline constexpr int kSearchMargin = 30;

    /// The weighted player (`LevelProfile::weighted`, `ComputerWeights.h`): the largest value of a weight, which the arena accepts from
    /// the command line (the smallest is 0).
    inline constexpr int kWeightMax = 65535;

    /// The shanten of a hand of 13 tiles is at most this (no set, no pair, no part: four sets and a pair away), so `kShantenCeiling -
    /// shanten` is the feature "nearness to a win", never below 0 for a hand of 13 tiles.
    inline constexpr int kShantenCeiling = 8;

    /// The worst grade of `Danger` (`High`, `DiscardDanger.h` asserts it) and the span of `KeepValue` (`kKeepValueTile - kKeepWorthless`,
    /// `ComputerTurn.h` asserts it): the features `kDangerWorst - danger` and `kKeepValueTile - keep` run from 0 to these.
    inline constexpr int kDangerWorst = 3;
    inline constexpr int kKeepSpread = 3;

    /// The most unseen copies the acceptance of a hand can count: every kind, every copy.
    inline constexpr int kAcceptanceMax = kKindCount * kCopiesPerTile;

    /// The largest `ClaimRank` (a kong; `ComputerClaim.h` asserts it).
    inline constexpr int kClaimRankMax = 2;

    /// The tiles left in the wall at which the wall slope of a claim (`wClaimWall`) is one whole weight: `wClaimWall * liveCount / kWallWeightUnit`.
    inline constexpr int kWallWeightUnit = 100;

    /// The values of `LevelProfile::handPlan` (`ComputerPlans.h`; `kLevel6Profile` and what is built on it, level 7 of the scale and level 8, play the one-suit plan by the hand). `kHandPlanSpeed` is
    /// no plan: the fastest win, which is Normal's own aim.
    inline constexpr int kHandPlanSpeed = 0;
    inline constexpr int kHandPlanOneSuit = 1;
    inline constexpr int kHandPlanPungs = 2;
    inline constexpr int kHandPlanConcealed = 3;
    inline constexpr int kHandPlanMax = kHandPlanConcealed;
    /// The largest `LevelProfile::planFromDiscard`, which the arena accepts from the command line.
    inline constexpr int kPlanFromDiscardMax = 24;
    /// The largest `LevelProfile::planLeaveAbove` the arena accepts from the command line. Not the largest shanten there is (8, a
    /// scattered hand): a limit of 7 or 8 would keep a plan that has nothing of a hand left.
    inline constexpr int kPlanLeaveAboveMax = 6;
    /// The largest `LevelProfile::planDecideGap`: the largest shanten there is.
    inline constexpr int kPlanDecideGapMax = 8;
    /// The largest `LevelProfile::planWorthMin` the arena accepts from the command line: ten times what a one-suit hand pays without its line.
    inline constexpr int kPlanWorthMinMax = 10'000;
    /// What `kLevel6Profile` and what is built on it ask of the rules before they play the one-suit plan (`LevelProfile::planWorthMin`): the typical one-suit hand
    /// has to pay at least 1.15 times what it pays without its line (the measurements: `docs/rule-effects.md`).
    inline constexpr int kPlanWorthMinPermille = 1150;
    /// When level 8 refuses the plan at its one decision of a hand (`LevelProfile::planDecideGap`, `planDecideFrom`): the pair the
    /// arena judged (`docs/bot-search.md`, "Decide once (stage 3)").
    inline constexpr int kLevel8PlanDecideGap = 2;
    inline constexpr int kLevel8PlanDecideFrom = 3;

    /// The weights with which the weighted player is Normal exactly (`docs/bot-weights.md`, "Policy"). Normal ranks by shanten, then
    /// acceptance, then (with `readDanger`) danger, then keep value, so each weight exceeds the largest spread of everything below it:
    /// `kNormalWeightSafeStep` is the weight `wSafe` that stands for `readDanger`, and is itself above the span of keep.
    inline constexpr int kNormalWeightKeep = 1;
    inline constexpr int kNormalWeightSafe = 0;
    inline constexpr int kNormalWeightSafeStep = 4;
    inline constexpr int kNormalWeightAcceptance = 16;
    inline constexpr int kNormalWeightShanten = 4400;

    /// The claim weights with which a claim is acceptable exactly when Normal's rule says so: a gain of acceptance alone is never
    /// enough (the margin is the whole span of acceptance and of rank), a lowered shanten always is, a value claim at an equal shanten is.
    inline constexpr int kNormalWeightClaimRank = 1;
    inline constexpr int kNormalWeightClaimWall = 0;
    inline constexpr int kNormalWeightClaimMargin = kNormalWeightAcceptance * kAcceptanceMax + kNormalWeightClaimRank * kClaimRankMax;
    inline constexpr int kNormalWeightClaimValue = kNormalWeightShanten;

    /// The weights of the two value features (`wValueDiscard`, `wValueClaim`): 0, the feature is off and costs nothing, which is what
    /// keeps the Normal-equivalent weights Normal's. `kWeightedValueDepth` is the horizon (draws) of both when a weight is above 0.
    inline constexpr int kNormalWeightValueDiscard = 0;
    inline constexpr int kNormalWeightValueClaim = 0;
    inline constexpr int kWeightedValueDepth = 1;

    static_assert(kNormalWeightClaimRank * kClaimRankMax < kNormalWeightAcceptance, "acceptance outranks the claim rank");
    static_assert(kNormalWeightKeep * kKeepSpread < kNormalWeightSafeStep, "danger outranks keep value");
    static_assert(kKeepSpread * kNormalWeightKeep + kDangerWorst * kNormalWeightSafeStep < kNormalWeightAcceptance, "acceptance outranks danger and keep value");
    static_assert(kAcceptanceMax * kNormalWeightAcceptance < kNormalWeightShanten, "shanten outranks acceptance");
    static_assert(kNormalWeightShanten - kNormalWeightAcceptance * kAcceptanceMax > kNormalWeightClaimMargin, "a lowered shanten passes the claim gate whatever the acceptance does");
    static_assert(kNormalWeightClaimValue - kNormalWeightAcceptance * kAcceptanceMax > kNormalWeightClaimMargin, "a value claim at an equal shanten passes the gate");
    static_assert(kNormalWeightClaimMargin >= kNormalWeightAcceptance * kAcceptanceMax + kNormalWeightClaimRank * kClaimRankMax, "a gain of acceptance and rank alone never passes the gate");
    static_assert(kNormalWeightShanten <= kWeightMax && kNormalWeightClaimMargin <= kWeightMax, "the defaults are in the range of the knobs");

    struct BotRating;

    /**
     * @brief The numbers a level plays by: what the choosers of `ComputerTurn.h` and `ComputerClaim.h` do differently from Normal.
     * `kNormalProfile` is the defaults, and **a knob that is off draws nothing from the rng**, so Normal's stream does not depend on
     * the knobs that exist. A percentage is 0..100; each roll is one `MahjongRng::Below(kPercentBase)` of the player's own seeded rng,
     * so one seed and one setup is one match.
     */
    struct LevelProfile {
        /// Step 5 of the own turn only: the share of discards chosen among those that leave the lowest shanten by `KeepValue` and the
        /// rng, ignoring the acceptance (the tile that gives the most improving copies). The hand never gets further from a win by it.
        int skipAcceptancePercent = 0;
        /// Step 2 of the own turn: the share of turns on which a discard that could declare the calling hand does not declare (the
        /// hand plays on by the later steps and is asked again next turn). `DeclareWin` (step 1) is never skipped.
        int skipDeclarationPercent = 0;
        /// The share of acceptable pung, kong and chow claims that are passed. A mahjong claim is never passed.
        int skipClaimPercent = 0;
        /// Whether a pung or kong of a value tile (a dragon, the own wind, the round wind) is taken at an equal shanten, for the double.
        bool takeValueClaimsAtEqualShanten = true;
        /// The search (`ComputerSearch.h`): the number of sampled worlds each candidate is played out in, 0 = no search at all (nothing
        /// drawn). Off in every profile of `kLevelProfiles`; only the arena and the tests turn it on.
        int searchWorlds = 0;
        /// At most this many candidates are looked at in a search decision, Normal's own choice among them (below 2 there is nothing to
        /// compare). Unused while `searchWorlds` is 0.
        int searchCandidates = kSearchDefaultCandidates;
        /// Normal's choice is replaced only when the best candidate's mean advantage in points is above this many tenths of the standard
        /// error of the paired difference (0: the best mean wins, if it is above 0). Unused while `searchWorlds` is 0.
        int searchMargin = 0;
        /// The plan search (`ComputerPlanSearch.h`): the worlds added at each decision it thinks at, every plan the seat can still
        /// reach played out in each (0..`kSearchMaxWorlds`; 0 = no plan search, nothing drawn). Above 0 the search chooses the plan:
        /// `handPlan`, the other plan knobs but `planWorthMin`, and `searchWorlds` are not read, and `searchMargin` is the margin by
        /// which a plan has to beat speed. Off in every profile of `kLevelProfiles`.
        int planSearchWorlds = 0;
        /// The worlds of the first decision of a hand the plan search thinks at (0..`kSearchMaxWorlds`; 0 = `planSearchWorlds`).
        /// Unused while `planSearchWorlds` is 0.
        int planSearchDealWorlds = 0;
        /// The percent of their weight the plan search's earlier rollouts lose at each later decision it thinks at while the table is
        /// the same (`PlanTableKey`). Unused while `planSearchWorlds` is 0.
        int planSearchFade = 0;
        /// The percent of their weight the plan search's earlier rollouts keep when the table has changed (0: they are dropped), in
        /// place of the fade. Unused while `planSearchWorlds` is 0.
        int planSearchKeepChanged = 0;
        /// Whether the pungs plan is a candidate of the plan search beside speed and one suit. Unused while `planSearchWorlds` is 0.
        bool planSearchPungs = false;
        /// Step 5 of the own turn: the number of the seat's own next draws the discard is rated over (`ValueDiscards`, `OwnDraws.h`, at most
        /// `kOwnDrawsMaxDepth`), in expected points; 0 = Normal's step 5, nothing of the new code runs. A decision with no rated discard
        /// falls back to Normal's. Draws nothing from the rng (ties go to Normal's order). Off in every level (`docs/own-draws-ev.md`).
        int ownDrawsDepth = 0;
        /// Step 2 of the own turn: the discard that declares the calling hand is the one with the best expected value (`ValueWaits`), not
        /// the one with the most unseen winning copies; false = Normal's step 2. Draws nothing from the rng when on. Off in every level.
        bool ownDrawsPickWait = false;
        /// The own-draws value (`ownDrawsDepth`, `ownDrawsPickWait`, `ownDrawsClaimDepth`, `ownDrawsDeclareDepth`) also counts the win on a discard of another
        /// seat: in each round the three others discard before the seat draws, and a discard of a winning kind wins
        /// (`OwnDrawsModel::discardWins`, `OwnDraws.h`). Alone it changes nothing. Draws nothing from the rng. Off in every level.
        bool ownDrawsDiscardWins = false;
        /// Step 3 of a claim window (after a mahjong claim and the pass of a waiting hand): the number of the seat's own next draws that
        /// each answer, the pass and every listed pung, kong and chow, is rated over (`ValueClaims`, `OwnDraws.h`, at most
        /// `kOwnDrawsMaxDepth`), in expected points; a claim is taken only when worth strictly more than the pass. 0 = Normal's steps 3
        /// and 4, nothing of the new code runs; a window with nothing rated falls back to them. Draws nothing from the rng, and
        /// `skipClaimPercent` and `takeValueClaimsAtEqualShanten` do not apply (the value decides). Off in every level.
        int ownDrawsClaimDepth = 0;
        /// Step 2 of the own turn: the number of draws the seat's choice between declaring now and playing on is rated over
        /// (`ValueWaits` against `ValueLater`, `OwnDraws.h`, at most `kOwnDrawsMaxDepth`); it declares when that is worth no less, else
        /// it plays the best discard that does not declare. It decides now or later only: the wait declared now is step 2's own
        /// (Normal's, the most unseen winning copies, or with `ownDrawsPickWait` the best of `ValueWaits`), so without that knob the
        /// comparison values the best wait while another one may be played, and each knob is measured alone. 0 = Normal's step 2,
        /// nothing of the new code runs. Draws nothing from the rng (`skipDeclarationPercent` is rolled first, as always). Off in every
        /// level.
        int ownDrawsDeclareDepth = 0;
        /// Steps 2, 4 and 5 of the own turn: among discards equal in what each step ranks by (unseen winning copies; shanten and
        /// acceptance), the one with the lowest `Danger` against the declared opponents (`DiscardDanger.h`) is chosen, then the lowest
        /// `KeepValue`, then the rng. A tie-break only: it never changes the shanten or the acceptance of the choice. Draws nothing from
        /// the rng, and with no declared opponent the play is Normal's exactly. Off in every level (`docs/bot-arena.md`, "The danger
        /// tie-break (`readDanger`)").
        bool readDanger = false;
        /// Step 2 of a claim window: a waiting hand offered a kong that keeps its wait (a concealed pung of the discard) takes it or
        /// passes by the expected points of each (`RateWaitingKong`, `ComputerClaim.h`); false = it passes every claim but mahjong.
        /// Draws nothing from the rng. On in every level.
        bool waitingKongByPoints = true;
        /// A wait counts only the tiles whose win the rules would accept (`WinningTilesReaching`, `WaitReach.h`): steps 2 and 4 of the
        /// turn list the discards that leave such a tile, and step 2 of a claim window is for a hand with one, so a hand that waits
        /// only on wins under the minimum plays on as any hand instead of keeping a dead wait. **Inert where no minimum is asked**
        /// (`AsksMinimum`): nothing is scored and the play is the shape-only one, rng stream included. Off is the shape-only wait of
        /// before (`docs/rules-hong-kong.md`). Draws nothing from the rng. On in every level.
        bool waitsReachMinimum = true;
        /// Whether a seat under rules that lock a declared hand and ask a minimum of a win plays for a yaku (`PlaysForYaku`,
        /// `HandAim.h`; `docs/bot-riichi.md`): it measures the hand towards the shapes and yaku such a hand can win by, and reads none
        /// of the knobs tuned on classic points. **Inert under every other rules.** Off is the play of before, the arena's
        /// comparator. Draws nothing from the rng. On in every level.
        bool yakuPlay = true;
        /// A seat that plays for a yaku and is this far from a ready hand or farther gives the hand up while an opponent has declared:
        /// it throws the least dangerous tile and claims nothing but mahjong (`docs/bot-riichi.md`, "Defence"). 0 = never. **Read by
        /// such a seat alone.** Draws nothing from the rng but among discards equal in every respect. The same in every level.
        int foldShanten = kFoldShanten;
        /// The weighted player (`ComputerWeights.h`): step 5 of the own turn and steps 3 and 4 of a claim window choose by the weights
        /// below instead of `BestDiscard` and `BestClaims`. On in `kLevel7Profile` (the base of level 8); **with the default weights the play is Normal's, rng
        /// stream included**, and off the code path is the unweighted one. Steps 1 to 4 of the turn and 1 and 2 of a window ignore it.
        bool weighted = false;
        /// Weighted discard rating: per step of the shanten of the 13 tiles left below `kShantenCeiling`.
        int wShanten = kNormalWeightShanten;
        /// Weighted discard rating: per unseen copy that improves the 13 tiles left (`AcceptanceOf`).
        int wAcceptance = kNormalWeightAcceptance;
        /// Weighted discard rating: per step of `KeepValue` below `kKeepValueTile` (a lower keep value is discarded sooner).
        int wKeep = kNormalWeightKeep;
        /// Weighted discard rating: per grade of `Danger` below `kDangerWorst`; read only with a declared opponent. 0 = danger not read.
        int wSafe = kNormalWeightSafe;
        /// Weighted claim rating: per `ClaimRank` of the claim (kong above pung above chow), the order of claims that rate the same.
        int wClaimRank = kNormalWeightClaimRank;
        /// Weighted claim gate: the bonus of a pung or kong of a value tile at an equal shanten.
        int wClaimValue = kNormalWeightClaimValue;
        /// Weighted claim gate: the claim's rating must exceed the pass's by more than this.
        int wClaimMargin = kNormalWeightClaimMargin;
        /// Weighted claim gate: added to the margin per `kWallWeightUnit` tiles in the live wall (the fewer tiles are left, the less margin a claim needs).
        int wClaimWall = kNormalWeightClaimWall;
        /// Weighted discard rating: per milli-point by which the discard's own-draws value (`ValueDiscards`) is above the lowest rated one.
        /// Read (and the value computed) only when above 0 and `weightedValueDepth` is above 0.
        int wValueDiscard = kNormalWeightValueDiscard;
        /// Weighted claim rating: per milli-point by which the claim's own-draws value (`ValueClaims`) is above the pass's (signed).
        /// Read (and the value computed) only when above 0 and `weightedValueDepth` is above 0.
        int wValueClaim = kNormalWeightValueClaim;
        /// The draws both value terms look ahead (`OwnDrawsModel::depth`, at most `kOwnDrawsMaxDepth`); 0 = no value term. Read only when a
        /// value weight is above 0.
        int weightedValueDepth = kWeightedValueDepth;
        /// The whole-hand plan the seat aims at (`kHandPlan...`, `ComputerPlans.h`). While a plan is active (`ActiveHandPlan`) it
        /// replaces step 5 of the own turn and steps 3 and 4 of a claim window, narrows the kongs of step 3 and of step 2 of a window,
        /// and no search runs; the skip, own-draws, `weighted` and search knobs are not looked at in the replaced steps. Winning,
        /// declaring a waiting hand and keeping its wait stay as without a plan. With `kHandPlanSpeed`, and whenever the plan is not
        /// active, every decision is the one of the profile without it, rng stream included. `kLevel6Profile` and what is built on it play the one-suit plan by
        /// the hand.
        int handPlan = kHandPlanSpeed;
        /// The seat plays without its plan until it has made this many discards in the hand (0..`kPlanFromDiscardMax`). Unused while
        /// `handPlan` is `kHandPlanSpeed`.
        int planFromDiscard = 0;
        /// The plan is chosen by the hand: `handPlan` is active only while the seat's own tiles are of the classes where the plan study
        /// found the one-suit plan pays in points on the dealt hand and after the third discard alike (`HandSuitsThePlan`,
        /// `ComputerPlans.h`), else the play is the one without a plan, rng stream included. Read from the view at each decision, as the
        /// rest of the plan. Unused while `handPlan` is `kHandPlanSpeed`; false = the plan whatever the hand.
        bool planByHand = false;
        /// The dealt hand is read once, on the seat's first view of the hand, and the one-suit plan stays on for the whole hand when it
        /// is of a class the plan study found to pay at K = 0 (`DealtHandSuitsThePlan`: 4+ honours, 8+ of a suit, 9+ of a suit and
        /// honours, a pair of a value tile), whatever the tiles become; the stateless rule `HandSuitsThePlan` stays in force beside it.
        /// A 14-tile first view (the seat's own first turn, which has the draw in it) is read as the deal: an approximation of the
        /// study's 13 tiles. `ComputerPlayer::StartHand` forgets the reading; a player first asked mid-hand plays the stateless rule.
        /// Draws nothing from the rng. Unused without `planByHand`; false = the stateless rule only. Off in every level
        /// (`docs/bot-search.md`, "The chooser with the memory of the deal").
        bool planMemory = false;
        /// Leave a far plan: from this many discards of the seat in the hand on (1..`kPlanFromDiscardMax`; 0 = never leave) the plan
        /// is off at a decision whose `PlanShantenOfView` is above `planLeaveAbove`, and the profile's own steps play it (a level's
        /// weights included), rng stream included. Read from the view alone at every decision, the own turn (3n + 2 tiles) and the
        /// claim window (3n + 1) alike: the shanten of 3n + 2 tiles is that of the best discard, which is what the window reads after
        /// the seat's discard. The shanten is computed only with the knob on; nothing is drawn from the rng. Unused while `handPlan`
        /// is `kHandPlanSpeed`. Off in every level (`docs/bot-search.md`, "Where the plan hands end"). It reads the one-suit plan's
        /// shanten (`PlanShantenOfView`): meant for `handPlan = kHandPlanOneSuit`.
        int planLeaveFrom = 0;
        /// The plan shanten (0..`kPlanLeaveAboveMax`) above which the seat leaves its plan once `planLeaveFrom` discards are made.
        /// Unused while `planLeaveFrom` is 0. The one-suit reading of `planLeaveFrom` holds here too.
        int planLeaveAbove = 0;
        /// Decide once (`PlanDecision`, `ComputerPlans.h`): at the first decision of the hand at which the plan is active (`ActiveHandPlan`
        /// with the leave knobs, own turn and claim window alike) the seat refuses the plan for the whole hand when the plan's shanten
        /// (`PlanShantenOfView`) is this many steps or more behind that of the whole hand (`PlanLagOfView`; 1..`kPlanDecideGapMax`;
        /// 0 = off). A refused hand plays as the profile with `handPlan = kHandPlanSpeed`, rng stream included; a yes changes nothing.
        /// Read from the view of that one decision, then kept until `ComputerPlayer::StartHand`. A player made mid-hand (its first view
        /// of the hand already shows an own discard or meld) refuses nothing in that hand. Draws nothing from the rng. Unused with
        /// `planMemory`, while `handPlan` is `kHandPlanSpeed` and where `planDecideUnlessLifted` holds it back; reads the one-suit
        /// plan's shanten, so meant for `kHandPlanOneSuit`.
        /// On in level 8 (`kLevel8PlanDecideGap`; `docs/bot-search.md`, "Decide once (stage 3)").
        int planDecideGap = 0;
        /// Decide once, as `planDecideGap`: refuse the plan for the hand when the deciding view has this many own discards or more
        /// (1..`kPlanFromDiscardMax`; 0 = off), so a plan that turns on late is not played. With both knobs either one refuses. A
        /// plan first active before that discard is played to the end of the hand, one first active later never. On in level 8
        /// (`kLevel8PlanDecideFrom`).
        int planDecideFrom = 0;
        /// Neither decide knob is read under rules where the one-suit line is what lifts the typical hand to the minimum
        /// (`OneSuitPayoffs::LineLiftsToWin`, `RuleQuestions.h`): there the seat plays the profile without them, rng stream included,
        /// because the hand a refusal falls back to loses to the plan (`docs/rule-effects.md`, "Level 8 below level 7 under
        /// `hong-kong`"). Asked of `TableView::rules` once per rules (`PlanWorthGate`), whether or not `planWorthMin` is on, and only
        /// with a decide knob on and without `planMemory`. On in level 8; false = decide once under every rules.
        bool planDecideUnlessLifted = false;
        /// The plan is played only where the rules pay for it: the typical one-suit hand has to pay at least this many thousandths of
        /// what it pays without its one-suit line (`OneSuitPaysAtLeast`, `RuleQuestions.h`; 1..`kPlanWorthMinMax`; 0 = off, the plan is
        /// played whatever the rules). Asked of `TableView::rules` once per rules (`PlanWorthGate`) and **before every other plan
        /// knob**: where it does not pay the play is the profile with `handPlan = kHandPlanSpeed`, rng stream included, and the memory
        /// of the deal and decide once are not read. Unused while `handPlan` is `kHandPlanSpeed`. On in `kLevel6Profile` and what is built on it (`kPlanWorthMinPermille`).
        int planWorthMin = 0;
        /// Under the classic rules (`TableView::rules == ClassicRules()`) every answer is that of the shipped network (`ChooseByNet`
        /// over `ShippedNet`, `ComputerNetShipped.h`), **read before every other knob**: no other one is looked at, nothing is drawn
        /// from the rng, and neither the memory of the deal, the decision about the plan nor the evidence of a search is touched.
        /// Under every other rules, and when the shipped bytes do not parse, the play is the profile with it off, rng stream
        /// included. On in level 8 alone (`docs/bot-net.md`, "Level 8 in the game").
        bool classicNet = false;
        /// Orders of discards written as data (`BotRating.h`), not a knob: steps 2, 4 and 5 of the own turn choose by its keys instead
        /// of the C++ order; null, or an order with no key, is the C++ one. A knob that replaces a step still replaces it: the
        /// `skipAcceptancePercent` roll, `ownDrawsDepth`, `weighted` and an active plan in step 5, `ownDrawsPickWait` in steps 2 and 4.
        /// Claims, kongs and the search's candidates never read it, and the advice is never given one. Whoever sets it keeps the rating
        /// alive as long as a player holds the profile. Null in every level.
        const BotRating* rating = nullptr;

        constexpr bool operator==(const LevelProfile&) const = default;
    };

    /// The Normal player: the defaults of `LevelProfile`.
    inline constexpr LevelProfile kNormalProfile{};

    /// What the old level 1 (`easy`) plays by: a player of the arena only (`kOldProfiles`).
    inline constexpr LevelProfile kEasyProfile{
        .skipAcceptancePercent = 60,
        .skipDeclarationPercent = 85,
        .skipClaimPercent = 35,
        .takeValueClaimsAtEqualShanten = false,
    };

    /// The old levels 2..4 take Easy's percentages by 3/4, 1/2 and 1/4 (rounded) and pass value claims up to old level 2
    /// (`docs/bot-search.md`, "Levels"): players of the arena only (`kOldProfiles`).
    inline constexpr LevelProfile kLevel2Profile{
        .skipAcceptancePercent = 45,
        .skipDeclarationPercent = 64,
        .skipClaimPercent = 26,
        .takeValueClaimsAtEqualShanten = false,
    };
    inline constexpr LevelProfile kLevel3Profile{.skipAcceptancePercent = 30, .skipDeclarationPercent = 43, .skipClaimPercent = 18};
    inline constexpr LevelProfile kLevel4Profile{.skipAcceptancePercent = 15, .skipDeclarationPercent = 21, .skipClaimPercent = 9};

    /// The old level 6: Normal that plays the one-suit plan from its first discard on a hand that suits it (`HandSuitsThePlan`), where the
    /// rules pay for the plan (`planWorthMin`; else it is Normal). Above Normal by points a hand on two fresh ranges, for fewer wins
    /// (`docs/bot-search.md`, "The chooser by the hand"). The base of level 7 of the scale.
    inline constexpr LevelProfile kLevel6Profile{.handPlan = kHandPlanOneSuit, .planByHand = true, .planWorthMin = kPlanWorthMinPermille};

    /// The old level 7: `kLevel6Profile` that also discards and claims by the weights tuned by self-play (`weighted`,
    /// `docs/bot-weights.md`, "The judged run (stage 4)"; the weights that a plan's steps replace are not read while the plan is
    /// active). Above the old level 6 by points a hand on two fresh ranges (`docs/bot-search.md`, "Level 7: level 6 with the
    /// self-play weights"). The base of level 8.
    inline constexpr LevelProfile kLevel7Profile = [] {
        LevelProfile profile = kLevel6Profile;
        profile.weighted = true;
        profile.wShanten = 7698;
        profile.wAcceptance = 8;
        profile.wKeep = 1;
        profile.wSafe = 1;
        profile.wClaimRank = 0;
        profile.wClaimValue = 6229;
        profile.wClaimMargin = 1358;
        profile.wClaimWall = 0;
        profile.wValueDiscard = 4;
        profile.wValueClaim = 2;
        return profile;
    }();

    /// Level 8: under the classic rules the shipped network (`classicNet`, `docs/bot-net.md`, "Level 8 in the game"), which reads
    /// nothing else of this profile. Under every other rules `kLevel7Profile` that decides once per hand, at the first decision at which the
    /// plan would turn on, whether the hand plays it, and refuses a plan that is far behind the whole hand or turns on late
    /// (`PlanDecision`, `ComputerPlans.h`). Under rules where the one-suit line lifts a hand to the minimum it does not decide and is
    /// `kLevel7Profile` (`planDecideUnlessLifted`). A player made in the middle of a hand it would have decided about plays as that to
    /// its end (`docs/bot-search.md`, "Level 8: level 7 that decides once").
    inline constexpr LevelProfile kLevel8Profile = [] {
        LevelProfile profile = kLevel7Profile;
        profile.planDecideGap = kLevel8PlanDecideGap;
        profile.planDecideFrom = kLevel8PlanDecideFrom;
        profile.planDecideUnlessLifted = true;
        profile.classicNet = true;
        return profile;
    }();

    /// The levels 1..7 of the scale: each plays 8 points a hand worse than the next one against three level-8 seats, as measured on the
    /// seeds of `docs/bot-levels.md` ("Scouting"; "The rule" is what a set of profiles has to pass). Only the four knobs of the rule are
    /// turned; **a declaration skip is at most `kScaleMaxDeclarationSkip`** (the owner's point 6: a level that passes most of its
    /// declarations is farmable at a mixed table) and no level below 8 has the network.
    inline constexpr int kScaleMaxDeclarationSkip = 45;

    /// Level 7: the old level 6 (`kLevel6Profile`, the chooser by the hand) that skips one acceptance choice in ten.
    inline constexpr LevelProfile kScale7Profile = [] {
        LevelProfile profile = kLevel6Profile;
        profile.skipAcceptancePercent = 10;
        return profile;
    }();
    /// Level 6: Normal that skips 18 acceptance choices in a hundred.
    inline constexpr LevelProfile kScale6Profile{.skipAcceptancePercent = 18};
    inline constexpr LevelProfile kScale5Profile{.skipAcceptancePercent = 17, .skipDeclarationPercent = 23, .skipClaimPercent = 10};
    inline constexpr LevelProfile kScale4Profile{.skipAcceptancePercent = 26, .skipDeclarationPercent = 37, .skipClaimPercent = 16};
    inline constexpr LevelProfile kScale3Profile{.skipAcceptancePercent = 39, .skipDeclarationPercent = 45, .skipClaimPercent = 24};
    /// Levels 2 and 1 pass value claims too.
    inline constexpr LevelProfile kScale2Profile{
        .skipAcceptancePercent = 60,
        .skipDeclarationPercent = 45,
        .skipClaimPercent = 35,
        .takeValueClaimsAtEqualShanten = false,
    };
    inline constexpr LevelProfile kScale1Profile{
        .skipAcceptancePercent = 90,
        .skipDeclarationPercent = 45,
        .skipClaimPercent = 45,
        .takeValueClaimsAtEqualShanten = false,
    };

    /// The profile of each level, the order of strength.
    inline constexpr const LevelProfile* kLevelProfiles[kLevelCount] = {
        &kScale1Profile, &kScale2Profile, &kScale3Profile, &kScale4Profile, &kScale5Profile, &kScale6Profile, &kScale7Profile, &kLevel8Profile,
    };

    /// The players of the levels before the scale of even steps (`docs/bot-levels.md`, "Today's levels"), the old 1..7 (old 8 is level 8
    /// as it stands): where records of `docs/bot-search.md` name a number, this is what that number played. Players of the arena
    /// (`old1`..`old7`) and of nothing else.
    inline constexpr int kOldProfileCount = 7;
    inline constexpr const LevelProfile* kOldProfiles[kOldProfileCount] = {
        &kEasyProfile, &kLevel2Profile, &kLevel3Profile, &kLevel4Profile, &kNormalProfile, &kLevel6Profile, &kLevel7Profile,
    };

    /// The profile of `level`. A value outside the scale gives Normal's.
    [[nodiscard]] constexpr const LevelProfile& ProfileOf(ComputerLevel level) noexcept {
        const int number = LevelNumber(level);
        if (number < kMinLevel || number > kMaxLevel) {
            return kNormalProfile;
        }
        return *kLevelProfiles[number - kMinLevel];
    }

    /// The levels for an error text: "a whole number", then the first and the last of the scale.
    [[nodiscard]] inline String LevelRangeText() {
        return Format("a whole number {}..{}", kMinLevel, kMaxLevel);
    }

}  // namespace BECore::Mahjong
