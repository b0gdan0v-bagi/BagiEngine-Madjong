#include <BECore/UI/UIImageComponent.h>
#include <Mahjong/Table/TileAtlas.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The dora indicators on the score table: which are shown after a won and a drawn hand, and where in the two shapes of the plate.
namespace BECore::Mahjong::Tests {

    class MahjongEndScreenIndicatorsTest : public MahjongTableTestBase {
    protected:
        /// East and West wait on the 5p, each with a pung of dragons; East draws first and discards the 1p, declaring or not, and South
        /// discards the 5p.
        static HandModel FivePinWindow(const MahjongSettings& settings, bool eastDeclares) {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "5p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p";
            if (settings.rules.doraWall) {
                spec.dora = "7p";
                spec.ura = "3m";
            }
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            EXPECT_TRUE(model.Discard(kSeat0, T("1p"), eastDeclares).has_value());
            PassAll(model);
            EXPECT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
            return model;
        }

        static MahjongSettings Riichi() {
            MahjongSettings settings = RiichiSettings();
            // The walls of these positions name four plain fives.
            settings.rules.redFives = false;
            return settings;
        }

        static void PassAll(HandModel& model) {
            while (model.GetPhase() == Phase::Claim || model.GetPhase() == Phase::RobKong) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// Every seat discards what it drew until the wall is gone.
        static HandModel Drawn(const MahjongSettings& settings) {
            HandModel model = FivePinWindow(settings, false);
            PassAll(model);
            while (model.GetPhase() == Phase::Discard) {
                const Seat seat = model.CurrentSeat();
                EXPECT_TRUE(model.Discard(seat, model.DrawnTile(seat)).has_value());
                PassAll(model);
            }
            return model;
        }

        void Show(const MahjongSettings& settings, const HandModel& model) {
            _game->SetSettings(settings);
            ASSERT_EQ(model.GetPhase(), Phase::Finished);
            ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, model));
            ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
            Draw();
            ASSERT_TRUE(CanvasShown("HandOver"));
        }

        /// Expects the tiles `prefix`0.. of the plate to be `tiles` and no more of them on screen.
        void ExpectRow(const char* prefix, const Vector<const char*>& tiles) const {
            for (int i = 0; i < static_cast<int>(kMostDoraIndicators); ++i) {
                const String name = Format("{}{}", prefix, i);
                const bool has = i < static_cast<int>(tiles.size());
                EXPECT_EQ(OnScreen("HandOver", name.c_str()), has) << name.c_str();
                if (has) {
                    const UIElement* element = Element("HandOver", name.c_str());
                    const UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
                    ASSERT_NE(image, nullptr) << name.c_str();
                    EXPECT_EQ(image->sprite.ToStringView(), SpriteName(T(tiles[static_cast<size_t>(i)]))) << name.c_str();
                }
            }
        }
    };

    TEST_F(MahjongEndScreenIndicatorsTest, ADeclaredWinShowsTheDoraAndTheUraInTheRowOfTheWinningTiles) {
        HandModel model = FivePinWindow(Riichi(), true);
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        PassAll(model);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        ExpectRow("Dora", {"7p"});
        ExpectRow("Ura", {"3m"});
        EXPECT_TRUE(OnScreen("HandOver", "DoraWord"));
        EXPECT_TRUE(OnScreen("HandOver", "UraWord"));
        EXPECT_FALSE(OnScreen("HandOver", "DoraCard")) << "the landscape plate has no card";
    }

    TEST_F(MahjongEndScreenIndicatorsTest, AWinWithoutADeclarationShowsTheDoraAlone) {
        HandModel model = FivePinWindow(Riichi(), false);
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        PassAll(model);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        ExpectRow("Dora", {"7p"});
        ExpectRow("Ura", {});
        EXPECT_FALSE(OnScreen("HandOver", "UraWord"));
    }

    TEST_F(MahjongEndScreenIndicatorsTest, ADrawnHandShowsTheDoraAlone) {
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), Drawn(Riichi())));
        EXPECT_TRUE(OnScreen("HandOver", "WinTiles")) << "the row is up for the indicators";
        EXPECT_FALSE(OnScreen("HandOver", "WinTile0"));
        ExpectRow("Dora", {"7p"});
        ExpectRow("Ura", {});
        EXPECT_FALSE(OnScreen("HandOver", "UraWord"));
    }

    TEST_F(MahjongEndScreenIndicatorsTest, UnderRulesWithoutADoraWallThePlateHoldsNoIndicator) {
        HandModel model = FivePinWindow(MahjongSettings{}, true);  // the classic lets only a declared hand win
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        PassAll(model);
        ASSERT_NO_FATAL_FAILURE(Show(MahjongSettings{}, model));
        for (const char* name : {"DoraLead", "DoraWord", "Dora0", "UraWord", "Ura0", "DoraCard"}) {
            EXPECT_FALSE(OnScreen("HandOver", name)) << name;
        }
    }

    TEST_F(MahjongEndScreenIndicatorsTest, ThePortraitPlateHoldsThemInTheCardAboveIt) {
        HandModel model = FivePinWindow(Riichi(), true);
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        PassAll(model);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        auto canvas = Canvas("HandOver");
        ASSERT_TRUE(canvas);
        size_t portraits = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            if (ShapeOf(window) != TableShape::Portrait) {
                return;
            }
            LayOutInWindow(*canvas, window);
            ExpectRow("Dora", {});
            ExpectRow("CardDora", {"7p"});
            ExpectRow("CardUra", {"3m"});
            EXPECT_TRUE(OnScreen("HandOver", "CardDoraWord")) << window.label.c_str();
            EXPECT_TRUE(OnScreen("HandOver", "CardUraWord")) << window.label.c_str();
            ++portraits;
        });
        EXPECT_GT(portraits, 0u);
    }

    TEST_F(MahjongEndScreenIndicatorsTest, TheUraFollowsTheShownWinnerOfSeveral) {
        HandModel model = FivePinWindow(Riichi(), true);
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        PassAll(model);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        const bool firstIsEast = model.Result()->winner == kSeat0;
        ExpectRow("Ura", firstIsEast ? Vector<const char*>{"3m"} : Vector<const char*>{});
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        Draw();
        ExpectRow("Dora", {"7p"});
        ExpectRow("Ura", firstIsEast ? Vector<const char*>{} : Vector<const char*>{"3m"});
    }

}  // namespace BECore::Mahjong::Tests
