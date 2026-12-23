#pragma once

#include <BECore/Reflection/TypeTraits.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/Match.h>
#include <expected>

namespace BECore::Mahjong {

    /*
     * The player's statistics: what a finished hand and a finished match add to the numbers of the slot `stats`. Plain C++ with a
     * reflected state, no scene and no disk (`MatchSaveStore` is the disk). Which match counts is the game's decision. The numbers of
     * this device's own matches and of online ones (`StatsSource`) are kept apart and never added up.
     */

    /// The newest matches kept one by one, for each source.
    inline constexpr size_t kMaxRecentMatches = 20;

    /// The most rule presets the numbers of a source are kept for: no further one is added, and a file with more is refused.
    inline constexpr size_t kMaxStatsRules = 64;

    // What a count and a sum of points of a loaded file may be, so that counting on and adding the presets up cannot overflow
    inline constexpr int64_t kMaxStatsCount = 1'000'000'000;
    inline constexpr int64_t kMaxStatsSum = 1'000'000'000'000'000;

    /// The best hand the person has won; none while `tiles` is empty.
    struct MahjongBestHand {
        BE_CLASS(MahjongBestHand)

        /// `HandScoreOf`: the hand's own score, under a table in han the points it pays; never the whole change of the points
        BE_REFLECT_FIELD int32_t score = 0;
        /// The fan under a fan table, the han under one in han
        BE_REFLECT_FIELD int32_t doubles = 0;
        /// Notation text (`ParseTiles`) in the order of `WinningTilesOf`
        BE_REFLECT_FIELD String tiles;
        /// `YYYY-MM-DD`
        BE_REFLECT_FIELD String date;

        bool operator==(const MahjongBestHand& other) const {
            return score == other.score && doubles == other.doubles && tiles == other.tiles && date == other.date;
        }
    };

    /// The numbers of the matches of one rule preset: score scales differ between presets, so they are kept apart.
    struct MahjongRulesStats {
        BE_CLASS(MahjongRulesStats)

        /// `RulesNameOf` the settings of the match
        BE_REFLECT_FIELD String rules;
        /// Finished matches, and how many of them ended in each place
        BE_REFLECT_FIELD int64_t matches = 0;
        BE_REFLECT_FIELD int64_t firsts = 0;
        BE_REFLECT_FIELD int64_t seconds = 0;
        BE_REFLECT_FIELD int64_t thirds = 0;
        BE_REFLECT_FIELD int64_t fourths = 0;
        /// The sum of the person's final points over the finished matches
        BE_REFLECT_FIELD int64_t matchScoreSum = 0;
        /// Played hands, also those of matches never finished
        BE_REFLECT_FIELD int64_t hands = 0;
        BE_REFLECT_FIELD int64_t handsWon = 0;
        BE_REFLECT_FIELD int64_t handsGivenAway = 0;
        BE_REFLECT_FIELD int64_t handsDrawn = 0;
        /// The sum of the scores of the won hands
        BE_REFLECT_FIELD int64_t wonScoreSum = 0;
        BE_REFLECT_FIELD MahjongBestHand best;

        bool operator==(const MahjongRulesStats& other) const {
            return rules == other.rules && matches == other.matches && firsts == other.firsts && seconds == other.seconds && thirds == other.thirds && fourths == other.fourths &&
                   matchScoreSum == other.matchScoreSum && hands == other.hands && handsWon == other.handsWon && handsGivenAway == other.handsGivenAway && handsDrawn == other.handsDrawn &&
                   wonScoreSum == other.wonScoreSum && best == other.best;
        }
    };

    /// One finished match.
    struct MahjongRecentMatch {
        BE_CLASS(MahjongRecentMatch)

        /// `YYYY-MM-DD`
        BE_REFLECT_FIELD String date;
        BE_REFLECT_FIELD String rules;
        BE_REFLECT_FIELD int32_t hands = 0;
        /// `LevelsText`: the level of each seat, the person's too; empty in an online match
        BE_REFLECT_FIELD String levels;
        /// The person's seat
        BE_REFLECT_FIELD int32_t seat = 0;
        /// 1..4 (`PlaceOf`)
        BE_REFLECT_FIELD int32_t place = 1;
        /// The final points, by seat
        BE_REFLECT_FIELD Vector<int32_t> scores;

        bool operator==(const MahjongRecentMatch& other) const {
            return date == other.date && rules == other.rules && hands == other.hands && levels == other.levels && seat == other.seat && place == other.place && scores == other.scores;
        }
    };

    /**
     * @brief The numbers of the online matches, as this device's seat of each room saw them.
     *
     * The last two members are its cursor. A room's view names no hand and no match, so each is known by a key the caller makes of a
     * finished hand (`OnlineHandKey`): never 0, which stands for none.
     */
    struct MahjongOnlineStats {
        BE_CLASS(MahjongOnlineStats)

        BE_REFLECT_FIELD Vector<MahjongRulesStats> totals;
        /// Newest first, at most `kMaxRecentMatches`
        BE_REFLECT_FIELD Vector<MahjongRecentMatch> recent;
        /// The key of the newest counted hand
        BE_REFLECT_FIELD uint64_t lastHand = 0;
        /// The key of the last hand of the newest counted match
        BE_REFLECT_FIELD uint64_t lastMatch = 0;

