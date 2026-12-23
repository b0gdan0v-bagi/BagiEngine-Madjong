#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/ScoreTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The cases switch its language, so this table is the file's own.
        UIStrings& OwnWords() {
            static UIStrings strings;
            static UIStrings& loaded = LoadShippedWords(strings);
            return loaded;
        }

        /// Whether `text` holds a digit outside its `{placeholders}`: a number that was typed in and not taken from the rules.
        bool HasDigitOutsidePlaceholders(StringView text) {
            bool inside = false;
            for (const char c : text) {
                if (c == '{') {
                    inside = true;
                } else if (c == '}') {
                    inside = false;
                } else if (!inside && c >= '0' && c <= '9') {
                    return true;
                }
            }
            return false;
        }

        RulesPage ClassicPage(const UIStrings& strings, int page) {
            return FormatRulesPage(strings, MahjongSettings{}, page);
        }

        /// The settings of a match under the preset with flowers and seasons.
        MahjongSettings FlowersSettings() {
            MahjongSettings settings;
            const RulePreset* preset = FindRulePreset("classic-flowers");
            if (preset == nullptr) {
                ADD_FAILURE() << "no preset classic-flowers";
                return settings;
            }
            ApplyPreset(settings, *preset);
            return settings;
        }

        template <typename Check>
        void ForEveryPage(Check&& check) {
            UIStrings& strings = OwnWords();
            ForEachLanguage(strings, [&](PoolString language) {
                for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
                    check(language, page, ClassicPage(strings, page));
                }
            });
        }

        String AllText(const RulesPage& page) {
            String text = page.title;
            for (const String& line : page.lines) {
                AppendFormat(text, "\n{}", line);
            }
            for (const String& item : page.items) {
                AppendFormat(text, "\n{}", item);
            }
            return text;
        }

        bool Contains(const String& text, int number) {
            return text.find(BECore::ToString(number)) != String::npos;
        }

        bool Contains(const String& text, const String& word) {
            return text.find(word) != String::npos;
        }

        constexpr int kTilesPage = 0;
        constexpr int kSetsPage = 1;
        constexpr int kTurnPage = 2;
        constexpr int kClaimsPage = 3;
        constexpr int kKongsPage = 4;
        constexpr int kCallingPage = 5;
        constexpr int kHandEndPage = 6;
        constexpr int kPointsPage = 7;
        constexpr int kDoublesPage = 8;
        constexpr int kWinnerPage = 9;
        constexpr int kLimitPage = 10;
        constexpr int kPaymentsPage = 11;
        constexpr int kMatchPage = 12;

        String Where(PoolString language, int page) {
            return Format("{}, page {}", String(language.ToStringView().data(), language.ToStringView().size()), page + 1);
        }

    }  // namespace

    // ----- the pages -----

    TEST(RulesTextTest, ThePagesAreThere) {
        // tiles, sets, a turn, claims, kongs, the calling hand, the end of a hand, points, doubles, the winner's doubles, limit hands, payments, the match
        EXPECT_EQ(RulesPageCount(MahjongSettings{}), 13);
    }

    TEST(RulesTextTest, EveryPageHasATitleAndTextWithinTheLimitsInEveryLanguage) {
        ForEveryPage([](PoolString language, int page, const RulesPage& content) {
            const String where = Where(language, page);
            EXPECT_FALSE(content.title.empty()) << where;
            EXPECT_FALSE(content.lines.empty() && content.items.empty()) << where;
            EXPECT_LE(content.lines.size(), static_cast<size_t>(kRulesMaxLines)) << where;
            EXPECT_LE(content.items.size(), static_cast<size_t>(kRulesMaxItems)) << where;
            EXPECT_LE(content.tileRows.size(), static_cast<size_t>(kRulesMaxTileRows)) << where;
            for (const Vector<Tile>& row : content.tileRows) {
                EXPECT_FALSE(row.empty()) << where;
                EXPECT_LE(row.size(), static_cast<size_t>(kRulesMaxRowTiles)) << where;
            }
            for (const String& line : content.lines) {
                EXPECT_FALSE(line.empty()) << where;
                EXPECT_LE(Utf8::CountCodePoints(line), kRulesMaxLineLength) << where << ": " << line.c_str();
            }
            for (const String& item : content.items) {
                EXPECT_FALSE(item.empty()) << where;
            }
            if (!content.items.empty()) {
                EXPECT_LE(content.lines.size(), 4u) << where << ": the plate holds the items with four lines at most";
            }
        });
    }

    TEST(RulesTextTest, NoTextIsLeftWithAPlaceholderOrAMissingKey) {
        ForEveryPage([](PoolString language, int page, const RulesPage& content) {
            const String text = AllText(content);
            EXPECT_EQ(text.find('{'), String::npos) << Where(language, page) << ": " << text;
            EXPECT_EQ(text.find('}'), String::npos) << Where(language, page) << ": " << text;
            EXPECT_EQ(text.find("rules."), String::npos) << Where(language, page) << ": a key is missing in " << text;
        });
    }

    TEST(RulesTextTest, NoTwoPagesShareATitleAndEveryLanguageSaysItsOwn) {
        Set<String> english;
        Set<String> russian;
        ForEveryPage([&](PoolString language, int, const RulesPage& content) {
            const bool isRussian = language == "ru"_intern;
            EXPECT_TRUE((isRussian ? russian : english).insert(content.title).second) << content.title.c_str() << " is the title of two pages";
        });
        EXPECT_EQ(english.size(), static_cast<size_t>(RulesPageCount(MahjongSettings{})));
        EXPECT_EQ(russian.size(), static_cast<size_t>(RulesPageCount(MahjongSettings{})));
        for (const String& title : russian) {
            EXPECT_FALSE(english.contains(title)) << title << " is not translated";
        }
    }

    TEST(RulesTextTest, EveryTileOfAnExampleIsAPlayableTile) {
        ForEveryPage([](PoolString language, int page, const RulesPage& content) {
            for (const Vector<Tile>& row : content.tileRows) {
                for (const Tile tile : row) {
                    EXPECT_TRUE(tile.IsValid() && tile.IsPlayable()) << Where(language, page);
                }
            }
        });
    }

    TEST(RulesTextTest, TheTilePagesShowTheTilesAndTheOthersNone) {
        const UIStrings& strings = OwnWords();
        const RulesPage tiles = ClassicPage(strings, kTilesPage);
        ASSERT_EQ(tiles.tileRows.size(), 2u);
        ASSERT_EQ(tiles.tileRows[0].size(), static_cast<size_t>(kRanksPerSuit));
        for (int rank = 1; rank <= kRanksPerSuit; ++rank) {
            EXPECT_EQ(tiles.tileRows[0][static_cast<size_t>(rank - 1)], Tile::Suited(TileSuit::Dots, rank));
        }
        EXPECT_EQ(tiles.tileRows[1].size(), static_cast<size_t>(kWindCount + kDragonCount));
        for (const Tile tile : tiles.tileRows[1]) {
            EXPECT_TRUE(tile.IsHonour());
        }
        EXPECT_TRUE(ClassicPage(strings, kTurnPage).tileRows.empty());
        EXPECT_TRUE(ClassicPage(strings, kClaimsPage).tileRows.empty());
        EXPECT_TRUE(ClassicPage(strings, kKongsPage).tileRows.empty());
        for (int page = kHandEndPage; page < RulesPageCount(MahjongSettings{}); ++page) {
            EXPECT_TRUE(ClassicPage(strings, page).tileRows.empty()) << page;
        }
    }

    TEST(RulesTextTest, TheExampleOfTheSetsPageIsAWholeWinningHand) {
        const RulesPage page = ClassicPage(OwnWords(), kSetsPage);
        ASSERT_EQ(page.tileRows.size(), 1u);
        const Vector<Tile>& hand = page.tileRows[0];
        EXPECT_EQ(hand.size(), static_cast<size_t>(kDealtTiles + 1));
        EXPECT_EQ(hand.size(), static_cast<size_t>(kWinningHandTiles));
        const TileCounts counts = CountTiles(hand);
        EXPECT_EQ(TotalTiles(counts), kWinningHandTiles);
        EXPECT_TRUE(IsWinningShape(counts, 0));
        const Vector<Decomposition> splits = Decompose(counts, kSetsInHand);
        ASSERT_FALSE(splits.empty());
        // the page says: a chow, a pung, a chow, a pung of dragons and a pair
        const Decomposition& split = splits[0];
        ASSERT_EQ(split.sets.size(), static_cast<size_t>(kSetsInHand));
        int chows = 0;
        int pungs = 0;
        int dragonPungs = 0;
        for (const ShapeSet& set : split.sets) {
            if (set.kind == MeldKind::Chow) {
                ++chows;
            } else {
                ++pungs;
                dragonPungs += set.first.IsDragon() ? 1 : 0;
            }
        }
        EXPECT_EQ(chows, 2);
        EXPECT_EQ(pungs, 2);
        EXPECT_EQ(dragonPungs, 1);
    }

    TEST(RulesTextTest, TheExampleOfTheCallingPageIsAWaitingHandThatIsNotComplete) {
        const RulesPage page = ClassicPage(OwnWords(), kCallingPage);
        ASSERT_EQ(page.tileRows.size(), 1u);
        const Vector<Tile>& hand = page.tileRows[0];
        EXPECT_EQ(hand.size(), static_cast<size_t>(kDealtTiles));
        const TileCounts counts = CountTiles(hand);
        EXPECT_TRUE(IsWaiting(counts, 0, TileCounts{}));
        const Vector<Tile> waits = WinningTiles(counts, 0, TileCounts{});
        EXPECT_EQ(waits.size(), 2u);  // "this hand waits for two kinds"
        for (const Tile wait : waits) {
            TileCounts completed = counts;
            ++completed[wait.Id()];
            EXPECT_TRUE(IsWinningShape(completed, 0));
        }
    }

    // ----- the height -----

    TEST(RulesTextTest, TheHeightOfEveryPageFitsThePlate) {
        ForEveryPage([](PoolString language, int page, const RulesPage& content) {
            EXPECT_LE(PageHeight(content), kRulesInnerHeight) << Where(language, page);
            EXPECT_GT(PageHeight(content), kRulesTitleHeight + kRulesPagerHeight) << Where(language, page);
        });
    }

    TEST(RulesTextTest, PageHeightCountsTheBlocksAPageUses) {
        RulesPage page;
        const int head = kRulesTitleHeight + kRulesBlockGap + kRulesPagerHeight;
        EXPECT_EQ(PageHeight(page), head);

        page.lines.resize(1);
        EXPECT_EQ(PageHeight(page), head + kRulesBlockGap + kRulesLineHeight);
        page.lines.resize(3);
        EXPECT_EQ(PageHeight(page), head + kRulesBlockGap + 3 * kRulesLineHeight + 2 * kRulesLineGap);

        page.items.resize(3);
        const int withItems = head + kRulesBlockGap + 3 * kRulesLineHeight + 2 * kRulesLineGap + kRulesBlockGap + 2 * kRulesItemHeight + kRulesItemGap;
        EXPECT_EQ(PageHeight(page), withItems);

        page.tileRows.resize(2);
        EXPECT_EQ(PageHeight(page), withItems + 2 * (kRulesBlockGap + kRulesTileHeight));
    }

    TEST(RulesTextTest, TheLimitsOfAPageAreWhatThePlateHoldsOnlyInTheCombinationsThePagesUse) {
        RulesPage lines;
        lines.lines.resize(kRulesMaxLines);
        lines.tileRows.resize(2);
        EXPECT_LE(PageHeight(lines), kRulesInnerHeight);

        RulesPage rows;  // the tiles page of a set with red fives
        rows.lines.resize(kRulesMaxLines - 1);
        rows.tileRows.resize(kRulesMaxTileRows);
        EXPECT_LE(PageHeight(rows), kRulesInnerHeight);

        RulesPage items;
        items.lines.resize(4);
        items.items.resize(kRulesMaxItems);
        EXPECT_LE(PageHeight(items), kRulesInnerHeight);

        RulesPage everything;  // the worst of every group does not fit: a page chooses
        everything.lines.resize(kRulesMaxLines);
        everything.items.resize(kRulesMaxItems);
        everything.tileRows.resize(kRulesMaxTileRows);
        EXPECT_GT(PageHeight(everything), kRulesInnerHeight);
    }

    // ----- out of range and the pager -----

    TEST(RulesTextTest, AnIndexOutOfRangeIsAnEmptyPage) {
        for (const int page : {-1, RulesPageCount(MahjongSettings{}), RulesPageCount(MahjongSettings{}) + 5, 1000, -1000}) {
            const RulesPage content = ClassicPage(OwnWords(), page);
            EXPECT_TRUE(content.title.empty()) << page;
            EXPECT_TRUE(content.lines.empty()) << page;
            EXPECT_TRUE(content.items.empty()) << page;
            EXPECT_TRUE(content.tileRows.empty()) << page;
        }
    }

    TEST(RulesTextTest, ThePagerSaysWhereYouAre) {
        UIStrings& strings = OwnWords();
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, kTilesPage), "Page 1 of 13");
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, kTurnPage), "Page 3 of 13");
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, RulesPageCount(MahjongSettings{}) - 1), "Page 13 of 13");
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, -4), "Page 1 of 13");
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, 100), "Page 13 of 13");
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, kTilesPage), "Страница 1 из 13");
        EXPECT_EQ(RulesPagerText(strings, MahjongSettings{}, kMatchPage), "Страница 13 из 13");
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
    }

    // ----- the numbers come from the rules -----

    TEST(RulesTextTest, NoTextOfThePagesHoldsANumberThatWasTypedIn) {
        EXPECT_FALSE(HasDigitOutsidePlaceholders("Page {n} of {total}"));
        EXPECT_FALSE(HasDigitOutsidePlaceholders("three in a row"));
        EXPECT_TRUE(HasDigitOutsidePlaceholders("13 tiles"));
        EXPECT_TRUE(HasDigitOutsidePlaceholders("{dealt} tiles and 2 more"));
        EXPECT_TRUE(HasDigitOutsidePlaceholders("x{n}2"));

        int checked = 0;
        for (const LanguageEntries& language : ReadShippedEntries()) {
            for (const StringEntry& entry : language.entries) {
                if (!StringView(entry.key).starts_with("rules.")) {
                    continue;
                }
                ++checked;
                EXPECT_FALSE(HasDigitOutsidePlaceholders(entry.text)) << language.id << ": " << entry.key << ": " << entry.text;
            }
        }
        EXPECT_GE(checked, 2 * (1 + 13 + 4 * 13));  // at least the pager, the titles and four lines of each page in both languages
    }

    TEST(RulesTextTest, ThePagesNameTheNumbersOfTheRulesAsTheCodeHasThem) {
        ForEveryPage([](PoolString language, int page, const RulesPage& content) {
            const String text = AllText(content);
            const String where = Where(language, page);
            switch (page) {
                case kTilesPage:
                    EXPECT_TRUE(Contains(text, static_cast<int>(kTileSetSize))) << where;
                    EXPECT_TRUE(Contains(text, kCopiesPerTile)) << where;
                    EXPECT_TRUE(Contains(text, kRanksPerSuit)) << where;
                    break;
                case kSetsPage:
                    EXPECT_TRUE(Contains(text, kWinningHandTiles)) << where;
                    EXPECT_TRUE(Contains(text, kDealtTiles)) << where;
                    EXPECT_TRUE(Contains(text, kPairsInSevenPairs)) << where;
                    EXPECT_TRUE(Contains(text, kOrphanKinds)) << where;
                    break;
                case kTurnPage:
                    EXPECT_TRUE(Contains(text, kDealtTiles)) << where;
                    EXPECT_TRUE(Contains(text, kWinningHandTiles)) << where;
                    break;
                case kKongsPage:
                    EXPECT_TRUE(Contains(text, static_cast<int>(kLooseTiles))) << where;
                    EXPECT_TRUE(Contains(text, static_cast<int>(kDeadWallTiles))) << where;
                    break;
                case kCallingPage:
                    EXPECT_TRUE(Contains(text, kDealtTiles)) << where;
                    break;
                case kPointsPage:
                    EXPECT_TRUE(Contains(text, kWinning)) << where;
                    EXPECT_TRUE(Contains(text, kWallTile)) << where;
                    EXPECT_TRUE(Contains(text, kOnlyTile)) << where;
                    EXPECT_TRUE(Contains(text, kHonourPointsFactor)) << where;
                    EXPECT_TRUE(Contains(text, kKongPointsFactor)) << where;
                    break;
                case kDoublesPage:
                    EXPECT_TRUE(Contains(text, LimitCap(kDefaultLimit, kScoreRounding))) << where;
                    EXPECT_TRUE(Contains(text, kScoreRounding)) << where;
                    break;
                case kWinnerPage:
                    EXPECT_TRUE(Contains(text, kWinning)) << where;
                    EXPECT_TRUE(Contains(text, kObviouslyLastCopies)) << where;
                    EXPECT_TRUE(Contains(text, kSeveralKongsCount)) << where;
                    break;
                case kLimitPage:
                    EXPECT_TRUE(Contains(text, LimitCap(kDefaultLimit, kScoreRounding))) << where;
                    EXPECT_TRUE(Contains(text, kOrphanKinds)) << where;
                    break;
                case kPaymentsPage:
                    EXPECT_TRUE(Contains(text, kEastPaymentFactor)) << where;
                    break;
                case kMatchPage:
                    EXPECT_TRUE(Contains(text, kStartingScore)) << where;
                    EXPECT_TRUE(Contains(text, kFullMatchHands)) << where;
                    EXPECT_TRUE(Contains(text, kShortMatchHands)) << where;
                    EXPECT_TRUE(Contains(text, kRoundsPerMatch)) << where;
                    break;
                default:
                    break;
            }
        });
    }

    TEST(RulesTextTest, ThePagesNameTheButtonsAsTheTableShowsThem) {
        UIStrings& strings = OwnWords();
        ForEachLanguage(strings, [&](PoolString language) {
            const String where = String(language.ToStringView().data(), language.ToStringView().size());
            const String turn = AllText(ClassicPage(strings, kTurnPage));
            for (const ButtonKind kind : {ButtonKind::ClaimPung, ButtonKind::ClaimKong, ButtonKind::ClaimChow0, ButtonKind::Pass, ButtonKind::ClaimMahjong, ButtonKind::Declare}) {
                EXPECT_TRUE(Contains(turn, WordOf(strings, kind))) << where << ": " << WordOf(strings, kind).c_str();
            }
            const String claims = AllText(ClassicPage(strings, kClaimsPage));
            for (const ButtonKind kind : {ButtonKind::ClaimPung, ButtonKind::ClaimKong, ButtonKind::ClaimChow0, ButtonKind::Pass, ButtonKind::ClaimMahjong}) {
                EXPECT_TRUE(Contains(claims, WordOf(strings, kind))) << where << ": " << WordOf(strings, kind).c_str();
            }
            EXPECT_TRUE(Contains(AllText(ClassicPage(strings, kKongsPage)), WordOf(strings, ButtonKind::UpgradeKong))) << where;
            EXPECT_TRUE(Contains(AllText(ClassicPage(strings, kCallingPage)), WordOf(strings, ButtonKind::Declare))) << where;
            EXPECT_TRUE(Contains(AllText(ClassicPage(strings, kHandEndPage)), Tr(strings, "handover.next"))) << where;
        });
    }

    TEST(RulesTextTest, TheTextFollowsTheLanguageAndTheTilesDoNot) {
        UIStrings& strings = OwnWords();
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        Vector<RulesPage> english;
        for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
            english.push_back(ClassicPage(strings, page));
        }
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
            const RulesPage russian = ClassicPage(strings, page);
            const RulesPage& base = english[static_cast<size_t>(page)];
            EXPECT_NE(russian.title, base.title) << page;
            EXPECT_EQ(russian.lines.size(), base.lines.size()) << page;
            ASSERT_EQ(russian.items.size(), base.items.size()) << page;
            for (size_t item = 0; item < russian.items.size(); ++item) {
                EXPECT_NE(russian.items[item], base.items[item]) << page << "/item " << item;
            }
            for (size_t line = 0; line < russian.lines.size() && line < base.lines.size(); ++line) {
                EXPECT_NE(russian.lines[line], base.lines[line]) << page << "/" << line;
            }
            EXPECT_EQ(russian.tileRows, base.tileRows) << page;  // a picture has no language
        }
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
    }

    // ----- the numbers of the pages are what the scoring and the payments do -----

    namespace {

        /// The first line of `kind` of a breakdown; the test fails when there is none.
        ScoreLine LineOfKind(const ScoreBreakdown& breakdown, ScoreKind kind) {
            for (const ScoreLine& line : breakdown.lines) {
                if (line.kind == kind) {
                    return line;
                }
            }
            ADD_FAILURE() << "no line " << Name(kind);
            return ScoreLine{kind, Tile{}, 0, 0};
        }

        bool HasItem(const RulesPage& page, const String& text) {
            return eastl::find(page.items.begin(), page.items.end(), text) != page.items.end();
        }

        /// An example item as the page words it: the score line of `ScoreSeat` behind the prefix of its kind ("Open: Pung of 5 Dots: 2").
        String PointsItem(const UIStrings& strings, const char* prefixKey, const ScoreLine& line) {
            const String text = ScoreLineText(strings, line, false);
            return prefixKey == nullptr ? text : Tr(strings, prefixKey, {{"line", text}});
        }

        /// A kind as the doubles pages print it: its name and the doubles of the score, no tile.
        String DoublesItem(const UIStrings& strings, const ScoreBreakdown& breakdown, ScoreKind kind) {
            return ScoreLineText(strings, ScoreLine{kind, Tile{}, 0, LineOfKind(breakdown, kind).doubles}, false);
        }

    }  // namespace

    TEST(RulesTextTest, ThePointsPageHoldsTheNumbersTheScoringGives) {
        UIStrings& strings = OwnWords();
        ForEachLanguage(strings, [&](PoolString language) {
            const String where = Where(language, kPointsPage);
            const RulesPage page = ClassicPage(strings, kPointsPage);

            struct Example {
                ScoreInput input;
                ScoreKind kind;
                const char* prefixKey;  // null for a line the page prints bare
            };
            const String quiet = kQuietChows;
            const Example examples[] = {
                {MakeInput(quiet, {OpenPung(T("5p"))}), ScoreKind::Pung, "rules.points.open"},            // an open pung of a simple tile
                {MakeInput(quiet, {OpenPung(T("9s"))}), ScoreKind::Pung, "rules.points.open"},            // of a terminal
                {MakeInput(Format("{} 5p 5p 5p", quiet)), ScoreKind::Pung, "rules.points.concealed"},     // a concealed pung
                {MakeInput(quiet, {OpenKong(T("5p"))}), ScoreKind::Kong, "rules.points.open"},            // an open kong
                {MakeInput(quiet, {ConcealedKong(T("Rd"))}), ScoreKind::Kong, "rules.points.concealed"},  // a concealed kong of an honour
                {MakeInput(Format("{} Rd Rd", quiet)), ScoreKind::Pair, nullptr},                         // the pair of dragons
            };
            ASSERT_EQ(page.items.size(), std::size(examples)) << where;
            for (size_t i = 0; i < std::size(examples); ++i) {
                const ScoreLine line = LineOfKind(ScoreSeat(examples[i].input), examples[i].kind);
                EXPECT_EQ(page.items[i], PointsItem(strings, examples[i].prefixKey, line)) << where << ": item " << i;
            }

            const ScoreBreakdown winner = ScoreSeat(MakeWinnerInput("1p 2p 3p 7m 8m 9m 5s 5s 5s Rd Rd Rd 9p 9p", "9p"));
            EXPECT_EQ(LinePoints(winner, ScoreKind::Win), kWinning) << where;
            EXPECT_EQ(LinePoints(winner, ScoreKind::WinTileFromWall), kWallTile) << where;
            EXPECT_EQ(LinePoints(winner, ScoreKind::OnlyWinningTile), kOnlyTile) << where;
            const String text = AllText(page);
            EXPECT_TRUE(Contains(text, LinePoints(winner, ScoreKind::Win))) << where;
            EXPECT_TRUE(Contains(text, LinePoints(winner, ScoreKind::WinTileFromWall))) << where;
            EXPECT_TRUE(Contains(text, LinePoints(winner, ScoreKind::OnlyWinningTile))) << where;

            // the chow is worth nothing and the pairs of the page are the ones that score
            EXPECT_EQ(ScoreSeat(MakeInput(kQuietChows, {OpenChow(T("4s"))})).points, 0) << where;
            EXPECT_EQ(ScoreSeat(MakeInput(Format("{} Sw Sw", quiet), {}, "", Wind::South)).points, kScoringPair) << where;
            EXPECT_EQ(ScoreSeat(MakeInput(Format("{} Sw Sw", quiet), {}, "", Wind::West, Wind::South)).points, kScoringPair) << where;
        });
    }

    TEST(RulesTextTest, TheDoublesForEveryoneAreTheDoublesTheScoringGives) {
        UIStrings& strings = OwnWords();
        const String quiet = kQuietChows;
        const ScoreBreakdown dragon = ScoreSeat(MakeInput(Format("{} Rd Rd Rd", quiet)));
        const ScoreBreakdown own = ScoreSeat(MakeInput(Format("{} Sw Sw Sw", quiet), {}, "", Wind::South, Wind::East));
        const ScoreBreakdown round = ScoreSeat(MakeInput(Format("{} Sw Sw Sw", quiet), {}, "", Wind::East, Wind::South));
        const ScoreBreakdown withHonours = ScoreSeat(MakeInput("1p 2p 3p 4p 5p 6p 7p 8p 9p Ww Ww"));
        const ScoreBreakdown noHonours = ScoreSeat(MakeInput("1p 2p 3p 4p 5p 6p 7p 8p 9p"));
        ForEachLanguage(strings, [&](PoolString language) {
            const String where = Where(language, kDoublesPage);
            const RulesPage page = ClassicPage(strings, kDoublesPage);
            ASSERT_EQ(page.items.size(), 5u) << where;  // the five kinds from `DragonSet` to `OneSuitNoHonours`
            EXPECT_EQ(page.items[0], DoublesItem(strings, dragon, ScoreKind::DragonSet)) << where;
            EXPECT_EQ(page.items[1], DoublesItem(strings, own, ScoreKind::OwnWindSet)) << where;
            EXPECT_EQ(page.items[2], DoublesItem(strings, round, ScoreKind::RoundWindSet)) << where;
            EXPECT_EQ(page.items[3], DoublesItem(strings, withHonours, ScoreKind::OneSuitWithHonours)) << where;
            EXPECT_EQ(page.items[4], DoublesItem(strings, noHonours, ScoreKind::OneSuitNoHonours)) << where;
            // the order the page says: points times the multiplier, then the limit, then rounded up
            const ScoreBreakdown score = ScoreSeat(MakeInput(Format("{} Rd Rd Rd 5p 5p", quiet)));
            EXPECT_EQ(score.raw, score.points << score.doubles) << where;
            EXPECT_EQ(score.score, RoundedUp(std::min(score.raw, LimitCap(kDefaultLimit, kScoreRounding)))) << where;
        });
    }

    TEST(RulesTextTest, TheDoublesForTheWinnerAreTheDoublesTheScoringGives) {
        UIStrings& strings = OwnWords();
        constexpr const char* kNoPointsTiles = "5s 6s 7s 7m 8m 9m 3m 4m 5m 2p 3p 4p Ww Ww";
        const auto win = [](const char* concealed, const char* tile, WinSource source = WinSource::SelfDraw, std::initializer_list<Meld> melds = {}) {
            return MakeWinnerInput(concealed, tile, source, melds);
        };
        ScoreInput loose = win(kNoPointsTiles, "4p");
        loose.result.loose = true;
        ScoreInput last = win(kNoPointsTiles, "4p");
        last.result.lastLiveTile = true;
        ScoreInput obvious = win(kNoPointsTiles, "4p", WinSource::Discard);
        obvious.visibleWinningTileCopies = kObviouslyLastCopies;
        ScoreInput calling = win(kNoPointsTiles, "4p");
        calling.hand.callingDeclared = true;
        calling.hand.callingAtDiscardCount = 0;
        const Vector<Pair<ScoreKind, ScoreInput>> cases = {
            {ScoreKind::OnlyPungs, win("2p 2p 2p 5s 5s 5s 7m 7m 7m 9m 9m 9m 4s 4s", "4s")},
            {ScoreKind::NoPoints, win(kNoPointsTiles, "4p", WinSource::Discard)},
            {ScoreKind::LooseTile, loose},
            {ScoreKind::LastTile, last},
            {ScoreKind::RobbedKong, win(kNoPointsTiles, "4p", WinSource::RobbedKong)},
            {ScoreKind::LittleFourWinds, win("Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw 1p 2p 3p", "1p")},
            {ScoreKind::LittleThreeDragons, win("Rd Rd Rd Wd Wd Wd Gd Gd 1p 2p 3p 4s 5s 6s", "1p")},
            {ScoreKind::TerminalsOrHonoursEverywhere, win("1p 2p 3p 7m 8m 9m 9s 9s 9s Ew Ew Ew 1m 1m", "1m")},
            {ScoreKind::FullyConcealed, win(kNoPointsTiles, "4p")},
            {ScoreKind::SeveralKongs, win("5s 6s 7s 3m 4m 5m Ww Ww", "Ww", WinSource::SelfDraw, {OpenKong(T("2p")), ConcealedKong(T("9s"))})},
            {ScoreKind::ObviouslyLast, obvious},
            {ScoreKind::CallingFirstHand, calling},
        };
        constexpr int kWinnerKinds = static_cast<int>(ScoreKind::CallingFirstHand) - static_cast<int>(ScoreKind::OnlyPungs) + 1;
        ASSERT_EQ(cases.size(), static_cast<size_t>(kWinnerKinds));
        ForEachLanguage(strings, [&](PoolString language) {
            const String where = Where(language, kWinnerPage);
            const RulesPage page = ClassicPage(strings, kWinnerPage);
            ASSERT_EQ(page.items.size(), static_cast<size_t>(kWinnerKinds)) << where;
            for (size_t i = 0; i < cases.size(); ++i) {
                const ScoreKind kind = static_cast<ScoreKind>(static_cast<int>(ScoreKind::OnlyPungs) + static_cast<int>(i));
                ASSERT_EQ(cases[i].first, kind) << where;
                const ScoreBreakdown breakdown = ScoreSeat(cases[i].second);
                ASSERT_EQ(CountLines(breakdown, kind), 1) << where << ": " << Name(kind);
                EXPECT_EQ(page.items[i], DoublesItem(strings, breakdown, kind)) << where << ": " << Name(kind);
            }
        });
    }

    TEST(RulesTextTest, TheLimitHandsOfThePageAreTheKindsOfTheEnumRange) {
        UIStrings& strings = OwnWords();
        constexpr int kFirst = static_cast<int>(ScoreKind::ConcealedPungsOneSuit);
        constexpr int kLast = static_cast<int>(ScoreKind::LooseTileFiveDots);
        constexpr int kLimitKinds = kLast - kFirst + 1;
        EXPECT_EQ(kLimitKinds, 12);
        ForEachLanguage(strings, [&](PoolString language) {
            const String where = Where(language, kLimitPage);
            const RulesPage page = ClassicPage(strings, kLimitPage);
            ASSERT_EQ(page.items.size(), static_cast<size_t>(kLimitKinds)) << where;
            Set<String> names;
            for (int kind = kFirst; kind <= kLast; ++kind) {
                const String expected = ScoreLineText(strings, ScoreLine{static_cast<ScoreKind>(kind), Tile{}, 0, 0}, true);
                EXPECT_EQ(page.items[static_cast<size_t>(kind - kFirst)], expected) << where;
                EXPECT_TRUE(HasItem(page, expected)) << where;
                names.insert(expected);
            }
            EXPECT_EQ(names.size(), static_cast<size_t>(kLimitKinds)) << where << ": two limit hands have one name";
        });
    }

    TEST(RulesTextTest, EveryScoreKindFromTheDoublesOnIsOnSomePageOfATableWithFlowers) {
        UIStrings& strings = OwnWords();
        const MahjongSettings flowers = FlowersSettings();
        ForEachLanguage(strings, [&](PoolString language) {
            String all;
            String classic;
            for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
                AppendFormat(all, "{}\n", AllText(FormatRulesPage(strings, flowers, page)));
                AppendFormat(classic, "{}\n", AllText(ClassicPage(strings, page)));
            }
            const String where = String(language.ToStringView().data(), language.ToStringView().size());
            // The kinds after `LooseTileFiveDots` are the rows of a preset with fan, whose pages are not these
            for (int kind = static_cast<int>(ScoreKind::DragonSet); kind <= static_cast<int>(ScoreKind::LooseTileFiveDots); ++kind) {
                const ScoreKind scoreKind = static_cast<ScoreKind>(kind);
                EXPECT_TRUE(Contains(all, ScoreKindName(strings, scoreKind))) << where << ": " << Name(scoreKind) << " is on no page";
                // A table without flowers explains no double of theirs
                const bool ofFlowers = scoreKind == ScoreKind::OwnBonus || scoreKind == ScoreKind::RoundBonus;
                EXPECT_EQ(Contains(classic, ScoreKindName(strings, scoreKind)), !ofFlowers) << where << ": " << Name(scoreKind);
            }
            EXPECT_TRUE(Contains(all, ScoreKindName(strings, ScoreKind::Bonus))) << where;
            EXPECT_FALSE(Contains(classic, ScoreKindName(strings, ScoreKind::Bonus))) << where;
        });
    }

    // ----- a table with flowers -----

    TEST(RulesTextTest, WithFlowersThePagesCountTheTilesAndListWhatABonusTileIsWorth) {
        UIStrings& strings = OwnWords();
        MahjongSettings settings = FlowersSettings();
        // Values no other number of the pages has
        settings.rules.points.bonus = 47;
        settings.rules.doubles.ownBonus = 2;
        settings.rules.doubles.roundBonus = 3;
        ForEachLanguage(strings, [&](PoolString language) {
            const RulesPage tiles = FormatRulesPage(strings, settings, kTilesPage);
            EXPECT_TRUE(Contains(AllText(tiles), static_cast<int>(kTileSetSizeWithBonus))) << Where(language, kTilesPage);
            EXPECT_FALSE(Contains(AllText(tiles), static_cast<int>(kTileSetSize))) << Where(language, kTilesPage);
            EXPECT_EQ(tiles.lines.size(), ClassicPage(strings, kTilesPage).lines.size() + 1) << Where(language, kTilesPage);
            for (int wind = 0; wind < kWindCount; ++wind) {
                EXPECT_TRUE(Contains(tiles.lines.back(), WindName(strings, static_cast<Wind>(wind)))) << Where(language, kTilesPage);
            }

            const RulesPage kongs = FormatRulesPage(strings, settings, kKongsPage);
            EXPECT_NE(kongs.title, ClassicPage(strings, kKongsPage).title) << Where(language, kKongsPage);
            EXPECT_EQ(kongs.lines.size(), ClassicPage(strings, kKongsPage).lines.size() + 1) << Where(language, kKongsPage);
            EXPECT_TRUE(Contains(kongs.lines.back(), static_cast<int>(kBonusCount))) << Where(language, kKongsPage);

            EXPECT_TRUE(HasItem(FormatRulesPage(strings, settings, kPointsPage), ScoreLineText(strings, ScoreLine{ScoreKind::Bonus, Tile{}, 47, 0}, false))) << Where(language, kPointsPage);
            const RulesPage doubles = FormatRulesPage(strings, settings, kDoublesPage);
            EXPECT_TRUE(HasItem(doubles, ScoreLineText(strings, ScoreLine{ScoreKind::OwnBonus, Tile{}, 0, 2}, false))) << Where(language, kDoublesPage);
            EXPECT_TRUE(HasItem(doubles, ScoreLineText(strings, ScoreLine{ScoreKind::RoundBonus, Tile{}, 0, 3}, false))) << Where(language, kDoublesPage);
        });
    }

    TEST(RulesTextTest, WithFlowersTheKongsPageShowsTheEightBonusTiles) {
        const RulesPage page = FormatRulesPage(OwnWords(), FlowersSettings(), kKongsPage);
        ASSERT_EQ(page.tileRows.size(), 1u);
        const Vector<Tile>& row = page.tileRows[0];
        ASSERT_EQ(row.size(), static_cast<size_t>(kBonusCount));
        for (size_t i = 0; i < row.size(); ++i) {
            EXPECT_EQ(row[i], Tile(static_cast<uint8_t>(kFirstFlowerId + i))) << i;
        }
    }

    TEST(RulesTextTest, ThePaymentsPageSaysWhatSettleDoes) {
        constexpr int kWinnerScore = 100;
        const SeatScores deltas = ClassicSettle({0, kWinnerScore, 0, 0}, kSeat1, kSeat0);
        EXPECT_EQ(deltas[kSeat0], -kWinnerScore * kEastPaymentFactor);
        EXPECT_EQ(deltas[kSeat2], -kWinnerScore);
        EXPECT_EQ(deltas[kSeat3], -kWinnerScore);
        EXPECT_EQ(Sum(deltas), 0);
        // East as the winner receives the factor from everyone; the losers settle among themselves once (seat 2 has 40 more than seats 1 and 3)
        constexpr int kLead = 40;
        const SeatScores eastWins = ClassicSettle({kWinnerScore, 0, kLead, 0}, kSeat0, kSeat0);
        EXPECT_EQ(eastWins[kSeat0], 3 * kWinnerScore * kEastPaymentFactor);
        EXPECT_EQ(eastWins[kSeat1], -kWinnerScore * kEastPaymentFactor - kLead);
        EXPECT_EQ(eastWins[kSeat2], -kWinnerScore * kEastPaymentFactor + 2 * kLead);
        const SeatScores drawn = ClassicSettle({100, 50, 30, 0}, kNoSeat, kSeat0);
        for (const int delta : drawn) {
            EXPECT_EQ(delta, 0);
        }
        // the page names the factor in both languages, and as a number only: no word for it ("double", "вдвое") that would outlive a change
        UIStrings& strings = OwnWords();
        ForEachLanguage(strings, [&](PoolString language) {
            const String text = AllText(ClassicPage(strings, kPaymentsPage));
            EXPECT_TRUE(Contains(text, kEastPaymentFactor)) << Where(language, kPaymentsPage);
            for (const char* word : {"double", "twice", "вдво", "дважды", "удво"}) {
                EXPECT_EQ(text.find(word), String::npos) << Where(language, kPaymentsPage) << ": " << word;
            }
        });
    }

}  // namespace BECore::Mahjong::Tests
