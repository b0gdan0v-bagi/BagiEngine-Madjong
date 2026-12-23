#include <Mahjong/Game/Match.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <tests/ScoreTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// `ShippedWords` in English and in Russian.
        const UIStrings& En() {
            return ShippedWords();
        }

        const UIStrings& Ru() {
            return ShippedWords("ru"_intern);
        }

        constexpr SeatSetup kTwoSeatsOfPeople{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};

        // The self-draw of ScoreHandTest: South (seat 1) draws the 4p after declaring with its first discard.
        FixedWallSpec SelfDrawSpec() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Ew Wd Gd 5p";
            spec.hands[kSeat1] = "3p 6s 6s 6s 7m 8m 9m Rd Rd Rd Sw Sw Nw";
            spec.hands[kSeat2] = "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 3s 3s Ww";
            spec.hands[kSeat3] = "3p 6p 9p 3m 6m 9m 1s 4s 7s Gd Nw Wd Ew";
            spec.live = "9m 2p 6p 7p 9s 4p";
            return spec;
        }

        HandModel PlayToSelfDrawWin() {
            HandModel model = MakeModel(SelfDrawSpec());
            EXPECT_TRUE(Lap(model, "Ew Nw Ww Gd Wd", {kSeat1}));
            EXPECT_TRUE(model.DeclareWin(kSeat1).has_value());
            return model;
        }

        SeatScores TotalsAfter(const HandSettlement& settlement) {
            SeatScores totals{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                totals[seat] = kStartingScore + settlement.deltas[seat];
            }
            return totals;
        }

        /// A row's five cells as the screen reads them left to right.
        String Cells(const ScoreRow& row) {
            return Format("{}|{}|{}|{}|{}", row.name, row.wind, row.hand, row.change, row.total);
        }

        /// A standing as "place|name|score", and "|first" for a first place.
        String Standing(const StandingRow& row) {
            return Format("{}|{}|{}{}", row.place, row.name, row.score, (row.first ? "|first" : ""));
        }

        ScoreLine MakeLine(ScoreKind kind, const char* tile, int points, int doubles) {
            ScoreLine line;
            line.kind = kind;
            line.tile = tile[0] != '\0' ? T(tile) : Tile{};
            line.points = points;
            line.doubles = doubles;
            return line;
        }

        /// A settlement that East wins by a self-draw with the given lines; the payments are made up and add up to zero.
        HandSettlement MadeUpWin(const Vector<ScoreLine>& lines) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Win;
            settlement.winner = kSeat2;
            settlement.east = kSeat0;
            settlement.scores = {0, 0, 100, 0};
            settlement.deltas = {-100, 0, 300, -200};
            settlement.breakdowns[kSeat2].won = true;
            settlement.breakdowns[kSeat2].lines = lines;
            settlement.breakdowns[kSeat2].score = 100;
            return settlement;
        }

        /// The table of a win of seat 3 under `hong-kong` whose breakdown holds `doubles` fan, `score` points and the limit hand `limit`.
        ScoreTable FanTable(const UIStrings& strings, int doubles, int score, Optional<ScoreKind> limit = {}) {
            HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::OneSuitNoHonours, "", 0, doubles)});
            settlement.scores = {0, 0, score, 0};
            settlement.breakdowns[kSeat2].doubles = doubles;
            settlement.breakdowns[kSeat2].score = score;
            settlement.breakdowns[kSeat2].limitHand = limit;
            return FormatScoreTable(strings, settlement, HandResult{ResultKind::Win, kSeat2, T("5p")}, TotalsAfter(settlement), kAllComputers, nullptr, HongKongSettings());
        }

    }  // namespace

    // ----- the names -----

    TEST(ScoreTextTest, EveryScoreKindHasANonEmptyDistinctName) {
        Vector<String> seen;
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            const String name = ScoreKindName(En(), kind);
            EXPECT_FALSE(name.empty()) << EnumUtils<ScoreKind>::ToString(kind).data();
            EXPECT_EQ(eastl::find(seen.begin(), seen.end(), name), seen.end()) << "the name '" << name.c_str() << "' is used twice";
            seen.push_back(name);
        }
        EXPECT_EQ(seen.size(), EnumUtils<ScoreKind>::Count());
    }

    TEST(ScoreTextTest, EveryTileHasADistinctNameAndTheSamplesReadRight) {
        Vector<String> seen;
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const String name = TileName(En(), Tile(id));
            EXPECT_FALSE(name.empty()) << int{id};
            EXPECT_EQ(eastl::find(seen.begin(), seen.end(), name), seen.end()) << name.c_str();
            seen.push_back(name);
        }
        EXPECT_STREQ(TileName(En(), T("5p")).c_str(), "5 Dots");
        EXPECT_STREQ(TileName(En(), T("9s")).c_str(), "9 Bamboo");
        EXPECT_STREQ(TileName(En(), T("1m")).c_str(), "1 Characters");
        EXPECT_STREQ(TileName(En(), T("Ew")).c_str(), "East Wind");
        EXPECT_STREQ(TileName(En(), T("Nw")).c_str(), "North Wind");
        EXPECT_STREQ(TileName(En(), T("Rd")).c_str(), "Red Dragon");
        EXPECT_STREQ(TileName(En(), T("Wd")).c_str(), "White Dragon");
        EXPECT_STREQ(TileName(En(), T("Gd")).c_str(), "Green Dragon");
        EXPECT_STREQ(TileName(En(), T("F1")).c_str(), "Flower 1");
        EXPECT_STREQ(TileName(En(), T("T4")).c_str(), "Season 4");
        EXPECT_STREQ(TileName(En(), Tile{}).c_str(), "No tile");
        EXPECT_STREQ(TileName(En(), T("0p")).c_str(), "Red 5 Dots");
    }

    TEST(ScoreTextTest, ALineReadsAsItsNameItsTileAndItsValue) {
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::Win, "", 20, 0), false).c_str(), "Win: 20");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::Pung, "5p", 8, 0), false).c_str(), "Pung of 5 Dots: 8");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::Pair, "Rd", 2, 0), false).c_str(), "Pair of Red Dragon: 2");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::Bonus, "F1", 4, 0), false).c_str(), "Bonus tile (Flower 1): 4");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::DragonSet, "Gd", 0, 1), false).c_str(), "Dragon set (Green Dragon): x2");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::OneSuitNoHonours, "", 0, 3), false).c_str(), "One suit, no honours: x8");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::LittleFourWinds, "", 0, 2), false).c_str(), "Little four winds: x4");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::ThirteenOrphans, "", 0, 0), true).c_str(), "Limit: Thirteen orphans");
    }

    TEST(ScoreTextTest, TheSeatsAreNamedInEveryLanguage) {
        EXPECT_STREQ(SeatName(En(), kSeat1, Wind::South).c_str(), "Seat 2 (South)");
        EXPECT_STREQ(SeatName(Ru(), kSeat1, Wind::South).c_str(), "Место 2 (Юг)");
        EXPECT_STREQ(SeatName(Ru(), kSeat3, Wind::North).c_str(), "Место 4 (Север)");
        EXPECT_STREQ(SeatLabel(En(), kSeat2, kAllComputers).c_str(), "Seat 3");
        EXPECT_STREQ(SeatLabel(Ru(), kSeat2, kAllComputers).c_str(), "Место 3");
        EXPECT_STREQ(WindName(Ru(), Wind::East).c_str(), "Восток");
        EXPECT_STREQ(WindName(Ru(), Wind::West).c_str(), "Запад");
    }

    TEST(ScoreTextTest, YouIsMarkedOnlyAtATableWithOnePersonInEveryLanguage) {
        // kDefaultSeatSetup: seat 0 is the only person
        EXPECT_STREQ(SeatLabel(En(), kSeat0, Wind::East, kDefaultSeatSetup).c_str(), "Seat 1 (East) You");
        EXPECT_STREQ(SeatLabel(Ru(), kSeat0, Wind::East, kDefaultSeatSetup).c_str(), "Место 1 (Восток) Вы");
        EXPECT_STREQ(SeatLabel(Ru(), kSeat0, kDefaultSeatSetup).c_str(), "Место 1 Вы");
        for (const UIStrings* strings : {&En(), &Ru()}) {
            EXPECT_EQ(SeatLabel(*strings, kSeat1, Wind::South, kDefaultSeatSetup), SeatName(*strings, kSeat1, Wind::South)) << "a computer is nobody";
            EXPECT_EQ(SeatLabel(*strings, kSeat0, Wind::East, kTwoSeatsOfPeople), SeatName(*strings, kSeat0, Wind::East)) << "two people: nobody is you";
            EXPECT_EQ(SeatLabel(*strings, kSeat0, Wind::East, kAllComputers), SeatName(*strings, kSeat0, Wind::East));
        }
    }

    TEST(ScoreTextTest, EveryNameInEveryLanguageIsNonEmptyDistinctAndNotItsKey) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Set<String> kinds;
            for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
                const String name = ScoreKindName(strings, kind);
                EXPECT_FALSE(name.empty());
                EXPECT_EQ(name.find("score.kind."), String::npos) << "the key stands in for a missing text: " << name;
                EXPECT_TRUE(kinds.insert(name).second) << "the name '" << name << "' is used twice";
            }
            EXPECT_EQ(kinds.size(), EnumUtils<ScoreKind>::Count());

            Set<String> tiles;
            for (uint8_t id = 0; id < kTileIdCount; ++id) {
                const String name = TileName(strings, Tile(id));
                EXPECT_FALSE(name.empty()) << int{id};
                EXPECT_EQ(name.find("tile."), String::npos) << name;
                EXPECT_EQ(name.find("suit."), String::npos) << name;
                EXPECT_EQ(name.find("wind."), String::npos) << name;
                EXPECT_EQ(name.find('{'), String::npos) << "a placeholder was left: " << name;
                EXPECT_TRUE(tiles.insert(name).second) << "the name '" << name << "' is used twice";
            }
            EXPECT_EQ(tiles.size(), static_cast<size_t>(kTileIdCount));
            EXPECT_EQ(TileName(strings, Tile{}).find("tile.none"), String::npos);
        });
    }

    TEST(ScoreTextTest, TheRussianNamesAndLinesReadRight) {
        EXPECT_STREQ(TileName(Ru(), T("5p")).c_str(), "Круги 5");
        EXPECT_STREQ(TileName(Ru(), T("9s")).c_str(), "Бамбук 9");
        EXPECT_STREQ(TileName(Ru(), T("1m")).c_str(), "Знаки 1");
        EXPECT_STREQ(TileName(Ru(), T("Ew")).c_str(), "Ветер: Восток");
        EXPECT_STREQ(TileName(Ru(), T("Rd")).c_str(), "Красный дракон");
        EXPECT_STREQ(TileName(Ru(), T("Wd")).c_str(), "Белый дракон");
        EXPECT_STREQ(TileName(Ru(), T("Gd")).c_str(), "Зелёный дракон");
        EXPECT_STREQ(TileName(Ru(), T("F1")).c_str(), "Цветок 1");
        EXPECT_STREQ(TileName(Ru(), T("T4")).c_str(), "Сезон 4");
        EXPECT_STREQ(TileName(Ru(), Tile{}).c_str(), "Нет кости");
        EXPECT_STREQ(TileName(Ru(), T("0m")).c_str(), "Знаки 5 (красная)");

        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::Win, "", 20, 0), false).c_str(), "Победа: 20");
        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::Pung, "5p", 8, 0), false).c_str(), "Пун (Круги 5): 8");
        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::Bonus, "F1", 4, 0), false).c_str(), "Бонусная кость (Цветок 1): 4");
        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::DragonSet, "Gd", 0, 1), false).c_str(), "Драконы (Зелёный дракон): x2");
        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::LittleFourWinds, "", 0, 2), false).c_str(), "Малые четыре ветра: x4");
        EXPECT_STREQ(ScoreLineText(Ru(), MakeLine(ScoreKind::ThirteenOrphans, "", 0, 0), true).c_str(), "Лимит: Тринадцать сирот");
    }

    // ----- the end of a hand -----

    TEST(ScoreTextTest, TheLinesOfAWinnerWithBonusTilesNameThemTwiceForOneThatIsBothInEveryLanguage) {
        // South in the East round: the second flower is its own, the first season the round's; the third flower is neither
        ScoreInput input = MakeWinnerInput("1p 2p 3p 7m 8m 9m 4s 5s 6s 2p 3p 4p 5m 5m", "4p", WinSource::SelfDraw, {}, Wind::South, Wind::East);
        input.hand.bonus = ParseTiles("F2 T1 F3").value();
        const ScoreBreakdown south = ScoreSeat(input);
        // East in the East round: the first flower is both
        input.seatWind = Wind::East;
        input.hand.bonus = ParseTiles("F1").value();
        const ScoreBreakdown east = ScoreSeat(input);

        const auto linesOf = [](const UIStrings& strings, const ScoreBreakdown& breakdown) {
            const HandSettlement settlement = MadeUpWin(breakdown.lines);
            HandResult result;
            result.kind = ResultKind::Win;
            result.winner = kSeat2;
            result.winningTile = T("4p");
            return FormatScoreTable(strings, settlement, result, TotalsAfter(settlement), kDefaultSeatSetup).lines;
        };
        const auto expectLines = [&](const UIStrings& strings, const ScoreBreakdown& breakdown, std::initializer_list<const char*> expected) {
            const Vector<String> lines = linesOf(strings, breakdown);
            for (const char* line : expected) {
                EXPECT_EQ(eastl::count(lines.begin(), lines.end(), String(line)), 1) << line;
            }
        };
        expectLines(En(), south, {"Bonus tile (Flower 2): 4", "Bonus tile (Season 1): 4", "Bonus tile (Flower 3): 4", "Own wind bonus (Flower 2): x2", "Round wind bonus (Season 1): x2"});
        expectLines(Ru(), south,
                    {"Бонусная кость (Цветок 2): 4", "Бонусная кость (Сезон 1): 4", "Бонусная кость (Цветок 3): 4", "Бонус своего ветра (Цветок 2): x2", "Бонус ветра раунда (Сезон 1): x2"});
        EXPECT_EQ(CountLines(south, ScoreKind::OwnBonus) + CountLines(south, ScoreKind::RoundBonus), 2) << "no line for the third flower";
        expectLines(En(), east, {"Bonus tile (Flower 1): 4", "Own wind bonus (Flower 1): x2", "Round wind bonus (Flower 1): x2"});
        expectLines(Ru(), east, {"Бонусная кость (Цветок 1): 4", "Бонус своего ветра (Цветок 1): x2", "Бонус ветра раунда (Цветок 1): x2"});
    }

    TEST(ScoreTextTest, TheWorkedSelfDrawFormatsToTheExpectedRows) {
        const HandModel model = PlayToSelfDrawWin();
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        const HandSettlement settlement = SettleHand(model);

        const ScoreTable table = FormatScoreTable(En(), settlement, *model.Result(), TotalsAfter(settlement), kDefaultSeatSetup);

        EXPECT_STREQ(table.headline.c_str(), "Seat 2 (South) wins by self-draw");
        EXPECT_STREQ(table.summary.c_str(), "Winning tile 4 Dots: 36 points x 8 = 288, score 290");
        // -600 / +1160 / -260 / -300: the worked payments of ScoreHandTest
        EXPECT_EQ(Cells(table.rows[kSeat0]), "Seat 1 You|E|0|-600|1400");
        EXPECT_EQ(Cells(table.rows[kSeat1]), "Seat 2|S|290|+1160|3160");
        EXPECT_EQ(Cells(table.rows[kSeat2]), "Seat 3|W|10|-260|1740");
        EXPECT_EQ(Cells(table.rows[kSeat3]), "Seat 4|N|0|-300|1700");
        EXPECT_EQ(table.winner, kSeat1);
        const char* const columns[] = {"Seat", "Wind", "Hand", "Change", "Total"};
        for (size_t column = 0; column < std::size(columns); ++column) {
            EXPECT_STREQ(table.columns[column].c_str(), columns[column]);
        }
        const char* const expected[] = {"Win: 20",
                                        "Tile from the wall: 2",
                                        "Pung of 6 Bamboo: 4",
                                        "Pung of Red Dragon: 8",
                                        "Pair of South Wind: 2",
                                        "Dragon set (Red Dragon): x2",
                                        "Fully concealed: x2",
                                        "Calling hand, first hand: x2"};
        ASSERT_EQ(table.lines.size(), std::size(expected)) << "the lines of the breakdown, as the rules print them";
        for (size_t i = 0; i < table.lines.size(); ++i) {
            EXPECT_STREQ(table.lines[i].c_str(), expected[i]) << "line " << i;
        }
    }

    TEST(ScoreTextTest, OnlyTheTableWithOnePersonMarksHimAsYou) {
        const HandModel model = PlayToSelfDrawWin();
        ASSERT_TRUE(model.Result().has_value());
        const HandSettlement settlement = SettleHand(model);

        const ScoreTable none = FormatScoreTable(En(), settlement, *model.Result(), TotalsAfter(settlement), kAllComputers);
        const ScoreTable two = FormatScoreTable(En(), settlement, *model.Result(), TotalsAfter(settlement), kTwoSeatsOfPeople);

        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(none.rows[seat].name.find("You"), String::npos) << seat;
            EXPECT_EQ(two.rows[seat].name.find("You"), String::npos) << seat;
        }
    }

    TEST(ScoreTextTest, AWinOnADiscardAndARobbedKongNameTheSeatThatPaidForIt) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("5p");

        result.source = WinSource::Discard;
        result.from = kSeat3;
        EXPECT_STREQ(FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers).headline.c_str(), "Seat 3 (West) wins on the discard of Seat 4 (North)");

        result.source = WinSource::RobbedKong;
        result.from = kSeat1;
        EXPECT_STREQ(FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers).headline.c_str(), "Seat 3 (West) wins by robbing the kong of Seat 2 (South)");
    }

    TEST(ScoreTextTest, ADrawnHandHasNoPaymentsAndNoLines) {
        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.east = kSeat1;

        const ScoreTable table = FormatScoreTable(En(), settlement, HandResult{}, SeatScores{2000, 2000, 2000, 2000}, kDefaultSeatSetup);

        EXPECT_STREQ(table.headline.c_str(), "Drawn hand");
        EXPECT_STREQ(table.summary.c_str(), "No payments");
        EXPECT_TRUE(table.lines.empty());
        EXPECT_EQ(table.winner, kNoSeat);
        EXPECT_TRUE(table.winningTiles.empty());
        EXPECT_EQ(Cells(table.rows[kSeat0]), "Seat 1 You|N|-|-|2000");
        EXPECT_EQ(Cells(table.rows[kSeat1]), "Seat 2|E|-|-|2000");
    }

    TEST(ScoreTextTest, ALimitHandIsOneLineAndTheSummaryHasNoMultiplication) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::ThirteenOrphans, "", 0, 0)});
        settlement.breakdowns[kSeat2].limitHand = ScoreKind::ThirteenOrphans;
        settlement.breakdowns[kSeat2].score = kLimit;
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("Rd");

        const ScoreTable table = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers);

        ASSERT_EQ(table.lines.size(), 1u);
        EXPECT_STREQ(table.lines[0].c_str(), "Limit: Thirteen orphans");
        EXPECT_STREQ(table.summary.c_str(), "Winning tile Red Dragon: score 500");
    }

    // ----- a table in fan -----

    TEST(ScoreTextTest, ALineOfAFanTableCountsFanAndALimitLineStaysALimit) {
        const ScoreLine mixed = MakeLine(ScoreKind::OneSuitNoHonours, "", 0, 7);
        EXPECT_STREQ(ScoreLineText(En(), mixed, false, ScoreUnit::Fan).c_str(), "One suit, no honours: 7 fan");
        EXPECT_STREQ(ScoreLineText(Ru(), mixed, false, ScoreUnit::Fan).c_str(), "Одна масть без почётных: 7 фан");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::Pung, "Rd", 0, 1), false, ScoreUnit::Fan).c_str(), "Pung of Red Dragon: 1 fan");
        EXPECT_STREQ(ScoreLineText(En(), MakeLine(ScoreKind::ThirteenOrphans, "", 0, 0), true, ScoreUnit::Fan).c_str(), "Limit: Thirteen orphans");
        EXPECT_STREQ(ScoreLineText(En(), mixed, false).c_str(), "One suit, no honours: x128") << "the unit of the classic is points";
    }

    TEST(ScoreTextTest, TheSummaryOfAFanHandSaysFanAndThePointsTheTableGives) {
        EXPECT_STREQ(FanTable(En(), 5, 24).summary.c_str(), "Winning tile 5 Dots: 5 fan = 24 points");
        EXPECT_STREQ(FanTable(Ru(), 5, 24).summary.c_str(), "Выигрышная кость Круги 5: 5 фан = 24 очк.");
        EXPECT_STREQ(FanTable(En(), 13, 384).summary.c_str(), "Winning tile 5 Dots: 13 fan = 384 points") << "the cap itself is no cut";
    }

    TEST(ScoreTextTest, AFanHandBeyondTheTablesCapSaysWhatItIsCountedAs) {
        EXPECT_STREQ(FanTable(En(), 17, 384).summary.c_str(), "Winning tile 5 Dots: 17 fan, counted as 13 (the limit) = 384 points");
        EXPECT_STREQ(FanTable(Ru(), 17, 384).summary.c_str(), "Выигрышная кость Круги 5: 17 фан, считается как 13 (лимит) = 384 очк.");
    }

    TEST(ScoreTextTest, ALimitHandOfAFanTableSaysTheFanItsScoreIsWorth) {
        EXPECT_STREQ(FanTable(En(), 0, 128, ScoreKind::ThirteenOrphans).summary.c_str(), "Winning tile 5 Dots: limit hand, 10 fan = 128 points");
        EXPECT_STREQ(FanTable(Ru(), 0, 128, ScoreKind::ThirteenOrphans).summary.c_str(), "Выигрышная кость Круги 5: лимитная рука, 10 фан = 128 очк.");
        // 129 lies between 10 fan (128) and 11 (192): the least fan that reaches it
        EXPECT_STREQ(FanTable(En(), 0, 129, ScoreKind::ThirteenOrphans).summary.c_str(), "Winning tile 5 Dots: limit hand, 11 fan = 129 points");
    }

    TEST(ScoreTextTest, TheHandColumnOfAFanTableHoldsTheWinnersPointsOnly) {
        const ScoreTable table = FanTable(En(), 5, 24);
        EXPECT_EQ(table.rows[kSeat2].hand, "24");
        for (const Seat seat : {kSeat0, kSeat1, kSeat3}) {
            EXPECT_EQ(table.rows[seat].hand, "-") << seat;
        }
        ASSERT_EQ(table.lines.size(), 1u);
        EXPECT_STREQ(table.lines[0].c_str(), "One suit, no honours: 5 fan");
    }

    TEST(ScoreTextTest, TheClassicsEndScreenIsTheSameWhenTheSettingsAreGiven) {
        const HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0), MakeLine(ScoreKind::OneSuitNoHonours, "", 0, 3)});
        const HandResult result{ResultKind::Win, kSeat2, T("5p")};
        const ScoreTable plain = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers);
        const ScoreTable given = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers, nullptr, MahjongSettings{});
        EXPECT_EQ(plain.summary, given.summary);
        EXPECT_EQ(plain.lines, given.lines);
        EXPECT_EQ(Cells(plain.rows[kSeat0]), Cells(given.rows[kSeat0]));
        EXPECT_EQ(plain.rows[kSeat0].hand, "0") << "a loser's number is shown where the points of a hand are the classic's";
    }

    TEST(ScoreTextTest, AWinnerWithMoreLinesThanThePlateHoldsGetsASummaryInTheLastOne) {
        constexpr int kExtraLines = 4;
        Vector<ScoreLine> lines;
        for (int i = 0; i < kMaxScoreLines + kExtraLines; ++i) {
            lines.push_back(MakeLine(ScoreKind::Bonus, "F1", 4, 0));
        }
        const HandSettlement settlement = MadeUpWin(lines);

        const ScoreTable table = FormatScoreTable(En(), settlement, HandResult{ResultKind::Win, kSeat2, T("5p")}, TotalsAfter(settlement), kAllComputers);

        ASSERT_EQ(table.lines.size(), static_cast<size_t>(kMaxScoreLines));
        EXPECT_STREQ(table.lines[kMaxScoreLines - 2].c_str(), "Bonus tile (Flower 1): 4");
        const int summed = kExtraLines + 1;  // the summary takes a line of the plate, so it also stands for the one it displaced
        const String summary = Format("+{} more", summed);
        EXPECT_STREQ(table.lines[kMaxScoreLines - 1].c_str(), summary.c_str()) << kMaxScoreLines + kExtraLines << " lines: " << kMaxScoreLines - 1 << " shown, " << summed << " summed up";

        lines.resize(kMaxScoreLines);
        const ScoreTable exact = FormatScoreTable(En(), MadeUpWin(lines), HandResult{ResultKind::Win, kSeat2, T("5p")}, TotalsAfter(settlement), kAllComputers);
        ASSERT_EQ(exact.lines.size(), static_cast<size_t>(kMaxScoreLines)) << "as many lines as the plate holds are all shown";
        EXPECT_STREQ(exact.lines.back().c_str(), "Bonus tile (Flower 1): 4");
    }

    TEST(ScoreTextTest, ALargeNumberOfDoublesStopsTheMultiplierAtTwoToTheFortieth) {
        const auto only = [](int doubles) { return MakeLine(ScoreKind::OnlyPungs, "", 0, doubles); };

        // kMostDoubles is 40: 2^40 = int64_t{1} << 40 = 1099511627776, 2^39 = 549755813888
        EXPECT_STREQ(ScoreLineText(En(), only(100), false).c_str(), "Only pungs: x1099511627776") << "100 doubles are cut to 40";
        EXPECT_STREQ(ScoreLineText(En(), only(41), false).c_str(), "Only pungs: x1099511627776") << "one past the clamp";
        EXPECT_STREQ(ScoreLineText(En(), only(40), false).c_str(), "Only pungs: x1099511627776") << "the clamp is reached, not passed";
        EXPECT_STREQ(ScoreLineText(En(), only(39), false).c_str(), "Only pungs: x549755813888") << "one below the clamp: half of it";
        EXPECT_STREQ(ScoreLineText(Ru(), only(100), false).c_str(), "Только пуны: x1099511627776");
        EXPECT_STREQ(ScoreLineText(Ru(), only(39), false).c_str(), "Только пуны: x549755813888");

        // A line with no doubles shows its points, with a negative count too (never a shift by a negative number)
        EXPECT_STREQ(ScoreLineText(En(), only(0), false).c_str(), "Only pungs: 0");
        EXPECT_STREQ(ScoreLineText(En(), only(-3), false).c_str(), "Only pungs: 0");
    }

    TEST(ScoreTextTest, TheWorkedSelfDrawFormatsToTheExpectedRowsInRussian) {
        const HandModel model = PlayToSelfDrawWin();
        ASSERT_TRUE(model.Result().has_value());
        const HandSettlement settlement = SettleHand(model);

        const ScoreTable table = FormatScoreTable(Ru(), settlement, *model.Result(), TotalsAfter(settlement), kDefaultSeatSetup);

        EXPECT_STREQ(table.headline.c_str(), "Место 2 (Юг) побеждает, взяв кость из стены");
        EXPECT_STREQ(table.summary.c_str(), "Выигрышная кость Круги 4: 36 очк. x 8 = 288, счёт 290");
        EXPECT_EQ(Cells(table.rows[kSeat0]), "Место 1 Вы|В|0|-600|1400");
        EXPECT_EQ(Cells(table.rows[kSeat1]), "Место 2|Ю|290|+1160|3160");
        EXPECT_EQ(Cells(table.rows[kSeat2]), "Место 3|З|10|-260|1740");
        EXPECT_EQ(Cells(table.rows[kSeat3]), "Место 4|С|0|-300|1700");
        const char* const columns[] = {"Место", "Ветер", "Рука", "Разница", "Итого"};
        for (size_t column = 0; column < std::size(columns); ++column) {
            EXPECT_STREQ(table.columns[column].c_str(), columns[column]);
        }
        const char* const expected[] = {"Победа: 20",
                                        "Кость из стены: 2",
                                        "Пун (Бамбук 6): 4",
                                        "Пун (Красный дракон): 8",
                                        "Пара (Ветер: Юг): 2",
                                        "Драконы (Красный дракон): x2",
                                        "Полностью закрытая: x2",
                                        "Заявка с первого хода: x2"};
        ASSERT_EQ(table.lines.size(), std::size(expected));
        for (size_t i = 0; i < table.lines.size(); ++i) {
            EXPECT_STREQ(table.lines[i].c_str(), expected[i]) << "line " << i;
        }
    }

    TEST(ScoreTextTest, EverySentenceOfTheHandScreenIsBuiltInEveryLanguage) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            const bool russian = language.ToStringView() == "ru";
            HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0), MakeLine(ScoreKind::OnlyPungs, "", 0, 1)});
            settlement.breakdowns[kSeat2].points = 20;
            settlement.breakdowns[kSeat2].doubles = 1;
            settlement.breakdowns[kSeat2].raw = 40;
            HandResult result;
            result.kind = ResultKind::Win;
            result.winner = kSeat2;
            result.winningTile = T("5p");
            const String winner = SeatName(strings, kSeat2, Wind::West);
            const String from = SeatName(strings, kSeat3, Wind::North);

            Set<String> headlines;
            for (const WinSource source : {WinSource::SelfDraw, WinSource::Discard, WinSource::RobbedKong}) {
                for (const Seat origin : {kSeat3, kNoSeat}) {
                    result.source = source;
                    result.from = origin;
                    const String headline = FormatScoreTable(strings, settlement, result, TotalsAfter(settlement), kAllComputers).headline;
                    EXPECT_NE(headline.find(winner), String::npos) << headline;
                    EXPECT_EQ(headline.find("handover."), String::npos) << "a key stands in for a missing text: " << headline;
                    EXPECT_EQ(headline.find('{'), String::npos) << "a placeholder was left: " << headline;
                    EXPECT_EQ(headline.find(from) != String::npos, source != WinSource::SelfDraw && origin == kSeat3) << headline;
                    headlines.insert(headline);
                }
            }
            EXPECT_EQ(headlines.size(), 5u) << "self-draw, discard (known / unknown), robbed kong (known / unknown)";

            const ScoreTable won = FormatScoreTable(strings, settlement, result, TotalsAfter(settlement), kAllComputers);
            EXPECT_EQ(won.summary.find("handover."), String::npos);
            EXPECT_EQ(won.summary.find('{'), String::npos);
            EXPECT_NE(won.summary.find("2"), String::npos);
            for (const String& caption : won.columns) {
                EXPECT_FALSE(caption.empty());
                EXPECT_EQ(caption.find("handover."), String::npos) << "a key stands in for a missing text: " << caption;
            }
            for (const ScoreRow& row : won.rows) {
                EXPECT_EQ(Cells(row).find("handover."), String::npos) << Cells(row);
                EXPECT_EQ(Cells(row).find('{'), String::npos) << Cells(row);
            }
            EXPECT_STREQ(won.rows[kSeat2].change.c_str(), "+300") << "the sign stays in the cell";
            EXPECT_STREQ(won.rows[kSeat0].change.c_str(), "-100");
            EXPECT_EQ(won.winner, kSeat2);

            HandSettlement drawn;
            drawn.kind = ResultKind::Drawn;
            const ScoreTable none = FormatScoreTable(strings, drawn, HandResult{}, SeatScores{2000, 2000, 2000, 2000}, kAllComputers);
            EXPECT_STREQ(none.headline.c_str(), russian ? "Ничья" : "Drawn hand");
            EXPECT_STREQ(none.summary.c_str(), russian ? "Без выплат" : "No payments");
            EXPECT_TRUE(none.lines.empty());
            EXPECT_EQ(Cells(none.rows[kSeat1]), russian ? "Место 2|Ю|-|-|2000" : "Seat 2|S|-|-|2000");
        });
    }

    TEST(ScoreTextTest, TheWinningTilesAreTheMeldsThenTheConcealedTilesWithTheWinningTileLast) {
        const HandModel model = PlayToSelfDrawWin();
        ASSERT_TRUE(model.Result().has_value());
        const HandSettlement settlement = SettleHand(model);
        const PlayerHand& hand = model.GetHand(kSeat1);
        ASSERT_EQ(hand.concealed.size(), 14u);

        const ScoreTable table = FormatScoreTable(En(), settlement, *model.Result(), TotalsAfter(settlement), kDefaultSeatSetup, &hand);

        ASSERT_EQ(table.winningTiles.size(), 14u);
        EXPECT_EQ(table.winningTiles.back(), T("4p")) << "the winning tile is the last one";
        Vector<Tile> others;
        for (size_t i = 0; i + 1 < table.winningTiles.size(); ++i) {
            others.push_back(table.winningTiles[i]);
        }
        Vector<Tile> expected = hand.concealed;
        expected.erase(eastl::find(expected.begin(), expected.end(), T("4p")));
        EXPECT_EQ(others, expected) << "the other 13 keep the order of the hand";
    }

    TEST(ScoreTextTest, AKongHandShowsEveryTileOfEveryMeldAndStaysWithinTheMost) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("5p");
        PlayerHand hand;
        hand.melds = {OpenKong(T("1m")), ConcealedKong(T("Rd")), OpenChow(T("3s")), OpenKong(T("Ew"))};
        hand.concealed = {T("5p"), T("5p")};

        const ScoreTable table = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers, &hand);

        ASSERT_EQ(table.winningTiles.size(), static_cast<size_t>(kMaxWinningTiles - 1)) << "three tiles in a chow, four in a kong, two in the pair";
        const Vector<Tile> expected = {T("1m"), T("1m"), T("1m"), T("1m"), T("Rd"), T("Rd"), T("Rd"), T("Rd"), T("3s"), T("4s"), T("5s"), T("Ew"), T("Ew"), T("Ew"), T("Ew"), T("5p"), T("5p")};
        EXPECT_EQ(table.winningTiles, expected) << "a chow runs up from its first tile";

        hand.melds.push_back(OpenKong(T("9m")));  // not a hand a game can reach: never more than the most the plate holds
        EXPECT_EQ(FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers, &hand).winningTiles.size(), static_cast<size_t>(kMaxWinningTiles));
    }

    TEST(ScoreTextTest, TheWinningTilesOfASetShowItsRedFive) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("5p");
        PlayerHand hand;
        hand.melds = {OpenChow(T("3s"))};
        hand.melds.front().red = true;
        hand.concealed = {T("5p")};

        const ScoreTable table = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers, &hand);

        EXPECT_EQ(table.winningTiles, (Vector<Tile>{T("3s"), T("4s"), T("0s"), T("5p")}));
    }

    TEST(ScoreTextTest, WithoutTheHandTheWinningTileIsAlone) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("Gd");

        const ScoreTable table = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers);

        ASSERT_EQ(table.winningTiles.size(), 1u);
        EXPECT_EQ(table.winningTiles[0], T("Gd"));
        EXPECT_TRUE(FormatScoreTable(En(), settlement, HandResult{}, TotalsAfter(settlement), kAllComputers).winningTiles.empty()) << "no winning tile, no tiles";
    }

    TEST(ScoreTextTest, ATileTheDisplayHandDoesNotKnowIsLeftOut) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("5p");
        PlayerHand hand;
        hand.concealed = {T("2p"), Tile{}, T("5p"), T("9s")};

        const ScoreTable table = FormatScoreTable(En(), settlement, result, TotalsAfter(settlement), kAllComputers, &hand);

        const Vector<Tile> expected = {T("2p"), T("9s"), T("5p")};
        EXPECT_EQ(table.winningTiles, expected);
    }

    TEST(ScoreTextTest, TheCellsOfTheLongestNumbersCarryTheSignAndNoPlaceholder) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::Win, "", 20, 0)});
        settlement.scores = {0, 0, kLimit, 0};
        settlement.deltas = {-3 * kLimit * 2, kLimit * 2, kLimit * 6, -kLimit * 2};
        const SeatScores totals{-99999, 99999, 123456, 0};
        for (const UIStrings* strings : {&En(), &Ru()}) {
            const ScoreTable table = FormatScoreTable(*strings, settlement, HandResult{ResultKind::Win, kSeat2, T("5p")}, totals, kDefaultSeatSetup);
            EXPECT_STREQ(table.rows[kSeat0].total.c_str(), "-99999");
            EXPECT_STREQ(table.rows[kSeat2].total.c_str(), "123456");
            EXPECT_EQ(table.rows[kSeat1].change[0], '+');
            EXPECT_EQ(table.rows[kSeat0].change[0], '-');
            for (const ScoreRow& row : table.rows) {
                EXPECT_EQ(Cells(row).find('{'), String::npos) << Cells(row);
            }
        }
    }

    TEST(ScoreTextTest, TheOtherSummariesAndTheMoreLineInRussian) {
        HandSettlement settlement = MadeUpWin({MakeLine(ScoreKind::ThirteenOrphans, "", 0, 0)});
        settlement.breakdowns[kSeat2].limitHand = ScoreKind::ThirteenOrphans;
        settlement.breakdowns[kSeat2].score = kLimit;
        HandResult result;
        result.kind = ResultKind::Win;
        result.winner = kSeat2;
        result.winningTile = T("Rd");
        const ScoreTable limit = FormatScoreTable(Ru(), settlement, result, TotalsAfter(settlement), kAllComputers);
        ASSERT_EQ(limit.lines.size(), 1u);
        EXPECT_STREQ(limit.lines[0].c_str(), "Лимит: Тринадцать сирот");
        EXPECT_STREQ(limit.summary.c_str(), "Выигрышная кость Красный дракон: счёт 500");

        settlement.breakdowns[kSeat2].limitHand.reset();
        settlement.breakdowns[kSeat2].points = 20;
        settlement.breakdowns[kSeat2].score = 20;
        EXPECT_STREQ(FormatScoreTable(Ru(), settlement, result, TotalsAfter(settlement), kAllComputers).summary.c_str(), "Выигрышная кость Красный дракон: 20 очк., счёт 20");

        Vector<ScoreLine> lines;
        for (int i = 0; i < kMaxScoreLines + 4; ++i) {
            lines.push_back(MakeLine(ScoreKind::Bonus, "F1", 4, 0));
        }
        const ScoreTable many = FormatScoreTable(Ru(), MadeUpWin(lines), HandResult{ResultKind::Win, kSeat2, T("5p")}, TotalsAfter(settlement), kAllComputers);
        ASSERT_EQ(many.lines.size(), static_cast<size_t>(kMaxScoreLines));
        EXPECT_STREQ(many.lines.back().c_str(), "ещё +5");
    }

    // ----- the end of a match -----

    TEST(ScoreTextTest, TheStandingsListTheSeatsBestFirstAndTiedSeatsShareAPlaceInSeatOrder) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.deltas = {100, -100, 100, -100};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());

        const StandingsTable table = FormatStandings(En(), match, kAllComputers);

        EXPECT_STREQ(table.headline.c_str(), "Tied for first: Seat 1, Seat 3");
        EXPECT_EQ(Standing(table.rows[0]), "1|Seat 1|2100|first");
        EXPECT_EQ(Standing(table.rows[1]), "1|Seat 3|2100|first");
        EXPECT_EQ(Standing(table.rows[2]), "3|Seat 2|1900");
        EXPECT_EQ(Standing(table.rows[3]), "3|Seat 4|1900");
    }

    TEST(ScoreTextTest, ASingleWinnerOfTheMatchIsNamedAndYouIsMarkedForTheOnePerson) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.deltas = {-300, 0, 100, 200};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());

        const StandingsTable table = FormatStandings(En(), match, kDefaultSeatSetup);

        EXPECT_STREQ(table.headline.c_str(), "Seat 4 wins the match");
        EXPECT_EQ(Standing(table.rows[0]), "1|Seat 4|2200|first");
        EXPECT_EQ(Standing(table.rows[1]), "2|Seat 3|2100");
        EXPECT_EQ(Standing(table.rows[2]), "3|Seat 2|2000");
        EXPECT_EQ(Standing(table.rows[3]), "4|Seat 1 You|1700");
    }

    TEST(ScoreTextTest, TheStandingsAreWordedInEveryLanguage) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.deltas = {100, -100, 100, -100};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());

        const StandingsTable tied = FormatStandings(Ru(), match, kAllComputers);
        EXPECT_STREQ(tied.headline.c_str(), "Делят первое место: Место 1, Место 3");
        EXPECT_EQ(Standing(tied.rows[0]), "1|Место 1|2100|first");
        EXPECT_EQ(Standing(tied.rows[3]), "3|Место 4|1900");

        HandSettlement second;
        second.kind = ResultKind::Drawn;
        second.deltas = {-300, 0, 100, 200};
        Match other;
        ASSERT_TRUE(other.Start(MahjongSettings{}, 1).has_value());
        ASSERT_TRUE(other.ApplySettlement(second).has_value());
        const StandingsTable one = FormatStandings(Ru(), other, kDefaultSeatSetup);
        EXPECT_STREQ(one.headline.c_str(), "Место 4 выигрывает матч");
        EXPECT_EQ(Standing(one.rows[0]), "1|Место 4|2200|first");
        EXPECT_EQ(Standing(one.rows[3]), "4|Место 1 Вы|1700");
    }

    TEST(ScoreTextTest, TheHeadlineOfATieNamesTwoThreeAndFourSeatsInEveryLanguage) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        EXPECT_STREQ(FormatStandings(En(), match, kAllComputers).headline.c_str(), "Tied for first: Seat 1, Seat 2, Seat 3, Seat 4");
        EXPECT_STREQ(FormatStandings(Ru(), match, kAllComputers).headline.c_str(), "Делят первое место: Место 1, Место 2, Место 3, Место 4");

        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.deltas = {100, 100, 100, -300};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        EXPECT_STREQ(FormatStandings(En(), match, kDefaultSeatSetup).headline.c_str(), "Tied for first: Seat 1 You, Seat 2, Seat 3");
        EXPECT_STREQ(FormatStandings(Ru(), match, kDefaultSeatSetup).headline.c_str(), "Делят первое место: Место 1 Вы, Место 2, Место 3");

        settlement.deltas = {0, 0, -100, 100};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        EXPECT_STREQ(FormatStandings(En(), match, kAllComputers).headline.c_str(), "Tied for first: Seat 1, Seat 2");
        EXPECT_STREQ(FormatStandings(Ru(), match, kAllComputers).headline.c_str(), "Делят первое место: Место 1, Место 2");
    }

    TEST(ScoreTextTest, AllFourSeatsTiedShareTheFirstPlaceAndALoneLastSeatIsFourth) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 1).has_value());
        const StandingsTable level = FormatStandings(En(), match, kAllComputers);
        for (const StandingRow& row : level.rows) {
            EXPECT_EQ(row.place, 1);
            EXPECT_TRUE(row.first);
        }

        HandSettlement settlement;
        settlement.kind = ResultKind::Drawn;
        settlement.deltas = {300, 0, 0, -300};
        ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        const StandingsTable table = FormatStandings(En(), match, kAllComputers);
        EXPECT_EQ(Standing(table.rows[0]), "1|Seat 1|2300|first");
        EXPECT_EQ(Standing(table.rows[1]), "2|Seat 2|2000");
        EXPECT_EQ(Standing(table.rows[2]), "2|Seat 3|2000");
        EXPECT_EQ(Standing(table.rows[3]), "4|Seat 4|1700");
    }

    TEST(ScoreTextTest, TheCoachTallyNamesTheHandAndTheMatch) {
        EXPECT_STREQ(FormatCoachTally(En(), CoachTally{3, 5}, CoachTally{9, 12}).c_str(), "Moves like the computer's: 3 of 5 this hand, 9 of 12 in the match");
        EXPECT_STREQ(FormatCoachTally(Ru(), CoachTally{3, 5}, CoachTally{9, 12}).c_str(), "Ходы как у компьютера: 3 из 5 в раздаче, 9 из 12 в матче");
    }

    TEST(ScoreTextTest, TheCoachTallyOfAHandWithNoMoveSaysTheMatchOnly) {
        EXPECT_STREQ(FormatCoachTally(En(), CoachTally{}, CoachTally{9, 12}).c_str(), "Moves like the computer's: 9 of 12 in the match");
        EXPECT_STREQ(FormatCoachTally(Ru(), CoachTally{}, CoachTally{0, 4}).c_str(), "Ходы как у компьютера: 0 из 4 в матче");
    }

    TEST(ScoreTextTest, TheCoachTallyIsEmptyWhenTheMatchHasNoMove) {
        EXPECT_TRUE(FormatCoachTally(En(), CoachTally{}, CoachTally{}).empty());
        EXPECT_TRUE(FormatCoachTally(Ru(), CoachTally{}, CoachTally{}).empty());
        EXPECT_TRUE(FormatCoachTally(En(), CoachTally{1, 1}, CoachTally{}).empty()) << "the match tally is what decides";
    }

}  // namespace BECore::Mahjong::Tests