        bool operator==(const MahjongOnlineStats& other) const {
            return totals == other.totals && recent == other.recent && lastHand == other.lastHand && lastMatch == other.lastMatch;
        }
    };

    /**
     * @brief The state of the slot `stats`.
     *
     * `matchId`, `handsCounted` and `matchCounted` are the cursor of the local match being counted: what of it the numbers hold already,
     * so that a hand that is played again after a restart, or a match offered again, is not counted twice. Adding a field needs no
     * version.
     */
    struct MahjongStatsSave {
        BE_CLASS(MahjongStatsSave)

        BE_REFLECT_FIELD Vector<MahjongRulesStats> totals;
        /// Newest first, at most `kMaxRecentMatches`
        BE_REFLECT_FIELD Vector<MahjongRecentMatch> recent;
        /// Empty before the first counted hand
        BE_REFLECT_FIELD String matchId;
        /// The number of the newest counted hand of that match, from 1
        BE_REFLECT_FIELD int32_t handsCounted = 0;
        BE_REFLECT_FIELD bool matchCounted = false;
        BE_REFLECT_FIELD MahjongOnlineStats online;

        bool operator==(const MahjongStatsSave& other) const {
            return totals == other.totals && recent == other.recent && matchId == other.matchId && handsCounted == other.handsCounted && matchCounted == other.matchCounted && online == other.online;
        }
    };

    /// Whose matches: those of one person against computers on this device, or those of online rooms.
    CORE_ENUM(StatsSource, uint8_t, Device, Online)

    /// What a finished hand was to the person. `Other`: another seat won and the person did not give it the tile.
    CORE_ENUM(StatsHandKind, uint8_t, Other, Won, GivenAway, Drawn)

    struct StatsHand {
        StatsHandKind kind = StatsHandKind::Other;
        // Of a won hand only
        int score = 0;
        int doubles = 0;
        Vector<Tile> tiles;
    };

    /// A finished match as the game tells it.
    struct StatsMatch {
        String date;
        String rules;
        /// The hands played
        int hands = 0;
        SeatLevels levels = UniformLevels(kDefaultLevel);
        Seat person = 0;
        SeatScores scores{};
    };

    /// The numbers of all presets together.
    struct StatsTotals {
        /// `rules` is empty
        MahjongRulesStats sums;
        /// The preset of `sums.best`; empty with no best hand
        String bestRules;
    };

    /// What the finished hand @p finished was to @p person (`SettleHand`). Won: by any of its winners. Given away: the others won on a
    /// discard of the person, or robbed a kong of the person.
    [[nodiscard]] StatsHand StatsHandOf(const HandModel& finished, Seat person);

    /// 1 + the seats with strictly more points than @p seat: equal points share a place.
    [[nodiscard]] int PlaceOf(const SeatScores& scores, Seat seat) noexcept;

    /**
     * @brief Adds hand number @p handNumber (from 1, a replayed drawn hand has a number of its own) of the match @p matchId.
     *
     * A new id takes over the cursor. False, and nothing changes, for an empty id and for a number the cursor holds already. A best
     * hand is replaced only by a strictly higher score.
     */
    bool CountHand(MahjongStatsSave& stats, StringView matchId, int handNumber, StringView rules, const StatsHand& hand, StringView date);

    /// Adds the finished match @p matchId: its place, its score and the entry of the recent list, once per cursor. False, and nothing
    /// changes, for an empty id, a person that is no seat and a match the cursor holds already.
    bool CountMatch(MahjongStatsSave& stats, StringView matchId, const StatsMatch& match);

    /// `CountHand` for the online numbers. False, and nothing changes, for the key 0 and for the hand the cursor holds.
    bool CountOnlineHand(MahjongStatsSave& stats, uint64_t handKey, StringView rules, const StatsHand& hand, StringView date);

    /// `CountMatch` for the online numbers; @p handKey is the key of the match's last hand. The entry of the recent list names no
    /// levels (`match.levels` is not read: a client is not told them). False, and nothing changes, for the key 0, a person that is no
    /// seat and the match the cursor holds.
    bool CountOnlineMatch(MahjongStatsSave& stats, uint64_t handKey, const StatsMatch& match);

    [[nodiscard]] const Vector<MahjongRulesStats>& TotalsOf(const MahjongStatsSave& stats, StatsSource source) noexcept;

    /// Newest first.
    [[nodiscard]] const Vector<MahjongRecentMatch>& RecentOf(const MahjongStatsSave& stats, StatsSource source) noexcept;

    /// Whether the source holds numbers or a recent match.
    [[nodiscard]] bool HasStats(const MahjongStatsSave& stats, StatsSource source) noexcept;

    /// The presets of one source added up.
    [[nodiscard]] StatsTotals TotalsOverAll(const MahjongStatsSave& stats, StatsSource source);

    /// Erases the numbers and the recent matches of both sources. **The cursors stay**: the running match goes on counting, and nothing
    /// erased comes back when `Continue` plays a hand again or a room shows its finished hand again.
    void ResetStats(MahjongStatsSave& stats);

    /// A loaded state, its recent lists cut to `kMaxRecentMatches`, or the first thing wrong: the whole slot is then not used.
    [[nodiscard]] std::expected<MahjongStatsSave, String> ReadStats(MahjongStatsSave save);

}  // namespace BECore::Mahjong
