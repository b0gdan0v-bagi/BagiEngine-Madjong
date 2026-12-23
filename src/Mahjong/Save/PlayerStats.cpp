#include "PlayerStats.h"

#include <EASTL/algorithm.h>
#include <Generated/PlayerStats.gen.hpp>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        constexpr char kTileSeparator = ' ';

        String NotationOf(const Vector<Tile>& tiles) {
            String text;
            for (const Tile tile : tiles) {
                if (!text.empty()) {
                    text.push_back(kTileSeparator);
                }
                const StringView notation = ToString(tile);
                text.append(notation.data(), notation.size());
            }
            return text;
        }

        void FollowMatch(MahjongStatsSave& stats, StringView matchId) {
            if (StringView(stats.matchId.c_str(), stats.matchId.size()) != matchId) {
                stats.matchId.assign(matchId.data(), matchId.size());
                stats.handsCounted = 0;
                stats.matchCounted = false;
            }
        }

        /// The numbers of the preset among @p totals, added when it has none; null when no further preset fits.
        MahjongRulesStats* TotalsOfRules(Vector<MahjongRulesStats>& totals, StringView rules) {
            for (MahjongRulesStats& entry : totals) {
                if (StringView(entry.rules.c_str(), entry.rules.size()) == rules) {
                    return &entry;
                }
            }
            if (totals.size() >= kMaxStatsRules) {
                return nullptr;
            }
            MahjongRulesStats& entry = totals.emplace_back();
            entry.rules.assign(rules.data(), rules.size());
            return &entry;
        }

        void CountPlace(MahjongRulesStats& totals, int place) {
            switch (place) {
                case 1:
                    ++totals.firsts;
                    break;
                case 2:
                    ++totals.seconds;
                    break;
                case 3:
                    ++totals.thirds;
                    break;
                default:
                    ++totals.fourths;
                    break;
            }
        }

        /// Whether @p candidate replaced @p best. A best hand that is not there has no score to beat.
        bool KeepBetter(MahjongBestHand& best, const MahjongBestHand& candidate) {
            if (candidate.tiles.empty() || (!best.tiles.empty() && candidate.score <= best.score)) {
                return false;
            }
            best = candidate;
            return true;
        }

        /// What a finished hand adds to the numbers of its preset.
        void AddHand(Vector<MahjongRulesStats>& all, StringView rules, const StatsHand& hand, StringView date) {
            MahjongRulesStats* totals = TotalsOfRules(all, rules);
            if (totals == nullptr) {
                return;
            }
            ++totals->hands;
            switch (hand.kind) {
                case StatsHandKind::Won: {
                    ++totals->handsWon;
                    totals->wonScoreSum += hand.score;
                    MahjongBestHand won;
                    won.score = hand.score;
                    won.doubles = hand.doubles;
                    won.tiles = NotationOf(hand.tiles);
                    won.date.assign(date.data(), date.size());
                    KeepBetter(totals->best, won);
                    break;
                }
                case StatsHandKind::GivenAway:
                    ++totals->handsGivenAway;
                    break;
                case StatsHandKind::Drawn:
                    ++totals->handsDrawn;
                    break;
                case StatsHandKind::Other:
                    break;
            }
        }

        /// What a finished match adds: the numbers of its preset and the entry of the recent list, with @p levels as its levels. The
        /// person has to be a seat.
        void AddMatch(Vector<MahjongRulesStats>& all, Vector<MahjongRecentMatch>& recent, const StatsMatch& match, String levels) {
            const int place = PlaceOf(match.scores, match.person);
            if (MahjongRulesStats* totals = TotalsOfRules(all, match.rules)) {
                ++totals->matches;
                CountPlace(*totals, place);
                totals->matchScoreSum += match.scores[match.person];
            }
            MahjongRecentMatch entry;
            entry.date = match.date;
            entry.rules = match.rules;
            entry.hands = match.hands;
            entry.levels = eastl::move(levels);
            entry.seat = match.person;
            entry.place = place;
            entry.scores.assign(match.scores.begin(), match.scores.end());
            recent.insert(recent.begin(), eastl::move(entry));
            if (recent.size() > kMaxRecentMatches) {
                recent.resize(kMaxRecentMatches);
            }
        }

        bool IsCount(int64_t value) noexcept {
            return value >= 0 && value <= kMaxStatsCount;
        }

        Optional<String> CheckTotals(const MahjongRulesStats& totals) {
            for (const int64_t count : {totals.matches, totals.firsts, totals.seconds, totals.thirds, totals.fourths, totals.hands, totals.handsWon, totals.handsGivenAway, totals.handsDrawn}) {
                if (!IsCount(count)) {
                    return Format("a count of the rules '{}' is {}, not within 0..{}", totals.rules, count, kMaxStatsCount);
                }
            }
            if (totals.matchScoreSum < -kMaxStatsSum || totals.matchScoreSum > kMaxStatsSum || totals.wonScoreSum < 0 || totals.wonScoreSum > kMaxStatsSum) {
                return Format("a sum of scores of the rules '{}' is out of bounds", totals.rules);
            }
            if (totals.best.score < 0 || totals.best.doubles < 0) {
                return Format("the best hand of the rules '{}' has a negative score or doubles", totals.rules);
            }
            const Optional<Vector<Tile>> tiles = ParseTiles(StringView(totals.best.tiles.c_str(), totals.best.tiles.size()));
            if (!tiles || tiles->size() > static_cast<size_t>(kMaxWinningTiles)) {
                return Format("the tiles of the best hand of the rules '{}' are not at most {} tiles", totals.rules, kMaxWinningTiles);
            }
            return std::nullopt;
        }

        Optional<String> CheckRecent(const MahjongRecentMatch& match, StatsSource source) {
            if (match.hands < 0) {
                return Format("a recent match has {} hands", match.hands);
            }
            if (!IsSeat(match.seat)) {
                return Format("a recent match has the person at the seat {}", match.seat);
            }
            if (match.place < 1 || match.place > kSeatCount) {
                return Format("a recent match has the place {}", match.place);
            }
            if (match.scores.size() != static_cast<size_t>(kSeatCount)) {
                return Format("a recent match has {} scores, not {}", match.scores.size(), kSeatCount);
            }
            const bool levels = source == StatsSource::Online ? match.levels.empty() : ParseLevelsText(StringView(match.levels.c_str(), match.levels.size())).has_value();
            if (!levels) {
                return Format("a recent match has the levels '{}'", match.levels);
            }
            return std::nullopt;
        }

        /// The numbers of one source as a file has them: its recent list is cut, anything else wrong is returned.
        Optional<String> CheckSource(const Vector<MahjongRulesStats>& totals, Vector<MahjongRecentMatch>& recent, StatsSource source) {
            if (totals.size() > kMaxStatsRules) {
                return Format("the statistics name {} rule sets, more than the {} allowed", totals.size(), kMaxStatsRules);
            }
            for (const MahjongRulesStats& entry : totals) {
                if (Optional<String> wrong = CheckTotals(entry)) {
                    return wrong;
                }
            }
            if (recent.size() > kMaxRecentMatches) {
                recent.resize(kMaxRecentMatches);
            }
            for (const MahjongRecentMatch& match : recent) {
                if (Optional<String> wrong = CheckRecent(match, source)) {
                    return wrong;
                }
            }
            return std::nullopt;
        }

    }  // namespace

    StatsHand StatsHandOf(const HandModel& finished, Seat person) {
        StatsHand hand;
        const HandSettlement settlement = SettleHand(finished);
        if (settlement.kind == ResultKind::Drawn) {
            hand.kind = StatsHandKind::Drawn;
            return hand;
        }
        const HandResult& result = *finished.Result();
        const bool further = settlement.alsoWon[person];
        if (settlement.winner == person || further) {
            hand.kind = StatsHandKind::Won;
            hand.score = HandScoreOf(settlement.scores, settlement.east, result, person, finished.GetSettings().rules);
            hand.doubles = settlement.breakdowns[person].doubles;
            // The winning tile went into the first winner's hand alone
            hand.tiles = WinningTilesOf(result, &finished.GetHand(person), !further);
        } else if (result.from == person && result.source != WinSource::SelfDraw) {
            hand.kind = StatsHandKind::GivenAway;
        }
        return hand;
    }

    int PlaceOf(const SeatScores& scores, Seat seat) noexcept {
        return 1 + static_cast<int>(eastl::count_if(scores.begin(), scores.end(), [own = scores[seat]](int other) { return other > own; }));
    }

    bool CountHand(MahjongStatsSave& stats, StringView matchId, int handNumber, StringView rules, const StatsHand& hand, StringView date) {
        if (matchId.empty()) {
            return false;
        }
        FollowMatch(stats, matchId);
        if (handNumber <= stats.handsCounted) {
            return false;
        }
        stats.handsCounted = handNumber;
        AddHand(stats.totals, rules, hand, date);
        return true;
    }

    bool CountMatch(MahjongStatsSave& stats, StringView matchId, const StatsMatch& match) {
        if (matchId.empty() || !IsSeat(match.person)) {
            return false;
        }
        FollowMatch(stats, matchId);
        if (stats.matchCounted) {
            return false;
        }
        stats.matchCounted = true;
        AddMatch(stats.totals, stats.recent, match, LevelsText(match.levels));
        return true;
    }

    bool CountOnlineHand(MahjongStatsSave& stats, uint64_t handKey, StringView rules, const StatsHand& hand, StringView date) {
        if (handKey == 0 || handKey == stats.online.lastHand) {
            return false;
        }
        stats.online.lastHand = handKey;
        AddHand(stats.online.totals, rules, hand, date);
        return true;
    }

    bool CountOnlineMatch(MahjongStatsSave& stats, uint64_t handKey, const StatsMatch& match) {
        if (handKey == 0 || handKey == stats.online.lastMatch || !IsSeat(match.person)) {
            return false;
        }
        stats.online.lastMatch = handKey;
        AddMatch(stats.online.totals, stats.online.recent, match, String());
        return true;
    }

    const Vector<MahjongRulesStats>& TotalsOf(const MahjongStatsSave& stats, StatsSource source) noexcept {
        return source == StatsSource::Online ? stats.online.totals : stats.totals;
    }

    const Vector<MahjongRecentMatch>& RecentOf(const MahjongStatsSave& stats, StatsSource source) noexcept {
        return source == StatsSource::Online ? stats.online.recent : stats.recent;
    }

    bool HasStats(const MahjongStatsSave& stats, StatsSource source) noexcept {
        return !TotalsOf(stats, source).empty() || !RecentOf(stats, source).empty();
    }

    StatsTotals TotalsOverAll(const MahjongStatsSave& stats, StatsSource source) {
        StatsTotals all;
        MahjongRulesStats& sums = all.sums;
        for (const MahjongRulesStats& entry : TotalsOf(stats, source)) {
            sums.matches += entry.matches;
            sums.firsts += entry.firsts;
            sums.seconds += entry.seconds;
            sums.thirds += entry.thirds;
            sums.fourths += entry.fourths;
            sums.matchScoreSum += entry.matchScoreSum;
            sums.hands += entry.hands;
            sums.handsWon += entry.handsWon;
            sums.handsGivenAway += entry.handsGivenAway;
            sums.handsDrawn += entry.handsDrawn;
            sums.wonScoreSum += entry.wonScoreSum;
            if (KeepBetter(sums.best, entry.best)) {
                all.bestRules = entry.rules;
            }
        }
        return all;
    }

    void ResetStats(MahjongStatsSave& stats) {
        stats.totals.clear();
        stats.recent.clear();
        stats.online.totals.clear();
        stats.online.recent.clear();
    }

    std::expected<MahjongStatsSave, String> ReadStats(MahjongStatsSave save) {
        if (!IsCount(save.handsCounted)) {
            return std::unexpected(Format("the counted hands of the running match are {}", save.handsCounted));
        }
        if (Optional<String> wrong = CheckSource(save.totals, save.recent, StatsSource::Device)) {
            return std::unexpected(eastl::move(*wrong));
        }
        if (Optional<String> wrong = CheckSource(save.online.totals, save.online.recent, StatsSource::Online)) {
            return std::unexpected(Format("online: {}", *wrong));
        }
        return save;
    }

}  // namespace BECore::Mahjong
