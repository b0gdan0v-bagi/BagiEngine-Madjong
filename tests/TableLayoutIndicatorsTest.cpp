#include <Common/Require.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Table/TileHover.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/ShippedTableLayout.h>

/// The block of the dora indicators: its zone and slots, which indicators are public, and what a slot shows.
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        constexpr float kPhoneTileWidths[] = {kViewerHandTileW, 60.0f, kPhoneHandTileMaxW};

        /// Every zone full, with both rows of indicators.
        TableInput FullInput(Seat viewer, const TableProfile& profile = {}) {
            TableInput input;
            input.viewer = viewer;
            input.profile = profile;
            input.concealedCount.fill(kMaxConcealedTiles);
            input.bonusCount.fill(kMaxBonusTiles);
            Meld kong;
            kong.kind = MeldKind::Kong;
            for (auto& melds : input.melds) {
                melds.assign(static_cast<size_t>(kMaxMelds), kong);
            }
            for (int entry = 0; entry < 100; ++entry) {
                input.discardSeats.push_back(static_cast<Seat>(entry % kSeatCount));
            }
            input.wallRemaining = 2 * kWallRingCells;
            input.indicatorRows = kIndicatorRows;
            return input;
        }

        Vector<TileSlot> IndicatorSlots(const TableLayout& layout) {
            Vector<TileSlot> found;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::Indicator) {
                    found.push_back(slot);
                }
            }
            return found;
        }

        void ExpectIndicatorsClear(const TableLayout& layout) {
            const Vector<TileSlot> indicators = IndicatorSlots(layout);
            ASSERT_EQ(indicators.size(), static_cast<size_t>(kIndicatorRows * kIndicatorsPerRow));
            for (const TileSlot& slot : indicators) {
                EXPECT_TRUE(InView(slot.rect, layout.viewWidth, layout.viewHeight, kLayoutTolerance));
                EXPECT_TRUE(Holds(layout.zones.indicators, slot.rect, kLayoutTolerance));
            }
            const Rect block = BoundsOf(layout, SlotRole::Indicator, 0);
            for (const TileSlot& slot : layout.slots) {
                if (slot.role != SlotRole::Indicator) {
                    EXPECT_FALSE(Overlaps(block, slot.rect, kLayoutTolerance)) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                }
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_FALSE(Overlaps(block, layout.zones.discards[seat], kLayoutTolerance)) << "discard block " << static_cast<int>(seat);
                EXPECT_FALSE(Overlaps(block, layout.zones.seatPlates[seat], kLayoutTolerance)) << "plate " << static_cast<int>(seat);
            }
            EXPECT_FALSE(Overlaps(block, layout.zones.wall, kLayoutTolerance));
            for (const FreeZone& region : layout.zones.freeRegions) {
                EXPECT_FALSE(Overlaps(block, region.rect, kLayoutTolerance)) << region.name.c_str();
            }
        }

        MahjongSettings Settings() {
            MahjongSettings settings = RiichiSettings();
            // The walls of these positions name four plain fives.
            settings.rules.redFives = false;
            return settings;
        }

        /// East and West wait on the 5p, each with a pung of dragons; East draws first.
        FixedWallSpec WaitingSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "5p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p";
            spec.dora = "7p";
            spec.ura = "3m";
            return spec;
        }

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = Settings()) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        void PassAll(HandModel& model) {
            while (model.GetPhase() == Phase::Claim || model.GetPhase() == Phase::RobKong) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// East discards the 1p, declaring or not, and South discards the 5p East and West wait on.
        HandModel FivePinWindow(bool eastDeclares) {
            HandModel model = Begin(WaitingSpec());
            EXPECT_TRUE(model.Discard(kSeat0, T("1p"), eastDeclares).has_value());
            PassAll(model);
            EXPECT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        void Win(HandModel& model, Seat seat) {
            ASSERT_TRUE(model.Claim(seat, ClaimKind::Mahjong).has_value()) << static_cast<int>(seat);
        }

        /// The faces the two rows show, as the draw asks for them; an invalid tile is a back.
        Array<Vector<Tile>, kIndicatorRows> Faces(const HandModel& model) {
            Array<Vector<Tile>, kIndicatorRows> faces;
            for (int row = 0; row < kIndicatorRows; ++row) {
                for (int place = 0; place < kIndicatorsPerRow; ++place) {
                    const TileSlot slot{Rect{}, SlotRole::Indicator, 0, place, row};
                    faces[row].push_back(TileOfSlot(model, slot, false).value_or(Tile{}));
                }
            }
            return faces;
        }

    }  // namespace

    TEST(TableLayoutIndicatorsTest, TheBlockLiesClearOfTheWorstTableInEveryShapeForEveryViewerAndThePhoneProfile) {
        const Pair<float, float> designs[] = {{kViewWidth, kViewHeight}, {kWideViewWidth, kViewHeight}, {kNarrowViewWidth, kNarrowViewHeight}, {kPortraitViewWidth, kPortraitViewHeight}};
        for (const auto& [width, height] : designs) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                SCOPED_TRACE(testing::Message() << "view " << width << "x" << height << " viewer " << static_cast<int>(viewer));
                ASSERT_NO_FATAL_FAILURE(ExpectIndicatorsClear(MakeTableLayout(FullInput(viewer), width, height)));
                if (!IsLandscapeLike(ShapeOfView(width, height))) {
                    continue;
                }
                for (const float handTileW : kPhoneTileWidths) {
                    ASSERT_NO_FATAL_FAILURE(ExpectIndicatorsClear(MakeTableLayout(FullInput(viewer, TableProfile{true, handTileW}), width, height)));
                }
            }
        }
    }

    TEST(TableLayoutIndicatorsTest, ARowIsFiveTilesSideBySideAndTheUraRowLiesUnderIt) {
        TableInput input = FullInput(0);
        for (int rows = 0; rows <= kIndicatorRows; ++rows) {
            input.indicatorRows = rows;
            const Vector<TileSlot> slots = IndicatorSlots(MakeTableLayout(input));
            ASSERT_EQ(slots.size(), static_cast<size_t>(rows * kIndicatorsPerRow)) << rows;
            for (size_t i = 0; i < slots.size(); ++i) {
                const TileSlot& slot = slots[i];
                EXPECT_EQ(slot.part, static_cast<int>(i) / kIndicatorsPerRow);
                EXPECT_EQ(slot.index, static_cast<int>(i) % kIndicatorsPerRow);
                EXPECT_EQ(slot.rect.x, slots[static_cast<size_t>(slot.index)].rect.x);
                EXPECT_EQ(slot.rect.y, slots[static_cast<size_t>(slot.part * kIndicatorsPerRow)].rect.y);
                if (slot.index > 0) {
                    EXPECT_NEAR(slot.rect.x, slots[i - 1].rect.x + slots[i - 1].rect.w, kLayoutTolerance);
                }
                if (slot.part > 0) {
                    EXPECT_NEAR(slot.rect.y, slots[static_cast<size_t>(slot.index)].rect.y + slot.rect.h, kLayoutTolerance);
                }
            }
        }
    }

    TEST(TableLayoutIndicatorsTest, ASpecWhoseBlockLiesOnAPileOrAFreeRegionIsRefused) {
        const auto refused = [](const ZoneRect& block, const char* needle) {
            TableLayoutSpec spec = ShippedTableLayoutSpec();
            spec.Shape(TableShape::Landscape).indicators = block;
            const Vector<String> problems = CheckTableLayoutSpec(spec);
            EXPECT_TRUE(eastl::any_of(problems.begin(), problems.end(), [needle](const String& problem) { return problem.find(needle) != String::npos; })) << needle;
        };
        const ShapeSpec& landscape = ShippedTableLayoutSpec().Shape(TableShape::Landscape);
        refused(landscape.seats[3].discards.rect, "overlaps the indicator zone");
        refused(landscape.wall, "the wall ring overlaps the indicator zone");
        ASSERT_FALSE(landscape.freeRegions.empty());
        refused(landscape.freeRegions.front().rect, "overlaps the indicator zone");
        refused(ZoneRect{0.25f, 0.42f, 0.001f, 0.001f}, "the indicator zone is too small");
    }

    TEST(TableLayoutIndicatorsTest, ATableWithoutADoraWallHasNoIndicatorRow) {
        FixedWallSpec plain = WaitingSpec();
        plain.dora.clear();
        plain.ura.clear();
        const HandModel classic = MakeModel(plain);
        EXPECT_EQ(IndicatorRowsOf(classic), 0);
        const HandModel riichi = Begin(WaitingSpec());
        EXPECT_EQ(IndicatorRowsOf(riichi), 1);
    }

    TEST(TableLayoutIndicatorsTest, TheRowShowsTheOpenIndicatorsAndAKongTurnsTheNext) {
        FixedWallSpec spec = SpecOf("7p 7p 7p 1s 4s 7s 1m 4m 7m 1p 4p Ew Rd", "7p Gd");
        spec.dora = "2m 3m";
        HandModel model = Begin(spec);
        const Vector<Tile> closed(kIndicatorsPerRow - 1, Tile{});
        Vector<Tile> first = Faces(model)[0];
        EXPECT_EQ(first.front(), T("2m"));
        EXPECT_EQ(Vector<Tile>(first.begin() + 1, first.end()), closed);

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("7p")).has_value());
        const Vector<Tile> after = Faces(model)[0];
        EXPECT_EQ(after[0], T("2m"));
        EXPECT_EQ(after[1], T("3m"));
        EXPECT_EQ(after[2], Tile{});
    }

    TEST(TableLayoutIndicatorsTest, TheUraShowsOnlyOnceAWinnerWhoHadDeclaredTakesTheHand) {
        const Vector<Tile> none(kIndicatorsPerRow, Tile{});
        HandModel undeclared = FivePinWindow(false);
        EXPECT_TRUE(RevealedUraIndicators(undeclared).empty()) << "a claim window";
        ASSERT_NO_FATAL_FAILURE(Win(undeclared, kSeat0));
        ASSERT_NO_FATAL_FAILURE(Win(undeclared, kSeat2));
        ASSERT_EQ(undeclared.GetPhase(), Phase::Finished);
        EXPECT_EQ(IndicatorRowsOf(undeclared), 1);
        EXPECT_EQ(Faces(undeclared)[1], none);

        // Two winners, of whom East alone had declared: whichever of them is the first, the ura shows
        HandModel declared = FivePinWindow(true);
        EXPECT_EQ(IndicatorRowsOf(declared), 1) << "a declaration alone shows nothing";
        ASSERT_NO_FATAL_FAILURE(Win(declared, kSeat0));
        ASSERT_NO_FATAL_FAILURE(Win(declared, kSeat2));
        ASSERT_EQ(declared.GetPhase(), Phase::Finished);
        ASSERT_FALSE(declared.GetHand(kSeat2).callingDeclared);
        EXPECT_EQ(IndicatorRowsOf(declared), kIndicatorRows);
        Vector<Tile> ura = none;
        ura.front() = T("3m");
        EXPECT_EQ(Faces(declared)[1], ura);
    }

    TEST(TableLayoutIndicatorsTest, ADrawnHandShowsNoUra) {
        HandModel model = Begin(WaitingSpec());
        ASSERT_TRUE(model.Discard(kSeat0, T("1p"), true).has_value());
        PassAll(model);
        while (model.GetPhase() != Phase::Finished) {
            const Seat seat = model.CurrentSeat();
            const Tile drawn = model.DrawnTile(seat);
            ASSERT_TRUE(model.Discard(seat, drawn.IsValid() ? drawn : model.GetHand(seat).concealed.back()).has_value());
            PassAll(model);
        }
        ASSERT_EQ(model.Result()->kind, ResultKind::Drawn);
        EXPECT_TRUE(RevealedUraIndicators(model).empty());
        EXPECT_EQ(IndicatorRowsOf(model), 1);
    }

    TEST(TableLayoutIndicatorsTest, OnlyRulesThatCountUraRevealIt) {
        EXPECT_TRUE(CountsUraDora(RiichiPreset().rules));
        EXPECT_FALSE(CountsUraDora(RuleSet{}));
    }

}  // namespace BECore::Mahjong::Tests
