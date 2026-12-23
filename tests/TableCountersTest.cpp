#include <BECore/UI/UITextComponent.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The riichi sticks on the ring, the words of the honba and the stakes, and the word that the person at the table is in furiten.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Waits on the 1m and the 4m.
        constexpr const char* kTwoSided = "2m 3m 4p 5p 6p 7p 8p 9p 2s 3s 4s 9s 9s";
        /// Waits on nothing and claims none of the 1m, the 4m and the dragons.
        constexpr const char* kNoWait = "5m 8m 9m 1p 3p 1s 5s 7s Ew Sw Ww Nw Gd";

        MahjongSettings Riichi() {
            MahjongSettings settings = RiichiSettings();
            // The walls of these positions name four plain fives.
            settings.rules.redFives = false;
            return settings;
        }

        /// East holds `east`, South `south`, and `live` is drawn in order.
        FixedWallSpec Spec(const char* east, const char* south, const char* live) {
            FixedWallSpec spec;
            spec.hands[0] = east;
            spec.hands[1] = south;
            spec.hands[2] = kNoWait;
            spec.hands[3] = kNoWait;
            spec.live = live;
            return spec;
        }

        HandModel Begin(const MahjongSettings& settings, const FixedWallSpec& spec, int honba = 0, int stakes = 0) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East, {}, honba, stakes).has_value());
            return model;
        }

        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
        }

    }  // namespace

    TEST(TableCountersTest, ADeclaredSeatHasAStickUnderAStakeAndNoneUnderTheClassic) {
        HandModel riichi = Begin(Riichi(), Spec(kTwoSided, kNoWait, "Rd"));
        Discard(riichi, "Rd", true);
        EXPECT_TRUE(HasRiichiStick(riichi, kSeat0));
        EXPECT_FALSE(HasRiichiStick(riichi, kSeat1));

        HandModel classic = Begin(MahjongSettings{}, Spec(kTwoSided, kNoWait, "Rd"));
        Discard(classic, "Rd", true);
        ASSERT_TRUE(classic.GetHand(kSeat0).callingDeclared);
        EXPECT_FALSE(HasRiichiStick(classic, kSeat0));
    }

    TEST(TableCountersTest, ADeclarationThatIsWonOnHasNoStick) {
        HandModel model = Begin(Riichi(), Spec(kTwoSided, kTwoSided, "4m"));
        Discard(model, "4m", true);
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        EXPECT_TRUE(HasRiichiStick(model, kSeat0)) << "the window on the declaring discard is still open";
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        EXPECT_FALSE(HasRiichiStick(model, kSeat0));
    }

    TEST(TableCountersTest, TheStickLiesOnTheRingOnTheSideOfItsSeat) {
        const TableLayout layout = MakeTableLayout(TableInput{});
        const Rect& panel = layout.zones.centerPanel;
        const Rect& wall = layout.zones.wall;
        for (int position = 0; position < kSeatCount; ++position) {
            const Rect stick = PanelRiichiStick(panel, wall, position, kRiichiStickLength, kRiichiStickThickness);
            EXPECT_TRUE(Holds(wall, stick, kLayoutTolerance)) << position;
            EXPECT_FALSE(Overlaps(panel, stick, kLayoutTolerance)) << position;
        }
        EXPECT_GT(PanelRiichiStick(panel, wall, 0, kRiichiStickLength, kRiichiStickThickness).y, panel.y + panel.h - kLayoutTolerance);
        EXPECT_GT(PanelRiichiStick(panel, wall, 1, kRiichiStickLength, kRiichiStickThickness).x, panel.x + panel.w - kLayoutTolerance);
        EXPECT_LT(PanelRiichiStick(panel, wall, 2, kRiichiStickLength, kRiichiStickThickness).y, panel.y);
        EXPECT_LT(PanelRiichiStick(panel, wall, 3, kRiichiStickLength, kRiichiStickThickness).x, panel.x);
    }

    class TableCountersSceneTest : public MahjongTableTestBase {
    protected:
        void Show(const MahjongSettings& settings, const HandModel& model, const SeatSetup& seats = kDefaultSeatSetup) {
            _game->SetSettings(settings);
            ASSERT_NO_FATAL_FAILURE(StartWith(seats, model));
        }

        bool SaysFuriten() const {
            return OnScreen("Hud", "Furiten");
        }
    };

    TEST_F(TableCountersSceneTest, TheTableDrawsAStickForEveryDeclaredSeat) {
        HandModel model = Begin(Riichi(), Spec(kTwoSided, kTwoSided, "Rd Gd"));
        Discard(model, "Rd", true);
        Discard(model, "Gd", true);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        const Vector<MarkDraw> sticks = MarksOf(_renderer->calls, kRiichiStick);
        ASSERT_EQ(sticks.size(), 2u);
        EXPECT_EQ(MarksOf(_renderer->calls, kRiichiStickDot).size(), 2u);
        // The viewer's lies along the bottom of the ring, the right seat's down its side: each on its place and over the stacks there
        int under = 0;
        const TableLayout& layout = _table->GetLayout();
        const float unit = LayoutScale(layout.viewWidth, layout.viewHeight);
        for (int position = 0; position < 2; ++position) {
            SCOPED_TRACE(position);
            const Rect place = PanelRiichiStick(layout.zones.centerPanel, layout.zones.wall, position, kRiichiStickLength * unit, kRiichiStickThickness * unit);
            EXPECT_TRUE(SameRect(sticks[position].rect, place, kSlotTolerance));
            for (const TileSlot& slot : layout.slots) {
                const bool across = slot.rect.x < place.x + place.w && place.x < slot.rect.x + slot.rect.w && slot.rect.y < place.y + place.h && place.y < slot.rect.y + slot.rect.h;
                if (slot.role != SlotRole::WallStack || !across) {
                    continue;
                }
                ++under;
                const size_t stack = TileCallAt(slot.rect);
                ASSERT_LT(stack, _renderer->calls.size()) << slot.index;
                EXPECT_GT(sticks[position].call, stack) << slot.index;
            }
        }
        EXPECT_GT(under, 0) << "no stack under either stick, so the order was not looked at";
    }

    TEST_F(TableCountersSceneTest, TheClassicTableHasNoStickNoCountersAndNoFuriten) {
        HandModel model = Begin(MahjongSettings{}, Spec(kTwoSided, kNoWait, "1m"));
        Discard(model, "1m", true);
        ASSERT_NO_FATAL_FAILURE(Show(MahjongSettings{}, model));
        EXPECT_TRUE(MarksOf(_renderer->calls, kRiichiStick).empty());
        EXPECT_FALSE(OnScreen("Hud", "Counters"));
        EXPECT_FALSE(SaysFuriten());
    }

    TEST_F(TableCountersSceneTest, TheCountersSayTheHonbaAndTheStakesOfEarlierHands) {
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), Begin(Riichi(), Spec(kTwoSided, kNoWait, "Rd"))));
        EXPECT_FALSE(OnScreen("Hud", "Counters")) << "nothing is left over in the first hand";

        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), Begin(Riichi(), Spec(kTwoSided, kNoWait, "Rd"), 1, 2)));
        ASSERT_TRUE(OnScreen("Hud", "Counters"));
        EXPECT_EQ(DisplayText(Element("Hud", "CountersText")), "Honba 1, bets 2");
    }

    TEST_F(TableCountersSceneTest, TheCountersStayOnOneLineOnTheTwoNarrowTables) {
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), Begin(Riichi(), Spec(kTwoSided, kNoWait, "Rd"), 12, 10)));
        for (const TableShape shape : {TableShape::Portrait, TableShape::Narrow}) {
            const MatrixWindow window = DesignWindowOf(shape);
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(Format("{} {}", window.label.c_str(), language.ToStringView().data()).c_str());
                SetWindow(*_renderer, window);
                Draw();
                ASSERT_TRUE(OnScreen("Hud", "Counters"));
                const UIElement& text = *Element("Hud", "CountersText");
                const auto* label = text.GetComponent<UITextComponent>();
                ASSERT_NE(label, nullptr);
                const float scale = Canvas("Hud")->GetLayout().GetResolved().scale;
                EXPECT_TRUE(text.CheckContent(text.rect.w, text.rect.h, scale).fits);
                EXPECT_LT(label->MeasureText(text, text.rect.w, scale).y, 2.0f * text.active.fontSize) << "one line";
            });
        }
    }

    TEST_F(TableCountersSceneTest, TheStakesOfADrawnHandAreSaidInTheNextOne) {
        FixedWallSpec spec;
        spec.hands[0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
        spec.hands[1] = "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 1s 2s 3s";
        spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
        spec.hands[3] = "1m 4m 5m 8p 9p 1s 9s Sw Ww Nw Rd Wd Gd";
        spec.live = "Gd Wd Sw Ww";
        spec.liveAfterDeal = 4;
        FixedStart start;
        start.deal = MakeFixedDeal(spec);
        start.scores.fill(25000);
        Match match;
        ASSERT_TRUE(match.Start(Riichi(), 1, start).has_value());
        Discard(match.Hand(), "Gd", true);
        Discard(match.Hand(), "Wd", true);
        Discard(match.Hand(), "Sw");
        Discard(match.Hand(), "Ww");
        ASSERT_EQ(match.Hand().GetPhase(), Phase::Finished);
        ASSERT_TRUE(match.EndHand().has_value());
        EXPECT_GT(match.Hand().Honba(), 0);
        EXPECT_EQ(TableCountersText(CoreManager::GetUIStrings(), match.Hand()), Format("Honba {}, bets 2", match.Hand().Honba()));
    }

    TEST_F(TableCountersSceneTest, AnOwnDiscardOfAWaitedTilePutsTheViewerInFuriten) {
        HandModel model = Begin(Riichi(), Spec(kTwoSided, kNoWait, "4m"));
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        EXPECT_FALSE(SaysFuriten()) << "the drawn tile, itself a wait, is no part of the waiting hand";
        Discard(model, "4m");
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        ASSERT_TRUE(SaysFuriten());
        EXPECT_EQ(DisplayText(Element("Hud", "FuritenText")), "Furiten");
    }

    TEST_F(TableCountersSceneTest, APassedWinPutsTheViewerInFuriten) {
        HandModel model = Begin(Riichi(), Spec(kTwoSided, kNoWait, "Rd 4m"));
        Discard(model, "Rd", true);
        Discard(model, "4m");
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        ASSERT_TRUE(model.Pass(kSeat0).has_value());
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        EXPECT_TRUE(SaysFuriten());
    }

    TEST_F(TableCountersSceneTest, TheHandOfAnotherSeatChangesNothing) {
        // South is in furiten, East is not: only the viewer's own hand is read
        HandModel model = Begin(Riichi(), Spec(kNoWait, kTwoSided, "Rd 4m"));
        Discard(model, "Rd");
        Discard(model, "4m");
        ASSERT_TRUE(model.GetHand(kSeat1).discardedKinds[T("4m").Id()] > 0);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model));
        EXPECT_FALSE(SaysFuriten());
    }

    TEST_F(TableCountersSceneTest, UnderTheCoverNothingSaysFuriten) {
        HandModel model = Begin(Riichi(), Spec(kTwoSided, kNoWait, "4m"));
        Discard(model, "4m");
        Discard(model, "Gd");
        Discard(model, "Gd");
        Discard(model, "Gd");
        ASSERT_EQ(model.CurrentSeat(), kSeat0);
        ASSERT_NO_FATAL_FAILURE(Show(Riichi(), model, kTwoPeople));
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        EXPECT_FALSE(SaysFuriten());
        _game->GetSession().Reveal();
        Draw();
        EXPECT_TRUE(SaysFuriten());
    }

}  // namespace BECore::Mahjong::Tests
