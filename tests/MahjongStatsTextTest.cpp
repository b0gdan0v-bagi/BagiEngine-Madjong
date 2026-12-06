#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/StringsTestSupport.h>

/** The pages of the screen `Statistics` over a made-up state (`Table/StatsText.h`). */
namespace BECore::Mahjong::Tests {

    namespace {

        /// The pages before the recent matches in the device's list; the online one has the rating before them
        constexpr int kSectionPages = static_cast<int>(StatsSection::Recent) - static_cast<int>(StatsSection::Matches);
        constexpr int kOnlineSectionPages = static_cast<int>(StatsSection::Recent);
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
            match.levels = "5,2,6,8";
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

        /// `MadeUpStats` of the device with @p recent online matches and the numbers of one rule set the device has too.
        MahjongStatsSave BothSources(int recent) {
            MahjongStatsSave stats = MadeUpStats(1);
            MahjongRulesStats classic = Totals("classic", 2, 11, 4);
            classic.firsts = 2;
            classic.matchScoreSum = 1300;
            stats.online.totals.push_back(classic);
            for (int i = 0; i < recent; ++i) {
                MahjongRecentMatch match = Recent(recent - i);
                match.levels.clear();
                stats.online.recent.push_back(match);
            }
            return stats;
        }

        StatsScreen ScreenOf(StatsSource source) {
            StatsScreen screen;
            screen.Restart(source);
            return screen;
        }

        StatsScreen ScreenAt(const MahjongStatsSave& stats, StringView filter, int page, StatsSource source = StatsSource::Device) {
            StatsScreen screen = ScreenOf(source);
            if (screen.ShowsRating()) {
                screen.StepPage(stats, 1);  // the filter says nothing of the rating
            }
            for (size_t step = 0; step < StatsFilters(stats, source).size() && screen.Filter() != filter; ++step) {
                screen.StepFilter(stats, 1);
            }
            EXPECT_EQ(screen.Filter(), filter);
            screen.StepPage(stats, page - screen.Page());
            EXPECT_EQ(screen.Page(), page);
            return screen;
        }

