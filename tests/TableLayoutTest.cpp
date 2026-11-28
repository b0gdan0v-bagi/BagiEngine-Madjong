#include <Common/Printers.h>
#include <Common/Require.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/TableLayoutSpec.h>
#include <Mahjong/Table/TableRegions.h>
#include <Mahjong/Table/TapSelect.h>
#include <Mahjong/Table/UiPalette.h>
#include <cmath>
#include <gtest/gtest.h>
#include <tests/RectTestSupport.h>
#include <tests/ShippedTableLayout.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::At;

        /// The most discards the layout must survive, all by one seat and spread over the seats.
        constexpr int kWorstPile = 100;
        constexpr int kWorstWall = 144;
        constexpr int kAllSlotRoles = 5;

        /// Landscape, wide, narrow (4:3, 3:2, 5:4) and portrait views: the designs, fitted ones, the wide boundary (2000 x 1000), a square (portrait) and a phone's 390 x 844.
        const ViewSize kViewSizes[] = {{kViewWidth, kViewHeight}, {1920.0f, 1080.0f},
                                       {800.0f, 800.0f},          {640.0f, 360.0f},
                                       {1000.0f, 400.0f},         {kWideViewWidth, kViewHeight},
                                       {2560.0f, 1080.0f},        {3200.0f, 900.0f},
                                       {2000.0f, 1000.0f},        {kPortraitViewWidth, kPortraitViewHeight},
                                       {390.0f, 844.0f},          {360.0f, 640.0f},
                                       {768.0f, 1024.0f},         {480.0f, 480.0f}};
        /// The designs of the shapes, the views the layout is made in unscaled.
        const ViewSize kDesigns[] = {{kViewWidth, kViewHeight}, {kWideViewWidth, kViewHeight}, {kNarrowViewWidth, kNarrowViewHeight}, {kPortraitViewWidth, kPortraitViewHeight}};
        const SlotRole kSeatRoles[] = {SlotRole::HandTile, SlotRole::MeldTile, SlotRole::BonusTile, SlotRole::DiscardTile};

        Meld MakeMeld(MeldKind kind) {
            Meld meld;
            meld.kind = kind;
            return meld;
        }

        /// Every zone at its limit for every seat; the pile is `pile` discards by `discardSeat` (or spread over the seats when kNoSeat).
        TableInput WorstInput(Seat viewer, int pile, Seat discardSeat) {
            TableInput input;
            input.viewer = viewer;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                input.concealedCount[seat] = kMaxConcealedTiles;
                input.bonusCount[seat] = kMaxBonusTiles;
                for (int meld = 0; meld < kMaxMelds; ++meld) {
                    input.melds[seat].push_back(MakeMeld(MeldKind::Kong));
                }
            }
            for (int entry = 0; entry < pile; ++entry) {
                input.discardSeats.push_back(discardSeat == kNoSeat ? entry % kSeatCount : discardSeat);
            }
            input.wallRemaining = kWorstWall;
            return input;
        }

        TableInput QuietInput(Seat viewer) {
            TableInput input;
            input.viewer = viewer;
            input.concealedCount = {14, 13, 13, 13};
            return input;
        }

        /// A hand of 14 with melds and bonus tiles beside it, for every seat.
        TableInput BusyInput(Seat viewer) {
            TableInput input = QuietInput(viewer);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                input.concealedCount[seat] = 14;
                input.melds[seat] = {MakeMeld(MeldKind::Pung), MakeMeld(MeldKind::Kong)};
                input.bonusCount[seat] = 3;
            }
            input.wallRemaining = 60;
            return input;
        }

        Vector<TileSlot> SlotsOf(const TableLayout& layout, SlotRole role, Seat seat) {
            Vector<TileSlot> found;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == role && slot.seat == seat) {
                    found.push_back(slot);
                }
            }
            return found;
        }

        void ExpectSlotsInsideTheView(const TableLayout& layout) {
            for (const TileSlot& slot : layout.slots) {
                EXPECT_GT(slot.rect.w, 0.0f);
                EXPECT_GT(slot.rect.h, 0.0f);
                EXPECT_TRUE(InView(slot.rect, layout.viewWidth, layout.viewHeight, kLayoutTolerance))
                    << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index << " at " << slot.rect.x << "," << slot.rect.y;
            }
        }

        /// The zones are the groups of slots of one role and seat (the wall is one); none may overlap another.
        void ExpectNoZoneOverlaps(const TableLayout& layout) {
            Vector<Pair<String, Rect>> zones;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (const SlotRole role : kSeatRoles) {
                    const Rect bounds = BoundsOf(layout, role, seat);
                    if (!bounds.IsEmpty()) {
                        zones.emplace_back(Format("role {} of seat {}", static_cast<int>(role), seat), bounds);
                    }
                }
            }
            const Rect wall = BoundsOf(layout, SlotRole::WallStack, 0);
            if (!wall.IsEmpty()) {
                zones.emplace_back("wall", wall);
            }
            for (size_t first = 0; first < zones.size(); ++first) {
                for (size_t second = first + 1; second < zones.size(); ++second) {
                    EXPECT_FALSE(Overlaps(zones[first].second, zones[second].second, kLayoutTolerance)) << zones[first].first << " overlaps " << zones[second].first;
                }
            }
        }

        /// The five zones of the plates: the discard block of each seat, then the wall ring.
        Vector<Rect> PlateZones(const TableLayout& layout) {
            Vector<Rect> zones(layout.zones.discards.begin(), layout.zones.discards.end());
            zones.push_back(layout.zones.wall);
            return zones;
        }

        void ExpectZonesAreSound(const TableLayout& layout) {
            const Vector<Rect> zones = PlateZones(layout);
            for (size_t first = 0; first < zones.size(); ++first) {
                EXPECT_GT(zones[first].w, 0.0f) << "zone " << first;
                EXPECT_GT(zones[first].h, 0.0f) << "zone " << first;
                EXPECT_TRUE(InView(zones[first], layout.viewWidth, layout.viewHeight, kLayoutTolerance)) << "zone " << first;
                for (size_t second = first + 1; second < zones.size(); ++second) {
                    EXPECT_FALSE(Overlaps(zones[first], zones[second], kLayoutTolerance)) << "zone " << first << " overlaps zone " << second;
                }
            }
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::DiscardTile) {
                    EXPECT_TRUE(Holds(layout.zones.discards[slot.seat], slot.rect, kLayoutTolerance)) << "discard " << slot.index << " of seat " << slot.seat;
                } else if (slot.role == SlotRole::WallStack) {
                    EXPECT_TRUE(Holds(layout.zones.wall, slot.rect, kLayoutTolerance)) << "wall stack " << slot.index;
                } else {
                    for (size_t zone = 0; zone < zones.size(); ++zone) {
                        EXPECT_FALSE(Overlaps(zones[zone], slot.rect, kLayoutTolerance)) << "role " << static_cast<int>(slot.role) << " of seat " << slot.seat << " over zone " << zone;
                    }
                }
            }
        }

        /// Whether `seat` sits at the left or the right of the screen for `viewer`: its tiles are turned.
        bool IsSideSeat(Seat viewer, Seat seat) {
            const int position = SeatPosition(viewer, seat);
            return position == 1 || position == 3;
        }

        void ExpectSameSlots(const TableLayout& a, const TableLayout& b) {
            ASSERT_EQ(a.slots.size(), b.slots.size());
            for (size_t i = 0; i < a.slots.size(); ++i) {
                EXPECT_NEAR(a.slots[i].rect.x, b.slots[i].rect.x, kLayoutTolerance);
                EXPECT_NEAR(a.slots[i].rect.y, b.slots[i].rect.y, kLayoutTolerance);
                EXPECT_NEAR(a.slots[i].rect.w, b.slots[i].rect.w, kLayoutTolerance);
                EXPECT_NEAR(a.slots[i].rect.h, b.slots[i].rect.h, kLayoutTolerance);
                EXPECT_EQ(a.slots[i].role, b.slots[i].role);
                EXPECT_EQ(a.slots[i].seat, b.slots[i].seat);
                EXPECT_EQ(a.slots[i].index, b.slots[i].index);
                EXPECT_EQ(a.slots[i].claimEdge, b.slots[i].claimEdge);
                EXPECT_EQ(a.slots[i].part, b.slots[i].part);
                EXPECT_EQ(a.slots[i].rotation, b.slots[i].rotation);
            }
        }

        /// The clear space between two rects (0 when they overlap or touch): the larger of the gaps along the two axes.
        float ClearSpace(const Rect& a, const Rect& b) {
            const float gapX = eastl::max(a.x - (b.x + b.w), b.x - (a.x + a.w));
            const float gapY = eastl::max(a.y - (b.y + b.h), b.y - (a.y + a.h));
            return eastl::max(0.0f, eastl::max(gapX, gapY));
        }

        /// The four seat plates of `layout` are of one size, inside the view, hold no slot, keep `kPlatePadding` clear of the zones
        /// (the zones grown by it) and of each other; `scale` is the factor of the view over the design.
        void ExpectSeatPlatesAreSound(const TableLayout& layout, float scale) {
            const float unit = static_cast<float>(kGridUnit) * scale;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Rect& plate = layout.zones.seatPlates[seat];
                EXPECT_NEAR(plate.w, kSeatPlateW * scale, kLayoutTolerance) << "seat " << seat;
                EXPECT_NEAR(plate.h, kSeatPlateH * scale, kLayoutTolerance) << "seat " << seat;
                EXPECT_TRUE(InView(plate, layout.viewWidth, layout.viewHeight, kLayoutTolerance)) << "seat " << seat;
                for (const TileSlot& slot : layout.slots) {
                    EXPECT_FALSE(Overlaps(plate, slot.rect, kLayoutTolerance))
                        << "plate of seat " << seat << " over role " << static_cast<int>(slot.role) << " of seat " << slot.seat << " index " << slot.index;
                }
                for (const Rect& zone : PlateZones(layout)) {
                    EXPECT_GE(ClearSpace(plate, Grown(zone, kPlatePadding * scale)), unit - kLayoutTolerance) << "plate of seat " << seat;
                }
                for (Seat other = seat + 1; other < kSeatCount; ++other) {
                    EXPECT_GE(ClearSpace(plate, layout.zones.seatPlates[other]), unit - kLayoutTolerance) << "plates of seats " << seat << " and " << other;
                }
            }
        }

        /// Everything a table of any input and any view size must keep: every slot inside the view, no zone over another, each zone
        /// holds its slots and no hand, meld or bonus slot lies over a zone, the plates clear of everything.
        void ExpectTableSound(const TableLayout& layout) {
            ExpectSlotsInsideTheView(layout);
            ExpectNoZoneOverlaps(layout);
            ExpectZonesAreSound(layout);
            ExpectSeatPlatesAreSound(layout, LayoutScale(layout.viewWidth, layout.viewHeight));
        }

        /// A tile of the layout as designed, upright: what the zone's solver chose, whatever turn the seat's slots have.
        struct TileSize {
            float w = 0.0f;
            float h = 0.0f;
        };

        /// The upright size of the first slot of `role` of `seat`; zero when the layout has none. A tile does not depend on how many lie
        /// in its zone, so the first slot of any layout that has one says it.
        TileSize TileSizeOf(const TableLayout& layout, SlotRole role, Seat seat) {
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == role && slot.seat == seat) {
                    const Rect upright = UprightRect(slot.rect, slot.rotation);
                    return TileSize{upright.w, upright.h};
                }
            }
            return TileSize{};
        }

        /// The size of the tiles of `role` at screen `position` of the landscape table of the active spec (`position` 0 is the viewer's).
        TileSize TileSizeAt(SlotRole role, int position) {
            const TableLayout layout = MakeTableLayout(WorstInput(0, kSeatCount, kNoSeat));
            return TileSizeOf(layout, role, SeatAtPosition(0, position));
        }

        /// The smallest tile width the active spec lets the zone of `role` of `seat` solve to (the discards and the wall have none).
        int MinTileWOf(const TableLayout& layout, SlotRole role, Seat seat) {
            const TableLayoutSpec* spec = ActiveTableLayoutSpec();
            const ShapeSpec* zones = spec != nullptr ? ZonesOf(*spec, layout.shape) : nullptr;
            if (zones == nullptr) {
                return 0;
            }
            const SeatSpec& seatSpec = zones->seats[SeatPosition(layout.viewer, seat)];
            switch (role) {
                case SlotRole::HandTile:
                    return seatSpec.hand.minTileW;
                case SlotRole::MeldTile:
                    return seatSpec.melds.minTileW;
                case SlotRole::BonusTile:
                    return seatSpec.bonus.minTileW;
                default:
                    return 0;
            }
        }

        /// A tile has the proportions of an atlas cell, 3 : 4, to the whole unit (the height is the width times 4/3, rounded down).
        void ExpectAtlasProportions(const TileSize& tile) {
            EXPECT_GT(tile.w, 0.0f);
            EXPECT_LE(tile.h, tile.w * 4.0f / 3.0f + kLayoutTolerance);
            EXPECT_GT(tile.h, tile.w * 4.0f / 3.0f - 1.0f - kLayoutTolerance);
        }

        /// Every slot of `role` of `seat` is one tile size (a square for a wall stack, else the proportions of an atlas cell) and the zone's
        /// minimum is kept; returns that size.
        TileSize ExpectOneTileSize(const TableLayout& layout, SlotRole role, Seat seat) {
            const TileSize first = TileSizeOf(layout, role, seat);
            if (role == SlotRole::WallStack) {
                EXPECT_GT(first.w, 0.0f);
                EXPECT_NEAR(first.w, first.h, kLayoutTolerance) << "a wall stack is a square";
            } else {
                ExpectAtlasProportions(first);
            }
            EXPECT_GE(first.w, static_cast<float>(MinTileWOf(layout, role, seat))) << "role " << static_cast<int>(role) << " seat " << seat;
            for (const TileSlot& slot : SlotsOf(layout, role, seat)) {
                const Rect upright = UprightRect(slot.rect, slot.rotation);
                EXPECT_NEAR(upright.w, first.w, kLayoutTolerance) << "role " << static_cast<int>(role) << " seat " << seat << " index " << slot.index;
                EXPECT_NEAR(upright.h, first.h, kLayoutTolerance) << "role " << static_cast<int>(role) << " seat " << seat << " index " << slot.index;
            }
            return first;
        }

    }  // namespace

    TEST(TableLayoutTest, SeatsSitCounterClockwiseFromTheBottom) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            EXPECT_EQ(SeatPosition(viewer, viewer), 0);
            EXPECT_EQ(SeatPosition(viewer, NextSeat(viewer)), 1) << "viewer " << viewer;
            EXPECT_EQ(SeatPosition(viewer, (viewer + 2) % kSeatCount), 2);
            EXPECT_EQ(SeatPosition(viewer, (viewer + 3) % kSeatCount), 3);
            for (int position = 0; position < kSeatCount; ++position) {
                EXPECT_EQ(SeatPosition(viewer, SeatAtPosition(viewer, position)), position);
            }
        }
        // South sits to East's right when East is at the bottom, West opposite, North on the left.
        EXPECT_EQ(SeatAtPosition(0, 1), 1);
        EXPECT_EQ(SeatAtPosition(0, 2), 2);
        EXPECT_EQ(SeatAtPosition(0, 3), 3);
        EXPECT_EQ(SeatAtPosition(2, 1), 3);
    }

    TEST(TableLayoutTest, EachSeatIsInItsZoneOfTheView) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = MakeTableLayout(QuietInput(viewer));
            const Rect bottom = BoundsOf(layout, SlotRole::HandTile, viewer);
            const Rect right = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 1));
            const Rect top = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 2));
            const Rect left = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 3));
            EXPECT_GT(bottom.y, kViewHeight * 0.8f) << "viewer " << viewer;
            EXPECT_LT(top.y + top.h, kViewHeight * 0.2f);
            EXPECT_GT(right.x, kViewWidth * 0.9f);
            EXPECT_LT(left.x + left.w, kViewWidth * 0.1f);
            EXPECT_GT(right.h, right.w);
            EXPECT_GT(left.h, left.w);
            EXPECT_GT(top.w, top.h);
            EXPECT_GT(bottom.w, bottom.h);
        }
    }

    TEST(TableLayoutTest, TheViewersHandIsOneRowInInputOrderAndLarge) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const int count : {1, 13, 14}) {
                TableInput input = QuietInput(viewer);
                input.concealedCount[viewer] = count;
                const TableLayout layout = MakeTableLayout(input);
                const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
                ASSERT_EQ(static_cast<int>(hand.size()), count);
                const TileSize tile = ExpectOneTileSize(layout, SlotRole::HandTile, viewer);
                EXPECT_GE(tile.w, kViewerHandTileW) << "large enough to touch";
                EXPECT_GE(tile.h, kViewerHandTileH);
                for (int i = 0; i < count; ++i) {
                    EXPECT_EQ(hand[i].index, i);
                    EXPECT_NEAR(hand[i].rect.y, hand[0].rect.y, kLayoutTolerance);
                    if (i > 0) {
                        const float gap = hand[i].rect.x - (hand[i - 1].rect.x + hand[i - 1].rect.w);
                        EXPECT_GE(gap, -kLayoutTolerance) << "tiles overlap";
                        EXPECT_LE(gap, tile.w) << "a gap wider than a tile";
                    }
                }
            }
        }
    }

    TEST(TableLayoutTest, TheOpponentsHandsAreSmallerThanTheViewersAndAsManyAsTheirConcealedTiles) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableInput input = QuietInput(viewer);
            const TableLayout layout = MakeTableLayout(input);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, seat);
                EXPECT_EQ(static_cast<int>(hand.size()), input.concealedCount[seat]);
                const TileSize tile = ExpectOneTileSize(layout, SlotRole::HandTile, seat);
                if (seat != viewer) {
                    const TileSize own = ExpectOneTileSize(layout, SlotRole::HandTile, viewer);
                    EXPECT_LT(tile.w, own.w) << "an opponent's hand is smaller than the viewer's";
                }
                for (const TileSlot& slot : hand) {
                    // a side seat's tile is turned: the screen rectangle is the tile on its side
                    EXPECT_NEAR(slot.rect.w, IsSideSeat(viewer, seat) ? tile.h : tile.w, kLayoutTolerance);
                    EXPECT_NEAR(slot.rect.h, IsSideSeat(viewer, seat) ? tile.w : tile.h, kLayoutTolerance);
                }
                for (size_t i = 1; i < hand.size(); ++i) {
                    EXPECT_FALSE(Overlaps(hand[i - 1].rect, hand[i].rect, kLayoutTolerance));
                }
            }
        }
    }

    TEST(TableLayoutTest, TheWorstTableFitsTheViewAndNoZoneOverlapsAnother) {
        for (const ViewSize& design : kDesigns) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const Seat discardSeat : {kNoSeat, 0, 1, 2, 3}) {
                    const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, discardSeat), design.width, design.height);
                    ASSERT_NO_FATAL_FAILURE(ExpectTableSound(layout)) << "view " << design.width << "x" << design.height << " viewer " << viewer;
                }
            }
        }
    }

    TEST(TableLayoutTest, TheWorstTableHasTheSlotsItAsksFor) {
        for (const ViewSize& design : kDesigns) {
            const TableLayout layout = MakeTableLayout(WorstInput(1, kWorstPile, kNoSeat), design.width, design.height);
            const int perSeat = kMaxConcealedTiles + kMaxMeldTiles + kMaxBonusTiles + kWorstPile / kSeatCount;
            EXPECT_EQ(static_cast<int>(layout.slots.size()), kSeatCount * perSeat + kWallRingCells);
            int roles[kAllSlotRoles] = {};
            for (const TileSlot& slot : layout.slots) {
                ++roles[static_cast<int>(slot.role)];
            }
            EXPECT_EQ(roles[static_cast<int>(SlotRole::HandTile)], kSeatCount * kMaxConcealedTiles);
            EXPECT_EQ(roles[static_cast<int>(SlotRole::MeldTile)], kSeatCount * kMaxMeldTiles);
            EXPECT_EQ(roles[static_cast<int>(SlotRole::BonusTile)], kSeatCount * kMaxBonusTiles);
            EXPECT_EQ(roles[static_cast<int>(SlotRole::DiscardTile)], kWorstPile);
            EXPECT_EQ(roles[static_cast<int>(SlotRole::WallStack)], kWallRingCells);
        }
    }

    TEST(TableLayoutTest, TooManyTilesAreSqueezedInsteadOfLeavingTheirZone) {
        TableInput input = WorstInput(0, kWorstPile, 2);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            input.concealedCount[seat] = 40;
            input.bonusCount[seat] = 20;
            for (int meld = 0; meld < 3; ++meld) {
                input.melds[seat].push_back(MakeMeld(MeldKind::Pung));
            }
        }
        input.wallRemaining = 1000;
        for (const ViewSize& design : kDesigns) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                input.viewer = viewer;
                const TableLayout layout = MakeTableLayout(input, design.width, design.height);
                ASSERT_NO_FATAL_FAILURE(ExpectTableSound(layout)) << "view " << design.width << "x" << design.height << " viewer " << viewer;
                EXPECT_EQ(static_cast<int>(SlotsOf(layout, SlotRole::WallStack, 0).size()), kWallRingCells);
            }
        }
    }

    TEST(TableLayoutTest, EverySlotIsInsideOtherViewSizesToo) {
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, kNoSeat), size.width, size.height);
                EXPECT_EQ(layout.viewWidth, size.width);
                EXPECT_EQ(layout.viewHeight, size.height);
                ASSERT_NO_FATAL_FAILURE(ExpectTableSound(layout)) << "view " << size.width << "x" << size.height << " viewer " << viewer;
            }
        }
    }

    TEST(TableLayoutTest, TheZonesHoldTheirSlotsAndOverlapNothingElse) {
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const Seat discardSeat : {kNoSeat, 0, 1, 2, 3}) {
                    ASSERT_NO_FATAL_FAILURE(ExpectTableSound(MakeTableLayout(WorstInput(viewer, kWorstPile, discardSeat), size.width, size.height)))
                        << "view " << size.width << "x" << size.height << " viewer " << viewer;
                }
                ASSERT_NO_FATAL_FAILURE(ExpectTableSound(MakeTableLayout(QuietInput(viewer), size.width, size.height)));
            }
        }
    }

    TEST(TableLayoutTest, TheDiscardZoneOfASeatFollowsItsPositionAndTheViewerThatIsNoSeatIsSeatZero) {
        const TableLayout seat0 = MakeTableLayout(QuietInput(0));
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = MakeTableLayout(QuietInput(viewer));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Rect& expected = seat0.zones.discards[SeatAtPosition(0, SeatPosition(viewer, seat))];
                EXPECT_NEAR(layout.zones.discards[seat].x, expected.x, kLayoutTolerance) << "viewer " << viewer << " seat " << seat;
                EXPECT_NEAR(layout.zones.discards[seat].y, expected.y, kLayoutTolerance) << "viewer " << viewer << " seat " << seat;
            }
            EXPECT_NEAR(layout.zones.wall.x, seat0.zones.wall.x, kLayoutTolerance);
        }
        for (const Seat noSeat : {kNoSeat, 4, -2}) {
            const TableLayout layout = MakeTableLayout(QuietInput(noSeat));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_NEAR(layout.zones.discards[seat].x, seat0.zones.discards[seat].x, kLayoutTolerance);
                EXPECT_NEAR(layout.zones.discards[seat].y, seat0.zones.discards[seat].y, kLayoutTolerance);
            }
        }
    }

    TEST(TableLayoutTest, TheSeatPlatesAreFourRectanglesOfOneSizeOnTheGridClearOfEverything) {
        const TableLayout design = MakeTableLayout(QuietInput(0));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Rect& plate = design.zones.seatPlates[seat];
            EXPECT_PRED2(OnGridWithin, plate.x, kLayoutTolerance) << "seat " << seat;
            EXPECT_PRED2(OnGridWithin, plate.y, kLayoutTolerance) << "seat " << seat;
            EXPECT_PRED2(OnGridWithin, plate.w, kLayoutTolerance);
            EXPECT_PRED2(OnGridWithin, plate.h, kLayoutTolerance);
            EXPECT_NEAR(plate.w, kSeatPlateW, kLayoutTolerance);
            EXPECT_NEAR(plate.h, kSeatPlateH, kLayoutTolerance);
        }
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const Seat discardSeat : {kNoSeat, 0, 1, 2, 3}) {
                ASSERT_NO_FATAL_FAILURE(ExpectTableSound(MakeTableLayout(WorstInput(viewer, kWorstPile, discardSeat)))) << "viewer " << viewer;
            }
            ASSERT_NO_FATAL_FAILURE(ExpectTableSound(MakeTableLayout(QuietInput(viewer)))) << "viewer " << viewer;
            ASSERT_NO_FATAL_FAILURE(ExpectTableSound(MakeTableLayout(BusyInput(viewer)))) << "viewer " << viewer;
        }
    }

    TEST(TableLayoutTest, TheSeatPlateOfASeatLiesAtItsScreenPositionForEveryViewer) {
        const TableLayout seat0 = MakeTableLayout(QuietInput(0));
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = MakeTableLayout(QuietInput(viewer));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                // The plate of the seat at position p for this viewer is the plate that seat p has for viewer 0
                const Rect& expected = seat0.zones.seatPlates[SeatPosition(viewer, seat)];
                EXPECT_NEAR(layout.zones.seatPlates[seat].x, expected.x, kLayoutTolerance) << "viewer " << viewer << " seat " << seat;
                EXPECT_NEAR(layout.zones.seatPlates[seat].y, expected.y, kLayoutTolerance) << "viewer " << viewer << " seat " << seat;
            }
            EXPECT_NEAR(layout.zones.seatPlates[viewer].y, seat0.zones.seatPlates[0].y, kLayoutTolerance);
            EXPECT_NEAR(layout.zones.seatPlates[viewer].x, seat0.zones.seatPlates[0].x, kLayoutTolerance);
        }
        for (const Seat noSeat : {kNoSeat, 4, -2}) {
            const TableLayout layout = MakeTableLayout(QuietInput(noSeat));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_NEAR(layout.zones.seatPlates[seat].x, seat0.zones.seatPlates[seat].x, kLayoutTolerance);
                EXPECT_NEAR(layout.zones.seatPlates[seat].y, seat0.zones.seatPlates[seat].y, kLayoutTolerance);
            }
        }
        const auto& plates = seat0.zones.seatPlates;
        EXPECT_GT(plates[0].y, plates[1].y);
        EXPECT_LT(plates[2].y, plates[1].y);
        EXPECT_LT(plates[3].x, plates[1].x);
    }

    TEST(TableLayoutTest, TheCenterPanelIsTheInsideOfTheWallRingAndTheSameForEveryViewer) {
        const TableLayout design = MakeTableLayout(WorstInput(0, 0, kNoSeat));
        const Rect& wall = design.zones.wall;
        const Rect& panel = design.zones.centerPanel;
        const TileSize stack = TileSizeOf(design, SlotRole::WallStack, 0);
        EXPECT_NEAR(stack.w, stack.h, kLayoutTolerance) << "a wall stack is a square";
        EXPECT_LE(static_cast<float>(kWallRingColumns) * stack.w, wall.w + kLayoutTolerance);
        EXPECT_LE(static_cast<float>(kWallRingRows) * stack.h, wall.h + kLayoutTolerance);
        EXPECT_NEAR(panel.x, wall.x + stack.w, kLayoutTolerance);
        EXPECT_NEAR(panel.y, wall.y + stack.h, kLayoutTolerance);
        EXPECT_NEAR(panel.w, wall.w - 2.0f * stack.w, kLayoutTolerance);
        EXPECT_NEAR(panel.h, wall.h - 2.0f * stack.h, kLayoutTolerance);
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const Rect& other = MakeTableLayout(QuietInput(viewer)).zones.centerPanel;
            EXPECT_NEAR(other.x, panel.x, kLayoutTolerance);
            EXPECT_NEAR(other.y, panel.y, kLayoutTolerance);
            EXPECT_NEAR(other.w, panel.w, kLayoutTolerance);
            EXPECT_NEAR(other.h, panel.h, kLayoutTolerance);
        }
    }

    TEST(TableLayoutTest, TheCenterPanelHoldsNoSlotAndNoZoneAndKeepsTheWallStacksOutside) {
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const Seat discardSeat : {kNoSeat, 0, 1, 2, 3}) {
                    const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, discardSeat), size.width, size.height);
                    const Rect& panel = layout.zones.centerPanel;
                    ASSERT_GT(panel.w, 0.0f);
                    ASSERT_GT(panel.h, 0.0f);
                    EXPECT_TRUE(InView(panel, layout.viewWidth, layout.viewHeight, kLayoutTolerance));
                    EXPECT_TRUE(Holds(layout.zones.wall, panel, kLayoutTolerance));
                    for (const TileSlot& slot : layout.slots) {
                        EXPECT_FALSE(Overlaps(panel, slot.rect, kLayoutTolerance))
                            << "role " << static_cast<int>(slot.role) << " of seat " << slot.seat << " index " << slot.index << " view " << size.width << "x" << size.height;
                    }
                    for (const Rect& zone : layout.zones.discards) {
                        EXPECT_FALSE(Overlaps(panel, zone, kLayoutTolerance));
                    }
                    for (const Rect& plate : layout.zones.seatPlates) {
                        EXPECT_FALSE(Overlaps(panel, plate, kLayoutTolerance));
                    }
                }
            }
        }
    }

    TEST(TableLayoutTest, TheSeatPlatesScaleWithAnotherViewSize) {
        const TableInput input = WorstInput(1, 30, kNoSeat);
        for (const ViewSize& size : kViewSizes) {
            const TableLayout layout = MakeTableLayout(input, size.width, size.height);
            const float scale = LayoutScale(size.width, size.height);
            const TableShape shape = ShapeOfView(size.width, size.height);
            const TableLayout shapeDesign = MakeTableLayout(input, DesignWidthOf(shape), DesignHeightOf(shape));
            ASSERT_NO_FATAL_FAILURE(ExpectSeatPlatesAreSound(layout, scale)) << "view " << size.width << "x" << size.height;
            const float offsetX = (size.width - DesignWidthOf(shape) * scale) / 2.0f;
            const float offsetY = (size.height - DesignHeightOf(shape) * scale) / 2.0f;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_NEAR(layout.zones.seatPlates[seat].x, offsetX + shapeDesign.zones.seatPlates[seat].x * scale, kLayoutTolerance) << "seat " << seat;
                EXPECT_NEAR(layout.zones.seatPlates[seat].y, offsetY + shapeDesign.zones.seatPlates[seat].y * scale, kLayoutTolerance) << "seat " << seat;
            }
        }
    }

    TEST(TableLayoutTest, AnotherViewSizeScalesTheDesignUniformlyAndCentresIt) {
        const TableInput input = WorstInput(0, 30, kNoSeat);
        const TableLayout design = MakeTableLayout(input);
        const TableLayout doubled = MakeTableLayout(input, 2.0f * kViewWidth, 2.0f * kViewHeight);
        ASSERT_EQ(design.slots.size(), doubled.slots.size());
        for (size_t i = 0; i < design.slots.size(); ++i) {
            EXPECT_NEAR(doubled.slots[i].rect.x, design.slots[i].rect.x * 2.0f, kLayoutTolerance);
            EXPECT_NEAR(doubled.slots[i].rect.y, design.slots[i].rect.y * 2.0f, kLayoutTolerance);
            EXPECT_NEAR(doubled.slots[i].rect.w, design.slots[i].rect.w * 2.0f, kLayoutTolerance);
            EXPECT_NEAR(doubled.slots[i].rect.h, design.slots[i].rect.h * 2.0f, kLayoutTolerance);
        }
        // A view twice as wide (a wide view) keeps the scale of the height and puts the table in the middle: the wing is the same ground.
        const TableLayout wide = MakeTableLayout(input, 2.0f * kViewWidth, kViewHeight);
        ASSERT_EQ(design.slots.size(), wide.slots.size());
        for (size_t i = 0; i < design.slots.size(); ++i) {
            EXPECT_NEAR(wide.slots[i].rect.x, design.slots[i].rect.x + kViewWidth / 2.0f, kLayoutTolerance);
            EXPECT_NEAR(wide.slots[i].rect.y, design.slots[i].rect.y, kLayoutTolerance);
            EXPECT_NEAR(wide.slots[i].rect.w, design.slots[i].rect.w, kLayoutTolerance);
        }
        // A portrait view scales the portrait design the same way.
        const TableLayout portrait = MakeTableLayout(input, kPortraitViewWidth, kPortraitViewHeight);
        const TableLayout portraitTall = MakeTableLayout(input, kPortraitViewWidth, kPortraitViewHeight + 200.0f);
        const TableLayout portraitDoubled = MakeTableLayout(input, 2.0f * kPortraitViewWidth, 2.0f * kPortraitViewHeight);
        ASSERT_EQ(portrait.slots.size(), portraitTall.slots.size());
        ASSERT_EQ(portrait.slots.size(), portraitDoubled.slots.size());
        for (size_t i = 0; i < portrait.slots.size(); ++i) {
            EXPECT_NEAR(portraitTall.slots[i].rect.x, portrait.slots[i].rect.x, kLayoutTolerance);
            EXPECT_NEAR(portraitTall.slots[i].rect.y, portrait.slots[i].rect.y + 100.0f, kLayoutTolerance);
            EXPECT_NEAR(portraitDoubled.slots[i].rect.x, portrait.slots[i].rect.x * 2.0f, kLayoutTolerance);
            EXPECT_NEAR(portraitDoubled.slots[i].rect.w, portrait.slots[i].rect.w * 2.0f, kLayoutTolerance);
        }
    }

    TEST(TableLayoutTest, DiscardsLieInRowsOfSixInTheOrderDiscarded) {
        TableInput input = QuietInput(0);
        for (int entry = 0; entry < 7; ++entry) {
            input.discardSeats.push_back(2);
        }
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> pile = SlotsOf(layout, SlotRole::DiscardTile, 2);
        ASSERT_EQ(pile.size(), 7u);
        const TileSize tile = ExpectOneTileSize(layout, SlotRole::DiscardTile, 2);
        for (int i = 0; i < kDiscardsPerRow; ++i) {
            EXPECT_NEAR(pile[i].rect.y, pile[0].rect.y, kLayoutTolerance);
            EXPECT_NEAR(pile[i].rect.x, pile[0].rect.x + static_cast<float>(i) * tile.w, kLayoutTolerance);
        }
        EXPECT_NEAR(pile[kDiscardsPerRow].rect.x, pile[0].rect.x, kLayoutTolerance);
        EXPECT_NEAR(pile[kDiscardsPerRow].rect.y, pile[0].rect.y + tile.h, kLayoutTolerance);
        EXPECT_EQ(pile[kDiscardsPerRow].index, kDiscardsPerRow);
    }

    namespace {

        /// Where cell `cell` of a pile of at most `kDiscardRowCapacity` rows lies, written out from how the seat reads it: the bottom and top
        /// seats row by row from the left, the next row below; the left seat down a column, the next column to its right; the right seat up
        /// a column starting at the right-hand edge of the block, the next column to its left.
        Rect ExpectedDiscardRect(const Rect& zone, const TileSize& tile, int position, int cell) {
            const float column = static_cast<float>(cell % kDiscardsPerRow);
            const float row = static_cast<float>(cell / kDiscardsPerRow);
            switch (position) {
                case 3:
                    return Rect(zone.x + row * tile.h, zone.y + column * tile.w, tile.h, tile.w);
                case 1:
                    return Rect(zone.x + zone.w - (row + 1.0f) * tile.h, zone.y + zone.h - (column + 1.0f) * tile.w, tile.h, tile.w);
                default:
                    return Rect(zone.x + column * tile.w, zone.y + row * tile.h, tile.w, tile.h);
            }
        }

        void ExpectDiscardCell(const TableLayout& layout, const TileSlot& slot, int cell) {
            const Rect expected = ExpectedDiscardRect(layout.zones.discards[slot.seat], TileSizeOf(layout, SlotRole::DiscardTile, slot.seat), SeatPosition(layout.viewer, slot.seat), cell);
            EXPECT_NEAR(slot.rect.x, expected.x, kLayoutTolerance) << "seat " << slot.seat << " cell " << cell;
            EXPECT_NEAR(slot.rect.y, expected.y, kLayoutTolerance) << "seat " << slot.seat << " cell " << cell;
            EXPECT_NEAR(slot.rect.w, expected.w, kLayoutTolerance) << "seat " << slot.seat << " cell " << cell;
            EXPECT_NEAR(slot.rect.h, expected.h, kLayoutTolerance) << "seat " << slot.seat << " cell " << cell;
        }

    }  // namespace

    TEST(TableLayoutTest, TheDiscardsOfASideSeatRunTheWayThatSeatReadsThemAndTheNextRowLiesTowardTheMiddle) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            TableInput input = QuietInput(viewer);
            for (int entry = 0; entry < kSeatCount * (kDiscardsPerRow + 1); ++entry) {  // seven each: a full row and one more
                input.discardSeats.push_back(entry % kSeatCount);
            }
            const TableLayout layout = MakeTableLayout(input);
            const Seat right = SeatAtPosition(viewer, 1);
            const Seat left = SeatAtPosition(viewer, 3);
            const Vector<TileSlot> rightPile = SlotsOf(layout, SlotRole::DiscardTile, right);
            const Vector<TileSlot> leftPile = SlotsOf(layout, SlotRole::DiscardTile, left);
            ASSERT_EQ(rightPile.size(), 7u);
            ASSERT_EQ(leftPile.size(), 7u);
            const TileSize leftTile = ExpectOneTileSize(layout, SlotRole::DiscardTile, left);
            const TileSize rightTile = ExpectOneTileSize(layout, SlotRole::DiscardTile, right);
            for (int i = 1; i < kDiscardsPerRow; ++i) {
                EXPECT_NEAR(leftPile[i].rect.x, leftPile[0].rect.x, kLayoutTolerance) << "viewer " << viewer;
                EXPECT_NEAR(leftPile[i].rect.y - leftPile[i - 1].rect.y, leftTile.w, kLayoutTolerance);
                EXPECT_NEAR(rightPile[i].rect.x, rightPile[0].rect.x, kLayoutTolerance);
                EXPECT_NEAR(rightPile[i - 1].rect.y - rightPile[i].rect.y, rightTile.w, kLayoutTolerance);
            }
            EXPECT_LT(leftPile[0].rect.x, leftPile[kDiscardsPerRow].rect.x);
            EXPECT_NEAR(leftPile[kDiscardsPerRow].rect.x - leftPile[0].rect.x, leftTile.h, kLayoutTolerance);
            EXPECT_NEAR(leftPile[kDiscardsPerRow].rect.y, leftPile[0].rect.y, kLayoutTolerance);
            EXPECT_GT(rightPile[0].rect.x, rightPile[kDiscardsPerRow].rect.x);
            EXPECT_NEAR(rightPile[0].rect.x - rightPile[kDiscardsPerRow].rect.x, rightTile.h, kLayoutTolerance);
            EXPECT_NEAR(rightPile[kDiscardsPerRow].rect.y, rightPile[0].rect.y, kLayoutTolerance);
            EXPECT_NEAR(leftPile[0].rect.y, layout.zones.discards[left].y, kLayoutTolerance);
            EXPECT_NEAR(leftPile[0].rect.x, layout.zones.discards[left].x, kLayoutTolerance);
            EXPECT_NEAR(rightPile[0].rect.y + rightPile[0].rect.h, layout.zones.discards[right].y + layout.zones.discards[right].h, kLayoutTolerance);
            EXPECT_NEAR(rightPile[0].rect.x + rightPile[0].rect.w, layout.zones.discards[right].x + layout.zones.discards[right].w, kLayoutTolerance);
            for (size_t i = 0; i < leftPile.size(); ++i) {
                ExpectDiscardCell(layout, leftPile[i], static_cast<int>(i));
                ExpectDiscardCell(layout, rightPile[i], static_cast<int>(i));
            }
        }
    }

    TEST(TableLayoutTest, ThePileOfASideSeatSqueezesItsRowsAlongTheHorizontalAndNeverLeavesItsBlock) {
        for (const ViewSize& design : kDesigns) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const int position : {1, 3}) {
                    const Seat seat = SeatAtPosition(viewer, position);
                    const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, seat), design.width, design.height);
                    const Vector<TileSlot> pile = SlotsOf(layout, SlotRole::DiscardTile, seat);
                    const Rect& zone = layout.zones.discards[seat];
                    const int rows = (static_cast<int>(pile.size()) + kDiscardsPerRow - 1) / kDiscardsPerRow;
                    ASSERT_GT(rows, kDiscardRowCapacity) << "the worst pile is longer than the block holds";
                    const TileSize tile = ExpectOneTileSize(layout, SlotRole::DiscardTile, seat);
                    const float pitch = tile.h * (kDiscardRowCapacity - 1) / static_cast<float>(rows - 1);
                    for (size_t i = 0; i < pile.size(); ++i) {
                        const float row = static_cast<float>(i / kDiscardsPerRow);
                        EXPECT_TRUE(Holds(zone, pile[i].rect, kLayoutTolerance)) << "viewer " << viewer << " position " << position << " tile " << i;
                        const float expectedX = position == 3 ? zone.x + row * pitch : zone.x + zone.w - tile.h - row * pitch;
                        EXPECT_NEAR(pile[i].rect.x, expectedX, kLayoutTolerance) << "tile " << i;
                    }
                }
            }
        }
    }

    TEST(TableLayoutTest, EachSeatsDiscardsStayInItsBlockWhateverTheOrderOfThePile) {
        TableInput input = QuietInput(1);
        // the pile interleaves the seats; each slot's index is the position in the pile
        const Seat order[] = {0, 1, 1, 3, 2, 0, 1, 1, 1, 0, 3, 3, 1, 1, 1, 1, 1};
        for (const Seat seat : order) {
            input.discardSeats.push_back(seat);
        }
        const TableLayout layout = MakeTableLayout(input);
        int seen = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Vector<TileSlot> pile = SlotsOf(layout, SlotRole::DiscardTile, seat);
            int own = 0;
            for (size_t entry = 0; entry < input.discardSeats.size(); ++entry) {
                if (input.discardSeats[entry] != seat) {
                    continue;
                }
                ASSERT_LT(own, static_cast<int>(pile.size()));
                EXPECT_EQ(pile[own].index, static_cast<int>(entry));
                ExpectDiscardCell(layout, pile[own], own);
                ++own;
            }
            EXPECT_EQ(own, static_cast<int>(pile.size()));
            seen += own;
        }
        EXPECT_EQ(seen, static_cast<int>(input.discardSeats.size()));
    }

    TEST(TableLayoutTest, ADiscardOfNoSeatHasNoSlot) {
        TableInput input = QuietInput(0);
        input.discardSeats = {0, kNoSeat, 9, 1};
        const TableLayout layout = MakeTableLayout(input);
        int discards = 0;
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::DiscardTile) {
                ++discards;
            }
        }
        EXPECT_EQ(discards, 2);
    }

    TEST(TableLayoutTest, MeldsTakeThreeTilesAndAKongFour) {
        TableInput input = QuietInput(0);
        input.melds[0] = {MakeMeld(MeldKind::Chow), MakeMeld(MeldKind::Kong), MakeMeld(MeldKind::Pung)};
        input.concealedCount[0] = 4;
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> melds = SlotsOf(layout, SlotRole::MeldTile, 0);
        ASSERT_EQ(melds.size(), 10u);
        const TileSize tile = ExpectOneTileSize(layout, SlotRole::MeldTile, 0);
        EXPECT_LT(tile.w, TileSizeOf(layout, SlotRole::HandTile, 0).w) << "a meld tile is smaller than a hand tile";
        const int expectedMeld[] = {0, 0, 0, 1, 1, 1, 1, 2, 2, 2};
        const int expectedPart[] = {0, 1, 2, 0, 1, 2, 3, 0, 1, 2};
        for (size_t i = 0; i < melds.size(); ++i) {
            EXPECT_EQ(melds[i].index, expectedMeld[i]);
            EXPECT_EQ(melds[i].part, expectedPart[i]);
            EXPECT_NEAR(melds[i].rect.w, tile.w, kLayoutTolerance);
            EXPECT_NEAR(melds[i].rect.y, melds[0].rect.y, kLayoutTolerance);
            if (i > 0) {
                const float gap = melds[i].rect.x - (melds[i - 1].rect.x + melds[i - 1].rect.w);
                EXPECT_NEAR(gap, melds[i].index == melds[i - 1].index ? 0.0f : kMeldGap, kLayoutTolerance);
            }
        }
        const Rect hand = BoundsOf(MakeTableLayout(input), SlotRole::HandTile, 0);
        EXPECT_GT(melds[0].rect.x, hand.x + hand.w);
    }

    TEST(TableLayoutTest, BonusTilesAreASmallRow) {
        TableInput input = QuietInput(0);
        input.bonusCount = {3, 2, 0, 8};
        const TableLayout layout = MakeTableLayout(input);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Vector<TileSlot> bonus = SlotsOf(layout, SlotRole::BonusTile, seat);
            ASSERT_EQ(static_cast<int>(bonus.size()), input.bonusCount[seat]);
            if (bonus.empty()) {
                continue;
            }
            const TileSize tile = ExpectOneTileSize(layout, SlotRole::BonusTile, seat);
            EXPECT_LT(tile.w, TileSizeOf(layout, SlotRole::HandTile, seat).w) << "a bonus tile is smaller than a hand tile";
            for (int i = 0; i < input.bonusCount[seat]; ++i) {
                EXPECT_EQ(bonus[i].index, i);
            }
        }
    }

    TEST(TableLayoutTest, TheWallIsOneStackPerTwoTilesAroundTheMiddle) {
        EXPECT_EQ(WallStackCount(0), 0);
        EXPECT_EQ(WallStackCount(-5), 0);
        EXPECT_EQ(WallStackCount(1), 1);
        EXPECT_EQ(WallStackCount(2), 1);
        EXPECT_EQ(WallStackCount(3), 2);
        EXPECT_EQ(WallStackCount(kWorstWall), kWallRingCells);
        EXPECT_EQ(WallStackCount(100000), kWallRingCells);
        EXPECT_EQ(kWallRingCells, kWorstWall / 2);
        for (const int remaining : {0, 1, 2, 3, 57, 92, 143, kWorstWall}) {
            TableInput input = QuietInput(2);
            input.wallRemaining = remaining;
            const Vector<TileSlot> wall = SlotsOf(MakeTableLayout(input), SlotRole::WallStack, 0);
            ASSERT_EQ(static_cast<int>(wall.size()), (remaining + 1) / 2) << "remaining " << remaining;
            for (size_t i = 0; i < wall.size(); ++i) {
                EXPECT_EQ(wall[i].index, static_cast<int>(i));
                for (size_t j = i + 1; j < wall.size(); ++j) {
                    EXPECT_FALSE(Overlaps(wall[i].rect, wall[j].rect, kLayoutTolerance)) << "stacks " << i << " and " << j;
                }
            }
        }
    }

    TEST(TableLayoutTest, TheWallRingIsAClosedLoopOfNeighbouringCells) {
        TableInput input = QuietInput(0);
        input.wallRemaining = kWorstWall;
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> wall = SlotsOf(layout, SlotRole::WallStack, 0);
        ASSERT_EQ(static_cast<int>(wall.size()), kWallRingCells);
        const TileSize stack = ExpectOneTileSize(layout, SlotRole::WallStack, 0);
        for (size_t i = 0; i < wall.size(); ++i) {
            const Rect& a = wall[i].rect;
            const Rect& b = wall[(i + 1) % wall.size()].rect;
            EXPECT_NEAR(std::abs(a.x - b.x) + std::abs(a.y - b.y), stack.w, kLayoutTolerance) << "cell " << i;
        }
    }

    TEST(TableLayoutTest, HitHandTileFindsTheTileAtItsCentreAndNothingOutside) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = MakeTableLayout(BusyInput(viewer));
            const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
            ASSERT_EQ(hand.size(), 14u);
            for (const TileSlot& slot : hand) {
                const Optional<int> hit = HitHandTile(layout, slot.rect.x + slot.rect.w / 2.0f, slot.rect.y + slot.rect.h / 2.0f);
                ASSERT_TRUE(hit.has_value());
                EXPECT_EQ(*hit, slot.index);
            }
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, viewer);
            EXPECT_FALSE(HitHandTile(layout, bounds.x - 1.0f, bounds.y + bounds.h / 2.0f).has_value());
            EXPECT_FALSE(HitHandTile(layout, bounds.x + bounds.w + 1.0f, bounds.y + bounds.h / 2.0f).has_value());
            EXPECT_FALSE(HitHandTile(layout, bounds.x + bounds.w / 2.0f, bounds.y - 1.0f).has_value());
            EXPECT_FALSE(HitHandTile(layout, bounds.x + bounds.w / 2.0f, layout.viewHeight + 1.0f).has_value());
            EXPECT_FALSE(HitHandTile(layout, -10.0f, -10.0f).has_value());
        }
    }

    TEST(TableLayoutTest, APointInTheGapBetweenTilesHitsTheNearestTile) {
        // the shipped layout has no gap in the hand row, so the rule is tried on a row with two gaps
        TableLayout layout;
        layout.viewer = 0;
        const float xs[] = {100.0f, 200.0f, 400.0f};
        for (int index = 0; index < 3; ++index) {
            layout.slots.push_back(TileSlot{Rect(xs[index], 600.0f, kViewerHandTileW, kViewerHandTileH), SlotRole::HandTile, 0, index});
        }
        const float y = 630.0f;
        // gap 1: 148..200, middle 174
        EXPECT_EQ(HitHandTile(layout, 160.0f, y), 0);
        EXPECT_EQ(HitHandTile(layout, 190.0f, y), 1);
        EXPECT_EQ(HitHandTile(layout, 174.0f, y), 1) << "on a tie the later tile";
        // gap 2: 248..400
        EXPECT_EQ(HitHandTile(layout, 300.0f, y), 1);
        EXPECT_EQ(HitHandTile(layout, 330.0f, y), 2);
        EXPECT_EQ(HitHandTile(layout, 160.0f, 668.0f), 0);
        EXPECT_FALSE(HitHandTile(layout, 160.0f, 599.0f).has_value());
    }

    TEST(TableLayoutTest, WhereTheHandIsSqueezedTheLaterOfTheNearestTilesWinsInTheMargin) {
        TableInput input = QuietInput(0);
        input.concealedCount[0] = 40;
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, 0);
        ASSERT_EQ(hand.size(), 40u);
        const float below = hand[0].rect.y + hand[0].rect.h + 2.0f;
        EXPECT_EQ(HitHandTile(layout, hand[10].rect.x + 0.5f, below), 10);
        EXPECT_EQ(HitHandTile(layout, hand.back().rect.x + hand.back().rect.w - 0.5f, below), 39);
    }

    TEST(TableLayoutTest, TheMarginUnderTheTilesAndTheWholeHeightOfTheStripHitTheTileAbove) {
        for (const ViewSize& size : kViewSizes) {
            const TableLayout layout = MakeTableLayout(BusyInput(0), size.width, size.height);
            const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, 0);
            ASSERT_EQ(hand.size(), 14u);
            // the bottom of the table fitted into the view: the table is centred, so there may be a bar under it
            const float fit = LayoutScale(size.width, size.height);
            const float viewBottom = (size.height + DesignHeightOf(ShapeOfView(size.width, size.height)) * fit) / 2.0f;
            for (const TileSlot& slot : hand) {
                const float x = slot.rect.x + slot.rect.w / 2.0f;
                EXPECT_EQ(HitHandTile(layout, x, slot.rect.y + 0.1f), slot.index) << "view " << size.width << "x" << size.height;
                EXPECT_EQ(HitHandTile(layout, x, slot.rect.y + slot.rect.h + 0.5f), slot.index) << "the margin under the tile";
                EXPECT_EQ(HitHandTile(layout, x, viewBottom - 0.1f), slot.index) << "the bottom of the view";
                EXPECT_FALSE(HitHandTile(layout, x, viewBottom + 0.1f).has_value()) << "under the view";
                EXPECT_FALSE(HitHandTile(layout, x, slot.rect.y - 0.1f).has_value()) << "above the tiles";
            }
        }
    }

    TEST(TableLayoutTest, TheHandStripStopsAtTheEdgesOfTheFirstAndTheLastTile) {
        const TableLayout layout = MakeTableLayout(BusyInput(0));
        const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, 0);
        ASSERT_EQ(hand.size(), 14u);
        const float y = hand[0].rect.y + hand[0].rect.h / 2.0f;
        EXPECT_FALSE(HitHandTile(layout, hand.front().rect.x - 0.5f, y).has_value());
        EXPECT_EQ(HitHandTile(layout, hand.front().rect.x + 0.1f, y), 0);
        EXPECT_EQ(HitHandTile(layout, hand.back().rect.x + hand.back().rect.w - 0.1f, y), 13);
        EXPECT_FALSE(HitHandTile(layout, hand.back().rect.x + hand.back().rect.w + 0.5f, y).has_value());
        const float below = hand[0].rect.y + hand[0].rect.h + 2.0f;
        EXPECT_FALSE(HitHandTile(layout, hand.front().rect.x - 0.5f, below).has_value());
        EXPECT_FALSE(HitHandTile(layout, hand.back().rect.x + hand.back().rect.w + 0.5f, below).has_value());
    }

    TEST(TableLayoutTest, NothingHitsWhereTheViewerHasNoHandTiles) {
        TableInput input = BusyInput(0);
        input.concealedCount[0] = 0;
        const TableLayout layout = MakeTableLayout(input);
        for (float x = 0.0f; x < kViewWidth; x += 16.0f) {
            for (float y = 0.0f; y < kViewHeight; y += 16.0f) {
                ASSERT_FALSE(HitHandTile(layout, x, y).has_value()) << x << "," << y;
            }
        }
    }

    TEST(TableLayoutTest, TheHitRegionOfTheHandReachesNeitherTheBonusRowNorTheMeldsNorAZone) {
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, kNoSeat), size.width, size.height);
                const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
                ASSERT_EQ(hand.size(), 14u);
                // the strip as the rule defines it, down to the bottom of the fitted view
                const Rect handBounds = BoundsOf(layout, SlotRole::HandTile, viewer);
                const float scale = handBounds.h / kViewerHandTileH;
                const Rect strip(handBounds.x, handBounds.y, handBounds.w, handBounds.h + 8.0f * scale);
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role == SlotRole::HandTile && slot.seat == viewer) {
                        continue;
                    }
                    if (slot.role == SlotRole::DiscardTile || slot.role == SlotRole::WallStack || slot.seat == viewer) {
                        EXPECT_FALSE(Overlaps(strip, slot.rect, kLayoutTolerance)) << "role " << static_cast<int>(slot.role) << " of seat " << slot.seat << " index " << slot.index;
                    }
                }
                for (const Rect& zone : PlateZones(layout)) {
                    EXPECT_FALSE(Overlaps(strip, zone, kLayoutTolerance));
                }
                EXPECT_FALSE(Overlaps(strip, layout.zones.centerPanel, kLayoutTolerance));
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role == SlotRole::HandTile && slot.seat == viewer) {
                        continue;
                    }
                    EXPECT_FALSE(HitHandTile(layout, slot.rect.x + slot.rect.w / 2.0f, slot.rect.y + slot.rect.h / 2.0f).has_value())
                        << "role " << static_cast<int>(slot.role) << " of seat " << slot.seat;
                }
            }
        }
    }

    TEST(TableLayoutTest, HitHandTileIgnoresEverythingButTheViewersHand) {
        const TableLayout layout = MakeTableLayout(WorstInput(0, 20, kNoSeat));
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::HandTile && slot.seat == 0) {
                continue;
            }
            const float x = slot.rect.x + slot.rect.w / 2.0f;
            const float y = slot.rect.y + slot.rect.h / 2.0f;
            const Optional<int> hit = HitHandTile(layout, x, y);
            if (hit) {
                ADD_FAILURE() << "a slot of role " << static_cast<int>(slot.role) << " of seat " << slot.seat << " hits hand tile " << *hit;
            }
        }
    }

    TEST(TableLayoutTest, WhereTilesOverlapTheLaterTileIsHit) {
        TableInput input = QuietInput(0);
        input.concealedCount[0] = 40;
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, 0);
        ASSERT_EQ(hand.size(), 40u);
        ASSERT_TRUE(Overlaps(hand[0].rect, hand[1].rect, kLayoutTolerance));
        // the point where tile 1 begins is over tile 0 too: the later one wins
        const Optional<int> hit = HitHandTile(layout, hand[1].rect.x + kLayoutTolerance, hand[1].rect.y + 1.0f);
        ASSERT_TRUE(hit.has_value());
        EXPECT_EQ(*hit, 1);
        const TileSlot& last = hand.back();
        EXPECT_EQ(HitHandTile(layout, last.rect.x + last.rect.w / 2.0f, last.rect.y + last.rect.h / 2.0f), 39);
        EXPECT_EQ(HitHandTile(layout, hand[0].rect.x + kLayoutTolerance, hand[0].rect.y + 1.0f), 0);
    }

    TEST(TableLayoutTest, TheLayoutIsDeterministic) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableInput input = WorstInput(viewer, 57, kNoSeat);
            ExpectSameSlots(MakeTableLayout(input), MakeTableLayout(input));
        }
    }

    TEST(TableLayoutTest, AViewerThatIsNoSeatIsLaidOutAsSeatZero) {
        for (const Seat viewer : {kNoSeat, 4, 100}) {
            TableInput input = WorstInput(0, 10, kNoSeat);
            const TableLayout expected = MakeTableLayout(input);
            input.viewer = viewer;
            const TableLayout layout = MakeTableLayout(input);
            EXPECT_EQ(layout.viewer, 0);
            ExpectSameSlots(expected, layout);
        }
    }

    TEST(TableLayoutTest, NegativeCountsLayOutNothing) {
        TableInput input;
        input.concealedCount = {-1, -5, 0, 0};
        input.bonusCount = {-2, 0, 0, 0};
        input.wallRemaining = -9;
        EXPECT_TRUE(MakeTableLayout(input).slots.empty());
    }

    // The claimed tile of an open set.

    namespace {

        Tile Parsed(StringView text) {
            return TryParse(text).value();
        }

        Meld ClaimedMeld(MeldKind kind, Seat from, StringView first, StringView claimed) {
            Meld meld = MakeMeld(kind);
            meld.first = Parsed(first);
            meld.claimed = Parsed(claimed);
            meld.from = from;
            meld.fromDiscard = true;
            return meld;
        }

        /// The edge of the claimed tile: rows the owner's screen position, columns the source is the next
        /// seat, across, the previous seat.
        Edge ExpectedEdge(int position, int offset) {
            constexpr Edge kTable[4][3] = {
                {Edge::Right, Edge::Top, Edge::Left},
                {Edge::Top, Edge::Left, Edge::Bottom},
                {Edge::Left, Edge::Bottom, Edge::Right},
                {Edge::Bottom, Edge::Right, Edge::Top},
            };
            return kTable[position][offset - 1];
        }

        /// The (part, edge) of every meld tile of `owner`'s meld `meld` that has an edge.
        Vector<Pair<int, Edge>> ClaimedTiles(const TableLayout& layout, Seat owner, int meld) {
            Vector<Pair<int, Edge>> found;
            for (const TileSlot& slot : SlotsOf(layout, SlotRole::MeldTile, owner)) {
                if (slot.index == meld && slot.claimEdge != Edge::None) {
                    found.emplace_back(slot.part, slot.claimEdge);
                }
            }
            return found;
        }

    }  // namespace

    TEST(TableLayoutTest, TheViewersHandStripOfTheWorstTableIsOneRowOf14Tiles) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, kNoSeat));
            const Rect hand = BoundsOf(layout, SlotRole::HandTile, viewer);
            const Rect melds = BoundsOf(layout, SlotRole::MeldTile, viewer);
            const TileSize tile = ExpectOneTileSize(layout, SlotRole::HandTile, viewer);
            EXPECT_NEAR(hand.w, static_cast<float>(kMaxConcealedTiles) * tile.w, kLayoutTolerance) << "14 tiles side by side, none left over";
            EXPECT_LE(hand.x + hand.w, melds.x + kLayoutTolerance);
            const Vector<TileSlot> tiles = SlotsOf(layout, SlotRole::HandTile, viewer);
            ASSERT_EQ(static_cast<int>(tiles.size()), kMaxConcealedTiles);
            for (size_t i = 1; i < tiles.size(); ++i) {
                EXPECT_NEAR(tiles[i].rect.x - tiles[i - 1].rect.x, tile.w, kLayoutTolerance) << "tile " << i;
            }
        }
    }

    TEST(TableLayoutTest, TheClaimedTileOfAPungOrKongFacesTheSeatItCameFrom) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (Seat owner = 0; owner < kSeatCount; ++owner) {
                for (const MeldKind kind : {MeldKind::Pung, MeldKind::Kong}) {
                    for (int offset = 1; offset < kSeatCount; ++offset) {
                        TableInput input = QuietInput(viewer);
                        input.melds[owner] = {MakeMeld(MeldKind::Pung), ClaimedMeld(kind, (owner + offset) % kSeatCount, "5p", "5p")};
                        const TableLayout layout = MakeTableLayout(input);
                        const int expectedPart = 3 - offset;  // the previous seat: first tile, across: middle, the next seat: last
                        const Vector<Pair<int, Edge>> claimed = ClaimedTiles(layout, owner, 1);
                        ASSERT_EQ(claimed.size(), 1u) << "viewer " << viewer << " owner " << owner << " offset " << offset;
                        EXPECT_EQ(claimed[0].first, expectedPart);
                        EXPECT_EQ(claimed[0].second, ExpectedEdge(SeatPosition(viewer, owner), offset)) << "viewer " << viewer << " owner " << owner << " offset " << offset;
                        EXPECT_TRUE(ClaimedTiles(layout, owner, 0).empty()) << "the meld that was not claimed";
                    }
                }
            }
        }
    }

    TEST(TableLayoutTest, TheClaimedTileOfAChowIsTheOneThatWasClaimedAndFacesThePreviousSeat) {
        const char* const kClaimed[] = {"4p", "5p", "6p"};
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (Seat owner = 0; owner < kSeatCount; ++owner) {
                for (int part = 0; part < 3; ++part) {
                    TableInput input = QuietInput(viewer);
                    input.melds[owner] = {ClaimedMeld(MeldKind::Chow, (owner + 3) % kSeatCount, "4p", kClaimed[part])};
                    const Vector<Pair<int, Edge>> claimed = ClaimedTiles(MakeTableLayout(input), owner, 0);
                    ASSERT_EQ(claimed.size(), 1u);
                    EXPECT_EQ(claimed[0].first, part);
                    EXPECT_EQ(claimed[0].second, ExpectedEdge(SeatPosition(viewer, owner), 3));
                }
            }
        }
    }

    TEST(TableLayoutTest, NoClaimedTileOnAConcealedKongAMeldNotFromADiscardOrACorruptOne) {
        TableInput input = QuietInput(0);
        Meld concealedKong = ClaimedMeld(MeldKind::Kong, 1, "5p", "5p");
        concealedKong.concealed = true;
        concealedKong.fromDiscard = false;
        Meld notFromDiscard = ClaimedMeld(MeldKind::Pung, 1, "5p", "5p");
        notFromDiscard.fromDiscard = false;
        Meld fromItself = ClaimedMeld(MeldKind::Pung, 0, "5p", "5p");
        Meld claimedOutsideTheChow = ClaimedMeld(MeldKind::Chow, 3, "4p", "9p");
        Meld noTile = MakeMeld(MeldKind::Chow);
        noTile.fromDiscard = true;
        noTile.from = 3;
        input.melds[0] = {concealedKong, notFromDiscard, fromItself, claimedOutsideTheChow, noTile};
        for (const TileSlot& slot : MakeTableLayout(input).slots) {
            EXPECT_EQ(slot.claimEdge, Edge::None) << "role " << static_cast<int>(slot.role) << " meld " << slot.index << " part " << slot.part;
        }
    }

    TEST(TableLayoutTest, AnUpgradedKongKeepsTheMarkOfItsPungAndAnyViewSizeKeepsTheEdges) {
        TableInput input = QuietInput(0);
        input.melds[2] = {ClaimedMeld(MeldKind::Kong, 1, "5p", "5p")};
        for (const ViewSize& size : kViewSizes) {
            const Vector<Pair<int, Edge>> claimed = ClaimedTiles(MakeTableLayout(input, size.width, size.height), 2, 0);
            ASSERT_EQ(claimed.size(), 1u);
            EXPECT_EQ(claimed[0].first, 0);
            EXPECT_EQ(claimed[0].second, Edge::Right);  // seat 2 is at the top for the viewer 0; the previous seat: right
        }
    }

    TEST(TableLayoutTest, BoundsOfMeldIsTheRectangleRoundTheTilesOfThatMeld) {
        TableInput input = QuietInput(0);
        input.melds[0] = {MakeMeld(MeldKind::Chow), MakeMeld(MeldKind::Kong)};
        input.melds[2] = {MakeMeld(MeldKind::Pung)};
        const TableLayout layout = MakeTableLayout(input);
        const Vector<TileSlot> melds = SlotsOf(layout, SlotRole::MeldTile, 0);
        ASSERT_EQ(melds.size(), 7u);
        const TileSize tile = ExpectOneTileSize(layout, SlotRole::MeldTile, 0);
        const Rect chow = BoundsOfMeld(layout, 0, 0);
        const Rect kong = BoundsOfMeld(layout, 0, 1);
        EXPECT_NEAR(chow.x, melds[0].rect.x, kLayoutTolerance);
        EXPECT_NEAR(chow.w, 3.0f * tile.w, kLayoutTolerance);
        EXPECT_NEAR(chow.h, tile.h, kLayoutTolerance);
        EXPECT_NEAR(kong.x, melds[3].rect.x, kLayoutTolerance);
        EXPECT_NEAR(kong.w, 4.0f * tile.w, kLayoutTolerance);
        EXPECT_FALSE(Overlaps(chow, kong, kLayoutTolerance));
        const TileSize topTile = ExpectOneTileSize(layout, SlotRole::MeldTile, 2);
        EXPECT_NEAR(BoundsOfMeld(layout, 2, 0).w, 3.0f * topTile.w, kLayoutTolerance);
        input.melds[1] = {MakeMeld(MeldKind::Pung)};
        const TableLayout withColumn = MakeTableLayout(input);
        const TileSize sideTile = ExpectOneTileSize(withColumn, SlotRole::MeldTile, 1);
        const Rect column = BoundsOfMeld(withColumn, 1, 0);
        EXPECT_NEAR(column.h, 3.0f * sideTile.w, kLayoutTolerance);
        EXPECT_NEAR(column.w, sideTile.h, kLayoutTolerance);
    }

    TEST(TableLayoutTest, BoundsOfMeldIsEmptyWhenThereIsNoSuchMeld) {
        TableInput input = QuietInput(0);
        input.melds[0] = {MakeMeld(MeldKind::Pung)};
        const TableLayout layout = MakeTableLayout(input);
        EXPECT_TRUE(BoundsOfMeld(layout, 0, 1).IsEmpty());
        EXPECT_TRUE(BoundsOfMeld(layout, 0, -1).IsEmpty());
        EXPECT_TRUE(BoundsOfMeld(layout, 1, 0).IsEmpty());
        EXPECT_TRUE(BoundsOfMeld(layout, kNoSeat, 0).IsEmpty());
    }

    // The turned side seats.

    TEST(TableLayoutTest, TheTilesOfTheSideSeatsAreTurnedAndWiderThanHighTheOthersAreUpright) {
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, kNoSeat), size.width, size.height);
                for (const TileSlot& slot : layout.slots) {
                    const int position = slot.role == SlotRole::WallStack ? 0 : SeatPosition(viewer, slot.seat);
                    const float expected = position == 3 ? kLeftSeatRotation : position == 1 ? kRightSeatRotation : 0.0f;
                    EXPECT_EQ(slot.rotation, expected) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                    if (position == 1 || position == 3) {
                        EXPECT_GT(slot.rect.w, slot.rect.h) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                    } else if (slot.role != SlotRole::WallStack) {
                        EXPECT_LT(slot.rect.w, slot.rect.h);
                    }
                }
            }
        }
        EXPECT_EQ(kLeftSeatRotation, 90.0f);
        EXPECT_EQ(kRightSeatRotation, 270.0f);
    }

    TEST(TableLayoutTest, TheSideStripsRunDownTheScreenWithThePitchOfTheTurnedTile) {
        TableInput input = QuietInput(0);
        input.concealedCount = {13, 13, 13, 13};
        input.bonusCount = {0, 3, 0, 3};
        input.melds[1] = {MakeMeld(MeldKind::Pung), MakeMeld(MeldKind::Chow)};
        input.melds[3] = {MakeMeld(MeldKind::Kong), MakeMeld(MeldKind::Pung)};
        const TableLayout layout = MakeTableLayout(input);
        for (const Seat seat : {1, 3}) {
            const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, seat);
            ASSERT_EQ(hand.size(), 13u);
            const TileSize handTile = ExpectOneTileSize(layout, SlotRole::HandTile, seat);
            for (size_t i = 0; i < hand.size(); ++i) {
                EXPECT_NEAR(hand[i].rect.w, handTile.h, kLayoutTolerance) << "seat " << seat << ": the tile lies on its side";
                EXPECT_NEAR(hand[i].rect.h, handTile.w, kLayoutTolerance);
                EXPECT_NEAR(hand[i].rect.x, hand[0].rect.x, kLayoutTolerance);
                if (i > 0) {
                    EXPECT_NEAR(hand[i].rect.y - hand[i - 1].rect.y, hand[i].rect.h, kLayoutTolerance) << "the pitch is the height of the turned tile";
                }
            }
            const Vector<TileSlot> bonus = SlotsOf(layout, SlotRole::BonusTile, seat);
            ASSERT_EQ(bonus.size(), 3u);
            ExpectOneTileSize(layout, SlotRole::BonusTile, seat);
            for (size_t i = 1; i < bonus.size(); ++i) {
                EXPECT_NEAR(bonus[i].rect.x, bonus[0].rect.x, kLayoutTolerance);
                EXPECT_NEAR(bonus[i].rect.y - bonus[i - 1].rect.y, bonus[i].rect.h, kLayoutTolerance);
            }
            const Vector<TileSlot> melds = SlotsOf(layout, SlotRole::MeldTile, seat);
            ASSERT_GE(melds.size(), 6u);
            ExpectOneTileSize(layout, SlotRole::MeldTile, seat);
            for (size_t i = 1; i < melds.size(); ++i) {
                EXPECT_NEAR(melds[i].rect.x, melds[0].rect.x, kLayoutTolerance);
                EXPECT_NEAR(melds[i].rect.w, melds[0].rect.w, kLayoutTolerance);
                const float gap = melds[i].rect.y - (melds[i - 1].rect.y + melds[i - 1].rect.h);
                EXPECT_NEAR(gap, melds[i].index == melds[i - 1].index ? 0.0f : kMeldGap, kLayoutTolerance) << "seat " << seat << " tile " << i;
            }
        }
    }

    TEST(TableLayoutTest, TheSideColumnsLieHandMeldsBonusBlockFromTheEdgeInwardsAndTheBlockIsAsLaid) {
        const TableLayout layout = MakeTableLayout(BusyInput(0));
        const Rect leftHand = BoundsOf(layout, SlotRole::HandTile, 3);
        const Rect leftMelds = BoundsOf(layout, SlotRole::MeldTile, 3);
        const Rect leftBonus = BoundsOf(layout, SlotRole::BonusTile, 3);
        const Rect rightHand = BoundsOf(layout, SlotRole::HandTile, 1);
        const Rect rightMelds = BoundsOf(layout, SlotRole::MeldTile, 1);
        const Rect rightBonus = BoundsOf(layout, SlotRole::BonusTile, 1);
        EXPECT_LT(leftHand.x + leftHand.w, leftMelds.x);
        EXPECT_LT(leftMelds.x + leftMelds.w, leftBonus.x);
        EXPECT_LT(leftBonus.x + leftBonus.w, layout.zones.discards[3].x);
        EXPECT_GT(rightHand.x, rightMelds.x + rightMelds.w);
        EXPECT_GT(rightMelds.x, rightBonus.x + rightBonus.w);
        EXPECT_GT(rightBonus.x, layout.zones.discards[1].x + layout.zones.discards[1].w);
        // the block holds six by five tiles, turned for the side seats
        const TableLayout worstLayout = MakeTableLayout(WorstInput(0, kWorstPile, kNoSeat));
        for (const Seat seat : {1, 3}) {
            const TileSize tile = ExpectOneTileSize(worstLayout, SlotRole::DiscardTile, seat);
            EXPECT_GE(worstLayout.zones.discards[seat].w, tile.h * kDiscardRowCapacity - kLayoutTolerance);
            EXPECT_GE(worstLayout.zones.discards[seat].h, tile.w * kDiscardsPerRow - kLayoutTolerance);
        }
        const TileSize bottom = ExpectOneTileSize(worstLayout, SlotRole::DiscardTile, 0);
        EXPECT_GE(worstLayout.zones.discards[0].w, bottom.w * kDiscardsPerRow - kLayoutTolerance);
        const TileSize top = ExpectOneTileSize(worstLayout, SlotRole::DiscardTile, 2);
        EXPECT_GE(worstLayout.zones.discards[2].w, top.w * kDiscardsPerRow - kLayoutTolerance);
        EXPECT_GE(worstLayout.zones.discards[2].h, top.h * kDiscardRowCapacity - kLayoutTolerance);
    }

    TEST(TableLayoutTest, TheUprightRectangleOfATurnedSlotSwapsWidthAndHeightAboutTheCentre) {
        const Rect screen(100.0f, 50.0f, 32.0f, 24.0f);
        for (const float rotation : {90.0f, 270.0f, -90.0f, -270.0f, 450.0f}) {
            const Rect upright = UprightRect(screen, rotation);
            EXPECT_EQ(upright.w, 24.0f) << rotation;
            EXPECT_EQ(upright.h, 32.0f) << rotation;
            EXPECT_NEAR(RectCentreX(upright), RectCentreX(screen), kLayoutTolerance) << rotation;
            EXPECT_NEAR(RectCentreY(upright), RectCentreY(screen), kLayoutTolerance) << rotation;
        }
        EXPECT_EQ(RectCentreX(screen), 116.0f);
        EXPECT_EQ(RectCentreY(screen), 62.0f);
        for (const float rotation : {0.0f, 180.0f, 360.0f, 45.0f, std::nanf("")}) {
            const Rect upright = UprightRect(screen, rotation);
            EXPECT_EQ(upright.x, screen.x);
            EXPECT_EQ(upright.y, screen.y);
            EXPECT_EQ(upright.w, screen.w);
            EXPECT_EQ(upright.h, screen.h);
        }
    }

    TEST(TableLayoutTest, TheUprightRectangleOfASideSlotIsTheTileAsDesignedTurnedBackAboutItsCentre) {
        const TableLayout layout = MakeTableLayout(QuietInput(0));
        for (const TileSlot& slot : SlotsOf(layout, SlotRole::HandTile, 1)) {
            const Rect upright = UprightRect(slot.rect, slot.rotation);
            EXPECT_EQ(upright.w, slot.rect.h) << "the tile as designed, on its side on the screen";
            EXPECT_EQ(upright.h, slot.rect.w);
            ExpectAtlasProportions(TileSize{upright.w, upright.h});
            EXPECT_GE(upright.w, static_cast<float>(MinTileWOf(layout, SlotRole::HandTile, 1)));
        }
        for (const TileSlot& slot : SlotsOf(layout, SlotRole::HandTile, 2)) {
            EXPECT_EQ(UprightRect(slot.rect, slot.rotation).x, slot.rect.x);
        }
    }

    // The phone profile: the viewer's hand large, one row across the view.

    namespace {

        /// The widths the phone profile is tried at: the desktop tile (the least), two in between, the widest it holds.
        const float kPhoneTileWidths[] = {kViewerHandTileW, 70.0f, 77.0f, kPhoneHandTileMaxW};

        TableInput PhoneInput(TableInput input, float handTileW) {
            input.profile = TableProfile{true, handTileW};
            return input;
        }

        /// Every table the phone profile has to hold for `viewer`: the worst ones (the pile of each seat and spread), a busy and a quiet one.
        Vector<TableInput> PhoneTables(Seat viewer, float handTileW) {
            Vector<TableInput> tables;
            for (const Seat discardSeat : {kNoSeat, 0, 1, 2, 3}) {
                tables.push_back(PhoneInput(WorstInput(viewer, kWorstPile, discardSeat), handTileW));
            }
            tables.push_back(PhoneInput(BusyInput(viewer), handTileW));
            tables.push_back(PhoneInput(QuietInput(viewer), handTileW));
            return tables;
        }

        /// The slots of every seat but `viewer`, and the wall, in layout order.
        Vector<TileSlot> SlotsApartFromTheViewers(const TableLayout& layout) {
            Vector<TileSlot> found;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::WallStack || slot.seat != layout.viewer) {
                    found.push_back(slot);
                }
            }
            return found;
        }

    }  // namespace

    TEST(TableLayoutTest, TheDefaultLayoutIsTheExplicitDesktopOneWhateverTheTileWidthOfAnUnusedPhoneProfile) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const TableInput& input : {WorstInput(viewer, kWorstPile, kNoSeat), BusyInput(viewer), QuietInput(viewer)}) {
                const TableLayout layout = MakeTableLayout(input);
                EXPECT_FALSE(layout.profile.phone);
                EXPECT_EQ(layout.profile.handTileW, kViewerHandTileW);
                for (const TableProfile& profile : {TableProfile{false, kViewerHandTileW}, TableProfile{false, 70.0f}, TableProfile{false, 0.0f}}) {
                    TableInput explicitInput = input;
                    explicitInput.profile = profile;
                    const TableLayout other = MakeTableLayout(explicitInput);
                    ExpectSameSlots(layout, other);
                    EXPECT_EQ(other.profile, TableProfile{});
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        EXPECT_TRUE(SameRect(layout.zones.discards[seat], other.zones.discards[seat], kLayoutTolerance));
                        EXPECT_TRUE(SameRect(layout.zones.seatPlates[seat], other.zones.seatPlates[seat], kLayoutTolerance));
                    }
                    EXPECT_TRUE(SameRect(layout.zones.wall, other.zones.wall, kLayoutTolerance));
                    EXPECT_TRUE(SameRect(layout.zones.centerPanel, other.zones.centerPanel, kLayoutTolerance));
                }
            }
        }
    }

    TEST(TableLayoutTest, ThePhoneProfileKeepsEveryZoneSoundAndEveryPlateClearAtEveryTileWidthForEveryViewer) {
        for (const float handTileW : kPhoneTileWidths) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const TableInput& input : PhoneTables(viewer, handTileW)) {
                    const TableLayout layout = MakeTableLayout(input);
                    ASSERT_TRUE(layout.profile.phone);
                    ASSERT_NO_FATAL_FAILURE(ExpectZonesAreSound(layout)) << "width " << handTileW << " viewer " << viewer;
                    ASSERT_NO_FATAL_FAILURE(ExpectSeatPlatesAreSound(layout, 1.0f)) << "width " << handTileW << " viewer " << viewer;
                    ASSERT_NO_FATAL_FAILURE(ExpectSlotsInsideTheView(layout)) << "width " << handTileW << " viewer " << viewer;
                    ASSERT_NO_FATAL_FAILURE(ExpectNoZoneOverlaps(layout)) << "width " << handTileW << " viewer " << viewer;
                }
            }
        }
    }

    TEST(TableLayoutTest, ThePhoneProfileHoldsTheSqueezedWorstTableAtEveryViewSizeToo) {
        TableInput input = WorstInput(0, kWorstPile, 0);
        input.profile = TableProfile{true, kPhoneHandTileMaxW};
        for (const ViewSize& size : kViewSizes) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                input.viewer = viewer;
                const TableLayout layout = MakeTableLayout(input, size.width, size.height);
                ASSERT_NO_FATAL_FAILURE(ExpectZonesAreSound(layout)) << "view " << size.width << "x" << size.height << " viewer " << viewer;
                ASSERT_NO_FATAL_FAILURE(ExpectSlotsInsideTheView(layout));
                ASSERT_NO_FATAL_FAILURE(ExpectNoZoneOverlaps(layout));
                ASSERT_NO_FATAL_FAILURE(ExpectSeatPlatesAreSound(layout, LayoutScale(size.width, size.height)));
            }
        }
    }

    TEST(TableLayoutTest, ThePhoneHandIsOneRowOfFourteenTilesOfTheWidthAskedForSideBySideFromTheLeft) {
        for (const float handTileW : kPhoneTileWidths) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableLayout layout = MakeTableLayout(PhoneInput(WorstInput(viewer, kWorstPile, kNoSeat), handTileW));
                const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
                ASSERT_EQ(static_cast<int>(hand.size()), kMaxConcealedTiles);
                for (int i = 0; i < kMaxConcealedTiles; ++i) {
                    EXPECT_EQ(hand[i].index, i);
                    EXPECT_NEAR(hand[i].rect.w, handTileW, kLayoutTolerance);
                    EXPECT_NEAR(hand[i].rect.h, handTileW * 4.0f / 3.0f, kLayoutTolerance) << "a tile of the atlas is 3 : 4";
                    EXPECT_NEAR(hand[i].rect.y, hand[0].rect.y, kLayoutTolerance);
                    if (i > 0) {
                        EXPECT_NEAR(hand[i].rect.x, hand[i - 1].rect.x + hand[i - 1].rect.w, kLayoutTolerance) << "side by side as on the desktop, width " << handTileW;
                    }
                    EXPECT_EQ(HitHandTile(layout, RectCentreX(hand[i].rect), RectCentreY(hand[i].rect)), i);
                }
                const Rect bounds = BoundsOf(layout, SlotRole::HandTile, viewer);
                EXPECT_NEAR(bounds.x, static_cast<float>(kRimWidth + kRackPadding), kLayoutTolerance) << "from the left, the rack past the hand ends at the rim";
                EXPECT_LE(bounds.x + bounds.w, kViewWidth - kRimWidth - kRackPadding + kLayoutTolerance);
                EXPECT_NEAR(bounds.y + bounds.h, kViewHeight - kRimWidth, kLayoutTolerance) << "the hand rests on the rim";
            }
        }
    }

    TEST(TableLayoutTest, AShortPhoneHandKeepsItsTilesWhereTheFullOneHasThem) {
        for (const int count : {1, 13}) {
            TableInput input = PhoneInput(QuietInput(0), 70.0f);
            const Vector<TileSlot> full = SlotsOf(MakeTableLayout(input), SlotRole::HandTile, 0);
            input.concealedCount[0] = count;
            const Vector<TileSlot> hand = SlotsOf(MakeTableLayout(input), SlotRole::HandTile, 0);
            ASSERT_EQ(static_cast<int>(hand.size()), count);
            ASSERT_GE(static_cast<int>(full.size()), count);
            for (int i = 0; i < count; ++i) {
                EXPECT_NEAR(hand[i].rect.x, full[i].rect.x, kLayoutTolerance);
            }
        }
        TableInput input = PhoneInput(QuietInput(0), kPhoneHandTileMaxW);
        input.concealedCount[0] = 40;
        const Rect bounds = BoundsOf(MakeTableLayout(input), SlotRole::HandTile, 0);
        EXPECT_LE(bounds.x + bounds.w, kViewWidth - kRimWidth - kRackPadding + kLayoutTolerance);
    }

    TEST(TableLayoutTest, ThePhoneProfileLeavesTheOpponentsTheWallAndTheCentrePanelWhereTheyAre) {
        for (const float handTileW : kPhoneTileWidths) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableInput desktopInput = WorstInput(viewer, kWorstPile, kNoSeat);
                const TableLayout desktop = MakeTableLayout(desktopInput);
                const TableLayout phone = MakeTableLayout(PhoneInput(desktopInput, handTileW));
                const Vector<TileSlot> expected = SlotsApartFromTheViewers(desktop);
                const Vector<TileSlot> slots = SlotsApartFromTheViewers(phone);
                ASSERT_EQ(expected.size(), slots.size());
                for (size_t i = 0; i < expected.size(); ++i) {
                    EXPECT_TRUE(SameRect(expected[i].rect, slots[i].rect, kLayoutTolerance)) << "slot " << i << " of seat " << expected[i].seat << " viewer " << viewer;
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (seat != viewer) {
                        EXPECT_TRUE(SameRect(desktop.zones.discards[seat], phone.zones.discards[seat], kLayoutTolerance)) << "seat " << seat;
                        EXPECT_TRUE(SameRect(desktop.zones.seatPlates[seat], phone.zones.seatPlates[seat], kLayoutTolerance)) << "seat " << seat;
                    }
                }
                EXPECT_TRUE(SameRect(desktop.zones.wall, phone.zones.wall, kLayoutTolerance));
                EXPECT_TRUE(SameRect(desktop.zones.centerPanel, phone.zones.centerPanel, kLayoutTolerance));
            }
        }
    }

    TEST(TableLayoutTest, ThePhoneMeldsAndBonusTilesLieInARowAboveTheHandRightOfTheBottomPlate) {
        for (const float handTileW : kPhoneTileWidths) {
            const TableLayout layout = MakeTableLayout(PhoneInput(WorstInput(2, kWorstPile, kNoSeat), handTileW));
            const Rect hand = BoundsOf(layout, SlotRole::HandTile, 2);
            const Rect melds = BoundsOf(layout, SlotRole::MeldTile, 2);
            const Rect bonus = BoundsOf(layout, SlotRole::BonusTile, 2);
            const Rect& plate = layout.zones.seatPlates[2];
            const Rect& discards = layout.zones.discards[2];
            EXPECT_LE(melds.y + melds.h, hand.y + kLayoutTolerance);
            EXPECT_LE(bonus.y + bonus.h, hand.y + kLayoutTolerance);
            EXPECT_GE(bonus.x, plate.x + plate.w);
            EXPECT_GE(melds.x, bonus.x + bonus.w);
            EXPECT_LE(discards.y + discards.h, melds.y + kLayoutTolerance) << "the discards end above the row";
            EXPECT_LE(discards.y + discards.h, bonus.y + kLayoutTolerance);
            EXPECT_GE(discards.y, layout.zones.wall.y + layout.zones.wall.h - kLayoutTolerance) << "and start below the wall ring";
            EXPECT_LT(discards.h, MakeTableLayout(WorstInput(2, kWorstPile, kNoSeat)).zones.discards[2].h) << "the lower block is lower than the desktop one";
            EXPECT_LE(plate.y + plate.h, kViewHeight - kRimWidth - kPhoneHandTileMaxW * 4.0f / 3.0f + kLayoutTolerance) << "the plate ends where the tallest hand tile starts";
        }
    }

    TEST(TableLayoutTest, ThePhoneDiscardsOfTheViewerRestInTheirLowerBlockAndSqueezeBeforeLeavingIt) {
        for (const int pile : {1, 6, 18, 19, 40, kWorstPile}) {
            const TableLayout layout = MakeTableLayout(PhoneInput(WorstInput(0, pile, 0), kPhoneHandTileMaxW));
            const Rect& zone = layout.zones.discards[0];
            const Vector<TileSlot> discards = SlotsOf(layout, SlotRole::DiscardTile, 0);
            ASSERT_EQ(static_cast<int>(discards.size()), pile);
            for (const TileSlot& slot : discards) {
                EXPECT_TRUE(Holds(zone, slot.rect, kLayoutTolerance)) << "pile " << pile << " tile " << slot.index;
            }
            EXPECT_NEAR(discards[0].rect.x, zone.x, kLayoutTolerance);
            EXPECT_NEAR(discards[0].rect.y, zone.y, kLayoutTolerance);
            if (pile > kDiscardsPerRow) {
                EXPECT_LE(discards[kDiscardsPerRow].rect.y - discards[0].rect.y, discards[0].rect.h + kLayoutTolerance) << "a row pitch is at most a tile's height";
            }
        }
        // three rows lie as the desktop block's rows do, without overlap: the block is as high as its three rows
        const Vector<TileSlot> three = SlotsOf(MakeTableLayout(PhoneInput(WorstInput(0, 18, 0), kPhoneHandTileMaxW)), SlotRole::DiscardTile, 0);
        ASSERT_GT(three.size(), static_cast<size_t>(kDiscardsPerRow));
        EXPECT_NEAR(three[kDiscardsPerRow].rect.y - three[0].rect.y, three[0].rect.h, kLayoutTolerance);
    }

    TEST(TableLayoutTest, ThePhoneTileWidthIsClampedBetweenTheDesktopTileAndTheWidestTheViewHolds) {
        EXPECT_EQ(MakeTableLayout(PhoneInput(QuietInput(0), 500.0f)).profile, (TableProfile{true, kPhoneHandTileMaxW}));
        EXPECT_EQ(MakeTableLayout(PhoneInput(QuietInput(0), 10.0f)).profile, (TableProfile{true, kViewerHandTileW}));
        EXPECT_EQ(MakeTableLayout(PhoneInput(QuietInput(0), std::nanf(""))).profile, (TableProfile{true, kViewerHandTileW}));
        EXPECT_EQ(MakeTableLayout(PhoneInput(QuietInput(0), 70.0f)).profile, (TableProfile{true, 70.0f}));
        ExpectSameSlots(MakeTableLayout(PhoneInput(WorstInput(1, 30, kNoSeat), 500.0f)), MakeTableLayout(PhoneInput(WorstInput(1, 30, kNoSeat), kPhoneHandTileMaxW)));
    }

    TEST(TableLayoutTest, TheShapeOfAViewIsPortraitNarrowWideOrLandscapeByItsAspect) {
        EXPECT_EQ(ShapeOfView(kViewWidth, kViewHeight), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(1920.0f, 1080.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(kPortraitViewWidth, kPortraitViewHeight), TableShape::Portrait);
        EXPECT_EQ(ShapeOfView(480.0f, 480.0f), TableShape::Portrait) << "a square is portrait, as `orientation:portrait`";
        EXPECT_EQ(ShapeOfView(480.0f, 479.0f), TableShape::Narrow) << "just under a square is the narrowest landscape";
        EXPECT_EQ(ShapeOfView(390.0f, 844.0f), TableShape::Portrait);
        EXPECT_EQ(ShapeOfView(1024.0f, 768.0f), TableShape::Narrow) << "4:3";
        EXPECT_EQ(ShapeOfView(1200.0f, 800.0f), TableShape::Narrow) << "3:2";
        EXPECT_EQ(ShapeOfView(1280.0f, 1024.0f), TableShape::Narrow) << "5:4";
        EXPECT_EQ(ShapeOfView(kNarrowViewWidth, kNarrowViewHeight), TableShape::Narrow);
        EXPECT_EQ(ShapeOfView(1500.0f, 1000.0f), TableShape::Narrow) << "3:2 again";
        EXPECT_EQ(ShapeOfView(1600.0f, 1000.0f), TableShape::Landscape) << "16:10 is not narrow";
        EXPECT_EQ(ShapeOfView(1999.0f, 1000.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(2000.0f, 1000.0f), TableShape::Wide) << "the boundary is wide, as `minAspect:2`";
        EXPECT_EQ(ShapeOfView(2560.0f, 1080.0f), TableShape::Wide);
        EXPECT_EQ(ShapeOfView(3200.0f, 900.0f), TableShape::Wide);
        EXPECT_EQ(ShapeOfView(kWideViewWidth, kViewHeight), TableShape::Wide);
        EXPECT_EQ(ShapeOfView(915.0f, 330.0f), TableShape::Wide) << "a landscape phone";
    }

    TEST(TableLayoutTest, AViewThatIsNotPositiveIsLandscape) {
        EXPECT_EQ(ShapeOfView(0.0f, 0.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(0.0f, 100.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(100.0f, 0.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(-5.0f, -1.0f), TableShape::Landscape) << "-1 >= -5, still not a view";
        EXPECT_EQ(ShapeOfView(-100.0f, 50.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfView(std::nanf(""), 100.0f), TableShape::Landscape);
    }

    TEST(TableLayoutTest, TheShapeOfAnOutputIsTheShapeOfAViewOfThatSize) {
        const ViewSize outputs[] = {{1280.0f, 720.0f},  {720.0f, 1280.0f},  {480.0f, 480.0f},   {1.0f, 1.0f},      {0.0f, 0.0f},     {390.0f, 844.0f},
                                    {2560.0f, 1080.0f}, {2000.0f, 1000.0f}, {1600.0f, 1000.0f}, {1024.0f, 768.0f}, {1200.0f, 800.0f}};
        for (const ViewSize& output : outputs) {
            EXPECT_EQ(ShapeOfOutput(output.width, output.height), ShapeOfView(output.width, output.height)) << output.width << " x " << output.height;
        }
        EXPECT_EQ(ShapeOfOutput(1.0f, 1.0f), TableShape::Portrait);
        EXPECT_EQ(ShapeOfOutput(0.0f, 0.0f), TableShape::Landscape);
        EXPECT_EQ(ShapeOfOutput(2560.0f, 1080.0f), TableShape::Wide);
        EXPECT_EQ(ShapeOfOutput(1024.0f, 768.0f), TableShape::Narrow);
    }

    TEST(TableLayoutTest, TheDesignOfAShapeIsItsViewSize) {
        EXPECT_EQ(DesignWidthOf(TableShape::Landscape), kViewWidth);
        EXPECT_EQ(DesignHeightOf(TableShape::Landscape), kViewHeight);
        EXPECT_EQ(DesignWidthOf(TableShape::Portrait), 720.0f);
        EXPECT_EQ(DesignHeightOf(TableShape::Portrait), 1280.0f);
        EXPECT_EQ(DesignWidthOf(TableShape::Wide), 1560.0f);
        EXPECT_EQ(DesignHeightOf(TableShape::Wide), kViewHeight);
        EXPECT_EQ(kWideWingWidth, 140.0f);
        EXPECT_EQ(DesignWidthOf(TableShape::Narrow), 1080.0f);
        EXPECT_EQ(DesignHeightOf(TableShape::Narrow), 768.0f);
        EXPECT_EQ(ShapeOfView(DesignWidthOf(TableShape::Narrow), DesignHeightOf(TableShape::Narrow)), TableShape::Narrow);
        for (const TableShape shape : {TableShape::Landscape, TableShape::Portrait, TableShape::Wide, TableShape::Narrow}) {
            EXPECT_EQ(ShapeOfView(DesignWidthOf(shape), DesignHeightOf(shape)), shape) << "each design size maps to its own shape";
        }
        EXPECT_FALSE(IsLandscapeLike(TableShape::Narrow));
        EXPECT_EQ(ShapeOfView(DesignWidthOf(TableShape::Wide), DesignHeightOf(TableShape::Wide)), TableShape::Wide);
        EXPECT_TRUE(IsLandscapeLike(TableShape::Landscape));
        EXPECT_TRUE(IsLandscapeLike(TableShape::Wide));
        EXPECT_FALSE(IsLandscapeLike(TableShape::Portrait));
    }

    TEST(TableLayoutTest, TheLayoutScaleFitsTheDesignOfTheShapeOfTheViewIntoIt) {
        EXPECT_FLOAT_EQ(LayoutScale(kViewWidth, kViewHeight), 1.0f);
        EXPECT_FLOAT_EQ(LayoutScale(640.0f, 360.0f), 0.5f);
        EXPECT_FLOAT_EQ(LayoutScale(1000.0f, 400.0f), 400.0f / 720.0f) << "height limited";
        EXPECT_FLOAT_EQ(LayoutScale(kPortraitViewWidth, kPortraitViewHeight), 1.0f);
        EXPECT_FLOAT_EQ(LayoutScale(360.0f, 640.0f), 0.5f);
        EXPECT_FLOAT_EQ(LayoutScale(390.0f, 844.0f), 390.0f / 720.0f) << "width limited";
        EXPECT_FLOAT_EQ(LayoutScale(800.0f, 800.0f), 800.0f / 1280.0f) << "a square is portrait: the height limits";
        EXPECT_FLOAT_EQ(LayoutScale(kWideViewWidth, kViewHeight), 1.0f);
        EXPECT_FLOAT_EQ(LayoutScale(kNarrowViewWidth, kNarrowViewHeight), 1.0f);
        EXPECT_FLOAT_EQ(LayoutScale(1024.0f, 768.0f), 1024.0f / 1080.0f) << "4:3: the width limits";
        EXPECT_FLOAT_EQ(LayoutScale(1200.0f, 800.0f), 800.0f / 768.0f) << "3:2: the height limits";
        EXPECT_FLOAT_EQ(LayoutScale(640.0f, 480.0f), 640.0f / 1080.0f);
        EXPECT_FLOAT_EQ(LayoutScale(2560.0f, 1080.0f), 1.5f) << "wide: the height limits";
        EXPECT_FLOAT_EQ(LayoutScale(1000.0f, 400.0f), 400.0f / 720.0f);
        EXPECT_FLOAT_EQ(LayoutScale(915.0f, 330.0f), 330.0f / 720.0f) << "a landscape phone is wider than 19.5:9: the height limits";
        EXPECT_FLOAT_EQ(LayoutScale(2000.0f, 1000.0f), 2000.0f / 1560.0f) << "the boundary of the wide view is narrower than 19.5:9: the width limits";
        EXPECT_EQ(LayoutScale(0.0f, 720.0f), 0.0f);
        EXPECT_EQ(LayoutScale(1280.0f, -1.0f), 0.0f);
        EXPECT_EQ(LayoutScale(std::nanf(""), 720.0f), 0.0f);
    }

    // The two shapes.

    namespace {

        TableLayout InPortrait(const TableInput& input) {
            return MakeTableLayout(input, kPortraitViewWidth, kPortraitViewHeight);
        }

        TableLayout InLandscape(const TableInput& input) {
            return MakeTableLayout(input, kViewWidth, kViewHeight);
        }

        const TableInput kAllTables[] = {
            WorstInput(0, kWorstPile, kNoSeat), WorstInput(0, kWorstPile, 0), WorstInput(0, kWorstPile, 1), WorstInput(0, kWorstPile, 2), WorstInput(0, kWorstPile, 3), BusyInput(0), QuietInput(0)};

        TableInput WithViewer(TableInput input, Seat viewer) {
            input.viewer = viewer;
            return input;
        }

    }  // namespace

    TEST(TableLayoutTest, TheLayoutRecordsTheShapeOfItsView) {
        for (const ViewSize& size : kViewSizes) {
            EXPECT_EQ(MakeTableLayout(QuietInput(0), size.width, size.height).shape, ShapeOfView(size.width, size.height)) << size.width << "x" << size.height;
        }
        EXPECT_EQ(InLandscape(QuietInput(0)).shape, TableShape::Landscape);
        EXPECT_EQ(InPortrait(QuietInput(0)).shape, TableShape::Portrait);
        EXPECT_EQ(MakeTableLayout(QuietInput(0), 480.0f, 480.0f).shape, TableShape::Portrait);
        EXPECT_EQ(MakeTableLayout(QuietInput(0), 0.0f, 0.0f).shape, TableShape::Landscape);
    }

    TEST(TableLayoutTest, TheWideLayoutIsTheLandscapeOneShiftedByTheWingAtTheScaleOfTheView) {
        const auto expectShifted = [](const TableInput& input, float width, float height) {
            const TableShape shape = ShapeOfView(width, height);
            ASSERT_EQ(shape, TableShape::Wide) << width << "x" << height;
            const TableLayout landscape = InLandscape(input);
            const TableLayout wide = MakeTableLayout(input, width, height);
            const float scale = LayoutScale(width, height);
            const float offsetX = (width - kWideViewWidth * scale) / 2.0f + kWideWingWidth * scale;
            const float offsetY = (height - kViewHeight * scale) / 2.0f;
            const auto expectRect = [&](const Rect& actual, const Rect& expected, const char* what) {
                EXPECT_NEAR(actual.x, offsetX + expected.x * scale, kLayoutTolerance) << what << " " << width << "x" << height;
                EXPECT_NEAR(actual.y, offsetY + expected.y * scale, kLayoutTolerance) << what << " " << width << "x" << height;
                EXPECT_NEAR(actual.w, expected.w * scale, kLayoutTolerance) << what << " " << width << "x" << height;
                EXPECT_NEAR(actual.h, expected.h * scale, kLayoutTolerance) << what << " " << width << "x" << height;
            };
            EXPECT_EQ(wide.shape, TableShape::Wide);
            EXPECT_EQ(wide.profile, landscape.profile);
            ASSERT_EQ(wide.slots.size(), landscape.slots.size());
            for (size_t i = 0; i < wide.slots.size(); ++i) {
                expectRect(wide.slots[i].rect, landscape.slots[i].rect, "slot");
                EXPECT_EQ(wide.slots[i].role, landscape.slots[i].role);
                EXPECT_EQ(wide.slots[i].seat, landscape.slots[i].seat);
                EXPECT_EQ(wide.slots[i].index, landscape.slots[i].index);
                EXPECT_EQ(wide.slots[i].part, landscape.slots[i].part);
                EXPECT_EQ(wide.slots[i].claimEdge, landscape.slots[i].claimEdge);
                EXPECT_EQ(wide.slots[i].rotation, landscape.slots[i].rotation);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                expectRect(wide.zones.discards[seat], landscape.zones.discards[seat], "discards");
                expectRect(wide.zones.seatPlates[seat], landscape.zones.seatPlates[seat], "plate");
            }
            expectRect(wide.zones.wall, landscape.zones.wall, "wall");
            expectRect(wide.zones.centerPanel, landscape.zones.centerPanel, "panel");
            ASSERT_EQ(wide.zones.freeRegions.size(), landscape.zones.freeRegions.size());
            for (size_t i = 0; i < wide.zones.freeRegions.size(); ++i) {
                EXPECT_EQ(wide.zones.freeRegions[i].name, landscape.zones.freeRegions[i].name);
                expectRect(wide.zones.freeRegions[i].rect, landscape.zones.freeRegions[i].rect, "free region");
            }
        };
        const ViewSize wideViews[] = {{kWideViewWidth, kViewHeight}, {2560.0f, 1080.0f}, {3200.0f, 900.0f}, {2000.0f, 1000.0f}, {915.0f, 330.0f}};
        for (const ViewSize& size : wideViews) {
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                for (const TableInput& table : kAllTables) {
                    expectShifted(WithViewer(table, viewer), size.width, size.height);
                    expectShifted(PhoneInput(WithViewer(table, viewer), 60.0f), size.width, size.height);
                    expectShifted(PhoneInput(WithViewer(table, viewer), kPhoneHandTileMaxW), size.width, size.height);
                }
            }
        }
    }

    TEST(TableLayoutTest, TheWideTableIsCentredOnItsViewAWingFromTheLeftEdge) {
        const TableLayout layout = MakeTableLayout(QuietInput(0), kWideViewWidth, kViewHeight);
        EXPECT_NEAR(RectCentreX(layout.zones.wall), kWideViewWidth / 2.0f, kLayoutTolerance);
        EXPECT_NEAR(RectCentreX(layout.zones.centerPanel), kWideViewWidth / 2.0f, kLayoutTolerance);
        for (const TileSlot& slot : layout.slots) {
            EXPECT_GE(slot.rect.x, kWideWingWidth - kLayoutTolerance) << "no tile in the wing";
            EXPECT_LE(slot.rect.x + slot.rect.w, kWideWingWidth + kViewWidth + kLayoutTolerance);
        }
    }

    TEST(TableLayoutTest, TheWideViewHoldsThePhoneProfileLikeTheLandscapeOne) {
        TableInput input = WorstInput(0, kWorstPile, kNoSeat);
        input.profile = TableProfile{true, 60.0f};
        const TableLayout wide = MakeTableLayout(input, kWideViewWidth, kViewHeight);
        EXPECT_TRUE(wide.profile.phone);
        EXPECT_EQ(wide.profile.handTileW, 60.0f);
        const Rect hand = BoundsOf(wide, SlotRole::HandTile, 0);
        EXPECT_NEAR(hand.y + hand.h, kViewHeight - kRimWidth, kLayoutTolerance);
        const Rect landscapeHand = BoundsOf(MakeTableLayout(input, kViewWidth, kViewHeight), SlotRole::HandTile, 0);
        EXPECT_NEAR(hand.x, landscapeHand.x + kWideWingWidth, kLayoutTolerance);
        EXPECT_NEAR(hand.w, landscapeHand.w, kLayoutTolerance);
        EXPECT_LE(hand.x + hand.w, kWideWingWidth + kViewWidth);
    }

    // The narrow view: the landscape table's middle and side columns, the viewer's side in rows of its own.

    namespace {

        TableLayout InNarrow(const TableInput& input) {
            return MakeTableLayout(input, kNarrowViewWidth, kNarrowViewHeight);
        }

        TableInput WithPhoneProfile(TableInput input) {
            input.profile = TableProfile{true, 60.0f};
            return input;
        }

    }  // namespace

    TEST(TableLayoutTest, TheNarrowLayoutRecordsItsShapeAndIgnoresTheProfileOfThePhone) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const TableInput& table : kAllTables) {
                const TableInput desktop = WithViewer(table, viewer);
                const TableLayout expected = InNarrow(desktop);
                EXPECT_EQ(expected.shape, TableShape::Narrow);
                EXPECT_EQ(expected.profile, TableProfile{});
                ExpectSameSlots(expected, InNarrow(WithPhoneProfile(desktop)));
                ExpectSameSlots(expected, InNarrow(PhoneInput(desktop, kPhoneHandTileMaxW)));
                EXPECT_EQ(InNarrow(WithPhoneProfile(desktop)).profile, TableProfile{});
                EXPECT_TRUE(SameRect(expected.zones.seatPlates[viewer], InNarrow(WithPhoneProfile(desktop)).zones.seatPlates[viewer], kLayoutTolerance));
                // a window of the shape, not only its design
                EXPECT_EQ(MakeTableLayout(WithPhoneProfile(desktop), 1024.0f, 768.0f).profile, TableProfile{});
            }
        }
    }

    TEST(TableLayoutTest, TheNarrowViewersHandIsOneRowOfFourteenTilesOfTheDesktopSizeInsideTheRackAndTheRimAndHitsByItsIndex) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InNarrow(WorstInput(viewer, kWorstPile, kNoSeat));
            const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
            ASSERT_EQ(static_cast<int>(hand.size()), kMaxConcealedTiles);
            for (int i = 0; i < kMaxConcealedTiles; ++i) {
                EXPECT_NEAR(hand[i].rect.w, kViewerHandTileW, kLayoutTolerance);
                EXPECT_NEAR(hand[i].rect.h, kViewerHandTileH, kLayoutTolerance);
                EXPECT_NEAR(hand[i].rect.y, hand[0].rect.y, kLayoutTolerance);
                EXPECT_EQ(hand[i].rotation, 0.0f);
                if (i > 0) {
                    EXPECT_GE(hand[i].rect.x - (hand[i - 1].rect.x + hand[i - 1].rect.w), -kLayoutTolerance) << "tiles overlap";
                }
                EXPECT_EQ(HitHandTile(layout, RectCentreX(hand[i].rect), RectCentreY(hand[i].rect)), i);
            }
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, viewer);
            EXPECT_NEAR(bounds.y + bounds.h, kNarrowViewHeight - kRimWidth, kLayoutTolerance) << "on the rim";
            EXPECT_NEAR(RectCentreX(bounds), kNarrowViewWidth / 2.0f, kLayoutTolerance) << "centred";
            EXPECT_GE(bounds.x, kRimWidth + kRackPadding);
            EXPECT_LE(bounds.x + bounds.w, kNarrowViewWidth - kRimWidth - kRackPadding + kLayoutTolerance);
        }
    }

    TEST(TableLayoutTest, TheNarrowBonusTilesAndMeldsLieInOneRowAboveTheHandClearOfASelectedTileTheBottomPlateAndTheDiscardBlock) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InNarrow(WorstInput(viewer, kWorstPile, kNoSeat));
            const Rect hand = BoundsOf(layout, SlotRole::HandTile, viewer);
            const Rect bonus = BoundsOf(layout, SlotRole::BonusTile, viewer);
            const Rect melds = BoundsOf(layout, SlotRole::MeldTile, viewer);
            const Rect& plate = layout.zones.seatPlates[viewer];
            const Rect& discards = layout.zones.discards[viewer];
            EXPECT_LE(bonus.y + bonus.h, hand.y - kSelectedTileRise + kLayoutTolerance) << "viewer " << viewer;
            EXPECT_LE(melds.y + melds.h, hand.y - kSelectedTileRise + kLayoutTolerance);
            EXPECT_NEAR(bonus.y + bonus.h, melds.y + melds.h, kLayoutTolerance) << "the two share the bottom line of the row";
            EXPECT_LE(bonus.x + bonus.w, melds.x) << "the bonus tiles are at the left of the melds";
            EXPECT_GE(bonus.x, kRimWidth);
            EXPECT_LE(melds.x + melds.w, kNarrowViewWidth - kRimWidth + kLayoutTolerance);
            EXPECT_GE(std::min(bonus.y, melds.y), plate.y + plate.h + kPlatePadding - kLayoutTolerance) << "clear of the bottom plate";
            EXPECT_GE(std::min(bonus.y, melds.y), discards.y + discards.h - kLayoutTolerance) << "under the discard block";
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::HandTile && slot.seat == viewer) {
                    const Rect raised = RaisedRect(slot.rect);
                    EXPECT_FALSE(Overlaps(raised, bonus, kLayoutTolerance)) << "tile " << slot.index;
                    EXPECT_FALSE(Overlaps(raised, melds, kLayoutTolerance)) << "tile " << slot.index;
                }
            }
            EXPECT_FALSE(Overlaps(plate, hand, kLayoutTolerance));
            EXPECT_FALSE(Overlaps(plate, bonus, kLayoutTolerance));
            EXPECT_FALSE(Overlaps(plate, melds, kLayoutTolerance));
        }
    }

    TEST(TableLayoutTest, TheNarrowMiddleOfTheTableIsTheLandscapeOneCentredInTheNarrowerView) {
        TableInput input = BusyInput(1);
        input.wallRemaining = kWorstWall;
        const TableLayout landscape = InLandscape(input);
        const TableLayout narrow = InNarrow(input);
        const float shiftX = (kNarrowViewWidth - kViewWidth) / 2.0f;
        for (const Seat seat : {static_cast<Seat>(0), static_cast<Seat>(2), static_cast<Seat>(1), static_cast<Seat>(3)}) {
            const int position = SeatPosition(input.viewer, seat);
            const Rect& before = landscape.zones.discards[seat];
            const Rect& after = narrow.zones.discards[seat];
            EXPECT_NEAR(after.w, before.w, kLayoutTolerance);
            EXPECT_NEAR(after.h, before.h, kLayoutTolerance);
            if (position == 0 || position == 2) {
                EXPECT_NEAR(after.x, before.x + shiftX, kLayoutTolerance) << "the top and the bottom block stay in the middle";
                EXPECT_NEAR(after.y, before.y, kLayoutTolerance);
            }
        }
        EXPECT_NEAR(narrow.zones.wall.x, landscape.zones.wall.x + shiftX, kLayoutTolerance);
        EXPECT_NEAR(narrow.zones.wall.y, landscape.zones.wall.y, kLayoutTolerance);
        EXPECT_NEAR(narrow.zones.wall.w, landscape.zones.wall.w, kLayoutTolerance);
        EXPECT_NEAR(narrow.zones.wall.h, landscape.zones.wall.h, kLayoutTolerance);
        EXPECT_NEAR(RectCentreX(narrow.zones.wall), kNarrowViewWidth / 2.0f, kLayoutTolerance);
        const Vector<TileSlot> landscapeWall = SlotsOf(landscape, SlotRole::WallStack, 0);
        const Vector<TileSlot> narrowWall = SlotsOf(narrow, SlotRole::WallStack, 0);
        ASSERT_EQ(landscapeWall.size(), narrowWall.size());
        for (size_t i = 0; i < narrowWall.size(); ++i) {
            EXPECT_EQ(narrowWall[i].index, landscapeWall[i].index);
            EXPECT_NEAR(narrowWall[i].rect.x, landscapeWall[i].rect.x + shiftX, kLayoutTolerance) << "cell " << i;
            EXPECT_NEAR(narrowWall[i].rect.y, landscapeWall[i].rect.y, kLayoutTolerance) << "cell " << i;
        }
        const Rect& panel = narrow.zones.centerPanel;
        const Rect& wall = narrow.zones.wall;
        const float stack = TileSizeOf(narrow, SlotRole::WallStack, 0).w;
        EXPECT_NEAR(panel.x, wall.x + stack, kLayoutTolerance);
        EXPECT_NEAR(panel.y, wall.y + stack, kLayoutTolerance);
        EXPECT_NEAR(panel.w, wall.w - 2.0f * stack, kLayoutTolerance);
        EXPECT_NEAR(panel.h, wall.h - 2.0f * stack, kLayoutTolerance);
    }

    TEST(TableLayoutTest, TheNarrowSideSeatsKeepTheirTurnsAndTheirColumnsAtTheEdgesOfTheView) {
        constexpr float kNarrowMoveLineBottom = 172.0f;    // MahjongHud.xml, narrow: the move line ends here
        constexpr float kNarrowBottomButtonsTop = 612.0f;  // MahjongHudMenu.xml, narrow: the buttons in the bottom left corner start under here
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InNarrow(WorstInput(viewer, kWorstPile, kNoSeat));
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::WallStack) {
                    EXPECT_EQ(slot.rotation, 0.0f);
                    continue;
                }
                const int position = SeatPosition(viewer, slot.seat);
                const float expected = position == 3 ? kLeftSeatRotation : position == 1 ? kRightSeatRotation : 0.0f;
                EXPECT_EQ(slot.rotation, expected) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
            }
            const Rect left = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 3));
            const Rect right = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 1));
            EXPECT_NEAR(left.x, kRimWidth, kLayoutTolerance);
            EXPECT_NEAR(right.x + right.w, kNarrowViewWidth - kRimWidth, kLayoutTolerance);
            // The columns lie between the move line of MahjongHud.xml (ends y 172) and the buttons of HudMenu.xml (the bottom left corner from y 612),
            // the hand column on the middle of the melds column, the same on both sides
            for (const Seat seat : {SeatAtPosition(viewer, 1), SeatAtPosition(viewer, 3)}) {
                const Rect hand = BoundsOf(layout, SlotRole::HandTile, seat);
                const Rect melds = BoundsOf(layout, SlotRole::MeldTile, seat);
                EXPECT_NEAR(RectCentreY(hand), RectCentreY(melds), kLayoutTolerance) << "seat " << seat;
                EXPECT_GE(std::min(hand.y, melds.y), kNarrowMoveLineBottom) << "seat " << seat;
                EXPECT_LE(std::max(hand.y + hand.h, melds.y + melds.h), kNarrowBottomButtonsTop) << "seat " << seat;
            }
            EXPECT_NEAR(RectCentreY(left), RectCentreY(right), kLayoutTolerance);
        }
    }

    TEST(TableLayoutTest, TheNarrowTableFitsEveryZoneAndEveryPlateForEveryViewerAndEveryTable) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const TableInput& table : kAllTables) {
                const TableLayout layout = InNarrow(WithViewer(table, viewer));
                ASSERT_NO_FATAL_FAILURE(ExpectZonesAreSound(layout)) << "viewer " << viewer;
                ASSERT_NO_FATAL_FAILURE(ExpectSeatPlatesAreSound(layout, 1.0f)) << "viewer " << viewer;
                ASSERT_NO_FATAL_FAILURE(ExpectSlotsInsideTheView(layout));
                ASSERT_NO_FATAL_FAILURE(ExpectNoZoneOverlaps(layout));
            }
        }
    }

    TEST(TableLayoutTest, EachSeatIsInItsZoneOfThePortraitView) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InPortrait(QuietInput(viewer));
            const Rect bottom = BoundsOf(layout, SlotRole::HandTile, viewer);
            const Rect right = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 1));
            const Rect top = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 2));
            const Rect left = BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(viewer, 3));
            EXPECT_GT(bottom.y, kPortraitViewHeight * 0.9f) << "viewer " << viewer;
            EXPECT_LT(top.y + top.h, kPortraitViewHeight * 0.07f);
            EXPECT_GE(top.y, kPortraitViewHeight * 0.02f) << "the top seat keeps a margin for a phone's status bar";
            EXPECT_GT(right.x, kPortraitViewWidth * 0.9f);
            EXPECT_LT(left.x + left.w, kPortraitViewWidth * 0.1f);
            EXPECT_GT(right.h, right.w);
            EXPECT_GT(left.h, left.w);
            EXPECT_GT(top.w, top.h);
            EXPECT_GT(bottom.w, bottom.h);
        }
    }

    TEST(TableLayoutTest, ThePortraitHandIsOneRowOfFourteenTilesOfTheDesktopSizeRestingOnTheRimInsideTheRack) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InPortrait(WorstInput(viewer, kWorstPile, kNoSeat));
            const Vector<TileSlot> hand = SlotsOf(layout, SlotRole::HandTile, viewer);
            ASSERT_EQ(static_cast<int>(hand.size()), kMaxConcealedTiles);
            for (int i = 0; i < kMaxConcealedTiles; ++i) {
                EXPECT_EQ(hand[i].index, i);
                EXPECT_NEAR(hand[i].rect.w, kViewerHandTileW, kLayoutTolerance);
                EXPECT_NEAR(hand[i].rect.h, kViewerHandTileH, kLayoutTolerance);
                EXPECT_NEAR(hand[i].rect.y, hand[0].rect.y, kLayoutTolerance);
                EXPECT_EQ(hand[i].rotation, 0.0f);
                if (i > 0) {
                    EXPECT_GE(hand[i].rect.x - (hand[i - 1].rect.x + hand[i - 1].rect.w), -kLayoutTolerance) << "tiles overlap";
                    EXPECT_LE(hand[i].rect.x - (hand[i - 1].rect.x + hand[i - 1].rect.w), 4.0f) << "a spread row, not a loose one";
                }
                EXPECT_EQ(HitHandTile(layout, RectCentreX(hand[i].rect), RectCentreY(hand[i].rect)), i);
            }
            const Rect bounds = BoundsOf(layout, SlotRole::HandTile, viewer);
            EXPECT_NEAR(bounds.x, kRimWidth + kRackPadding, kLayoutTolerance) << "across the view";
            EXPECT_NEAR(bounds.x + bounds.w, kPortraitViewWidth - kRimWidth - kRackPadding, kLayoutTolerance);
            EXPECT_NEAR(bounds.y + bounds.h, kPortraitViewHeight - kRimWidth, kLayoutTolerance) << "on the rim";
        }
        TableInput input = QuietInput(0);
        const Vector<TileSlot> full = SlotsOf(InPortrait(input), SlotRole::HandTile, 0);
        input.concealedCount[0] = 13;
        const Vector<TileSlot> thirteen = SlotsOf(InPortrait(input), SlotRole::HandTile, 0);
        ASSERT_EQ(thirteen.size(), 13u);
        ASSERT_GE(full.size(), thirteen.size());
        for (size_t i = 0; i < thirteen.size(); ++i) {
            EXPECT_NEAR(thirteen[i].rect.x, full[i].rect.x, kLayoutTolerance);
        }
        input.concealedCount[0] = 40;
        const Rect squeezed = BoundsOf(InPortrait(input), SlotRole::HandTile, 0);
        EXPECT_LE(squeezed.x + squeezed.w, kPortraitViewWidth - kRimWidth - kRackPadding + kLayoutTolerance);
    }

    TEST(TableLayoutTest, ThePortraitMeldsAndBonusTilesLieInRowsAboveTheHandClearOfASelectedTileAndOfTheBottomPlate) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InPortrait(WorstInput(viewer, kWorstPile, kNoSeat));
            const Rect hand = BoundsOf(layout, SlotRole::HandTile, viewer);
            const Rect melds = BoundsOf(layout, SlotRole::MeldTile, viewer);
            const Rect bonus = BoundsOf(layout, SlotRole::BonusTile, viewer);
            const Rect& plate = layout.zones.seatPlates[viewer];
            const Rect raised = RaisedRect(hand);
            EXPECT_LE(melds.y + melds.h, raised.y - kLayoutTolerance) << "the melds end above a raised tile";
            EXPECT_LE(bonus.y + bonus.h, melds.y + kLayoutTolerance) << "the bonus row lies above the melds";
            EXPECT_LE(plate.y + plate.h, bonus.y + kLayoutTolerance) << "the plate of the viewer ends above its rows";
            EXPECT_GE(melds.x, kRimWidth - kLayoutTolerance);
            EXPECT_LE(melds.x + melds.w, kPortraitViewWidth - kRimWidth + kLayoutTolerance);
            EXPECT_LE(bonus.x + bonus.w, kPortraitViewWidth - kRimWidth + kLayoutTolerance);
            const Rect& discards = layout.zones.discards[viewer];
            EXPECT_LE(discards.y + discards.h, plate.y - kLayoutTolerance) << "the viewer's discards end above its plate";
            EXPECT_LT(layout.zones.wall.y + layout.zones.wall.h, discards.y) << "and start under the wall ring";
        }
    }

    TEST(TableLayoutTest, ThePortraitLayoutIgnoresTheProfileOfThePhone) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableInput desktop = WorstInput(viewer, kWorstPile, kNoSeat);
            TableInput phone = desktop;
            phone.profile = TableProfile{true, kPhoneHandTileMaxW};
            const TableLayout expected = InPortrait(desktop);
            const TableLayout layout = InPortrait(phone);
            EXPECT_EQ(layout.profile, TableProfile{});
            ExpectSameSlots(expected, layout);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameRect(expected.zones.seatPlates[seat], layout.zones.seatPlates[seat], kLayoutTolerance));
                EXPECT_TRUE(SameRect(expected.zones.discards[seat], layout.zones.discards[seat], kLayoutTolerance));
            }
            EXPECT_TRUE(InLandscape(phone).profile.phone);
        }
    }

    TEST(TableLayoutTest, EveryZoneAndPlateOfThePortraitTableIsSoundForEveryViewerAndEveryTable) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (const TableInput& table : kAllTables) {
                const TableLayout layout = InPortrait(WithViewer(table, viewer));
                ASSERT_NO_FATAL_FAILURE(ExpectZonesAreSound(layout)) << "viewer " << viewer;
                ASSERT_NO_FATAL_FAILURE(ExpectSeatPlatesAreSound(layout, 1.0f)) << "viewer " << viewer;
                ASSERT_NO_FATAL_FAILURE(ExpectSlotsInsideTheView(layout));
                ASSERT_NO_FATAL_FAILURE(ExpectNoZoneOverlaps(layout));
            }
        }
    }

    TEST(TableLayoutTest, ThePortraitSeatPlatesAreOnTheGridAndLieAtTheScreenPositionOfTheirSeat) {
        const TableLayout seat0 = InPortrait(QuietInput(0));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const Rect& plate = seat0.zones.seatPlates[seat];
            EXPECT_PRED2(OnGridWithin, plate.x, kLayoutTolerance) << "seat " << seat;
            EXPECT_PRED2(OnGridWithin, plate.y, kLayoutTolerance) << "seat " << seat;
            EXPECT_NEAR(plate.w, kSeatPlateW, kLayoutTolerance);
            EXPECT_NEAR(plate.h, kSeatPlateH, kLayoutTolerance);
        }
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableLayout layout = InPortrait(QuietInput(viewer));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameRect(layout.zones.seatPlates[seat], seat0.zones.seatPlates[SeatPosition(viewer, seat)], kLayoutTolerance)) << "viewer " << viewer << " seat " << seat;
                EXPECT_TRUE(SameRect(layout.zones.discards[seat], seat0.zones.discards[SeatPosition(viewer, seat)], kLayoutTolerance)) << "viewer " << viewer << " seat " << seat;
            }
        }
        const auto& plates = seat0.zones.seatPlates;
        EXPECT_GT(plates[0].y, plates[1].y);
        EXPECT_LT(plates[2].y, plates[0].y);
        EXPECT_LT(plates[3].x, plates[1].x);
    }

    TEST(TableLayoutTest, ThePortraitCenterPanelIsTheInsideOfTheWallRingAndTheSameForEveryViewer) {
        TableInput input = QuietInput(0);
        input.wallRemaining = kWorstWall;
        const TableLayout design = InPortrait(input);
        const Rect& wall = design.zones.wall;
        const Rect& panel = design.zones.centerPanel;
        const float stack = ExpectOneTileSize(design, SlotRole::WallStack, 0).w;
        EXPECT_NEAR(panel.x, wall.x + stack, kLayoutTolerance);
        EXPECT_NEAR(panel.y, wall.y + stack, kLayoutTolerance);
        EXPECT_NEAR(panel.w, wall.w - 2.0f * stack, kLayoutTolerance);
        EXPECT_NEAR(panel.h, wall.h - 2.0f * stack, kLayoutTolerance);
        EXPECT_NEAR(wall.w, stack * kWallRingColumns, kLayoutTolerance);
        EXPECT_NEAR(wall.h, stack * kWallRingRows, kLayoutTolerance);
        EXPECT_NEAR(RectCentreX(wall), kPortraitViewWidth / 2.0f, kLayoutTolerance);
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            EXPECT_TRUE(SameRect(InPortrait(QuietInput(viewer)).zones.centerPanel, panel, kLayoutTolerance));
        }
    }

    TEST(TableLayoutTest, ThePortraitWallRingHasTheCellsAndTheOrderOfTheLandscapeOne) {
        TableInput input = QuietInput(1);
        input.wallRemaining = kWorstWall;
        const Vector<TileSlot> landscape = SlotsOf(InLandscape(input), SlotRole::WallStack, 0);
        const Vector<TileSlot> portrait = SlotsOf(InPortrait(input), SlotRole::WallStack, 0);
        ASSERT_EQ(landscape.size(), portrait.size());
        ASSERT_EQ(static_cast<int>(portrait.size()), kWallRingCells);
        const float shiftX = portrait[0].rect.x - landscape[0].rect.x;
        const float shiftY = portrait[0].rect.y - landscape[0].rect.y;
        for (size_t i = 0; i < portrait.size(); ++i) {
            EXPECT_EQ(portrait[i].index, landscape[i].index);
            EXPECT_NEAR(portrait[i].rect.x - landscape[i].rect.x, shiftX, kLayoutTolerance) << "cell " << i;
            EXPECT_NEAR(portrait[i].rect.y - landscape[i].rect.y, shiftY, kLayoutTolerance) << "cell " << i;
            EXPECT_NEAR(portrait[i].rect.w, landscape[i].rect.w, kLayoutTolerance) << "a stack is as large as in the landscape ring";
        }
    }

    TEST(TableLayoutTest, TheOpponentsTilesInPortraitAreNoSmallerThanLandscapesAndTheViewersDiscardsAreLarger) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            const TableInput input = WorstInput(viewer, 60, kNoSeat);
            const TableLayout landscape = InLandscape(input);
            const TableLayout portrait = InPortrait(input);
            ASSERT_EQ(landscape.slots.size(), portrait.slots.size());
            for (size_t i = 0; i < portrait.slots.size(); ++i) {
                const TileSlot& a = landscape.slots[i];
                const TileSlot& b = portrait.slots[i];
                ASSERT_EQ(a.role, b.role);
                ASSERT_EQ(a.seat, b.seat);
                EXPECT_EQ(a.rotation, b.rotation) << "slot " << i;
                EXPECT_EQ(a.claimEdge, b.claimEdge);
                if (a.role == SlotRole::WallStack) {
                    continue;  // the ring is held by its own test above
                }
                const bool viewers = a.seat == viewer;
                const float upright = b.rotation == 0 ? b.rect.w : b.rect.h;
                const float landscapeUpright = a.rotation == 0 ? a.rect.w : a.rect.h;
                if (viewers && (a.role == SlotRole::HandTile || a.role == SlotRole::MeldTile || a.role == SlotRole::BonusTile)) {
                    EXPECT_NEAR(a.rect.w, b.rect.w, kLayoutTolerance) << "the viewer's rows keep the size of the landscape table";
                } else if (viewers) {
                    EXPECT_GT(b.rect.w, a.rect.w) << "the viewer's discards are larger";
                    EXPECT_GT(b.rect.h, a.rect.h);
                    ExpectAtlasProportions(TileSize{b.rect.w, b.rect.h});
                } else {
                    EXPECT_GE(upright, landscapeUpright) << "slot " << i << " role " << static_cast<int>(a.role) << " seat " << a.seat;
                }
            }
        }
    }

    TEST(TableLayoutTest, ThePortraitDiscardsOfTheViewerLieInRowsAndSqueezeBeforeLeavingTheirBlock) {
        for (const int pile : {1, 6, 7, 30, 36, 37, kWorstPile}) {
            const TableLayout layout = InPortrait(WorstInput(0, pile, 0));
            const Rect& zone = layout.zones.discards[0];
            const Vector<TileSlot> discards = SlotsOf(layout, SlotRole::DiscardTile, 0);
            ASSERT_EQ(static_cast<int>(discards.size()), pile);
            const float tileW = discards[0].rect.w;
            const float tileH = discards[0].rect.h;
            EXPECT_NEAR(discards[0].rect.x, zone.x, kLayoutTolerance);
            EXPECT_NEAR(discards[0].rect.y, zone.y, kLayoutTolerance);
            EXPECT_NEAR(zone.w, tileW * kDiscardsPerRow, kLayoutTolerance);
            for (const TileSlot& slot : discards) {
                EXPECT_TRUE(Holds(zone, slot.rect, kLayoutTolerance)) << "pile " << pile << " tile " << slot.index;
                EXPECT_NEAR(slot.rect.x, zone.x + static_cast<float>(slot.index % kDiscardsPerRow) * tileW, kLayoutTolerance);
            }
            if (pile > kDiscardsPerRow) {
                EXPECT_NEAR(discards[kDiscardsPerRow].rect.y, discards[0].rect.y + std::min(tileH, (zone.h - tileH) / static_cast<float>((pile + kDiscardsPerRow - 1) / kDiscardsPerRow - 1)),
                            kLayoutTolerance);
            }
        }
    }

    TEST(TableLayoutTest, TheClaimedTilesOfAnOpenMeldAndTheirEdgesAreTheSameInBothShapes) {
        for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
            for (Seat owner = 0; owner < kSeatCount; ++owner) {
                for (const MeldKind kind : {MeldKind::Pung, MeldKind::Kong}) {
                    for (int offset = 1; offset < kSeatCount; ++offset) {
                        TableInput input = QuietInput(viewer);
                        input.melds[owner] = {MakeMeld(MeldKind::Pung), ClaimedMeld(kind, (owner + offset) % kSeatCount, "5p", "5p")};
                        const Vector<Pair<int, Edge>> claimed = ClaimedTiles(InPortrait(input), owner, 1);
                        ASSERT_EQ(claimed.size(), 1u) << "viewer " << viewer << " owner " << owner << " offset " << offset;
                        EXPECT_EQ(claimed[0].first, 3 - offset);
                        EXPECT_EQ(claimed[0].second, ExpectedEdge(SeatPosition(viewer, owner), offset)) << "viewer " << viewer << " owner " << owner << " offset " << offset;
                        EXPECT_TRUE(ClaimedTiles(InPortrait(input), owner, 0).empty());
                    }
                }
            }
        }
        for (const ViewSize& size : kViewSizes) {
            TableInput input = QuietInput(2);
            input.melds[0] = {ClaimedMeld(MeldKind::Chow, 3, "4p", "5p")};
            const Vector<Pair<int, Edge>> claimed = ClaimedTiles(MakeTableLayout(input, size.width, size.height), 0, 0);
            ASSERT_EQ(claimed.size(), 1u) << size.width << "x" << size.height;
            EXPECT_EQ(claimed[0].first, 1);
            EXPECT_EQ(claimed[0].second, ExpectedEdge(SeatPosition(2, 0), 3));
        }
    }

    TEST(TableLayoutTest, TheLandscapeTableKeepsTheNumbersOfItsDesign) {
        // The numbers of the landscape table: a change to the landscape layout fails here.
        TableInput input = QuietInput(0);
        input.concealedCount = {14, 14, 14, 14};
        input.bonusCount = {1, 1, 1, 1};
        input.wallRemaining = kWorstWall;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            input.melds[seat] = {MakeMeld(MeldKind::Pung)};
            input.discardSeats.push_back(seat);
        }
        for (const TableLayout& layout : {InLandscape(input), MakeTableLayout(input)}) {
            const Array<Rect, 4> discards = {Rect(544, 442, 168, 185), Rect(968, 268, 185, 168), Rect(562, 94, 156, 170), Rect(124, 268, 185, 168)};
            const Array<Rect, 4> plates = {Rect(96, 532, 152, 80), Rect(1000, 180, 152, 80), Rect(400, 100, 152, 80), Rect(124, 180, 152, 80)};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameRect(layout.zones.discards[seat], discards[seat], kLayoutTolerance)) << "seat " << seat;
                EXPECT_TRUE(SameRect(layout.zones.seatPlates[seat], plates[seat], kLayoutTolerance)) << "seat " << seat;
            }
            EXPECT_TRUE(SameRect(layout.zones.wall, Rect(458, 268, 364, 168), kLayoutTolerance));
            EXPECT_TRUE(SameRect(layout.zones.centerPanel, Rect(472, 282, 336, 140), kLayoutTolerance));
            const Array<Rect, 4> firstHand = {Rect(72, 648, 48, 64), Rect(1230, 128, 42, 32), Rect(444, 8, 35, 46), Rect(8, 128, 42, 32)};
            const Array<Rect, 4> firstMeld = {Rect(764, 672, 30, 40), Rect(1189, 128, 37, 28), Rect(436, 58, 24, 32), Rect(54, 128, 37, 28)};
            const Array<Rect, 4> firstBonus = {Rect(72, 616, 24, 32), Rect(1161, 192, 24, 18), Rect(852, 58, 17, 22), Rect(95, 192, 24, 18)};
            const Array<Rect, 4> firstDiscard = {Rect(544, 442, 28, 37), Rect(1116, 408, 37, 28), Rect(562, 94, 26, 34), Rect(124, 268, 37, 28)};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameRect(At(SlotsOf(layout, SlotRole::HandTile, seat), 0).rect, firstHand[seat], kLayoutTolerance)) << "hand of seat " << seat;
                EXPECT_TRUE(SameRect(At(SlotsOf(layout, SlotRole::MeldTile, seat), 0).rect, firstMeld[seat], kLayoutTolerance)) << "melds of seat " << seat;
                EXPECT_TRUE(SameRect(At(SlotsOf(layout, SlotRole::BonusTile, seat), 0).rect, firstBonus[seat], kLayoutTolerance)) << "bonus of seat " << seat;
                EXPECT_TRUE(SameRect(At(SlotsOf(layout, SlotRole::DiscardTile, seat), 0).rect, firstDiscard[seat], kLayoutTolerance)) << "discard of seat " << seat;
            }
            const Vector<TileSlot> wall = SlotsOf(layout, SlotRole::WallStack, 0);
            ASSERT_FALSE(wall.empty());
            EXPECT_TRUE(SameRect(wall.front().rect, Rect(458, 268, 14, 14), kLayoutTolerance));
            EXPECT_TRUE(SameRect(wall.back().rect, Rect(458, 282, 14, 14), kLayoutTolerance));
        }
        // the 14th tile of the viewer's hand
        EXPECT_TRUE(SameRect(At(SlotsOf(InLandscape(input), SlotRole::HandTile, 0), 13).rect, Rect(696, 648, 48, 64), kLayoutTolerance));
    }

    TEST(TableLayoutTest, TheOtherShapesKeepTheViewersHandTileAndThePlatesOfTheirDesign) {
        // One named golden per shape besides the landscape one: a change to a zone of the file that moves the viewer's hand or a plate fails here.
        TableInput input = QuietInput(0);
        input.concealedCount = {14, 14, 14, 14};
        struct Golden {
            const char* name;
            float width;
            float height;
            Rect hand;
            Array<Rect, 4> plates;
        };
        const Golden goldens[] = {
            {"narrow", kNarrowViewWidth, kNarrowViewHeight, Rect(204, 696, 48, 64), {Rect(88, 532, 152, 80), Rect(800, 180, 152, 80), Rect(300, 96, 152, 80), Rect(120, 180, 152, 80)}},
            {"portrait", kPortraitViewWidth, kPortraitViewHeight, Rect(12, 1208, 48, 64), {Rect(12, 1028, 152, 80), Rect(444, 308, 152, 80), Rect(284, 308, 152, 80), Rect(124, 308, 152, 80)}},
            {"wide",
             kWideViewWidth,
             kViewHeight,
             Rect(72.0f + kWideWingWidth, 648, 48, 64),
             {Rect(96.0f + kWideWingWidth, 532, 152, 80), Rect(1000.0f + kWideWingWidth, 180, 152, 80), Rect(400.0f + kWideWingWidth, 100, 152, 80), Rect(124.0f + kWideWingWidth, 180, 152, 80)}}};
        for (const Golden& golden : goldens) {
            const TableLayout layout = MakeTableLayout(input, golden.width, golden.height);
            EXPECT_TRUE(SameRect(At(SlotsOf(layout, SlotRole::HandTile, 0), 0).rect, golden.hand, kLayoutTolerance)) << golden.name << " hand";
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameRect(layout.zones.seatPlates[seat], golden.plates[seat], kLayoutTolerance)) << golden.name << " plate of seat " << seat;
            }
        }
    }

    TEST(TableLayoutTest, TheNarrowAndPortraitTablesSolveTheTileSizesOfTheirDesign) {
        // The upright width of the first tile of each piece of an opponent, by screen position 1 (right), 2 (top), 3 (left): {hand, melds, bonus, discards}.
        // The narrow side columns are as long as the bottom left buttons of HudMenu.xml allow; the portrait side seats are the landscape ones.
        struct Sizes {
            float hand;
            float melds;
            float bonus;
            float discards;
        };
        struct Golden {
            const char* name;
            float width;
            float height;
            Array<Sizes, 3> opponents;
        };
        const Golden goldens[] = {{"narrow", kNarrowViewWidth, kNarrowViewHeight, {{{30, 25, 18, 28}, {35, 24, 17, 26}, {30, 25, 18, 28}}}},
                                  {"portrait", kPortraitViewWidth, kPortraitViewHeight, {{{32, 28, 18, 28}, {36, 24, 17, 26}, {32, 28, 18, 28}}}}};
        TableInput input = WorstInput(0, 60, kNoSeat);
        for (const Golden& golden : goldens) {
            const TableLayout layout = MakeTableLayout(input, golden.width, golden.height);
            for (Seat seat = 1; seat < kSeatCount; ++seat) {
                const Sizes& expected = golden.opponents[static_cast<size_t>(seat - 1)];
                const auto upright = [&](SlotRole role) {
                    const TileSlot slot = At(SlotsOf(layout, role, seat), 0);
                    return slot.rotation == 0 ? slot.rect.w : slot.rect.h;
                };
                EXPECT_EQ(upright(SlotRole::HandTile), expected.hand) << golden.name << " hand of seat " << seat;
                EXPECT_EQ(upright(SlotRole::MeldTile), expected.melds) << golden.name << " melds of seat " << seat;
                EXPECT_EQ(upright(SlotRole::BonusTile), expected.bonus) << golden.name << " bonus of seat " << seat;
                EXPECT_EQ(upright(SlotRole::DiscardTile), expected.discards) << golden.name << " discards of seat " << seat;
            }
        }
    }

    TEST(TableLayoutTest, TheFreeRegionsOfTheShippedFileLieClearOfTheWorstCaseTableInEveryShapeViewerAndProfile) {
        // What the canvases of the table rely on is the free regions of config/TableLayout.xml, not numbers of the node files: the check of the
        // spec holds each one inside the view and clear of every tile, block, ring and plate (the phone profile included).
        const TableLayoutSpec& spec = ShippedTableLayoutSpec();
        for (const String& problem : CheckTableLayoutSpec(spec)) {
            ADD_FAILURE() << problem.c_str();
        }
        for (const TableShape shape : EnumUtils<TableShape>::Values()) {
            const ShapeSpec* zones = ZonesOf(spec, shape);
            ASSERT_NE(zones, nullptr);
            EXPECT_EQ(zones->freeRegions.size(), std::size(kFreeRegionNames)) << EnumUtils<TableShape>::ToString(shape).data();
        }
    }

    TEST(TableLayoutTest, TheTopBonusRowLeavesTheOptionsButtonOfTheMenu) {
        // The one clearance left to a node file: the Options button of MahjongHudMenu.xml (a Screen canvas, not a region of the table) lies
        // right of the top seat's bonus row, in the landscape view and a wing further right in the wide one.
        constexpr float kOptionsButtonLeft = 996.0f;
        for (const float wing : {0.0f, kWideWingWidth}) {
            const float width = kViewWidth + 2.0f * wing;
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                const TableLayout layout = MakeTableLayout(WorstInput(viewer, kWorstPile, kNoSeat), width, kViewHeight);
                ASSERT_EQ(layout.shape, wing == 0.0f ? TableShape::Landscape : TableShape::Wide);
                const Rect topBonus = BoundsOf(layout, SlotRole::BonusTile, SeatAtPosition(viewer, 2));
                EXPECT_LE(topBonus.x + topBonus.w, wing + kOptionsButtonLeft) << "MahjongHudMenu.xml Options button, viewer " << viewer;
            }
        }
    }

    TEST(TableLayoutTest, ARebuildIntoAUsedLayoutEqualsANewOneAndKeepsItsStorage) {
        const TableLayoutSpec spec = ShippedSpecWithTestRegions();
        TableLayout reused = MakeTableLayout(WorstInput(2, kWorstPile, 1), spec, kPortraitViewWidth, kPortraitViewHeight);  // more slots than below
        const TileSlot* storage = reused.slots.data();
        const FreeZone* freeStorage = reused.zones.freeRegions.data();
        ASSERT_FALSE(reused.zones.freeRegions.empty());
        const TableInput input = WorstInput(0, 10, 3);

        RebuildTableLayout(reused, input, spec, kViewWidth, kViewHeight);
        const TableLayout fresh = MakeTableLayout(input, spec, kViewWidth, kViewHeight);

        EXPECT_EQ(reused.slots.data(), storage);
        EXPECT_EQ(reused.zones.freeRegions.data(), freeStorage);
        EXPECT_EQ(reused.viewer, fresh.viewer);
        EXPECT_EQ(reused.shape, fresh.shape);
        EXPECT_TRUE(reused.profile == fresh.profile);
        ASSERT_EQ(reused.slots.size(), fresh.slots.size());
        for (size_t i = 0; i < fresh.slots.size(); ++i) {
            const TileSlot& a = reused.slots[i];
            const TileSlot& b = fresh.slots[i];
            EXPECT_TRUE(SameRect(a.rect, b.rect, kLayoutTolerance)) << "slot " << i;
            EXPECT_TRUE(a.role == b.role && a.seat == b.seat && a.index == b.index && a.part == b.part && a.claimEdge == b.claimEdge && a.rotation == b.rotation) << "slot " << i;
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_TRUE(SameRect(reused.zones.discards[seat], fresh.zones.discards[seat], kLayoutTolerance));
            EXPECT_TRUE(SameRect(reused.zones.seatPlates[seat], fresh.zones.seatPlates[seat], kLayoutTolerance));
        }
        EXPECT_TRUE(SameRect(reused.zones.wall, fresh.zones.wall, kLayoutTolerance));
        EXPECT_TRUE(SameRect(reused.zones.centerPanel, fresh.zones.centerPanel, kLayoutTolerance));
        ASSERT_EQ(reused.zones.freeRegions.size(), fresh.zones.freeRegions.size());
        for (size_t i = 0; i < fresh.zones.freeRegions.size(); ++i) {
            EXPECT_EQ(reused.zones.freeRegions[i].name, fresh.zones.freeRegions[i].name);
            EXPECT_TRUE(SameRect(reused.zones.freeRegions[i].rect, fresh.zones.freeRegions[i].rect, kLayoutTolerance)) << "free region " << i;
        }
    }

    TEST(TableLayoutTest, ARebuildForAShapeWithoutFreeRegionsOrASpecDropsThemAndKeepsTheStorage) {
        const TableLayoutSpec spec = ShippedSpecWithTestRegions();
        TableLayout layout = MakeTableLayout(WorstInput(0, 10, 3), spec, kViewWidth, kViewHeight);
        const FreeZone* storage = layout.zones.freeRegions.data();
        ASSERT_FALSE(layout.zones.freeRegions.empty());
        RebuildTableLayout(layout, WorstInput(0, 10, 3), TableLayoutSpec{}, kViewWidth, kViewHeight);
        EXPECT_TRUE(layout.zones.freeRegions.empty());
        RebuildTableLayout(layout, WorstInput(0, 10, 3), spec, kViewWidth, kViewHeight);
        EXPECT_EQ(layout.zones.freeRegions.data(), storage);
        EXPECT_FALSE(layout.zones.freeRegions.empty());
    }

}  // namespace BECore::Mahjong::Tests
