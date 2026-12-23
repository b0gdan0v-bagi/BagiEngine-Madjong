#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/// The wall with dora indicators (`RuleSet::doraWall`): its shape, its fixed deck and the rules it does not play with.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr size_t kFullWall = 136;
        constexpr size_t kDealtTotal = static_cast<size_t>(kDealtTiles) * kSeatCount;

        MahjongSettings DoraSettings() {
            MahjongSettings settings;
            settings.rules.doraWall = true;
            return settings;
        }

        Vector<Tile> Tiles(const char* text) {
            return BECore::Tests::Require(ParseTiles(text));
        }

        /// Whether the deck of `deal` is refused with `what` as part of the first problem.
        void ExpectRefused(const FixedDeal& deal, WallShape shape, StringView what) {
            const std::expected<Wall, String> wall = TryBuildFixedWall(deal, false, shape);
            ASSERT_FALSE(wall.has_value()) << ToStd(String(what));
            EXPECT_NE(wall.error().find(String(what)), String::npos) << wall.error().c_str();
        }

    }  // namespace

    TEST(RiichiWallTest, FourReplacementsAndTenIndicatorsLeaveSeventyLiveTilesAfterTheDeal) {
        const Pair<MahjongSettings, WallShape> shapes[] = {{MahjongSettings{}, WallShape{2, 14}}, {DoraSettings(), WallShape{4, 10}}};
        for (const auto& [settings, shape] : shapes) {
            MahjongRng rng(7);
            Wall wall = MakeWall(rng, settings, 0);
            EXPECT_EQ(wall.LooseCount(), shape.reserve);
            EXPECT_EQ(wall.DeadWallSize(), shape.dead);
            EXPECT_EQ(wall.LiveCount(), kFullWall - shape.reserve - shape.dead);
            DealHands(wall, 0, false);
            EXPECT_EQ(wall.LiveCount(), kFullWall - shape.reserve - shape.dead - kDealtTotal);
        }
    }

    TEST(RiichiWallTest, OneSeedGivesOneRingOrderUnderBothShapes) {
        MahjongRng classic(7);
        MahjongRng dora(7);
        EXPECT_EQ(WallTileIds(MakeWall(classic, MahjongSettings{}, 0)), WallTileIds(MakeWall(dora, DoraSettings(), 0)));
        EXPECT_EQ(classic.Below(kFullWall), dora.Below(kFullWall)) << "the shape draws nothing from the rng";
    }

    TEST(RiichiWallTest, EveryLooseDrawShortensTheLiveWallByOne) {
        MahjongRng rng(7);
        Wall wall = MakeWall(rng, DoraSettings(), 0);
        const Vector<Tile> replacements = wall.LooseTiles();
        const size_t live = wall.LiveCount();
        const Vector<Tile> dead = wall.DeadWall();
        for (size_t kong = 0; kong < replacements.size(); ++kong) {
            EXPECT_EQ(wall.DrawLoose(), replacements[kong]);
            EXPECT_EQ(wall.LiveCount(), live - kong - 1);
            EXPECT_EQ(wall.LooseCount(), replacements.size());
        }
        EXPECT_EQ(wall.DeadWall(), dead);
    }

    TEST(RiichiWallTest, AFixedDeckLaysTheNamedIndicatorsAndPadsTheRest) {
        FixedWallSpec spec = MakeSampleSpec();
        spec.loose = "4s 5s 6s 7s 8s";
        spec.dora = "9s 9s";
        spec.ura = "Wd";
        const Wall wall = MakeFixedWall(spec, false, 0, kDoraWallShape);
        EXPECT_EQ(TileIds(wall.LooseTiles()), TileIds("4s 5s 6s 7s"));
        ASSERT_EQ(wall.DeadWallSize(), kDoraWallShape.dead);
        const Vector<Tile>& dead = wall.DeadWall();
        EXPECT_EQ(dead[0], T("9s"));
        EXPECT_EQ(dead[1], T("9s"));
        EXPECT_EQ(dead[kMostDoraIndicators], T("Wd"));
        // The refill is the live tile just before the dead wall.
        EXPECT_EQ(wall.LiveTiles().back(), T("8s"));

        Wall dealt = wall;
        const Array<PlayerHand, kSeatCount> hands = DealHands(dealt, 0, false);
        Vector<int> every = EveryTileId(hands, dealt);
        EXPECT_EQ(every.size(), kFullWall);
        EXPECT_EQ(eastl::count(every.begin(), every.end(), static_cast<int>(T("9s").Id())), kCopiesPerTile);
    }

    TEST(RiichiWallTest, TheIndicatorsOfADealAreWrittenOnlyWhenNamed) {
        FixedWallSpec spec = MakeSampleSpec();
        const String plain = FixedDealText(MakeFixedDeal(spec));
        EXPECT_EQ(plain.find("\"dora\""), String::npos);
        EXPECT_EQ(plain.find("\"ura\""), String::npos);

        spec.dora = "9s Ew";
        spec.ura = "Wd";
        const FixedDeal deal = MakeFixedDeal(spec);
        const String text = FixedDealText(deal);
        const BECore::Tests::JsonDoc doc(StringView(text.c_str(), text.size()));
        ASSERT_TRUE(doc.IsParsed()) << text.c_str();
        EXPECT_EQ(BECore::Tests::Require(FixedDealFromJson(doc)), deal);
    }

    TEST(RiichiWallTest, IndicatorsAreRefusedUnderAWallWithoutThemAndPastTheFifth) {
        FixedDeal deal = MakeFixedDeal(MakeSampleSpec());
        deal.dora = Tiles("9s");
        ExpectRefused(deal, WallShape{}, "deal.dora: the wall of these rules has no indicators");
        EXPECT_TRUE(TryBuildFixedWall(deal, false, kDoraWallShape).has_value());

        deal.dora.clear();
        deal.ura = Tiles("9s 9s 9s 9s Ew Sw");
        ExpectRefused(deal, kDoraWallShape, "deal.ura: at most 5 indicators, has 6");
    }

    TEST(RiichiWallTest, ItNeverPlaysWithTheFlowers) {
        MahjongSettings settings = DoraSettings();
        EXPECT_TRUE(IsPlayable(settings));
        settings.flowers = true;
        EXPECT_FALSE(IsPlayable(settings));
        Match match;
        EXPECT_FALSE(match.Start(settings, 1).has_value());

        RuleSet rules = DoraSettings().rules;
        rules.flowers = true;
        EXPECT_FALSE(IsPlayable(rules));

        // Flowers turned on apart do not stay on under such a preset.
        settings = MahjongSettings{};
        settings.flowers = true;
        ApplyPreset(settings, RulePreset{.name = "dora"_intern, .rules = DoraSettings().rules});
        EXPECT_FALSE(settings.flowers);
        EXPECT_TRUE(IsPlayable(settings));
    }

}  // namespace BECore::Mahjong::Tests
