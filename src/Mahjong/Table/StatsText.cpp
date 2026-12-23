#include "StatsText.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kNoValue = "-";
        constexpr StringView kScoreSeparator = "  ";
        constexpr StringView kLevelSeparator = ", ";
        constexpr int64_t kWholeInPercent = 100;

        const MahjongRulesStats* FindTotals(const MahjongStatsSave& stats, StatsSource source, StringView rules) {
            for (const MahjongRulesStats& totals : TotalsOf(stats, source)) {
                if (StringView(totals.rules.c_str(), totals.rules.size()) == rules) {
                    return &totals;
                }
            }
            return nullptr;
        }

        /// The sections at the head of the enum that the list of @p source has no page of
        int SkippedSections(StatsSource source) noexcept {
            return source == StatsSource::Online ? 0 : static_cast<int>(StatsSection::Matches);
        }

        /// The sections before the recent matches have one page each
        int FirstRecentPage(StatsSource source) noexcept {
            return static_cast<int>(StatsSection::Recent) - SkippedSections(source);
        }

        int ClampPage(const MahjongStatsSave& stats, StatsSource source, int page) noexcept {
            return eastl::clamp(page, 0, StatsPageCount(stats, source) - 1);
        }

        StatsSection SectionOf(StatsSource source, int page) noexcept {
            return page < FirstRecentPage(source) ? static_cast<StatsSection>(page + SkippedSections(source)) : StatsSection::Recent;
        }

        /// Whether the filter of the rules says anything of @p section
        bool IsFiltered(StatsSection section) noexcept {
            return section != StatsSection::Rating && section != StatsSection::Recent;
        }

        /// @p sum / @p count to the nearest whole number, halves away from zero.
        int64_t Rounded(int64_t sum, int64_t count) noexcept {
            const int64_t half = count / 2;
            return (sum >= 0 ? sum + half : sum - half) / count;
        }

        String Number(int64_t value) {
            return Format("{}", value);
        }

        String Mean(int64_t sum, int64_t count) {
            return count > 0 ? Number(Rounded(sum, count)) : String(kNoValue.data(), kNoValue.size());
        }

        /// The unit of the numbers kept under @p rules; points for a name this program has no preset of.
        ScoreUnit UnitOfRules(StringView rules) {
            const RulePreset* preset = FindRulePreset(rules);
            return preset != nullptr ? ScoreUnitOf(preset->rules) : ScoreUnit::Points;
        }

        /// Whether the source holds numbers of a table in han and of another one: their scores are of two scales, which no average joins.
        bool MixesHan(const MahjongStatsSave& stats, StatsSource source) {
            const Vector<MahjongRulesStats>& totals = TotalsOf(stats, source);
            const auto isHan = [](const MahjongRulesStats& entry) { return UnitOfRules(StringView(entry.rules.c_str(), entry.rules.size())) == ScoreUnit::Han; };
            return eastl::any_of(totals.begin(), totals.end(), isHan) && !eastl::all_of(totals.begin(), totals.end(), isHan);
        }

        String Share(const UIStrings& strings, int64_t part, int64_t whole) {
            if (whole <= 0) {
                return Number(part);
            }
            return Tr(strings, "stats.value.share", {{"count", Number(part)}, {"percent", Number(Rounded(part * kWholeInPercent, whole))}});
        }

        void AddRow(const UIStrings& strings, StatsPage& page, StringView captionKey, String value) {
            page.rows.push_back({Tr(strings, captionKey), eastl::move(value)});
        }

        void AddMatches(const UIStrings& strings, const MahjongRulesStats& totals, bool averaged, StatsPage& page) {
            AddRow(strings, page, "stats.row.matches", Number(totals.matches));
            AddRow(strings, page, "stats.row.first", Number(totals.firsts));
            AddRow(strings, page, "stats.row.second", Number(totals.seconds));
            AddRow(strings, page, "stats.row.third", Number(totals.thirds));
            AddRow(strings, page, "stats.row.fourth", Number(totals.fourths));
            AddRow(strings, page, "stats.row.meanScore", Mean(totals.matchScoreSum, averaged ? totals.matches : 0));
        }

        void AddHands(const UIStrings& strings, const MahjongRulesStats& totals, bool averaged, StatsPage& page) {
            AddRow(strings, page, "stats.row.hands", Number(totals.hands));
            AddRow(strings, page, "stats.row.won", Share(strings, totals.handsWon, totals.hands));
            AddRow(strings, page, "stats.row.givenAway", Share(strings, totals.handsGivenAway, totals.hands));
            AddRow(strings, page, "stats.row.drawn", Number(totals.handsDrawn));
            AddRow(strings, page, "stats.row.meanWon", Mean(totals.wonScoreSum, averaged ? totals.handsWon : 0));
        }

        /// The score of a hand won under @p rules, with its fan or han under a table that counts them.
        String BestScore(const UIStrings& strings, const MahjongBestHand& best, StringView rules) {
            const ScoreUnit unit = UnitOfRules(rules);
            // A yakuman counts no han
            if (unit == ScoreUnit::Han && best.doubles > 0) {
                return Tr(strings, "stats.value.han", {{"score", Number(best.score)}, {"han", Number(best.doubles)}});
            }
            if (unit != ScoreUnit::Fan) {
                return Number(best.score);
            }
            const RulePreset* preset = FindRulePreset(rules);
            // A limit hand counts no doubles: its fan is its score read back through the table, as on the end screen
            const int fan = best.doubles > 0 ? best.doubles : FanOfScore(preset->rules, kDefaultLimit, best.score);
            return Tr(strings, "stats.value.fan", {{"score", Number(best.score)}, {"fan", Number(fan)}});
        }

        void AddBestHand(const UIStrings& strings, const MahjongBestHand& best, StringView rules, StatsPage& page) {
            if (best.tiles.empty()) {
                page.note = Tr(strings, "stats.noBest");
                return;
            }
            AddRow(strings, page, "stats.row.score", BestScore(strings, best, rules));
            AddRow(strings, page, "stats.row.rules", RulePresetName(strings, rules));
            AddRow(strings, page, "stats.row.date", best.date);
            if (Optional<Vector<Tile>> tiles = ParseTiles(StringView(best.tiles.c_str(), best.tiles.size()))) {
                page.tiles = eastl::move(*tiles);
                if (page.tiles.size() > static_cast<size_t>(kMaxWinningTiles)) {
                    page.tiles.resize(kMaxWinningTiles);
                }
            }
        }

        /// The final points by seat, the person's own in brackets.
        String PointsOf(const MahjongRecentMatch& match) {
            String text;
            for (size_t seat = 0; seat < match.scores.size(); ++seat) {
                if (!text.empty()) {
                    text.append(kScoreSeparator.data(), kScoreSeparator.size());
                }
                const bool own = static_cast<int>(seat) == match.seat;
                text.append(own ? Format("[{}]", match.scores[seat]) : Format("{}", match.scores[seat]));
            }
            return text;
        }

        String ComputerLevelsOf(const MahjongRecentMatch& match) {
            String text;
            const Optional<SeatLevels> levels = ParseLevelsText(StringView(match.levels.c_str(), match.levels.size()));
            for (Seat seat = 0; levels && seat < kSeatCount; ++seat) {
                if (seat == match.seat) {
                    continue;
                }
                if (!text.empty()) {
                    text.append(kLevelSeparator.data(), kLevelSeparator.size());
                }
                const StringView level = LevelText((*levels)[seat]);
                text.append(level.data(), level.size());
            }
            return text;
        }

        /// What stands beside the place: a room tells a client no levels
        String OpponentsOf(const UIStrings& strings, const MahjongRecentMatch& match, StatsSource source) {
            if (source == StatsSource::Online) {
                return Tr(strings, "stats.recent.online");
            }
            return Tr(strings, "stats.recent.levels", {{"levels", ComputerLevelsOf(match)}});
        }

        void AddRecent(const UIStrings& strings, const MahjongStatsSave& stats, StatsSource source, int recentPage, StatsPage& page) {
            const Vector<MahjongRecentMatch>& matches = RecentOf(stats, source);
            if (matches.empty()) {
                page.note = Tr(strings, "stats.noRecent");
                return;
            }
            const size_t first = static_cast<size_t>(recentPage) * kStatsMatchesPerPage;
            const size_t end = eastl::min(matches.size(), first + kStatsMatchesPerPage);
            for (size_t i = first; i < end; ++i) {
                const MahjongRecentMatch& match = matches[i];
                page.rows.push_back({Tr(strings, "stats.recent.head", {{"date", match.date}, {"rules", RulePresetName(strings, match.rules)}}), String()});
                page.rows.push_back({PointsOf(match), String()});
                page.rows.push_back({OpponentsOf(strings, match, source), Tr(strings, "stats.recent.place", {{"place", Number(match.place)}})});
            }
        }

        /// The sentence of a rating that has no numbers to show
        StringView RatingNoteKey(OnlineRatingState state) noexcept {
            switch (state) {
                case OnlineRatingState::Unavailable:
                    return "stats.rating.unavailable";
                case OnlineRatingState::SignIn:
                    return "stats.rating.signIn";
                case OnlineRatingState::Unreachable:
                    return "stats.rating.unreachable";
                case OnlineRatingState::NoRatings:
                    return "stats.rating.noRatings";
                case OnlineRatingState::NoMatches:
                    return "stats.rating.noMatches";
                case OnlineRatingState::Idle:  // the question follows the page
                case OnlineRatingState::Asking:
                case OnlineRatingState::Rated:
                    break;
            }
            return "stats.rating.asking";
        }

        void AddRating(const UIStrings& strings, const StatsRating& rating, StatsPage& page) {
            if (rating.state != OnlineRatingState::Rated) {
                page.note = Tr(strings, RatingNoteKey(rating.state));
                return;
            }
            AddRow(strings, page, "stats.row.rating", Number(rating.rating));
            AddRow(strings, page, "stats.row.ratedMatches", Number(rating.matches));
            AddRow(strings, page, "stats.row.lastChange", Format("{:+}", rating.lastChange));
            page.scale = Tr(strings, "stats.rating.scale",
                            {{"start", Number(kStartRating)}, {"anchor", Number(kPointAnchorRating)}, {"level", Number(kPointAnchorLevel.number)}, {"step", Number(kRatingPerLevel)}});
        }

        StringView TitleKey(StatsSection section) noexcept {
            switch (section) {
                case StatsSection::Rating:
                    return "stats.title.rating";
                case StatsSection::Matches:
                    return "stats.title.matches";
                case StatsSection::Hands:
                    return "stats.title.hands";
                case StatsSection::BestHand:
                    return "stats.title.best";
                case StatsSection::Recent:
                    return "stats.title.recent";
            }
            return "stats.title.matches";
        }

        StringView SourceKey(StatsSource source) noexcept {
            return source == StatsSource::Online ? "stats.source.online" : "stats.source.local";
        }

    }  // namespace

    void StatsScreen::Restart(StatsSource source) {
        _source = source;
        _filter.clear();
        _page = 0;
        _confirmingReset = false;
        ++_version;
    }

    void StatsScreen::ToggleSource(const MahjongStatsSave& stats) {
        if (_confirmingReset) {
            return;
        }
        const int page = ClampPage(stats, _source, _page);
        const int skipped = SkippedSections(_source);
        _source = _source == StatsSource::Device ? StatsSource::Online : StatsSource::Device;
        _filter.clear();
        _page = ClampPage(stats, _source, page == 0 ? 0 : page + skipped - SkippedSections(_source));
        ++_version;
    }

    void StatsScreen::StepFilter(const MahjongStatsSave& stats, int step) {
        if (_confirmingReset || !IsFiltered(SectionOf(_source, ClampPage(stats, _source, _page)))) {
            return;
        }
        const Vector<String> filters = StatsFilters(stats, _source);
        const int count = static_cast<int>(filters.size());
        const auto found = eastl::find(filters.begin(), filters.end(), _filter);
        const int at = found == filters.end() ? 0 : static_cast<int>(found - filters.begin());
        _filter = filters[static_cast<size_t>(((at + step) % count + count) % count)];
        ++_version;
    }

    void StatsScreen::StepPage(const MahjongStatsSave& stats, int step) {
        if (_confirmingReset) {
            return;
        }
        _page = ClampPage(stats, _source, ClampPage(stats, _source, _page) + step);
        ++_version;
    }

    void StatsScreen::AskReset(const MahjongStatsSave& stats) {
        if (_confirmingReset || !HasStats(stats) || SectionOf(_source, ClampPage(stats, _source, _page)) == StatsSection::Rating) {
            return;
        }
        _confirmingReset = true;
        ++_version;
    }

    bool StatsScreen::CancelReset() {
        if (!_confirmingReset) {
            return false;
        }
        _confirmingReset = false;
        ++_version;
        return true;
    }

    bool HasStats(const MahjongStatsSave& stats) noexcept {
        return HasStats(stats, StatsSource::Device) || HasStats(stats, StatsSource::Online);
    }

    Vector<String> StatsFilters(const MahjongStatsSave& stats, StatsSource source) {
        Vector<String> filters(1);
        for (const RulePresetWords& words : OfferedRulePresets()) {
            if (FindTotals(stats, source, words.preset) != nullptr) {
                filters.emplace_back(words.preset.data(), words.preset.size());
            }
        }
        for (const MahjongRulesStats& totals : TotalsOf(stats, source)) {
            if (FindRulePresetWords(StringView(totals.rules.c_str(), totals.rules.size())) == nullptr) {
                filters.push_back(totals.rules);
            }
        }
        return filters;
    }

    int StatsPageCount(const MahjongStatsSave& stats, StatsSource source) noexcept {
        const int matches = static_cast<int>(RecentOf(stats, source).size());
        return FirstRecentPage(source) + eastl::max((matches + kStatsMatchesPerPage - 1) / kStatsMatchesPerPage, 1);
    }

    StatsPage FormatStatsPage(const UIStrings& strings, const MahjongStatsSave& stats, const StatsScreen& screen, const StatsRating& rating) {
        StatsPage page;
        const StatsSource source = screen.Source();
        const int number = ClampPage(stats, source, screen.Page());
        page.section = SectionOf(source, number);
        page.title = Tr(strings, TitleKey(page.section));
        page.source = Tr(strings, SourceKey(source));
        page.pager = Tr(strings, "stats.pager", {{"n", Number(number + 1)}, {"total", Number(StatsPageCount(stats, source))}});
        page.hasPrevious = number > 0;
        page.hasNext = number + 1 < StatsPageCount(stats, source);
        page.canReset = HasStats(stats) && page.section != StatsSection::Rating;
        page.confirmingReset = screen.IsConfirmingReset();

        const MahjongRulesStats* own = FindTotals(stats, source, screen.Filter());
        const bool filtered = IsFiltered(page.section);
        page.filter = own != nullptr && filtered ? RulePresetName(strings, screen.Filter()) : Tr(strings, "stats.filter.all");
        page.canFilter = filtered && !TotalsOf(stats, source).empty();
        if (page.section == StatsSection::Rating) {
            AddRating(strings, rating, page);
            return page;
        }
        if (!HasStats(stats, source)) {
            page.note = Tr(strings, "stats.empty");
            return page;
        }
        if (page.section == StatsSection::Recent) {
            AddRecent(strings, stats, source, number - FirstRecentPage(source), page);
            return page;
        }
        const StatsTotals all = own == nullptr ? TotalsOverAll(stats, source) : StatsTotals{};
        const MahjongRulesStats& totals = own != nullptr ? *own : all.sums;
        const bool averaged = own != nullptr || !MixesHan(stats, source);
        switch (page.section) {
            case StatsSection::Matches:
                AddMatches(strings, totals, averaged, page);
                break;
            case StatsSection::Hands:
                AddHands(strings, totals, averaged, page);
                break;
            case StatsSection::BestHand: {
                const String& rules = own != nullptr ? own->rules : all.bestRules;
                AddBestHand(strings, totals.best, StringView(rules.c_str(), rules.size()), page);
                break;
            }
            case StatsSection::Rating:
            case StatsSection::Recent:
                break;
        }
        return page;
    }

}  // namespace BECore::Mahjong