        StatsPage PageAt(const MahjongStatsSave& stats, StringView filter, int page, StatsSource source = StatsSource::Device) {
            return FormatStatsPage(ShippedWords(), stats, ScreenAt(stats, filter, page, source), StatsRating{});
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

    TEST(MahjongStatsTextTest, EveryPageOfEveryFilterOfBothSourcesIsWordedInEveryLanguageAndFitsTheRows) {
        UIStrings strings;
        LoadShippedWords(strings);
        MahjongStatsSave stats = MadeUpStats(static_cast<int>(kMaxRecentMatches));
        stats.online = BothSources(static_cast<int>(kMaxRecentMatches)).online;
        Vector<String> titles;
        Vector<String> sources;
        ForEachLanguage(strings, [&](PoolString) {
            for (const StatsSource source : {StatsSource::Device, StatsSource::Online}) {
                StatsScreen screen = ScreenOf(source);
                for (size_t filter = 0; filter < StatsFilters(stats, source).size(); ++filter) {
                    screen.StepPage(stats, -StatsPageCount(stats, source));
                    for (int number = 0; number < StatsPageCount(stats, source); ++number) {
                        const StatsPage page = FormatStatsPage(strings, stats, screen, StatsRating{});
                        ExpectWords(page.title);
                        ExpectWords(page.source);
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
                    screen.StepPage(stats, -StatsPageCount(stats, source));
                    screen.StepPage(stats, source == StatsSource::Online ? 1 : 0);  // the filter says nothing of the rating
                    screen.StepFilter(stats, 1);
                }
                sources.push_back(FormatStatsPage(strings, stats, screen, StatsRating{}).source);
            }
            titles.push_back(FormatStatsPage(strings, stats, StatsScreen{}, StatsRating{}).title);
        });
        ASSERT_EQ(titles.size(), 2u);
        EXPECT_NE(titles[0], titles[1]);
        ASSERT_EQ(sources.size(), 4u);
        EXPECT_NE(sources[0], sources[1]) << "each source has a name of its own";
        EXPECT_NE(sources[0], sources[2]) << "in each language";
        EXPECT_NE(sources[1], sources[3]);
    }

    TEST(MahjongStatsTextTest, TheFilterStepsThroughAllRulesThenThoseWithNumbersAsAListOfThemShows) {
        const MahjongStatsSave stats = MadeUpStats(1);
        EXPECT_EQ(StatsFilters(stats, StatsSource::Device), (Vector<String>{"", "classic", "hong-kong", kUnknownRules}));

        StatsScreen screen;
        screen.StepFilter(stats, -1);
        EXPECT_EQ(screen.Filter(), kUnknownRules) << "round the ends";
        EXPECT_EQ(FormatStatsPage(ShippedWords(), stats, screen, StatsRating{}).filter, kUnknownRules) << "rules nobody words are named as they are";
        screen.StepFilter(stats, 1);
        EXPECT_EQ(screen.Filter(), "");
        screen.StepFilter(stats, 1);
        EXPECT_EQ(FormatStatsPage(ShippedWords(), stats, screen, StatsRating{}).filter, RulePresetName(ShippedWords(), "classic"));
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
        ASSERT_EQ(StatsPageCount(stats, StatsSource::Device), pages);

        StatsScreen screen = ScreenAt(stats, "hong-kong", kSectionPages);
        const StatsPage first = FormatStatsPage(ShippedWords(), stats, screen, StatsRating{});
        EXPECT_EQ(first.section, StatsSection::Recent);
        EXPECT_FALSE(first.canFilter);
        EXPECT_EQ(first.filter, Tr(ShippedWords(), "stats.filter.all"));
        ASSERT_EQ(first.rows.size(), static_cast<size_t>(kStatsRows));
        EXPECT_NE(first.rows[0].caption.find("2026-11-20"), String::npos) << first.rows[0].caption.c_str();
        EXPECT_NE(first.rows[2].value.find('3'), String::npos) << "the place";
        EXPECT_EQ(first.rows[1].caption, "480  [560]  470  490") << "the person's points are marked";
        EXPECT_NE(first.rows[2].caption.find("5, 6, 8"), String::npos) << "the levels of the computers: " << first.rows[2].caption.c_str();
        EXPECT_TRUE(first.rows[0].value.empty() && first.rows[1].value.empty());
        const uint64_t version = screen.Version();
        screen.StepFilter(stats, 1);
        EXPECT_EQ(screen.Version(), version) << "the filter says nothing of this page";

        screen.StepPage(stats, 100);
        EXPECT_EQ(screen.Page(), pages - 1);
        const StatsPage last = FormatStatsPage(ShippedWords(), stats, screen, StatsRating{});
        EXPECT_FALSE(last.hasNext);
        EXPECT_TRUE(last.hasPrevious);
        const int onTheLast = static_cast<int>(kMaxRecentMatches) - (pages - kSectionPages - 1) * kStatsMatchesPerPage;
        ASSERT_EQ(last.rows.size(), static_cast<size_t>(onTheLast * kStatsRowsPerMatch));
        EXPECT_NE(last.rows[last.rows.size() - kStatsRowsPerMatch].caption.find("2026-11-01"), String::npos) << "the oldest comes last";

        screen.StepPage(stats, -100);
        EXPECT_EQ(screen.Page(), 0);
        const StatsPage start = FormatStatsPage(ShippedWords(), stats, screen, StatsRating{});
        EXPECT_FALSE(start.hasPrevious);
        EXPECT_EQ(screen.Filter(), "hong-kong") << "the filter is kept";

        const MahjongStatsSave unfinished = MadeUpStats(0);
        EXPECT_EQ(StatsPageCount(unfinished, StatsSource::Device), kSectionPages + 1);
        EXPECT_EQ(PageAt(unfinished, "", kSectionPages).note, Tr(ShippedWords(), "stats.noRecent"));
    }

    TEST(MahjongStatsTextTest, WithNothingCountedEveryPageSaysSoAndNothingCanBeChosenOrErased) {
        const MahjongStatsSave empty;
        StatsScreen screen;
        for (int number = 0; number < StatsPageCount(empty, StatsSource::Device); ++number) {
            const StatsPage page = FormatStatsPage(ShippedWords(), empty, screen, StatsRating{});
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
        const StatsScreen screen = ScreenAt(stats, "hong-kong", StatsPageCount(stats, StatsSource::Device) - 1);

        const StatsPage erased = FormatStatsPage(ShippedWords(), MahjongStatsSave{}, screen, StatsRating{});

        EXPECT_EQ(erased.filter, Tr(ShippedWords(), "stats.filter.all"));
        EXPECT_FALSE(erased.hasNext);
        EXPECT_EQ(erased.note, Tr(ShippedWords(), "stats.empty"));
    }

    TEST(MahjongStatsTextTest, TheQuestionOfErasingHoldsTheScreenAndOneStepOfEscapeTakesItDown) {
        const MahjongStatsSave stats = MadeUpStats(5);
        StatsScreen screen = ScreenAt(stats, "classic", 1);
        EXPECT_FALSE(screen.CancelReset()) << "no question: Escape closes the screen";

        screen.AskReset(stats);
        EXPECT_TRUE(FormatStatsPage(ShippedWords(), stats, screen, StatsRating{}).confirmingReset);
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

    TEST(MahjongStatsTextTest, TheSourceIsToggledToAllRulesFromTheFirstPageToTheFirstAndElseWithinTheSection) {
        const MahjongStatsSave stats = BothSources(1);
        StatsScreen screen = ScreenAt(stats, "hong-kong", 1);
        EXPECT_EQ(screen.Source(), StatsSource::Device);

        const uint64_t turned = screen.Version();
        screen.ToggleSource(stats);
        EXPECT_NE(screen.Version(), turned);
        EXPECT_EQ(screen.Source(), StatsSource::Online);
        EXPECT_EQ(screen.Filter(), "") << "the other source has rules of its own";
        EXPECT_EQ(screen.Page(), 2) << "the hands again";
        screen.ToggleSource(stats);
        EXPECT_EQ(screen.Source(), StatsSource::Device);
        EXPECT_EQ(screen.Page(), 1);

        StatsScreen first;
        first.ToggleSource(stats);
        EXPECT_TRUE(first.ShowsRating());
        first.ToggleSource(stats);
        EXPECT_EQ(first.Page(), 0);
        first.ToggleSource(stats);
        first.StepPage(stats, 1);
        first.ToggleSource(stats);
        EXPECT_EQ(first.Page(), 0) << "the matches";

        const MahjongStatsSave longer = BothSources(static_cast<int>(kMaxRecentMatches));
        StatsScreen last = ScreenOf(StatsSource::Online);
        last.StepPage(longer, 100);
        ASSERT_EQ(last.Page(), StatsPageCount(longer, StatsSource::Online) - 1);
        last.ToggleSource(longer);
        EXPECT_EQ(last.Page(), StatsPageCount(longer, StatsSource::Device) - 1) << "a page past the end is the last one";

        screen.AskReset(stats);
        const uint64_t asked = screen.Version();
        screen.ToggleSource(stats);
        EXPECT_EQ(screen.Version(), asked) << "nothing under the question";
        EXPECT_EQ(screen.Source(), StatsSource::Device);

        screen.Restart(StatsSource::Online);
        EXPECT_EQ(screen.Source(), StatsSource::Online);
        EXPECT_FALSE(screen.IsConfirmingReset());
        screen.Restart();
        EXPECT_EQ(screen.Source(), StatsSource::Device);
    }

    TEST(MahjongStatsTextTest, FiltersAndPagesCountTheChosenSourceAloneAndNeverTheSumOfBoth) {
        const MahjongStatsSave stats = BothSources(5);
        EXPECT_EQ(StatsFilters(stats, StatsSource::Online), (Vector<String>{"", "classic"}));
        EXPECT_EQ(StatsPageCount(stats, StatsSource::Device), kSectionPages + 1);
        EXPECT_EQ(StatsPageCount(stats, StatsSource::Online), kOnlineSectionPages + (5 + kStatsMatchesPerPage - 1) / kStatsMatchesPerPage);

        for (const char* filter : {"", "classic"}) {
            EXPECT_EQ(ValuesOf(PageAt(stats, filter, 1, StatsSource::Online)), (Vector<String>{"2", "2", "0", "0", "0", "650"})) << filter;
            EXPECT_EQ(ValuesOf(PageAt(stats, filter, 2, StatsSource::Online))[0], "11") << filter;
        }
        EXPECT_EQ(ValuesOf(PageAt(stats, "", 1))[0], "32") << "the device's hands without the online ones";
        EXPECT_EQ(PageAt(stats, "", 3, StatsSource::Online).note, Tr(ShippedWords(), "stats.noBest")) << "the device's best hands are not its";
        EXPECT_EQ(PageAt(stats, "", 0, StatsSource::Online).source, Tr(ShippedWords(), "stats.source.online"));
        EXPECT_EQ(PageAt(stats, "", 0).source, Tr(ShippedWords(), "stats.source.local"));
    }

    TEST(MahjongStatsTextTest, ARecentMatchAgainstARetiredLevelShowsLevelEight) {
        MahjongStatsSave stats = MadeUpStats(1);
        stats.recent[0].levels = "9,5,10,2";  // the person sits at seat 1
        const StatsPage page = PageAt(stats, "", kSectionPages);
        ASSERT_EQ(page.rows.size(), static_cast<size_t>(kStatsRowsPerMatch));
        EXPECT_EQ(page.rows[2].caption, Tr(ShippedWords(), "stats.recent.levels", {{"levels", "8, 8, 2"}}));
    }

    TEST(MahjongStatsTextTest, ARecentOnlineMatchSaysItWasOnlineWhereALocalOneListsTheLevels) {
        const MahjongStatsSave stats = BothSources(1);

        const StatsPage online = PageAt(stats, "", kOnlineSectionPages, StatsSource::Online);
        ASSERT_EQ(online.rows.size(), static_cast<size_t>(kStatsRowsPerMatch));
        EXPECT_EQ(online.rows[1].caption, "480  [560]  470  490");
        EXPECT_EQ(online.rows[2].caption, Tr(ShippedWords(), "stats.recent.online"));
        EXPECT_EQ(online.rows[2].value, Tr(ShippedWords(), "stats.recent.place", {{"place", "3"}}));

        const StatsPage local = PageAt(stats, "", kSectionPages);
        ASSERT_EQ(local.rows.size(), static_cast<size_t>(kStatsRowsPerMatch));
        EXPECT_EQ(local.rows[2].caption, Tr(ShippedWords(), "stats.recent.levels", {{"levels", "5, 6, 8"}}));
    }

    TEST(MahjongStatsTextTest, AnEmptySourceBesideAFilledOneSaysSoAndStillOffersToErase) {
        const MahjongStatsSave device = MadeUpStats(3);
        MahjongStatsSave online;
        online.online = BothSources(3).online;
        const struct {
            const MahjongStatsSave& stats;
            StatsSource empty;
        } cases[] = {{device, StatsSource::Online}, {online, StatsSource::Device}};
        for (const auto& tried : cases) {
            EXPECT_TRUE(HasStats(tried.stats));
            StatsScreen screen = ScreenOf(tried.empty);
            if (screen.ShowsRating()) {
                screen.StepPage(tried.stats, 1);  // the rating is no count of this file
            }
            for (int number = screen.Page(); number < StatsPageCount(tried.stats, tried.empty); ++number) {
                const StatsPage page = FormatStatsPage(ShippedWords(), tried.stats, screen, StatsRating{});
                EXPECT_TRUE(page.rows.empty());
                EXPECT_EQ(page.note, Tr(ShippedWords(), "stats.empty"));
                EXPECT_FALSE(page.canFilter);
                EXPECT_TRUE(page.canReset) << "erasing takes the other source too";
                screen.StepPage(tried.stats, 1);
            }
            screen.AskReset(tried.stats);
            EXPECT_TRUE(screen.IsConfirmingReset());
        }
    }

    TEST(MahjongStatsTextTest, TheOnlineListStartsWithTheRatingWhichNoFilterAndNoErasingReaches) {
        const MahjongStatsSave stats = BothSources(3);
        EXPECT_EQ(StatsPageCount(MadeUpStats(3), StatsSource::Online), StatsPageCount(MadeUpStats(0), StatsSource::Device) + 1) << "one page more";
        EXPECT_FALSE(StatsScreen{}.ShowsRating());
        StatsScreen screen = ScreenOf(StatsSource::Online);
        ASSERT_TRUE(screen.ShowsRating());

        const uint64_t version = screen.Version();
        screen.StepFilter(stats, 1);
        screen.AskReset(stats);
        EXPECT_EQ(screen.Version(), version);
        EXPECT_FALSE(screen.IsConfirmingReset());

        const StatsRating rated{OnlineRatingState::Rated, 1523, 12, 7};
        const StatsPage page = FormatStatsPage(ShippedWords(), stats, screen, rated);
        EXPECT_EQ(page.section, StatsSection::Rating);
        EXPECT_EQ(page.title, Tr(ShippedWords(), "stats.title.rating"));
        EXPECT_EQ(ValuesOf(page), (Vector<String>{"1523", "12", "+7"}));
        EXPECT_TRUE(page.note.empty());
        EXPECT_EQ(page.scale, "1500 at the start; 2000 plays like level 8; one level is 100");
        EXPECT_EQ(page.filter, Tr(ShippedWords(), "stats.filter.all"));
        EXPECT_FALSE(page.canFilter);
        EXPECT_FALSE(page.canReset);
        EXPECT_FALSE(page.hasPrevious);
        EXPECT_TRUE(page.hasNext);

        StatsRating moved = rated;
        moved.lastChange = -3;
        EXPECT_EQ(ValuesOf(FormatStatsPage(ShippedWords(), stats, screen, moved))[2], "-3");
        moved.lastChange = 0;
        EXPECT_EQ(ValuesOf(FormatStatsPage(ShippedWords(), stats, screen, moved))[2], "+0") << "the change is always signed";
        EXPECT_EQ(ValuesOf(FormatStatsPage(ShippedWords(), MahjongStatsSave{}, screen, rated)), ValuesOf(page)) << "the server's, whatever this device counted";

        screen.StepPage(stats, 1);
        EXPECT_FALSE(screen.ShowsRating());
        EXPECT_EQ(FormatStatsPage(ShippedWords(), stats, screen, rated).section, StatsSection::Matches);
    }

    TEST(MahjongStatsTextTest, ARatingWithoutNumbersIsOneSentenceOfItsStateInEveryLanguage) {
        UIStrings strings;
        LoadShippedWords(strings);
        const MahjongStatsSave stats = BothSources(1);
        const StatsScreen screen = ScreenOf(StatsSource::Online);
        ForEachLanguage(strings, [&](PoolString) {
            Vector<String> notes;
            for (const OnlineRatingState state : EnumUtils<OnlineRatingState>::Values()) {
                if (state == OnlineRatingState::Rated) {
                    continue;
                }
                const StatsPage page = FormatStatsPage(strings, stats, screen, StatsRating{state, 1523, 12, 7});
                EXPECT_TRUE(page.rows.empty()) << EnumUtils<OnlineRatingState>::ToString(state).data();
                ExpectWords(page.note);
                if (state == OnlineRatingState::Idle) {
                    EXPECT_EQ(page.note, Tr(strings, "stats.rating.asking")) << "the question follows the page";
                    continue;
                }
                EXPECT_EQ(eastl::find(notes.begin(), notes.end(), page.note), notes.end()) << page.note.c_str();
                notes.push_back(page.note);
            }
            const StatsPage rated = FormatStatsPage(strings, stats, screen, StatsRating{OnlineRatingState::Rated, 1523, 12, 7});
            ASSERT_EQ(rated.rows.size(), 3u);
            ExpectWords(rated.scale);
            EXPECT_EQ(rated.scale.find('{'), String::npos) << rated.scale.c_str();
            for (const OnlineRatingState state : EnumUtils<OnlineRatingState>::Values()) {
                if (state != OnlineRatingState::Rated) {
                    EXPECT_TRUE(FormatStatsPage(strings, stats, screen, StatsRating{state, 1523, 12, 7}).scale.empty()) << "the scale goes with numbers";
                }
            }
            for (const StatsRow& row : rated.rows) {
                ExpectWords(row.caption);
            }
            ExpectWords(rated.title);
        });
    }

}  // namespace BECore::Mahjong::Tests
