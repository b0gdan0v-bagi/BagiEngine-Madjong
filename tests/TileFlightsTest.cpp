#include <Common/Require.h>
#include <Mahjong/Table/TileFlights.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/ShippedTableLayout.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        constexpr int kHandSize = 13;
        constexpr int kWallTiles = 100;
        constexpr Seat kViewer = 0;

        struct PileItem {
            Seat seat;
            Tile tile;
        };

        /// What a frame shows, in the terms of the test; `Snapshot` turns it into a `TableSnapshot` through the real layout.
        struct Scene {
            Seat viewer = kViewer;
            Array<int, kSeatCount> concealed{kHandSize, kHandSize, kHandSize, kHandSize};
            Array<Vector<Meld>, kSeatCount> melds;
            Vector<PileItem> pile;
            int wall = kWallTiles;
            Vector<Tile> viewerHand;
            /// The face-up concealed tiles of the other seats (`viewerHand` is the viewer's); a hand of backs has none.
            Array<Vector<Tile>, kSeatCount> openHand;
            Seat drawSeat = kNoSeat;
            int drawIndex = -1;
            Seat winSeat = kNoSeat;
            int winIndex = -1;
            float viewWidth = kViewWidth;
            float viewHeight = kViewHeight;
        };

        TableSnapshot Snapshot(const Scene& scene) {
            TableInput input;
            input.viewer = scene.viewer;
            input.concealedCount = scene.concealed;
            Array<Vector<Tile>, kSeatCount> open = scene.openHand;
            if (!scene.viewerHand.empty()) {
                open[scene.viewer] = scene.viewerHand;
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (!open[seat].empty()) {
                    input.concealedCount[seat] = static_cast<int>(open[seat].size());
                }
            }
            input.melds = scene.melds;
            input.wallRemaining = scene.wall;
            TableSnapshot snapshot;
            for (const PileItem& item : scene.pile) {
                input.discardSeats.push_back(item.seat);
                snapshot.pile.push_back(item.tile);
            }
            snapshot.layout = MakeTableLayout(input, scene.viewWidth, scene.viewHeight);
            snapshot.openHand = open;
            snapshot.melds = scene.melds;
            snapshot.wallRemaining = scene.wall;
            snapshot.drawSeat = scene.drawSeat;
            snapshot.drawIndex = scene.drawIndex;
            snapshot.winSeat = scene.winSeat;
            snapshot.winIndex = scene.winIndex;
            return snapshot;
        }

        Meld MakeMeld(MeldKind kind, const char* first, bool concealed, Seat from = kNoSeat, const char* claimed = nullptr) {
            Meld meld;
            meld.kind = kind;
            meld.concealed = concealed;
            meld.first = T(first);
            meld.from = from;
            meld.fromDiscard = from != kNoSeat;
            if (claimed != nullptr) {
                meld.claimed = T(claimed);
            }
            return meld;
        }

        Vector<Tile> Tiles(std::initializer_list<const char*> texts) {
            Vector<Tile> tiles;
            for (const char* text : texts) {
                tiles.push_back(T(text));
            }
            return tiles;
        }

        HandMove ClaimMove(MoveKind kind, Seat seat, const char* tile, Seat from, int meld) {
            HandMove move;
            move.kind = kind;
            move.seat = seat;
            move.tile = T(tile);
            move.from = from;
            move.meld = meld;
            return move;
        }

        const TileSlot* Find(const TableSnapshot& snapshot, const SlotKey& key) {
            for (const TileSlot& slot : snapshot.layout.slots) {
                if (key.Matches(slot)) {
                    return &slot;
                }
            }
            return nullptr;
        }

        const TileFlight* FlightOf(const Vector<TileFlight>& flights, const SlotKey& key) {
            for (const TileFlight& flight : flights) {
                if (flight.key == key) {
                    return &flight;
                }
            }
            return nullptr;
        }

        /// The middle hand slot of `seat` in `snapshot` (`kHandSize` tiles: index 6).
        SlotKey MiddleSlot(const TableSnapshot& snapshot, Seat seat) {
            int count = 0;
            for (const TileSlot& slot : snapshot.layout.slots) {
                count += slot.role == SlotRole::HandTile && slot.seat == seat ? 1 : 0;
            }
            return SlotKey{SlotRole::HandTile, seat, count / 2, 0};
        }

        /// A flight must name a slot of the new frame, once.
        void ExpectOnlySlotsOfAfter(const Vector<TileFlight>& flights, const TableSnapshot& after) {
            for (size_t i = 0; i < flights.size(); ++i) {
                EXPECT_NE(Find(after, flights[i].key), nullptr) << "flight " << i;
                for (size_t j = i + 1; j < flights.size(); ++j) {
                    EXPECT_FALSE(flights[i].key == flights[j].key) << "flights " << i << " and " << j << " name one slot";
                }
            }
        }

        SlotKey Discard(Seat seat, int index) {
            return SlotKey{SlotRole::DiscardTile, seat, index, 0};
        }

        SlotKey MeldPart(Seat seat, int meld, int part) {
            return SlotKey{SlotRole::MeldTile, seat, meld, part};
        }

        SlotKey Hand(Seat seat, int index) {
            return SlotKey{SlotRole::HandTile, seat, index, 0};
        }

        /// The part of meld 0 of `seat` in `snapshot` that carries the claimed edge, -1 for none.
        int ClaimedPartOf(const TableSnapshot& snapshot, Seat seat, int meld) {
            for (const TileSlot& slot : snapshot.layout.slots) {
                if (slot.role == SlotRole::MeldTile && slot.seat == seat && slot.index == meld && slot.claimEdge != Edge::None) {
                    return slot.part;
                }
            }
            return -1;
        }

    }  // namespace

    // -- discards --

    TEST(TileFlightsTest, AnOpponentsDiscardFliesFromTheMiddleOfItsHand) {
        Scene before;
        Scene afterScene = before;
        afterScene.concealed[1] = kHandSize - 1;
        afterScene.pile = {{1, T("5p")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Discard(1, 0));
        EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, 1));
        ExpectOnlySlotsOfAfter(flights, after);
    }

    TEST(TileFlightsTest, AnOpponentAtEachPositionFliesFromItsOwnHand) {
        for (Seat seat = 1; seat < kSeatCount; ++seat) {
            Scene before;
            Scene afterScene = before;
            afterScene.pile = {{seat, T("Ew")}};
            const TableSnapshot beforeSnapshot = Snapshot(before);
            const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
            ASSERT_EQ(flights.size(), 1u) << "seat " << seat;
            EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, seat));
        }
    }

    TEST(TileFlightsTest, TheViewersDiscardLeavesFromTheSlotOfThatTile) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd"});
        afterScene.pile = {{0, T("Gd")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Discard(0, 0));
        EXPECT_TRUE(flights[0].source == Hand(0, 13));
    }

    TEST(TileFlightsTest, AMiddleTileOfTheViewersHandLeavesFromItsOwnSlot) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "4s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
        afterScene.pile = {{0, T("5s")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].source == Hand(0, 4));
    }

    TEST(TileFlightsTest, ATileHeldTwiceLeavesFromTheFirstCopyAndTheSecondDiscardFromTheNext) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "5p", "5p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd"});
        const TableSnapshot beforeSnapshot = Snapshot(before);

        Scene one = before;
        one.viewerHand = Tiles({"1p", "2p", "5p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd"});
        one.pile = {{0, T("5p")}};
        const auto single = PlanFlights(beforeSnapshot, Snapshot(one), {});
        ASSERT_EQ(single.size(), 1u);
        EXPECT_TRUE(single[0].source == Hand(0, 2));

        Scene two = before;
        two.viewerHand = Tiles({"1p", "2p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd"});
        two.pile = {{0, T("5p")}, {0, T("5p")}};
        const auto both = PlanFlights(beforeSnapshot, Snapshot(two), {});
        ASSERT_EQ(both.size(), 2u);
        EXPECT_TRUE(both[0].source == Hand(0, 2));
        EXPECT_TRUE(both[1].source == Hand(0, 3));
    }

    TEST(TileFlightsTest, ATileDrawnAndDiscardedInOneBatchLeavesFromTheMiddleOfTheHand) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd"});
        Scene afterScene = before;
        afterScene.pile = {{0, T("Gd")}};  // not in the old hand: drawn and discarded between the two frames
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, 0));
    }

    TEST(TileFlightsTest, TwoDiscardsInOneBatchBothFly) {
        Scene before;
        before.pile = {{3, T("1s")}};
        Scene afterScene = before;
        afterScene.pile = {{3, T("1s")}, {0, T("4p")}, {1, T("9s")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 2u);
        EXPECT_TRUE(flights[0].key == Discard(0, 1));
        EXPECT_TRUE(flights[1].key == Discard(1, 2));
        EXPECT_TRUE(flights[1].source == MiddleSlot(beforeSnapshot, 1));
    }

    // -- claims --

    TEST(TileFlightsTest, AClaimedPungFliesFromThePileSlotAndTheOthersFromTheClaimersHand) {
        Scene before;
        before.pile = {{1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.concealed[2] = kHandSize - 2;
        afterScene.melds[2] = {MakeMeld(MeldKind::Pung, "5p", false, 1, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const HandMove move = ClaimMove(MoveKind::ClaimPung, 2, "5p", 1, 0);
        const auto flights = PlanFlights(beforeSnapshot, after, {&move, 1});
        ASSERT_EQ(flights.size(), 3u);
        const int claimed = ClaimedPartOf(after, 2, 0);
        ASSERT_GE(claimed, 0);
        for (int part = 0; part < 3; ++part) {
            const TileFlight* flight = FlightOf(flights, MeldPart(2, 0, part));
            ASSERT_NE(flight, nullptr) << "part " << part;
            EXPECT_TRUE(flight->source == (part == claimed ? Discard(1, 0) : MiddleSlot(beforeSnapshot, 2)));
            EXPECT_TRUE(flight->source == (part == claimed ? Discard(1, 0) : MiddleSlot(beforeSnapshot, 2))) << "part " << part;
        }
        ExpectOnlySlotsOfAfter(flights, after);
    }

    TEST(TileFlightsTest, AClaimedChowFliesTheClaimedTileFromThePileAndTheOtherTwoFromTheHand) {
        Scene before;
        before.pile = {{2, T("9s")}, {1, T("4p")}};
        Scene afterScene = before;
        afterScene.pile = {{2, T("9s")}};
        afterScene.concealed[2] = kHandSize - 2;
        afterScene.melds[2] = {MakeMeld(MeldKind::Chow, "4p", false, 1, "4p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 3u);
        EXPECT_EQ(ClaimedPartOf(after, 2, 0), 0);
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, 0))).source == Discard(1, 1));
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, 1))).source == MiddleSlot(beforeSnapshot, 2));
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, 2))).source == MiddleSlot(beforeSnapshot, 2));
    }

    TEST(TileFlightsTest, AClaimedChowWithTheClaimedTileInTheMiddleMarksThatPart) {
        Scene before;
        before.pile = {{1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.melds[2] = {MakeMeld(MeldKind::Chow, "4p", false, 1, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 3u);
        EXPECT_EQ(ClaimedPartOf(after, 2, 0), 1);
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, 1))).source == Discard(1, 0));
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, 0))).source == MiddleSlot(beforeSnapshot, 2));
    }

    TEST(TileFlightsTest, AClaimedKongFliesFourTilesOneFromThePile) {
        Scene before;
        before.pile = {{3, T("Rd")}};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.concealed[1] = kHandSize - 3;
        afterScene.melds[1] = {MakeMeld(MeldKind::Kong, "Rd", false, 3, "Rd")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 4u);
        const int claimed = ClaimedPartOf(after, 1, 0);
        ASSERT_GE(claimed, 0);
        for (int part = 0; part < 4; ++part) {
            EXPECT_TRUE(Require(FlightOf(flights, MeldPart(1, 0, part))).source == (part == claimed ? Discard(3, 0) : MiddleSlot(beforeSnapshot, 1)));
        }
    }

    TEST(TileFlightsTest, AClaimedMeldTakesTheRedFiveFromItsOwnSlot) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "5p", "0p", "6p", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        before.pile = {{3, T("4p")}};
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "5p", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        afterScene.pile = {};
        Meld chow = MakeMeld(MeldKind::Chow, "4p", false, 3, "4p");
        chow.red = true;
        afterScene.melds[0] = {chow};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        const TileFlight* five = FlightOf(flights, MeldPart(0, 0, 1));
        ASSERT_NE(five, nullptr);
        EXPECT_TRUE(five->source == Hand(0, 3));
    }

    TEST(TileFlightsTest, AClaimedRedFiveLiesAtTheClaimedPlaceAndFliesThereFromThePile) {
        for (const MeldKind kind : {MeldKind::Pung, MeldKind::Kong}) {
            const int tiles = MeldTileCount(kind);
            SCOPED_TRACE(tiles);
            Scene before;
            before.viewerHand = kind == MeldKind::Pung ? Tiles({"1p", "2p", "5p", "5p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"})
                                                       : Tiles({"1p", "2p", "5p", "5p", "5p", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
            before.pile = {{3, T("0p")}};
            Scene afterScene = before;
            afterScene.viewerHand =
                kind == MeldKind::Pung ? Tiles({"1p", "2p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"}) : Tiles({"1p", "2p", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
            afterScene.pile = {};
            Meld meld = MakeMeld(kind, "5p", false, 3, "0p");
            meld.red = true;
            afterScene.melds[0] = {meld};
            const TableSnapshot beforeSnapshot = Snapshot(before);
            const TableSnapshot after = Snapshot(afterScene);
            const auto flights = PlanFlights(beforeSnapshot, after, {});
            ASSERT_EQ(flights.size(), static_cast<size_t>(tiles));
            const int claimed = ClaimedPartOf(after, 0, 0);
            ASSERT_GE(claimed, 0);
            ASSERT_NE(claimed, tiles - 1) << "the last place is where `MeldFaces` lays the red one";
            const MeldFaceList faces = TableMeldFaces(meld, 0);
            int fromHand = 0;
            for (int part = 0; part < tiles; ++part) {
                SCOPED_TRACE(part);
                EXPECT_EQ(faces[static_cast<size_t>(part)], T(part == claimed ? "0p" : "5p"));
                const TileFlight* flight = FlightOf(flights, MeldPart(0, 0, part));
                ASSERT_NE(flight, nullptr);
                if (part == claimed) {
                    EXPECT_TRUE(flight->source == Discard(3, 0));
                } else {
                    EXPECT_TRUE(flight->source == Hand(0, 2 + fromHand));
                    ++fromHand;
                }
            }
        }
    }

    TEST(TileFlightsTest, TheViewersClaimTakesItsOtherTilesFromTheCopiesInItsHand) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "5p", "5p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        before.pile = {{3, T("5p")}};
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        afterScene.pile = {};
        afterScene.melds[0] = {MakeMeld(MeldKind::Pung, "5p", false, 3, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 3u);
        const int claimed = ClaimedPartOf(after, 0, 0);
        ASSERT_GE(claimed, 0);
        int fromHand = 0;
        for (int part = 0; part < 3; ++part) {
            const TileFlight* flight = FlightOf(flights, MeldPart(0, 0, part));
            ASSERT_NE(flight, nullptr);
            if (part == claimed) {
                EXPECT_TRUE(flight->source == Discard(3, 0));
            } else {
                EXPECT_TRUE(flight->source == Hand(0, 2 + fromHand));
                ++fromHand;
            }
        }
    }

    TEST(TileFlightsTest, ADiscardAndItsClaimInOneBatchFlyTheClaimedTileFromTheDiscardersHand) {
        Scene before;  // the pile is empty: seat 1 discards the 5p and seat 2 pungs it before the next frame
        Scene afterScene = before;
        afterScene.concealed[2] = kHandSize - 2;
        afterScene.melds[2] = {MakeMeld(MeldKind::Pung, "5p", false, 1, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const HandMove move = ClaimMove(MoveKind::ClaimPung, 2, "5p", 1, 0);
        const auto flights = PlanFlights(beforeSnapshot, after, {&move, 1});
        ASSERT_EQ(flights.size(), 3u);
        const int claimed = ClaimedPartOf(after, 2, 0);
        for (int part = 0; part < 3; ++part) {
            EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, part))).source == (part == claimed ? MiddleSlot(beforeSnapshot, 1) : MiddleSlot(beforeSnapshot, 2)));
            EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, part))).source == MiddleSlot(beforeSnapshot, part == claimed ? 1 : 2)) << "part " << part;
        }
    }

    TEST(TileFlightsTest, AClaimAndTheClaimersDiscardInOneBatchFlyAtTheSameTime) {
        // a pending discard of seat 1 is claimed by seat 2, which then discards the 9s: the pile still has one entry, but not the same one
        Scene before;
        before.pile = {{1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {{2, T("9s")}};
        afterScene.concealed[2] = kHandSize - 2;
        afterScene.melds[2] = {MakeMeld(MeldKind::Pung, "5p", false, 1, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const HandMove moves[] = {ClaimMove(MoveKind::ClaimPung, 2, "5p", 1, 0)};
        const auto flights = PlanFlights(beforeSnapshot, after, moves);
        ASSERT_EQ(flights.size(), 4u);
        const int claimed = ClaimedPartOf(after, 2, 0);
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, claimed))).source == Discard(1, 0));
        const TileFlight* discard = FlightOf(flights, Discard(2, 0));
        ASSERT_NE(discard, nullptr);
        EXPECT_TRUE(discard->source == MiddleSlot(beforeSnapshot, 2));
        ExpectOnlySlotsOfAfter(flights, after);
    }

    TEST(TileFlightsTest, AClaimWithoutItsMoveNamesTheDiscarderFromTheMeld) {
        Scene before;
        Scene afterScene = before;
        afterScene.melds[3] = {MakeMeld(MeldKind::Pung, "Wd", false, 2, "Wd")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 3u);
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(3, 0, ClaimedPartOf(after, 3, 0)))).source == MiddleSlot(beforeSnapshot, 2));
    }

    TEST(TileFlightsTest, AMoveOfAnotherSeatDoesNotRenameTheDiscarder) {
        Scene before;
        Scene afterScene = before;
        afterScene.melds[2] = {MakeMeld(MeldKind::Pung, "5p", false, 1, "5p")};
        const HandMove other = ClaimMove(MoveKind::ClaimPung, 3, "5p", 0, 0);
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {&other, 1});
        EXPECT_TRUE(Require(FlightOf(flights, MeldPart(2, 0, ClaimedPartOf(after, 2, 0)))).source == MiddleSlot(beforeSnapshot, 1));
    }

    // -- kongs --

    TEST(TileFlightsTest, AConcealedKongFliesAllFourTilesFromTheOwnersHand) {
        Scene before;
        Scene afterScene = before;
        afterScene.concealed[1] = kHandSize - 4;
        afterScene.melds[1] = {MakeMeld(MeldKind::Kong, "7s", true)};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 4u);
        for (int part = 0; part < 4; ++part) {
            const TileFlight* flight = FlightOf(flights, MeldPart(1, 0, part));
            ASSERT_NE(flight, nullptr);
            EXPECT_TRUE(flight->source == MiddleSlot(beforeSnapshot, 1));
        }
    }

    TEST(TileFlightsTest, TheViewersConcealedKongTakesTheFourCopiesFromItsHand) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "7s", "7s", "7s", "7s", "4m", "5m", "6m", "Ew", "Ew", "Rd"});
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "4m", "5m", "6m", "Ew", "Ew", "Rd"});
        afterScene.melds[0] = {MakeMeld(MeldKind::Kong, "7s", true)};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 4u);
        for (int part = 0; part < 4; ++part) {
            EXPECT_TRUE(Require(FlightOf(flights, MeldPart(0, 0, part))).source == Hand(0, 3 + part));
        }
    }

    TEST(TileFlightsTest, AnUpgradedKongFliesItsOneNewTile) {
        Scene before;
        before.melds[2] = {MakeMeld(MeldKind::Pung, "5p", false, 1, "5p")};
        Scene afterScene = before;
        afterScene.melds[2] = {MakeMeld(MeldKind::Kong, "5p", false, 1, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == MeldPart(2, 0, 3));
        EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, 2));
    }

    TEST(TileFlightsTest, TheViewersUpgradedKongTakesTheTileFromItsHand) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "5p", "4m", "5m", "6m", "Ew", "Ew", "Rd", "Rd", "Gd", "Gd"});
        before.melds[0] = {MakeMeld(MeldKind::Pung, "5p", false, 2, "5p")};
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "4m", "5m", "6m", "Ew", "Ew", "Rd", "Rd", "Gd", "Gd"});
        afterScene.melds[0] = {MakeMeld(MeldKind::Kong, "5p", false, 2, "5p")};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].source == Hand(0, 3));
    }

    // -- the draw --

    TEST(TileFlightsTest, TheViewersDrawFliesFromTheLastWallStackToTheDrawnIndex) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd"});
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
        afterScene.wall = kWallTiles - 1;
        afterScene.drawSeat = 0;
        afterScene.drawIndex = 13;
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto flights = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Hand(0, 13));
        EXPECT_TRUE(flights[0].source == (SlotKey{SlotRole::WallStack, 0, WallStackCount(kWallTiles) - 1, 0}));
    }

    TEST(TileFlightsTest, TheDrawnIndexNeedNotBeTheLastSlot) {
        Scene before;
        Scene afterScene = before;
        afterScene.concealed[0] = kHandSize + 1;
        afterScene.wall = kWallTiles - 1;
        afterScene.drawSeat = 0;
        afterScene.drawIndex = 4;
        const auto flights = PlanFlights(Snapshot(before), Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Hand(0, 4));
    }

    TEST(TileFlightsTest, AnOpponentsDrawFliesToItsLastSlot) {
        for (Seat seat = 1; seat < kSeatCount; ++seat) {
            Scene before;
            Scene afterScene = before;
            afterScene.concealed[seat] = kHandSize + 1;
            afterScene.wall = kWallTiles - 1;
            afterScene.drawSeat = seat;
            afterScene.drawIndex = kHandSize;
            const TableSnapshot beforeSnapshot = Snapshot(before);
            const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
            ASSERT_EQ(flights.size(), 1u) << "seat " << seat;
            EXPECT_TRUE(flights[0].key == Hand(seat, kHandSize));
            EXPECT_TRUE(flights[0].source == (SlotKey{SlotRole::WallStack, 0, WallStackCount(kWallTiles) - 1, 0}));
        }
    }

    TEST(TileFlightsTest, ADiscardAndTheNextSeatsDrawInOneBatchBothFly) {
        Scene before;
        before.concealed[1] = kHandSize + 1;
        Scene afterScene = before;
        afterScene.concealed[1] = kHandSize;
        afterScene.concealed[2] = kHandSize + 1;
        afterScene.pile = {{1, T("3s")}};
        afterScene.wall = kWallTiles - 1;
        afterScene.drawSeat = 2;
        afterScene.drawIndex = kHandSize;
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 2u);
        EXPECT_NE(FlightOf(flights, Discard(1, 0)), nullptr);
        EXPECT_NE(FlightOf(flights, Hand(2, kHandSize)), nullptr);
    }

    TEST(TileFlightsTest, NoDrawFlightWhenTheWallDidNotShrinkOrNobodyDrew) {
        Scene before;
        Scene sameWall = before;
        sameWall.concealed[1] = kHandSize + 1;
        sameWall.drawSeat = 1;
        sameWall.drawIndex = kHandSize;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(sameWall), {}).empty());

        Scene nobody = sameWall;
        nobody.wall = kWallTiles - 1;
        nobody.drawSeat = kNoSeat;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(nobody), {}).empty());

        Scene grown = sameWall;
        grown.wall = kWallTiles + 2;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(grown), {}).empty());
    }

    TEST(TileFlightsTest, NoDrawFlightWhenTheOldFrameShowsNoWall) {
        Scene before;
        Scene afterScene = before;
        afterScene.concealed[1] = kHandSize + 1;
        afterScene.wall = kWallTiles - 1;
        afterScene.drawSeat = 1;
        afterScene.drawIndex = kHandSize;
        TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        ASSERT_EQ(PlanFlights(beforeSnapshot, after, {}).size(), 1u);
        for (auto it = beforeSnapshot.layout.slots.begin(); it != beforeSnapshot.layout.slots.end();) {
            it = it->role == SlotRole::WallStack ? beforeSnapshot.layout.slots.erase(it) : it + 1;
        }
        EXPECT_TRUE(PlanFlights(beforeSnapshot, after, {}).empty());
    }

    // -- nothing to plan --

    TEST(TileFlightsTest, NothingNewPlansNothing) {
        Scene scene;
        scene.pile = {{1, T("5p")}, {2, T("9s")}};
        scene.melds[3] = {MakeMeld(MeldKind::Pung, "Wd", false, 2, "Wd")};
        scene.viewerHand = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd"});
        const TableSnapshot snapshot = Snapshot(scene);
        EXPECT_TRUE(PlanFlights(snapshot, snapshot, {}).empty());
    }

    TEST(TileFlightsTest, AShorterTableOrAHandThatShrinksPlansNothing) {
        Scene before;
        before.pile = {{1, T("5p")}};
        before.melds[2] = {MakeMeld(MeldKind::Pung, "Wd", false, 1, "Wd")};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.melds[2] = {};
        afterScene.concealed[1] = kHandSize - 1;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).empty());
    }

    TEST(TileFlightsTest, AnEmptyOldFrameAnotherViewerOrAnotherViewSizePlanNothing) {
        Scene before;
        Scene afterScene = before;
        afterScene.pile = {{1, T("5p")}};

        const TableSnapshot empty;
        EXPECT_TRUE(PlanFlights(empty, Snapshot(afterScene), {}).empty());

        Scene otherViewer = afterScene;
        otherViewer.viewer = 2;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(otherViewer), {}).empty());

        Scene otherSize = afterScene;
        otherSize.viewWidth = 1920.0f;
        otherSize.viewHeight = 1080.0f;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(otherSize), {}).empty());

        Scene narrower = afterScene;
        narrower.viewWidth = 800.0f;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(narrower), {}).empty());

        EXPECT_EQ(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).size(), 1u);
    }

    TEST(TileFlightsTest, ATileWithNoHandSlotInTheOldFrameDoesNotFly) {
        Scene before;
        before.concealed[1] = 0;
        Scene afterScene = before;
        afterScene.pile = {{1, T("5p")}};
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).empty());
    }

    TEST(TileFlightsTest, AViewerWhoseHandIsHiddenFliesFromTheMiddleOfIt) {
        Scene before;  // viewerHand empty: the hand is not face up, so no tile is known
        Scene afterScene = before;
        afterScene.pile = {{0, T("5p")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, 0));
    }

    TEST(TileFlightsTest, AFaceUpHandOfAnotherSeatDiscardsFromTheSlotOfThatTileAtEachPosition) {
        for (Seat seat = 1; seat < kSeatCount; ++seat) {
            Scene before;
            before.openHand[seat] = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
            Scene afterScene = before;
            afterScene.openHand[seat] = Tiles({"1p", "2p", "3p", "4s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd", "Gd"});
            afterScene.pile = {{seat, T("5s")}};
            const TableSnapshot beforeSnapshot = Snapshot(before);
            const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
            ASSERT_EQ(flights.size(), 1u) << "seat " << seat;
            EXPECT_TRUE(flights[0].key == Discard(seat, 0)) << "seat " << seat;
            EXPECT_TRUE(flights[0].source == Hand(seat, 4)) << "seat " << seat;
        }
    }

    TEST(TileFlightsTest, ADuplicateInAFaceUpHandOfAnotherSeatUsesTheNextUnusedCopy) {
        Scene before;
        before.openHand[2] = Tiles({"1p", "2p", "5p", "5p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd"});
        Scene afterScene = before;
        afterScene.openHand[2] = Tiles({"1p", "2p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd"});
        afterScene.pile = {{2, T("5p")}, {2, T("5p")}};
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 2u);
        EXPECT_TRUE(flights[0].source == Hand(2, 2));
        EXPECT_TRUE(flights[1].source == Hand(2, 3));
    }

    TEST(TileFlightsTest, TheFaceUpHandOfOneSeatDoesNotLendItsTilesToAnotherSeatOrToAHandOfBacks) {
        Scene before;
        before.openHand[2] = Tiles({"1p", "2p", "3p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew", "Rd", "Rd"});
        Scene afterScene = before;
        afterScene.pile = {{1, T("2p")}, {3, T("5s")}};  // seats 1 and 3 show backs; the tiles are in the hand of seat 2 only
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 2u);
        EXPECT_TRUE(flights[0].source == MiddleSlot(beforeSnapshot, 1));
        EXPECT_TRUE(flights[1].source == MiddleSlot(beforeSnapshot, 3));
    }

    TEST(TileFlightsTest, EveryFlightNamesASlotOfTheNewFrameAndTheResultIsDeterministic) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "5p", "5p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        before.pile = {{3, T("5p")}, {1, T("2s")}};
        Scene afterScene = before;
        afterScene.viewerHand = Tiles({"1p", "2p", "6s", "7s", "8s", "3m", "4m", "5m", "Ew", "Ew", "Rd"});
        afterScene.pile = {{3, T("5p")}, {1, T("2s")}, {2, T("9s")}};
        afterScene.melds[0] = {MakeMeld(MeldKind::Pung, "5p", false, 3, "5p")};
        afterScene.melds[1] = {MakeMeld(MeldKind::Kong, "Rd", true)};
        afterScene.wall = kWallTiles - 2;
        afterScene.drawSeat = 3;
        afterScene.drawIndex = kHandSize;
        afterScene.concealed[3] = kHandSize + 1;
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto first = PlanFlights(beforeSnapshot, after, {});
        const auto second = PlanFlights(beforeSnapshot, after, {});
        ASSERT_FALSE(first.empty());
        ExpectOnlySlotsOfAfter(first, after);
        ASSERT_EQ(first.size(), second.size());
        for (size_t i = 0; i < first.size(); ++i) {
            EXPECT_TRUE(first[i].key == second[i].key);
            EXPECT_TRUE(first[i].source == second[i].source);
        }
    }

    // -- a mahjong on a discard --

    TEST(TileFlightsTest, AMahjongOnADiscardFliesTheWinningTileFromThePileSlotToTheWinnersHandSlotAtEachPosition) {
        for (Seat winner = 0; winner < kSeatCount; ++winner) {
            const Seat discarder = NextSeat(winner);
            Scene before;
            before.pile = {{discarder, T("5p")}};
            Scene afterScene = before;
            afterScene.pile = {};
            afterScene.concealed[winner] = kHandSize + 1;
            afterScene.winSeat = winner;
            afterScene.winIndex = 6;
            const TableSnapshot beforeSnapshot = Snapshot(before);
            const TableSnapshot after = Snapshot(afterScene);
            const auto flights = PlanFlights(beforeSnapshot, after, {});
            ASSERT_EQ(flights.size(), 1u) << "winner " << winner;
            EXPECT_TRUE(flights[0].key == Hand(winner, 6)) << "winner " << winner;
            EXPECT_TRUE(flights[0].source == Discard(discarder, 0)) << "winner " << winner;
            ExpectOnlySlotsOfAfter(flights, after);
        }
    }

    TEST(TileFlightsTest, AMahjongOnADiscardTakesTheLastPileEntryWhateverTheOtherEntriesAre) {
        Scene before;
        before.pile = {{2, T("1s")}, {3, T("9m")}, {1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {{2, T("1s")}, {3, T("9m")}};
        afterScene.concealed[0] = kHandSize + 1;
        afterScene.winSeat = 0;
        afterScene.winIndex = 13;
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Hand(0, 13));
        EXPECT_TRUE(flights[0].source == Discard(1, 2));
    }

    TEST(TileFlightsTest, AWinningTileHeldTwiceFliesTheLastCopy) {
        Scene before;
        before.viewerHand = Tiles({"1p", "2p", "3p", "5p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew"});
        before.pile = {{1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.viewerHand = Tiles({"1p", "2p", "3p", "5p", "5p", "6p", "4s", "5s", "6s", "7m", "8m", "9m", "Ew", "Ew"});
        afterScene.winSeat = 0;
        afterScene.winIndex = 4;  // the last 5p
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const auto flights = PlanFlights(beforeSnapshot, Snapshot(afterScene), {});
        ASSERT_EQ(flights.size(), 1u);
        EXPECT_TRUE(flights[0].key == Hand(0, 4));
        EXPECT_TRUE(flights[0].source == Discard(1, 0));
    }

    TEST(TileFlightsTest, NoWinFlightWhenBothFramesShowTheWin) {
        Scene before;
        before.pile = {{1, T("5p")}};
        before.concealed[2] = kHandSize + 1;
        before.winSeat = 2;
        before.winIndex = 6;
        Scene afterScene = before;
        afterScene.pile = {};
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).empty());
    }

    TEST(TileFlightsTest, NoWinFlightWhenTheOldPileHasNoSuchEntry) {
        Scene before;  // the discard and the win fall into one batch: the pile is empty before
        Scene afterScene = before;
        afterScene.concealed[2] = kHandSize + 1;
        afterScene.winSeat = 2;
        afterScene.winIndex = 6;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).empty());

        // the entry is still in the new pile: it did not leave
        Scene stays = before;
        stays.pile = {{1, T("5p")}};
        Scene staysAfter = stays;
        staysAfter.concealed[2] = kHandSize + 1;
        staysAfter.winSeat = 2;
        staysAfter.winIndex = 6;
        EXPECT_TRUE(PlanFlights(Snapshot(stays), Snapshot(staysAfter), {}).empty());
    }

    TEST(TileFlightsTest, NoWinFlightForASelfDrawOrWithoutAWinner) {
        Scene before;
        before.pile = {{1, T("5p")}};
        Scene afterScene = before;
        afterScene.pile = {};  // the entry is gone (a claimed tile, say) but nobody won on it
        afterScene.concealed[2] = kHandSize + 1;
        EXPECT_TRUE(PlanFlights(Snapshot(before), Snapshot(afterScene), {}).empty());
    }

    TEST(TileFlightsTest, TheOtherSlotsOfTheWinnersHandDoNotFlyAndThePlanIsDeterministic) {
        Scene before;
        before.pile = {{3, T("2m")}};
        Scene afterScene = before;
        afterScene.pile = {};
        afterScene.concealed[1] = kHandSize + 1;
        afterScene.winSeat = 1;
        afterScene.winIndex = 13;
        const TableSnapshot beforeSnapshot = Snapshot(before);
        const TableSnapshot after = Snapshot(afterScene);
        const auto first = PlanFlights(beforeSnapshot, after, {});
        const auto second = PlanFlights(beforeSnapshot, after, {});
        ASSERT_EQ(first.size(), 1u);
        ASSERT_EQ(second.size(), 1u);
        EXPECT_TRUE(first[0].key == second[0].key);
        EXPECT_TRUE(first[0].source == second[0].source);
        for (int i = 0; i <= kHandSize; ++i) {
            EXPECT_EQ(FlightOf(first, Hand(1, i)) != nullptr, i == 13) << "slot " << i;
        }
    }

}  // namespace BECore::Mahjong::Tests
