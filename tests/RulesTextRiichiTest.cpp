#include <BECore/Text/Utf8.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>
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

        /// The title, the lines and the items of every page of `settings`, a line each.
        String AllPages(const UIStrings& strings, const MahjongSettings& settings) {
            String text;
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                AppendFormat(text, "{}\n", content.title);
                for (const String& line : content.lines) {
                    AppendFormat(text, "{}\n", line);
                }
                for (const String& item : content.items) {
                    AppendFormat(text, "{}\n", item);
                }
            }
            return text;
        }

        bool Says(const String& text, StringView words) {
            return text.find(words.data(), 0, words.size()) != String::npos;
        }

        /// The items of every page of `settings` under the title of `titleKey`, in page order.
        Vector<String> ItemsUnder(const UIStrings& strings, const MahjongSettings& settings, StringView titleKey) {
            const String title = Tr(strings, titleKey);
            Vector<String> items;
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                if (content.title == title) {
                    items.insert(items.end(), content.items.begin(), content.items.end());
                }
            }
            return items;
        }

        /// The lines of every page of `settings` under the titles of `titleKeys`, in page order.
        Vector<String> LinesUnder(const UIStrings& strings, const MahjongSettings& settings, std::initializer_list<StringView> titleKeys) {  //-NoStd: a braced list of titles
            Vector<String> lines;
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                for (const StringView key : titleKeys) {
                    if (content.title == Tr(strings, key)) {
                        lines.insert(lines.end(), content.lines.begin(), content.lines.end());
                    }
                }
            }
            return lines;
        }

        Vector<String> YakuLines(const UIStrings& strings, const MahjongSettings& settings) {
            return LinesUnder(strings, settings, {"rules.han.yaku.title", "rules.han.yaku.more"});
        }

        /// Whether one of `lines` begins with the sentence of `key` and names `name` among its names.
        bool Names(const Vector<String>& lines, const String& start, const String& name) {
            return eastl::any_of(lines.begin(), lines.end(), [&](const String& line) {
                if (line.find(start) != 0) {
                    return false;
                }
                const String names = Format(", {}", StringView(line.data() + start.size(), line.size() - start.size()));
                return Says(names, Format(", {},", name)) || Says(names, Format(", {}.", name));
            });
        }

        /// How a sentence that names names begins: its words with none, less the full stop.
        String StartOf(const UIStrings& strings, StringView key, int han = 0, int open = 0) {
            String start = Tr(strings, key, {{"han", Format("{}", han)}, {"open", Format("{}", open)}, {"names", String()}});
            start.pop_back();
            return start;
        }

        /// How many kinds of line the sentences that begin like one of `starts` name.
        size_t CountNames(const UIStrings& strings, const Vector<String>& lines, const Vector<String>& starts) {
            size_t count = 0;
            for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
                const String name = ScoreKindName(strings, kind);
                count += static_cast<size_t>(eastl::count_if(starts.begin(), starts.end(), [&](const String& start) { return Names(lines, start, name); }));
            }
            return count;
        }

        bool Holds(const Vector<String>& items, const String& item) {
            return eastl::find(items.begin(), items.end(), item) != items.end();
        }

        /// A yaku as docs/rules-riichi.md gives it; `open` 0: a closed hand only.
        struct Yaku {
            ScoreKind kind;
            int closed;
            int open;
        };

        constexpr Yaku kYaku[] = {
            {ScoreKind::Riichi, 1, 0},
            {ScoreKind::DoubleRiichi, 2, 0},
            {ScoreKind::Ippatsu, 1, 0},
            {ScoreKind::ConcealedSelfDraw, 1, 0},
            {ScoreKind::Pinfu, 1, 0},
            {ScoreKind::AllSimples, 1, 1},
            {ScoreKind::TwinChows, 1, 0},
            {ScoreKind::DoubleTwinChows, 3, 0},
            {ScoreKind::DragonSet, 1, 1},
            {ScoreKind::OwnWindSet, 1, 1},
            {ScoreKind::RoundWindSet, 1, 1},
            {ScoreKind::LastTile, 1, 1},
            {ScoreKind::LastDiscard, 1, 1},
            {ScoreKind::LooseTile, 1, 1},
            {ScoreKind::RobbedKong, 1, 1},
            {ScoreKind::SevenPairs, 2, 0},
            {ScoreKind::ThreeSuitChows, 2, 1},
            {ScoreKind::ThreeSuitPungs, 2, 2},
            {ScoreKind::FullStraight, 2, 1},
            {ScoreKind::OutsideHand, 2, 1},
            {ScoreKind::OnlyPungs, 2, 2},
            {ScoreKind::ThreeConcealedPungs, 2, 2},
            {ScoreKind::ThreeKongs, 2, 2},
            {ScoreKind::LittleThreeDragons, 2, 2},
            {ScoreKind::MixedOrphans, 2, 2},
            {ScoreKind::TerminalOutsideHand, 3, 2},
            {ScoreKind::OneSuitWithHonours, 3, 2},
            {ScoreKind::OneSuitNoHonours, 6, 5},
        };

        String StartOf(const UIStrings& strings, const Yaku& yaku) {
            const char* key = yaku.open == 0 ? "rules.han.yaku.closedOnly" : (yaku.open == yaku.closed ? "rules.han.yaku.same" : "rules.han.yaku.openLess");
            return StartOf(strings, key, yaku.closed, yaku.open);
        }

        size_t CountYaku(const UIStrings& strings, const MahjongSettings& settings) {
            Vector<String> starts;
            for (const Yaku& yaku : kYaku) {
                String start = StartOf(strings, yaku);
                if (eastl::find(starts.begin(), starts.end(), start) == starts.end()) {
                    starts.push_back(eastl::move(start));
                }
            }
            return CountNames(strings, YakuLines(strings, settings), starts);
        }

    }  // namespace

    TEST(RulesTextRiichiTest, EveryPageFitsThePlateInBothLanguagesAndLacksNoWord) {
        UIStrings& strings = OwnWords();
        const MahjongSettings settings = RiichiSettings();
        ForEachLanguage(strings, [&](PoolString language) {
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                const String where = Format("{}, page {}", language.ToStringView().data(), page + 1);
                EXPECT_FALSE(content.lines.empty()) << where.c_str();
                EXPECT_LE(content.lines.size(), static_cast<size_t>(kRulesMaxLines)) << where.c_str();
                EXPECT_LE(content.items.size(), static_cast<size_t>(kRulesMaxItems)) << where.c_str();
                EXPECT_LE(PageHeight(content), kRulesInnerHeight) << where.c_str();
                for (const String& line : content.lines) {
                    EXPECT_FALSE(StringView(line.data(), line.size()).starts_with("rules.")) << where.c_str() << ": a key is missing, " << line.c_str();
                    EXPECT_EQ(line.find('{'), String::npos) << where.c_str() << ": " << line.c_str();
                    EXPECT_LE(Utf8::CountCodePoints(line), kRulesMaxLineLength) << where.c_str() << ": " << line.c_str();
                }
            }
        });
    }

    TEST(RulesTextRiichiTest, TheNumbersAreThoseOfTheRulesAndTheButtonsAreNamedAsTheTableShowsThem) {
        const UIStrings& strings = ShippedWords();
        MahjongSettings settings = RiichiSettings();
        settings.rules.callingStake = 1111;
        settings.rules.honbaPayment = 222;
        settings.rules.drawPool = 3333;
        settings.rules.targetScore = 44444;
        settings.rules.handsPerMatch = 12;
        settings.startingScore = 55555;

        const String text = AllPages(strings, settings);

        for (const char* number : {"1111", "222", "666", "3333", "44444", "12 hands", "6 hands", "55555"}) {
            EXPECT_TRUE(Says(text, number)) << number;
        }
        const String declare = WordOf(strings, ButtonKind::Declare, RiichiSettings().rules);
        const String mahjong = WordOf(strings, ButtonKind::ClaimMahjong);
        EXPECT_TRUE(Says(text, declare)) << declare.c_str();
        EXPECT_TRUE(Says(text, mahjong)) << mahjong.c_str();
    }

    TEST(RulesTextRiichiTest, TheDeclarationAndItsMarksAreSaidInTheWordsOfRiichi) {
        UIStrings& strings = OwnWords();
        ForEachLanguage(strings, [&strings](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            const bool russian = language == "ru"_intern;
            const Vector<String> declare = LinesUnder(strings, RiichiSettings(), {"rules.han.riichi.title"});
            const Vector<String> furiten = LinesUnder(strings, RiichiSettings(), {"rules.han.furiten.title"});
            ASSERT_GT(declare.size(), 1u);
            ASSERT_FALSE(furiten.empty());
            for (const String& line : {declare[1], furiten.back()}) {
                EXPECT_TRUE(Says(line, russian ? "риичи" : "riichi")) << line.c_str();
                EXPECT_FALSE(Says(line, russian ? "заяв" : "calling")) << line.c_str();
            }
        });
    }

    TEST(RulesTextRiichiTest, TheYakuAreTheRowsOfTheTableWithTheHanOfAClosedAndOfAnOpenHand) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();

        const Vector<String> lines = YakuLines(strings, riichi);

        for (const Yaku& yaku : kYaku) {
            EXPECT_TRUE(Names(lines, StartOf(strings, yaku), ScoreKindName(strings, yaku.kind))) << Name(yaku.kind);
        }
        EXPECT_EQ(CountYaku(strings, riichi), std::size(kYaku));
        MahjongSettings without = riichi;
        without.rules.doubles.littleThreeDragons = 0;
        EXPECT_EQ(CountYaku(strings, without), std::size(kYaku) - 1) << "a row that counts nothing is not listed";
    }

    TEST(RulesTextRiichiTest, AYakuMarkedClosedIsNotScoredOnceASetIsClaimed) {
        struct Case {
            ScoreKind kind;
            const char* closed;
            const char* concealed;
            Meld meld;
            const char* winningTile;
        };
        constexpr const char* kFourChows = "1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m 9s 9s";
        constexpr const char* kThreeOfFour = "1p 2p 3p 5p 6p 7p 2s 3s 4s 9s 9s";
        const Case cases[] = {
            {ScoreKind::Riichi, kFourChows, kThreeOfFour, OpenChow(T("7m")), "5p"},
            {ScoreKind::DoubleRiichi, kFourChows, kThreeOfFour, OpenChow(T("7m")), "5p"},
            {ScoreKind::Ippatsu, kFourChows, kThreeOfFour, OpenChow(T("7m")), "5p"},
            {ScoreKind::ConcealedSelfDraw, kFourChows, kThreeOfFour, OpenChow(T("7m")), "5p"},
            {ScoreKind::Pinfu, kFourChows, kThreeOfFour, OpenChow(T("7m")), "5p"},
            {ScoreKind::TwinChows, "1p 2p 3p 1p 2p 3p 5s 6s 7s 2m 3m 4m 9s 9s", "1p 2p 3p 1p 2p 3p 5s 6s 7s 9s 9s", OpenChow(T("2m")), "5s"},
            {ScoreKind::DoubleTwinChows, "1p 2p 3p 1p 2p 3p 5s 6s 7s 5s 6s 7s 9s 9s", "1p 2p 3p 1p 2p 3p 5s 6s 7s 9s 9s", OpenChow(T("5s")), "9s"},
        };
        for (const Case& one : cases) {
            const bool selfDraw = one.kind == ScoreKind::ConcealedSelfDraw;
            const auto scored = [&](ScoreInput input) {
                input.hand.callingDeclared = one.kind == ScoreKind::Riichi || one.kind == ScoreKind::DoubleRiichi || one.kind == ScoreKind::Ippatsu;
                input.doubleCalling = one.kind == ScoreKind::DoubleRiichi;
                input.ippatsu = one.kind == ScoreKind::Ippatsu;
                return ScoreSeat(UnderRiichi(eastl::move(input)));
            };
            const WinSource source = selfDraw ? WinSource::SelfDraw : WinSource::Discard;

            EXPECT_EQ(CountLines(scored(MakeWinnerInput(one.closed, one.winningTile, source)), one.kind), 1) << Name(one.kind);
            EXPECT_EQ(CountLines(scored(MakeWinnerInput(one.concealed, one.winningTile, source, {one.meld})), one.kind), 0) << Name(one.kind);
        }
        // Seven pairs, the orphans and nine gates are shapes a claimed set breaks; four concealed pungs takes a claimed one for none
        const ScoreInput claimed = UnderRiichi(MakeWinnerInput("2p 2p 2p 3s 3s 3s 5m 5m 5m 9s 9s", "9s", WinSource::SelfDraw, {OpenPung(T("7p"))}));
        EXPECT_FALSE(ScoreSeat(claimed).limitHand.has_value());
    }

    TEST(RulesTextRiichiTest, TheYakumanAreTheLimitRowsThatAreOn) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();

        const Vector<String> lines = LinesUnder(strings, riichi, {"rules.han.yakuman.title"});

        const ScoreKind open[] = {ScoreKind::HonoursOnly, ScoreKind::TerminalsOnly,   ScoreKind::AllGreen,     ScoreKind::BigThreeDragons, ScoreKind::BigFourWinds,
                                  ScoreKind::FourKongs,   ScoreKind::LittleFourWinds, ScoreKind::HeavenlyHand, ScoreKind::EarthlyHand};
        const ScoreKind closed[] = {ScoreKind::ThirteenOrphans, ScoreKind::FourConcealedPungs, ScoreKind::NineGates};
        const String anyStart = StartOf(strings, "rules.han.yakuman.any");
        const String closedStart = StartOf(strings, "rules.han.yakuman.closed");
        for (const ScoreKind kind : open) {
            EXPECT_TRUE(Names(lines, anyStart, ScoreKindName(strings, kind))) << Name(kind);
        }
        for (const ScoreKind kind : closed) {
            EXPECT_TRUE(Names(lines, closedStart, ScoreKindName(strings, kind))) << Name(kind);
        }
        EXPECT_EQ(CountNames(strings, lines, {anyStart, closedStart}), std::size(open) + std::size(closed));
        MahjongSettings without = riichi;
        without.rules.limitHands.allGreen = false;
        EXPECT_FALSE(Names(LinesUnder(strings, without, {"rules.han.yakuman.title"}), anyStart, ScoreKindName(strings, ScoreKind::AllGreen)));
    }

    TEST(RulesTextRiichiTest, TheFuAreThoseOfTheRows) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();
        const RuleSet& rules = riichi.rules;
        const auto scoreOfFu = [&rules, &riichi](int fu) { return TotalsOf(fu, 1, riichi.limit, rules).score; };

        EXPECT_EQ(scoreOfFu(rules.points.win + 1), scoreOfFu(rules.points.win + kFuStep)) << "the step the page names";
        EXPECT_LT(scoreOfFu(rules.points.win + kFuStep), scoreOfFu(rules.points.win + kFuStep + 1));
        EXPECT_EQ(ItemsUnder(strings, riichi, "rules.han.fu.title"),
                  (Vector<String>{"Win: 20", "Closed win on a discard: 10", "Tile from the wall: 2", "Wait: 2", "Pair: 2", "Open hand without fu: 10", "Seven pairs: 25"}));
        EXPECT_EQ(ItemsUnder(strings, riichi, "rules.han.setFu.title"),
                  (Vector<String>{"Open: Pung of 5 Dots: 2", "Open: Pung of 9 Bamboo: 4", "Concealed: Pung of 5 Dots: 4", "Concealed: Pung of 9 Bamboo: 8", "Open: Kong of 5 Dots: 8",
                                  "Open: Kong of 9 Bamboo: 16", "Concealed: Kong of 5 Dots: 16", "Concealed: Kong of 9 Bamboo: 32"}));
    }

    TEST(RulesTextRiichiTest, TheLimitsPayWhatTheTablesPaymentGives) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();

        const Vector<String> lines = LinesUnder(strings, riichi, {"rules.han.limits.title"});

        for (const char* tier : {"Mangan, 5 han: 8000 on a discard; own draw 2000 from each and 4000 from East. East wins: 12000, or 4000 each.",
                                 "Haneman, 6-7 han: 12000 on a discard; own draw 3000 from each and 6000 from East. East wins: 18000, or 6000 each.",
                                 "Baiman, 8-10 han: 16000 on a discard; own draw 4000 from each and 8000 from East. East wins: 24000, or 8000 each.",
                                 "Sanbaiman, 11-12 han: 24000 on a discard; own draw 6000 from each and 12000 from East. East wins: 36000, or 12000 each.",
                                 "Yakuman, 13+ han: 32000 on a discard; own draw 8000 from each and 16000 from East. East wins: 48000, or 16000 each."}) {
            EXPECT_TRUE(Holds(lines, String(tier))) << tier;
        }
        const String text = AllPages(strings, riichi);
        EXPECT_TRUE(Says(text, "4 han from 40 fu"));
        EXPECT_TRUE(Says(text, "3 han from 70 fu"));
        EXPECT_TRUE(Says(text, "White Dragon, Green Dragon, Red Dragon, White Dragon"));
    }

    TEST(RulesTextRiichiTest, ATableInHanHasPagesOfItsOwnAndNoRedFiveWithoutThem) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();
        MahjongSettings plain = riichi;
        plain.rules.redFives = false;

        EXPECT_NE(RulesPageCount(riichi), RulesPageCount(MahjongSettings{}));
        EXPECT_EQ(RulesPageCount(HongKongSettings()), RulesPageCount(MahjongSettings{}));
        EXPECT_NE(RulesPagerText(strings, riichi, 0), RulesPagerText(strings, MahjongSettings{}, 0));
        EXPECT_EQ(FormatRulesPage(strings, plain, 0).lines.size() + 1, FormatRulesPage(strings, riichi, 0).lines.size());
        const RulesPage tiles = FormatRulesPage(strings, riichi, 0);
        EXPECT_EQ(FormatRulesPage(strings, plain, 0).tileRows.size() + 1, tiles.tileRows.size());
        EXPECT_EQ(tiles.tileRows.back(), (Vector<Tile>{Tile::RedFive(TileSuit::Dots), Tile::RedFive(TileSuit::Bamboo), Tile::RedFive(TileSuit::Characters)}));
        EXPECT_FALSE(GiveSameRulesPages(riichi, plain));
    }

}  // namespace BECore::Mahjong::Tests
