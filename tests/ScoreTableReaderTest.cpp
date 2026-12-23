#include <tests/ScoreTableTestSupport.h>

/// The `<table>` element of a rule preset: the shipped one, what a file may change over a base, what is refused and which tables are
/// the same.
namespace BECore::Mahjong::Tests {

    namespace {

        /// A whole table with `winner` as the rows of that group and no other row.
        String WholeTable(StringView winner) {
            return Format(
                R"(<table><winner>{}</winner><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/>)"
                R"(<totals raw="total.points" cap="total.limit" score="total.raw"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/></table>)",
                winner);
        }

        /// A table with no base that holds `elements` alone.
        String MissingFrom(StringView elements) {
            return Format("<table>{}</table>", elements);
        }

        Vector<ScoreKind> KindsOf(const Vector<ScoreLineRow>& rows) {
            Vector<ScoreKind> kinds;
            for (const ScoreLineRow& row : rows) {
                kinds.push_back(row.kind);
            }
            return kinds;
        }

        Vector<ScoreKind> KindsOf(const Vector<ScoreLimitRow>& rows) {
            Vector<ScoreKind> kinds;
            for (const ScoreLimitRow& row : rows) {
                kinds.push_back(row.kind);
            }
            return kinds;
        }

    }  // namespace

    TEST(ScoreTableReaderTest, TheShippedTableHasEveryKindOnceInLineAndPriorityOrder) {
        const ScoreRuleTable* table = ShippedClassicTable();
        ASSERT_NE(table, nullptr);
        using enum ScoreKind;
        const Vector<ScoreKind> lines[] = {
            {Win, WinTileFromWall, OnlyWinningTile},
            {Pung, Kong},
            {Pair},
            {Bonus},
            {DragonSet, OwnWindSet, RoundWindSet},
            {OneSuitWithHonours, OneSuitNoHonours},
            {OwnBonus, RoundBonus},
            {OnlyPungs, NoPoints, LittleFourWinds, LittleThreeDragons, TerminalsOrHonoursEverywhere, FullyConcealed, SeveralKongs},
            {LooseTile, LastTile, RobbedKong, ObviouslyLast, CallingFirstHand},
        };
        static_assert(std::size(lines) == kScoreGroupCount);
        const Vector<ScoreKind> limits = {SevenPairsHonours, SevenPairsOneSuit, ConcealedPungsOneSuit, HonoursOnly,    TerminalsOnly,    AllGreen, BigThreeDragons,
                                          BigFourWinds,      FourKongs,         ThirteenOrphans,       LastTileOneDot, LooseTileFiveDots};
        size_t rows = limits.size();
        for (const ScoreGroup group : EnumUtils<ScoreGroup>::Values()) {
            const Vector<ScoreKind>& expected = lines[static_cast<size_t>(group)];
            EXPECT_TRUE(KindsOf(table->Rows(group)) == expected) << Format("{}", group).c_str();
            rows += expected.size();
        }
        EXPECT_TRUE(KindsOf(table->limits) == limits);

        // With every list as written, one row per kind of the classic and no kind twice (the kinds after `LooseTileFiveDots` are the
        // rows of other presets)
        EXPECT_EQ(rows, static_cast<size_t>(LooseTileFiveDots) + 1);
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            if (kind > LooseTileFiveDots) {
                continue;
            }
            size_t found = static_cast<size_t>(eastl::count(limits.begin(), limits.end(), kind));
            for (const Vector<ScoreKind>& group : lines) {
                found += static_cast<size_t>(eastl::count(group.begin(), group.end(), kind));
            }
            EXPECT_EQ(found, 1u) << Format("{}", kind).c_str();
        }
    }

    TEST(ScoreTableReaderTest, ARowIsChangedAttributeByAttributeRemovedOrAdded) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        const ScoreRuleTable* table = TableOf(R"(<table>
            <winner>
                <line kind="WinTileFromWall" points="7"/>
                <line kind="OnlyWinningTile" off="true"/>
                <line kind="DragonSet" doubles="1"/>
                <line kind="OwnWindSet" doubles="2" before="WinTileFromWall"/>
            </winner>
            <limits><limit kind="Win" score="50" before="SevenPairsHonours"/><limit kind="FourKongs" off="true"/></limits>
            <totals cap="total.limit"/>
        </table>)",
                                              classic);
        ASSERT_NE(table, nullptr);

        using enum ScoreKind;
        const Vector<ScoreLineRow>& winner = table->Rows(ScoreGroup::Winner);
        ASSERT_TRUE(KindsOf(winner) == (Vector<ScoreKind>{Win, OwnWindSet, WinTileFromWall, DragonSet}));
        const ScoreLineRow& before = classic->Rows(ScoreGroup::Winner)[1];
        EXPECT_EQ(winner[2].points.text, String("7"));
        EXPECT_EQ(winner[2].when.text, before.when.text) << "an attribute the file does not name stays";
        EXPECT_EQ(winner[2].tile, before.tile);
        EXPECT_EQ(winner[3].tile, ScoreTileSource::None);
        EXPECT_TRUE(winner[3].when.text.empty());
        EXPECT_TRUE(winner[3].when.value.GetConst()) << "no `when`: always";
        EXPECT_EQ(winner[3].points.value.GetConst(), 0);
        EXPECT_EQ(table->Rows(ScoreGroup::Shape).size(), classic->Rows(ScoreGroup::Shape).size()) << "a group the file leaves out stays";

        ASSERT_EQ(table->limits.size(), classic->limits.size());
        EXPECT_EQ(table->limits.front().kind, Win);
        EXPECT_EQ(eastl::count_if(table->limits.begin(), table->limits.end(), [](const ScoreLimitRow& row) { return row.kind == FourKongs; }), 0);
        EXPECT_EQ(table->totals.cap.text, String("total.limit"));
        EXPECT_EQ(table->totals.raw.text, classic->totals.raw.text);
        EXPECT_EQ(table->totals.score.text, classic->totals.score.text);
    }

    TEST(ScoreTableReaderTest, AWrongTableIsRefusedNamingThePresetTheRowAndTheAttribute) {
        struct Case {
            String text;
            bool overClassic;
            const char* where;
            const char* what;
        };
        const Case cases[] = {
            {R"(<table size="1"/>)", true, "table.size", "unknown attribute"},
            {R"(<table><bonus/></table>)", true, "table.bonus", "unknown element"},
            {R"(<table><suits/><suits/></table>)", true, "table.suits", "written twice"},
            {R"(<table><totals/><totals/></table>)", true, "table.totals", "written twice"},
            {R"(<table><totals unit="percent"/></table>)", true, "table.totals.unit", "'percent' is none of 'points', 'fan' and 'han'"},
            {R"(<table><totals unit="Fan"/></table>)", true, "table.totals.unit", "none of"},
            {R"(<table><totals unit="fan" unit="points"/></table>)", true, "table.totals.unit", "written twice"},
            {R"(<table><winner points="1"/></table>)", true, "table.winner.points", "unknown attribute"},
            {R"(<table><limits size="1"/></table>)", true, "table.limits.size", "unknown attribute"},
            {R"(<table><winner><limit kind="Win"/></winner></table>)", true, "table.winner.limit", "unknown element"},
            {R"(<table><limits><line kind="Win"/></limits></table>)", true, "table.limits.line", "unknown element"},
            {R"(<table><winner><line points="1"/></winner></table>)", true, "table.winner.line", "kind: missing"},
            {R"(<table><winner><line kind="Wins"/></winner></table>)", true, "table.winner.line.kind", "unknown kind 'Wins'"},
            {R"(<table><winner><line kind="Win" score="1"/></winner></table>)", true, "table.winner.Win.score", "unknown attribute"},
            {R"(<table><limits><limit kind="FourKongs" points="1"/></limits></table>)", true, "table.limits.FourKongs.points", "unknown attribute"},
            {R"(<table><winner><line kind="Win" points="1" points="2"/></winner></table>)", true, "table.winner.Win.points", "written twice"},
            {R"(<table><winner><line kind="Win"><points/></line></winner></table>)", true, "table.winner.Win.points", "unknown element"},
            {R"(<table><winner><line kind="Win"/><line kind="Win"/></winner></table>)", true, "table.winner.Win", "kind is written twice"},
            {R"(<table><winner><line kind="Win" off="yes"/></winner></table>)", true, "table.winner.Win.off", "'yes'"},
            {R"(<table><winner><line kind="Pung" off="true"/></winner></table>)", true, "table.winner.Pung.off", "no such row"},
            {R"(<table><winner><line kind="Win" off="true" points="1"/></winner></table>)", true, "table.winner.Win.points", "takes nothing else"},
            {R"(<table><winner><line kind="Pung" before="Wins"/></winner></table>)", true, "table.winner.Pung.before", "unknown kind 'Wins'"},
            {R"(<table><winner><line kind="Pung" before="Kong"/></winner></table>)", true, "table.winner.Pung.before", "no row 'Kong'"},
            {R"(<table><winner><line kind="Win" before="WinTileFromWall"/></winner></table>)", true, "table.winner.Win.before", "has the row already"},
            {R"(<table><winner><line kind="Win" tile="flower"/></winner></table>)", true, "table.winner.Win.tile", "unknown tile source 'flower'"},
            {R"(<table><winner><line kind="Win" tile="set"/></winner></table>)", true, "table.winner.Win.tile", "no tile 'set'"},
            {R"(<table><setDoubles><line kind="DragonSet" tile="tile"/></setDoubles></table>)", true, "table.setDoubles.DragonSet.tile", "no tile 'tile'"},
            {R"(<table><suits><line kind="OneSuitNoHonours" tile="pair"/></suits></table>)", true, "table.suits.OneSuitNoHonours.tile", "no tile 'pair'"},
            {R"(<table><winner><line kind="Win" points="rules.points.wins"/></winner></table>)", true, "table.winner.Win.points: column 1", "wins"},
            {R"(<table><winner><line kind="Win" points="1 +"/></winner></table>)", true, "table.winner.Win.points", "column 4"},
            {R"(<table><winner><line kind="Win" points=""/></winner></table>)", true, "table.winner.Win.points", "column"},
            {R"(<table><winner><line kind="Win" when="1"/></winner></table>)", true, "table.winner.Win.when", "column"},
            {R"(<table><pair><line kind="Pair" points="lines.points"/></pair></table>)", true, "table.pair.Pair.points", "unknown level 'lines'"},
            {R"(<table><limits><limit kind="FourKongs" when="lines.points == 0"/></limits></table>)", true, "table.limits.FourKongs.when", "unknown level 'lines'"},
            {R"(<table><limits><limit kind="Win"/></limits></table>)", true, "table.limits.Win.score", "missing"},
            {R"(<table><totals points="1"/></table>)", true, "table.totals.points", "unknown attribute"},
            {R"(<table><totals><raw/></totals></table>)", true, "table.totals.raw", "unknown element"},
            {R"(<table><totals raw="total.limit + hand.suits"/></table>)", true, "table.totals.raw", "unknown level 'hand'"},
            {R"(<table><payment/><payment/></table>)", true, "table.payment", "written twice"},
            {R"(<table><payment score="1"/></table>)", true, "table.payment.score", "unknown attribute"},
            {R"(<table><payment amount="1" amount="2"/></table>)", true, "table.payment.amount", "written twice"},
            {R"(<table><payment><amount/></payment></table>)", true, "table.payment.amount", "unknown element"},
            {R"(<table><payment amount="1 +"/></table>)", true, "table.payment.amount", "column 4"},
            {R"(<table><payment amount="pay.selfDraw"/></table>)", true, "table.payment.amount", "column"},
            {R"(<table><payment amount="hand.suits"/></table>)", true, "table.payment.amount", "unknown level 'hand'"},
            {R"(<table><winner><line kind="Win" points="pay.payeeScore"/></winner></table>)", true, "table.winner.Win.points", "unknown level 'pay'"},
            {R"(<table><win/><win/></table>)", true, "table.win", "written twice"},
            {R"(<table><win minimum="1"/></table>)", true, "table.win.minimum", "unknown attribute"},
            {R"(<table><win may="true" may="true"/></table>)", true, "table.win.may", "written twice"},
            {R"(<table><win><may/></win></table>)", true, "table.win.may", "unknown element"},
            {R"(<table><win may="1"/></table>)", true, "table.win.may", "column"},
            {R"(<table><win may="hand.won"/></table>)", true, "table.win.may", "unknown level 'hand'"},
            {R"(<table><win may="claim.fromPrevious"/></table>)", true, "table.win.may", "unknown level 'claim'"},
            {R"(<table><win minimumAsked="scored.score > 0"/></table>)", true, "table.win.minimumAsked", "unknown level 'scored'"},
            {R"(<table><win minimumMet="call.callingDeclared"/></table>)", true, "table.win.minimumMet", "unknown level 'call'"},
            {R"(<table><claim/><claim/></table>)", true, "table.claim", "written twice"},
            {R"(<table><claim pung="true"/></table>)", true, "table.claim.pung", "unknown attribute"},
            {R"(<table><claim chow="true &amp;&amp;"/></table>)", true, "table.claim.chow", "column"},
            {R"(<table><claim robKong="call.callingDeclared"/></table>)", true, "table.claim.robKong", "unknown level 'call'"},
            {R"(<table/>)", false, "table.winner", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.suits", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><totals raw="1" cap="1" score="1"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.limits", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.totals", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" score="1"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.totals.cap", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.payment", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.payment.amount", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment amount="0"/><claim chow="true" robKong="true"/>)"),
             false, "table.win", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment amount="0"/><win may="true" minimumMet="true"/><claim chow="true" robKong="true"/>)"),
             false, "table.win.minimumAsked", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/>)"),
             false, "table.claim", "missing"},
            {MissingFrom(
                 R"(<winner/><setPoints/><pair/><bonusPoints/><setDoubles/><suits/><bonusDoubles/><shape/><circumstances/><limits/><totals raw="1" cap="1" score="1"/><payment amount="0"/><win may="true" minimumAsked="false" minimumMet="true"/><claim chow="true"/>)"),
             false, "table.claim.robKong", "missing"},
            {WholeTable(R"(<line kind="Win" off="true"/>)"), false, "table.winner.Win.off", "no such row"},
        };
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        for (const Case& wrong : cases) {
            const auto read = ReadTable(wrong.text, wrong.overClassic ? classic : nullptr);
            ASSERT_FALSE(read.has_value()) << wrong.text.c_str();
            for (const char* part : {"rules preset 'test': ", wrong.where, wrong.what}) {
                EXPECT_NE(read.error().find(part), String::npos) << "'" << part << "' in: " << read.error().c_str();
            }
        }
    }

    TEST(ScoreTableReaderTest, ThePaymentIsReplacedOverABaseAndIsPartOfATable) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        EXPECT_EQ(TableOf(R"(<table><payment/></table>)", classic), classic) << "a file that names no attribute changes nothing";
        const ScoreRuleTable* paid = TableOf(R"(<table><payment amount="pay.payeeScore"/></table>)", classic);
        ASSERT_NE(paid, nullptr);
        EXPECT_NE(paid, classic);
        EXPECT_NE(paid->digest, classic->digest);
        EXPECT_EQ(paid->payment.text, String("pay.payeeScore"));
        EXPECT_EQ(paid->totals.score.text, classic->totals.score.text);
    }

    TEST(ScoreTableReaderTest, TheUnitIsPointsUnlessTheTotalsSayFanAndItIsKeptOverABase) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        EXPECT_EQ(classic->unit, ScoreUnit::Points);
        const ScoreRuleTable* whole = TableOf(WholeTable(""));
        ASSERT_NE(whole, nullptr);
        EXPECT_EQ(whole->unit, ScoreUnit::Points) << "no base and no attribute: points";

        const ScoreRuleTable* fan = TableOf(R"(<table><totals unit="fan"/></table>)", classic);
        ASSERT_NE(fan, nullptr);
        EXPECT_EQ(fan->unit, ScoreUnit::Fan);
        EXPECT_NE(fan, classic);
        EXPECT_EQ(fan->totals.raw.text, classic->totals.raw.text) << "the unit alone changes nothing else";
        EXPECT_EQ(TableOf(R"(<table><totals unit="points"/></table>)", classic), classic) << "the unit that is the default is no change";

        // Over a table in fan: the unit stays unless the file says another
        EXPECT_EQ(TableOf(R"(<table><totals cap="total.limit"/></table>)", fan)->unit, ScoreUnit::Fan);
        EXPECT_EQ(TableOf(R"(<table><totals unit="points"/></table>)", fan), classic);

        const RuleSet overFan = [&] {
            const auto preset = ParseRulePreset(R"(<rules name="test" base="hong-kong"><table><payment amount="0"/></table></rules>)", ShippedRulePresets());
            EXPECT_TRUE(preset.has_value());
            return preset ? preset->rules : RuleSet{};
        }();
        EXPECT_EQ(ScoreUnitOf(overFan), ScoreUnit::Fan);
        EXPECT_EQ(ScoreUnitOf(ClassicWithTable(R"(<payment amount="0"/>)")), ScoreUnit::Points);
        EXPECT_EQ(ScoreUnitOf(RuleSet{}), ScoreUnit::Points);
    }

    TEST(ScoreTableReaderTest, TablesThatDifferInTheUnitOnlyAreTwoTablesAndAPointsTableKeepsItsDigest) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        EXPECT_EQ(classic->digest, kClassicScoreTableDigest);
        const ScoreRuleTable* fan = TableOf(R"(<table><totals unit="fan"/></table>)", classic);
        ASSERT_NE(fan, nullptr);
        EXPECT_NE(fan->canonicalText, classic->canonicalText);
        EXPECT_NE(fan->digest, classic->digest);
        EXPECT_NE(fan->canonicalText.find("\nunit fan\n"), String::npos) << "the unit is a line of its own";
        EXPECT_EQ(classic->canonicalText.find("unit"), String::npos) << "a table in points writes the text it wrote before the unit";
        EXPECT_EQ(TableOf(R"(<table><totals unit="fan"/></table>)", classic), fan) << "the same table in fan is the same object";
    }

    TEST(ScoreTableReaderTest, AConditionIsReplacedAloneOverABaseAndIsPartOfATable) {
        const ScoreRuleTable* classic = ShippedClassicTable();
        ASSERT_NE(classic, nullptr);
        EXPECT_EQ(TableOf(R"(<table><win/><claim/></table>)", classic), classic) << "a file that names no attribute changes nothing";
        const ScoreRuleTable* won = TableOf(R"(<table><win may="true"/></table>)", classic);
        const ScoreRuleTable* claimed = TableOf(R"(<table><claim chow="true"/></table>)", classic);
        ASSERT_TRUE(won != nullptr && claimed != nullptr);
        EXPECT_NE(won, classic);
        EXPECT_NE(claimed, classic);
        EXPECT_NE(won, claimed);
        EXPECT_EQ(won->win.may.text, String("true"));
        EXPECT_EQ(won->win.minimumMet.text, classic->win.minimumMet.text);
        EXPECT_EQ(claimed->claim.chow.text, String("true"));
        EXPECT_EQ(claimed->claim.robKong.text, classic->claim.robKong.text);
    }

    TEST(ScoreTableReaderTest, TheLayoutOfAFileIsNoPartOfATable) {
        const ScoreRuleTable* plain = TableOf(WholeTable(R"(<line kind="Win" tile="winning" when="hand.won &amp;&amp; hand.loose" points="rules.points.win + 1"/>)"));
        const ScoreRuleTable* laidOut = TableOf(R"xml(<table>
            <!-- the same table -->
            <payment amount=" ( 0 ) " />
            <claim robKong="(true)" chow="true" />
            <win minimumMet="true" may=" true " minimumAsked="false" />
            <totals score="total.raw"   cap="(total.limit)" raw="total.points" />
            <limits></limits>
            <circumstances/><shape/><bonusDoubles/><suits/><setDoubles/><bonusPoints/><pair/><setPoints/>
            <winner>
                <!-- the only row -->
                <line points="  (rules.points.win+1)" when="((hand.won) &amp;&amp;
                    hand.loose)" tile="winning" kind="Win" />
            </winner>
        </table>)xml");
        ASSERT_NE(plain, nullptr);
        EXPECT_EQ(laidOut, plain) << "equal canonical texts are one table";
    }

    TEST(ScoreTableReaderTest, AChangedFormulaRowOrderOrTileIsAnotherTable) {
        const StringView win = R"(<line kind="Win" tile="winning" points="1"/>)";
        const StringView pung = R"(<line kind="Pung" points="2"/>)";
        const String texts[] = {
            WholeTable(Format("{}{}", win, pung)),
            WholeTable(Format("{}{}", pung, win)),
            WholeTable(Format(R"({}<line kind="Pung" points="3"/>)", win)),
            WholeTable(Format(R"({}<line kind="Pung" doubles="2"/>)", win)),
            WholeTable(Format(R"({}<line kind="Pung" points="2" when="true"/>)", win)),
            WholeTable(Format(R"(<line kind="Win" points="1"/>{})", pung)),
            // A text of a formula that looks like the parts of the canonical text is still one formula
            WholeTable(Format(R"({}<line kind="Pung" points="2" when="hand.seatWindTile == 'points 2'"/>)", win)),
        };
        Vector<const ScoreRuleTable*> tables;
        for (const String& text : texts) {
            const ScoreRuleTable* table = TableOf(text);
            ASSERT_NE(table, nullptr);
            for (const ScoreRuleTable* other : tables) {
                EXPECT_NE(table, other) << text.c_str();
                EXPECT_NE(table->canonicalText, other->canonicalText) << text.c_str();
                EXPECT_NE(table->digest, other->digest) << text.c_str();
            }
            tables.push_back(table);
        }
        EXPECT_EQ(TableOf(texts[0]), tables[0]) << "the same text is the same table";
    }

}  // namespace BECore::Mahjong::Tests
