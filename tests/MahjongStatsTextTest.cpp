#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/StringsTestSupport.h>

/** The pages of the screen `Statistics` over a made-up state (`Table/StatsText.h`). */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kSectionPages = static_cast<int>(StatsSection::Recent);
        constexpr const char* kUnknownRules = "from-tomorrow";
        constexpr const char* kBestTiles = "1p 1p 1p 2p 3p 4p 5p 6p 7p 8p 8p 9p 9p 9p";

        MahjongRulesStats Totals(const char* rules, int64_t matches, int64_t hands, int64_t won) {
            MahjongRulesStats totals;
            totals.rules = rules;
            totals.matches = matches;
            totals.hands = hands;
            totals.handsWon = won;
            return totals;
        }

        MahjongRecentMatch Recent(int day) {
            MahjongRecentMatch match;
            match.date = Format("2026-11-{:02}", day);
            match.rules = "classic";
            match.hands = 16;
            match.levels = "5,2,6,10";
            match.seat = 1;
            match.place = 3;
            match.scores = {480, 560, 470, 490};
            return match;
        }

        /// Numbers of three rule sets, listed in another order than the filter steps through them, and @p recent finished matches.
        MahjongStatsSave MadeUpStats(int recent) {
            MahjongStatsSave stats;
            stats.totals.push_back(Totals(kUnknownRules, 0, 1, 0));
            MahjongRulesStats hongKong = Totals("hong-kong", 0, 7, 2);
            hongKong.wonScoreSum = 200;
            hongKong.best = {};
            hongKong.best.score = 192;
            hongKong.best.doubles = 5;
            hongKong.best.tiles = kBestTiles;
            hongKong.best.date = "2026-11-30";
            stats.totals.push_back(hongKong);
            MahjongRulesStats classic = Totals("classic", 3, 24, 6);
            classic.firsts = 1;
            classic.seconds = 1;
            classic.fourths = 1;
            classic.matchScoreSum = 1601;
            classic.handsGivenAway = 3;
            classic.handsDrawn = 2;
            classic.wonScoreSum = 100;
            classic.best.score = 48;
            classic.best.doubles = 1;
            classic.best.tiles = "5p 5p 5p 6p 6p";
            classic.best.date = "2026-11-29";
            stats.totals.push_back(classic);
            for (int i = 0; i < recent; ++i) {
                stats.recent.push_back(Recent(recent - i));
            }
            return stats;
        }

        StatsScreen ScreenAt(const MahjongStatsSave& stats, StringView filter, int page) {
            StatsScreen screen;
            for (size_t step = 0; step < StatsFilters(stats).size() && screen.Filter() != filter; ++step) {
                screen.StepFilter(stats, 1);
            }
            EXPECT_EQ(screen.Filter(), filter);
            screen.StepPage(stats, page);
            EXPECT_EQ(screen.Page(), page);
            return screen;
        }

        StatsPage PageAt(const MahjongStatsSave& stats, StringView filter, int page) {
            return FormatStatsPage(ShippedWords(), stats, ScreenAt(stats, filter, page));
        }

        Vector<String> ValuesOf(const StatsPage& page) {
            Vector<String> values;
            for (const StatsRow& row : page.rows) {
                values.push_back(row.value);
            }
            return values;
        }

        /// A word of the page that is no key of the table and has no placeholder left.
        void ExpectWords(const String& text) {
            EXPECT_FALSE(text.empty());
            EXPECT_EQ(text.find("stats."), String::npos) << text.c_str();
            EXPECT_EQ(text.find('{'), String::npos) << text.c_str();
        }

    }  // namespace

    TEST(MahjongStatsTextTest, EveryPageOfEveryFilterIsWordedInEveryLanguageAndFitsTheRows) {
        UIStrings strings;
        LoadShippedWords(strings);
        const MahjongStatsSave stats = MadeUpStats(static_cast<int>(kMaxRecentMatches));
        Vector<String> titles;
        ForEachLanguage(strings, [&](PoolString) {
            StatsScreen screen;
            for (size_t filter = 0; filter < StatsFilters(stats).size(); ++filter) {
                screen.StepPage(stats, -StatsPageCount(stats));
                for (int number = 0; number < StatsPageCount(stats); ++number) {
                    const StatsPage page = FormatStatsPage(strings, stats, screen);
                    ExpectWords(page.title);
                    ExpectWords(page.filter);
                    ExpectWords(page.pager);
                    EXPECT_LE(page.rows.size(), static_cast<size_t>(kStatsRows));
                    EXPECT_LE(page.tiles.size(), static_cast<size_t>(kMaxWinningTiles));
                    EXPECT_NE(page.rows.empty(), page.note.empty()) << "rows or one sentence";
                    for (const StatsRow& row : page.rows) {
                        ExpectWords(row.caption);
                        if (!row.value.empty()) {
                            ExpectWords(row.value);
                        }
                    }
                    if (!page.note.empty()) {
                        ExpectWords(page.note);
                    }
                    screen.StepPage(stats, 1);
                }
                screen.StepPage(stats, -StatsPageCount(stats));
                screen.StepFilter(stats, 1);
            }
            titles.push_back(FormatStatsPage(strings, stats, StatsScreen{}).title);
        });
        ASSERT_EQ(titles.size(), 2u);
        EXPECT_NE(titles[0], titles[1]);
    }

    TEST(MahjongStatsTextTest, TheFilterStepsThroughAllRulesThenThoseWithNumbersAsAListOfThemShows) {
        const MahjongStatsSave stats = MadeUpStats(1);
        EXPECT_EQ(StatsFilters(stats), (Vector<String>{"", "classic", "hong-kong", kUnknownRules}));

        StatsScreen screen;
        screen.StepFilter(stats, -1);
        EXPECT_EQ(screen.Filter(), kUnknownRules) << "round the ends";
        EXPECT_EQ(FormatStatsPage(ShippedWords(), stats, screen).filter, kUnknownRules) << "rules nobody words are named as they are";
        screen.StepFilter(stats, 1);
        EXPECT_EQ(screen.Filter(), "");
        screen.StepFilter(stats, 1);
        EXPECT_EQ(FormatStatsPage(ShippedWords(), stats, screen).filter, RulePresetName(ShippedWords(), "classic"));
    }

    TEST(MahjongStatsTextTest, ThePagesOfTheMatchesAndTheHandsCountTheRulesOfTheFilter) {
        const MahjongStatsSave stats = MadeUpStats(0);
        EXPECT_EQ(ValuesOf(PageAt(stats, "classic", 0)), (Vector<String>{"3", "1", "1", "0", "1", "534"})) << "the mean is rounded";
        EXPECT_EQ(ValuesOf(PageAt(stats, "classic", 1)), (Vector<String>{"24", "6 (25%)", "3 (13%)", "2", "17"}));
        EXPECT_EQ(ValuesOf(PageAt(stats, "hong-kong", 0)), (Vector<String>{"0", "0", "0", "0", "0", "-"})) << "a mean of nothing is a dash";
        EXPECT_EQ(ValuesOf(PageAt(stats, kUnknownRules, 1)), (Vector<String>{"1", "0 (0%)", "0 (0%)", "0", "-"}));
        EXPECT_EQ(ValuesOf(PageAt(stats, "", 1))[0], "32") << "all rules add up";
    }

    TEST(MahjongStatsTextTest, TheBestHandShowsItsTilesAndItsFanUnderATableOfFan) {
        MahjongStatsSave stats = MadeUpStats(0);
        const UIStrings& strings = ShippedWords();

        const StatsPage classic = PageAt(stats, "classic", 2);
        EXPECT_EQ(ValuesOf(classic), (Vector<String>{"48", RulePresetName(strings, "classic"), "2026-11-29"}));
        EXPECT_EQ(classic.tiles, (Vector<Tile>{T("5p"), T("5p"), T("5p"), T("6p"), T("6p")}));

        const StatsPage all = PageAt(stats, "", 2);
        EXPECT_EQ(ValuesOf(all), (Vector<String>{"192 (5 fan)", RulePresetName(strings, "hong-kong"), "2026-11-30"})) << "the highest of all, worded by its own rules";
        EXPECT_EQ(all.tiles.size(), 14u);

        stats.totals[1].best.doubles = 0;
        const String limit = ValuesOf(PageAt(stats, "hong-kong", 2))[0];
        EXPECT_EQ(limit.find("(0 fan)"), String::npos) << "a hand that counts no doubles has the fan of its score: " << limit.c_str();
        EXPECT_NE(limit.find("fan)"), String::npos);

        const StatsPage none = PageAt(stats, kUnknownRules, 2);
        EXPECT_TRUE(none.rows.empty());
        EXPECT_TRUE(none.tiles.empty());
        EXPECT_EQ(none.note, Tr(strings, "stats.noBest"));
    }

    TEST(MahjongStatsTextTest, TheRecentMatchesArePagedNewestFirstOverAllRules) {
        const MahjongStatsSave stats = MadeUpStats(static_cast<int>(kMaxRecentMatches));
        const int pages = kSectionPages + (static_cast<int>(kMaxRecentMatches) + kStatsMatchesPerPage - 1) / kStatsMatchesPerPage;
        ASSERT_EQ(StatsPageCount(stats), pages);

        StatsScreen screen = ScreenAt(stats, "hong-kong", kSectionPages);
        const StatsPage first = FormatStatsPage(ShippedWords(), stats, screen);
        EXPECT_EQ(first.section, StatsSection::Recent);
        EXPECT_FALSE(first.canFilter);
        EXPECT_EQ(first.filter, Tr(ShippedWords(), "stats.filter.all"));
        ASSERT_EQ(first.rows.size(), static_cast<size_t>(kStatsRows));
        EXPECT_NE(first.rows[0].caption.find("2026-11-20"), String::npos) << first.rows[0].caption.c_str();
        EXPECT_NE(first.rows[2].value.find('3'), String::npos) << "the place";
        EXPECT_EQ(first.rows[1].caption, "480  [560]  470  490") << "the person's points are marked";
        EXPECT_NE(first.rows[2].caption.find("5, 6, 10"), String::npos) << "the levels of the computers: " << first.rows[2].caption.c_str();
        EXPECT_TRUE(first.rows[0].value.empty() && first.rows[1].value.empty());
        const uint64_t version = screen.Version();
        screen.StepFilter(stats, 1);
        EXPECT_EQ(screen.Version(), version) << "the filter says nothing of this page";

        screen.StepPage(stats, 100);
        EXPECT_EQ(screen.Page(), pages - 1);
        const StatsPage last = FormatStatsPage(ShippedWords(), stats, screen);
        EXPECT_FALSE(last.hasNext);
        EXPECT_TRUE(last.hasPrevious);
        const int onTheLast = static_cast<int>(kMaxRecentMatches) - (pages - kSectionPages - 1) * kStatsMatchesPerPage;
        ASSERT_EQ(last.rows.size(), static_cast<size_t>(onTheLast * kStatsRowsPerMatch));
        EXPECT_NE(last.rows[last.rows.size() - kStatsRowsPerMatch].caption.find("2026-11-01"), String::npos) << "the oldest comes last";

        screen.StepPage(stats, -100);
        EXPECT_EQ(screen.Page(), 0);
        const StatsPage start = FormatStatsPage(ShippedWords(), stats, screen);
        EXPECT_FALSE(start.hasPrevious);
        EXPECT_EQ(screen.Filter(), "hong-kong") << "the filter is kept";

        const MahjongStatsSave unfinished = MadeUpStats(0);
        EXPECT_EQ(StatsPageCount(unfinished), kSectionPages + 1);
        EXPECT_EQ(PageAt(unfinished, "", kSectionPages).note, Tr(ShippedWords(), "stats.noRecent"));
    }

    TEST(MahjongStatsTextTest, WithNothingCountedEveryPageSaysSoAndNothingCanBeChosenOrErased) {
        const MahjongStatsSave empty;
        StatsScreen screen;
        for (int number = 0; number < StatsPageCount(empty); ++number) {
            const StatsPage page = FormatStatsPage(ShippedWords(), empty, screen);
            EXPECT_TRUE(page.rows.empty());
            EXPECT_TRUE(page.tiles.empty());
            EXPECT_EQ(page.note, Tr(ShippedWords(), "stats.empty"));
            EXPECT_FALSE(page.canFilter);
            EXPECT_FALSE(page.canReset);
            screen.StepPage(empty, 1);
        }
        screen.AskReset(empty);
        EXPECT_FALSE(screen.IsConfirmingReset());
    }

    TEST(MahjongStatsTextTest, AScreenTurnedToWhatIsErasedShowsAllRulesAndThePagesThereAre) {
        const MahjongStatsSave stats = MadeUpStats(static_cast<int>(kMaxRecentMatches));
        const StatsScreen screen = ScreenAt(stats, "hong-kong", StatsPageCount(stats) - 1);

        const StatsPage erased = FormatStatsPage(ShippedWords(), MahjongStatsSave{}, screen);

        EXPECT_EQ(erased.filter, Tr(ShippedWords(), "stats.filter.all"));
        EXPECT_FALSE(erased.hasNext);
        EXPECT_EQ(erased.note, Tr(ShippedWords(), "stats.empty"));
    }

    TEST(MahjongStatsTextTest, TheQuestionOfErasingHoldsTheScreenAndOneStepOfEscapeTakesItDown) {
        const MahjongStatsSave stats = MadeUpStats(5);
        StatsScreen screen = ScreenAt(stats, "classic", 1);
        EXPECT_FALSE(screen.CancelReset()) << "no question: Escape closes the screen";

        screen.AskReset(stats);
        EXPECT_TRUE(FormatStatsPage(ShippedWords(), stats, screen).confirmingReset);
        const uint64_t asked = screen.Version();
        screen.StepPage(stats, 1);
        screen.StepFilter(stats, 1);
        screen.AskReset(stats);
        EXPECT_EQ(screen.Version(), asked);

        EXPECT_TRUE(screen.CancelReset());
        EXPECT_NE(screen.Version(), asked);
        EXPECT_FALSE(screen.IsConfirmingReset());
        EXPECT_EQ(screen.Page(), 1);
        EXPECT_FALSE(screen.CancelReset());

        screen.AskReset(stats);
        screen.Restart();
        EXPECT_FALSE(screen.IsConfirmingReset());
        EXPECT_EQ(screen.Page(), 0);
        EXPECT_EQ(screen.Filter(), "");
    }

}  // namespace BECore::Mahjong::Tests
