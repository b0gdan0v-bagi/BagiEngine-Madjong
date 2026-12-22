#include <BECore/Time/FrameDemand.h>
#include <Mahjong/Table/TileFlights.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/UiStyleTestSupport.h>

namespace BECore::Mahjong::Tests {

    // The flights are over long before the next computer step, so the pace does not change
    static_assert(kTileFlightSeconds < kComputerStepSeconds);

    namespace {

        constexpr const char* kSeat1HoldsThree5p = "5p 5p 5p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
        constexpr const char* kThree1pHand = "1p 1p 1p 4s 7s 1m 4m 7m 4p 7p Sw Ew Gd";
        /// A quarter of a second: exact in floats, so sums of it are exact; half a blink period (0.5 s) is a quarter.
        constexpr float kQuarter = 0.25f;
        /// Seat 0 waits on the 5p with a pair of winds (the others wait as `kSeat2Waits`, `kSeat3Waits`) and declares with its first discard.
        constexpr const char* kWaitingHand0 = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Sw Sw";

    }  // namespace

    /**
     * What the flights of the table let be seen and what waits for them: faces, marks, the blink of a new set, the pace. Where each tile
     * flies from and to is in `MahjongTableBoardTest`.
     */
    class MahjongTableFlightTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            MahjongTableTestBase::SetUp();
            if (HasFatalFailure()) {
                return;
            }
            UseFlights();
        }

        HandModel& Model() const {
            return _game->GetMatch().Hand();
        }

        TableSession& Session() const {
            return _game->GetSession();
        }

        /// A match with `seats` and a fixed model laid; the first frame is drawn (nothing flies: nothing was drawn before).
        void StartWith(const SeatSetup& seats, const HandModel& model) {
            ASSERT_NO_FATAL_FAILURE(MahjongTableTestBase::StartWith(seats, model));
            ASSERT_EQ(_table->FlightCount(), 0u) << "the first frame of a table has nothing to fly from";
        }

        /// The middle hand slot of `seat`, where a tile of a hand that shows no identity leaves from.
        static FlightOrigin MiddleHand(const TableLayout& layout, Seat seat) {
            int count = 0;
            for (const TileSlot& slot : layout.slots) {
                count += slot.role == SlotRole::HandTile && slot.seat == seat ? 1 : 0;
            }
            return SlotOrigin(layout, SlotRole::HandTile, seat, count / 2);
        }

        static FlightOrigin LastWallStack(const TableLayout& layout) {
            const TileSlot* last = nullptr;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::WallStack && (last == nullptr || slot.index > last->index)) {
                    last = &slot;
                }
            }
            EXPECT_NE(last, nullptr) << "the wall has stacks";
            return last != nullptr ? FlightOrigin{last->rect, last->rotation} : FlightOrigin{};
        }

        static SlotKey Pile(Seat seat, int entry) {
            return {SlotRole::DiscardTile, seat, entry, 0};
        }

        /// The place of `tile` in the hand of `seat` as the model holds it now.
        SlotKey InHand(Seat seat, Tile tile) const {
            return {SlotRole::HandTile, seat, IndexOf(seat, tile), 0};
        }

        /// The pose of the tile that flies from `from` to the slot `to` of the last layout, `fraction` of the flight's time into it.
        TilePose InTheAir(const FlightOrigin& from, const SlotKey& to, float fraction) const {
            const TileSlot* slot = SlotOf(to.role, to.seat, to.index, to.part);
            if (slot == nullptr) {
                ADD_FAILURE() << "no slot role " << static_cast<int>(to.role) << " seat " << to.seat << " index " << to.index;
                return {};
            }
            return PoseBetween(from, *slot, Ease(kTileFlightEase, fraction));
        }

        /// Every slot of the layout is drawn once whatever flies: as many tile draws as slots.
        void ExpectEverySlotDrawnOnce() const {
            EXPECT_EQ(TileCalls().size(), _table->GetLayout().slots.size());
        }

        /// The meld tile slots of `seat`'s meld `meld` in the last layout, by part.
        Vector<const TileSlot*> MeldSlots(Seat seat, int meld) const {
            Vector<const TileSlot*> found;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.role == SlotRole::MeldTile && slot.seat == seat && slot.index == meld) {
                    found.push_back(&slot);
                }
            }
            return found;
        }

        /// The tile draws that show a face (not a back, not a wall stack), counted from the draw calls (the order of a frame with flights is not the order of the slots).
        int FaceUpCalls() const {
            int faces = 0;
            for (const DrawCall& call : TileCalls()) {
                faces += SameSource(call, BackRect()) || SameSource(call, StackRect()) ? 0 : 1;
            }
            return faces;
        }

        /// The tiles that are public in the last layout: the pile, the bonus tiles and the open sets.
        int PublicFaces() const {
            int count = 0;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.role == SlotRole::DiscardTile || slot.role == SlotRole::BonusTile) {
                    ++count;
                } else if (slot.role == SlotRole::MeldTile && !Hand().GetHand(slot.seat).melds[static_cast<size_t>(slot.index)].concealed) {
                    ++count;
                }
            }
            return count;
        }

        int HeldBy(Seat seat) const {
            return static_cast<int>(Hand().GetHand(seat).concealed.size());
        }

        /// No concealed tile is face up: only public tiles show a face.
        void ExpectNoConcealedFace() const {
            EXPECT_EQ(FaceUpCalls(), PublicFaces());
        }

        /// Seat 0 has declared with its first discard; after the four discards of the default it is to act again with the Nw drawn, and seat 1
        /// draws a Sw next, which seat 0 may pung.
        static HandModel ViewerDeclaredModel(const char* discards = "Gd Rd Wd Gd") {
            FixedWallSpec spec;
            spec.hands[kSeat0] = kWaitingHand0;
            spec.hands[kSeat1] = kQuiet1;
            spec.hands[kSeat2] = kSeat2Waits;
            spec.hands[kSeat3] = kSeat3Waits;
            spec.live = "Gd Rd Wd Gd Nw Sw";
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(Lap(model, discards, {kSeat0}));
            EXPECT_TRUE(model.GetHand(kSeat0).callingDeclared);
            return model;
        }

        /// `color` is drawn exactly once in the last frame, at `rect`.
        void ExpectOneRectAt(const Color& color, const Rect& rect, const char* what) const {
            const Vector<Rect> found = RectsOf(color);
            ASSERT_EQ(found.size(), 1u) << what;
            EXPECT_TRUE(SameRect(found[0], rect)) << what << ": at " << found[0].x << "," << found[0].y << " " << found[0].w << "x" << found[0].h << ", expected " << rect.x << "," << rect.y << " "
                                                  << rect.w << "x" << rect.h;
        }

        /// Runs the batch just drawn through its start, half way and landing, and calls `check(arrival fraction)` after each draw.
        template <class Check>
        void AtStartHalfAndLanding(Check check) {
            check(0.0f);
            AdvanceTime(kHalfFlight);
            Draw();
            check(0.5f);
            AdvanceTime(kHalfFlight);
            Draw();
            check(1.0f);
        }

        /// The fill that lies behind the meld `meld` of `seat` in the last layout.
        Rect HighlightOf(Seat seat, int meld) const {
            return Grown(BoundsOfMeld(_table->GetLayout(), seat, meld), kActingMargin);
        }

        /// Seat 1 (the person) pungs the 5p East has discarded; the batch has just been drawn, three tiles are in the air. `before` is the
        /// layout of the frame before.
        void PungByThePerson(TableLayout& before) {
            ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
            AdvanceTime(kTileFlightSeconds);
            Draw();
            before = _table->GetLayout();
            EmitAction("MahjongClaimPung");
            ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
            Draw();
            ASSERT_EQ(_table->FlightCount(), 3u);
        }
    };

    // ----- frames on demand -----

    TEST_F(MahjongTableFlightTest, OnDemandOnlyATableThatMovesAsksForFrames) {
        FrameDemand& demand = CoreManager::GetFrameDemand();
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        FrameDemand::Clock::time_point now{};
        // More frames than the settle frames, and whether the last one still asked for another
        const auto asks = [&] {
            for (int i = 0; i < FrameDemand::kSettleFrames + 2; ++i) {
                static_cast<void>(demand.Plan(now, {}));
                demand.BeginFrame(now);
                AdvanceTime(kTileFlightSeconds / 16.0f);
                Draw();
                demand.EndFrame();
            }
            return demand.Plan(now, {}).kind == FramePlanKind::Frame;
        };

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p Gd"))));
        EXPECT_FALSE(asks()) << "the table waits for the person";

        ASSERT_FALSE(ClickHandTile(IndexOf(kSeat0, T("4s"))));
        EXPECT_TRUE(asks()) << "tiles fly";
        AdvanceTime(kTileFlightSeconds);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        EXPECT_TRUE(asks()) << "a computer is to act";

        _game->OpenOptions();
        ASSERT_TRUE(_game->IsTablePaused());
        EXPECT_FALSE(asks()) << "the table is paused";
        demand.Reset();
    }

    // ----- no peeking -----

    TEST_F(MahjongTableFlightTest, AnOpponentsConcealedKongFliesAsFourBacksAndShowsNoFace) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p 5p");
        spec.hands[kSeat1] = kSeat1HoldsThree5p;
        spec.loose = "9m";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(Lap(model, "9p"));  // seat 1 has drawn the fourth 5p
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));

        ASSERT_TRUE(Model().DeclareConcealedKong(kSeat1, T("5p")).has_value());
        Draw();

        ASSERT_EQ(_table->FlightCount(), 5u) << "the four of the kong and the loose tile";
        AtStartHalfAndLanding([&](float fraction) {
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat0)) << "fraction " << fraction;
            ExpectEverySlotDrawnOnce();
        });
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongTableFlightTest, ForAPersonNoTileOfAnOpponentInTheAirShowsAFaceBeforeItIsPublic) {
        constexpr SeatSetup kPersonAtSeat3{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Person};
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat3, MakeModel(SpecOf(kPlainHand, "9p Gd Rd Wd"))));
        // The viewer's own concealed tiles are faces; everything else that shows a face is public
        for (int step = 0; step < kFlightSteps; ++step) {
            ASSERT_TRUE(Session().StepComputer().has_value());
            Draw();
            EXPECT_GT(_table->FlightCount(), 0u) << "step " << step;
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat3));
            ExpectEverySlotDrawnOnce();
            AdvanceTime(kHalfFlight);
            Draw();
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat3));
            AdvanceTime(kHalfFlight);
            Draw();
            ASSERT_EQ(_table->FlightCount(), 0u) << "step " << step << " moves " << Hand().Moves().size();
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat3));
        }
    }

    TEST_F(MahjongTableFlightTest, UnderTheHotSeatCoverNothingFliesAndNoConcealedTileIsFaceUpThenRevealOpensTheViewersFlights) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd Rd");
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(spec));
        Draw();
        ASSERT_TRUE(Session().HandoffPending()) << "the cover for seat 0 is up";
        ExpectNoConcealedFace();

        // Seat 0 shows itself, discards; seat 1 (a person) is next, so the cover goes up for it and the viewer changes: nothing flies across
        Session().Reveal();
        Draw();
        ASSERT_TRUE(Session().PerformPerson(HandAction::MakeDiscard(T("4s"), false)).has_value());
        ASSERT_TRUE(Session().HandoffPending());
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u) << "the viewer changed: no flight crosses it";
        ExpectNoConcealedFace();
        ExpectEverySlotDrawnOnce();

        // After Reveal seat 1 is the viewer: what flies now is its own discard and the draw of the next, a computer, as a back
        Session().Reveal();
        Draw();
        ASSERT_EQ(_table->GetLayout().viewer, kSeat1);
        ASSERT_TRUE(Session().PerformPerson(HandAction::MakeDiscard(T("2m"), false)).has_value());
        Draw();
        ASSERT_EQ(_table->GetLayout().viewer, kSeat1);
        ASSERT_EQ(_table->FlightCount(), 2u);
        AtStartHalfAndLanding([&](float fraction) {
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat1)) << "fraction " << fraction;
            ExpectEverySlotDrawnOnce();
        });
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    // ----- nothing lost, nothing drawn twice, nothing moved in the model -----

    TEST_F(MahjongTableFlightTest, ABatchOfManyMovesFromTheControlApiFliesTheFinalSlotsAndBreaksNothing) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p");
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        EXPECT_FALSE(ClickHandTile(IndexOf(kSeat0, T("9p"))));
        Draw();
        AdvanceTime(kTileFlightSeconds);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        const size_t moves = Hand().Moves().size();

        // The control API does not wait: the three computers play until the person acts again, all in one batch
        ASSERT_GT(Session().RunComputers(), 2);
        ASSERT_GE(Hand().Moves().size(), moves + 3);
        Draw();

        EXPECT_GE(_table->FlightCount(), 3u);
        ExpectEverySlotDrawnOnce();
        AdvanceTime(kTileFlightSeconds);
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        ExpectEverySlotDrawnOnce();
        ExpectTableDrawn(false, Session().Viewer());
    }

    TEST_F(MahjongTableFlightTest, FlightsOffPlanNothingAndTilesStayAtTheirSlots) {
        _table->SetTileFlightSeconds(0.0f);
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd");
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        EXPECT_FALSE(ClickHandTile(IndexOf(kSeat0, T("4s"))));
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        ExpectTableDrawn(false, kSeat0);
    }

    TEST_F(MahjongTableFlightTest, TheModelAndTheSessionAreTheSameWithFlightsOnAndOffOverAWholeHandOfComputers) {
        const auto play = [&](bool flights, Vector<String>& log) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers, kSeed));
            _table->SetTileFlightSeconds(flights ? kTileFlightSeconds : 0.0f);
            Draw();
            const auto firstVersion = Session().Version();  // the counter runs on across matches: what is compared is the distance from the start
            for (int period = 0; period < kActionLimit && Session().GetPhase() == SessionPhase::Playing; ++period) {
                for (int quarter = 0; quarter < 4; ++quarter) {  // the fourth ends the period of the pace: the computer plays
                    AdvanceTime(kQuarter);
                    Draw();
                    ExpectEverySlotDrawnOnce();
                }
                log.push_back(Format("{} {}", Session().Version() - firstVersion, Snapshot(Hand())));
            }
            ASSERT_NE(Session().GetPhase(), SessionPhase::Playing) << "the hand ended";
        };
        Vector<String> withFlights;
        Vector<String> without;
        ASSERT_NO_FATAL_FAILURE(play(true, withFlights));
        ASSERT_NO_FATAL_FAILURE(play(false, without));
        EXPECT_EQ(withFlights, without);
        EXPECT_GT(withFlights.size(), 20u);
    }

    // ----- the marks follow the flying tile -----

    TEST_F(MahjongTableFlightTest, TheTintOfTheLastDiscardIsOnTheFlyingTileAndThenOnItsSlot) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd");
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        const TableLayout before = _table->GetLayout();
        const int index = IndexOf(kSeat0, T("4s"));
        ASSERT_GE(index, 0);
        EXPECT_FALSE(ClickHandTile(index));
        Draw();

        const FlightOrigin from = SlotOrigin(before, SlotRole::HandTile, kSeat0, index);
        AtStartHalfAndLanding([&](float fraction) {
            ExpectOneRectAt(kLastDiscardMark, BoxOf(InTheAir(from, Pile(kSeat0, 0), fraction)), "the tint of the last discard");
            ExpectEverySlotDrawnOnce();
        });
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongTableFlightTest, TheTintOfTheDrawnTileIsOnTheFlyingTileAndThenOnItsPlaceInTheRow) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd Rd Wd 8s");
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(Lap(model, "9p Gd Rd"));
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));
        const TableLayout before = _table->GetLayout();
        ASSERT_TRUE(Model().Discard(kSeat3, T("Wd")).has_value());
        ASSERT_EQ(Model().DrawnTile(kSeat0), T("8s"));
        Draw();

        AtStartHalfAndLanding([&](float fraction) {
            ExpectOneRectAt(kDrawnTileMark, BoxOf(InTheAir(LastWallStack(before), InHand(kSeat0, T("8s")), fraction)), "the tint of the drawn tile");
            ExpectOneRectAt(kLastDiscardMark, BoxOf(InTheAir(MiddleHand(before, kSeat3), Pile(kSeat3, 3), fraction)), "the tint of the discard that came with it");
        });
    }

    TEST_F(MahjongTableFlightTest, TheBarOfTheClaimedEdgeTravelsWithTheClaimedTile) {
        TableLayout before;
        ASSERT_NO_FATAL_FAILURE(PungByThePerson(before));
        const TileSlot* claimed = nullptr;
        for (const TileSlot* slot : MeldSlots(kSeat1, 0)) {
            claimed = slot->claimEdge != Edge::None ? slot : claimed;
        }
        ASSERT_NE(claimed, nullptr);
        // Seat 1 is the viewer and took the tile from the seat on its left, into an unturned set: the bar is on the tile's own left side
        // all the way from the turned pile
        ASSERT_EQ(claimed->claimEdge, Edge::Left);
        ASSERT_EQ(claimed->rotation, 0.0f);
        const FlightOrigin from = SlotOrigin(before, SlotRole::DiscardTile, kSeat0, 0);
        const SlotKey to = SlotKey::Of(*claimed);
        AtStartHalfAndLanding([&](float fraction) {
            const TilePose tile = InTheAir(from, to, fraction);
            const Rect bar = BarOf(tile.upright, Edge::Left, kItemClaimedEdgeWidth * tile.upright.w / kItemWidth);
            ExpectOneRectAt(kClaimedEdge, BoxOf(bar, tile), "the bar of the claimed edge");
        });
    }

    TEST_F(MahjongTableFlightTest, TheFrameOfThePendingDiscardFollowsTheDiscardInTheAir) {
        FixedWallSpec spec = SpecOf(kPlainHand, "5p");
        spec.hands[kSeat1] = kPairOfFivesHand;
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, MakeModel(spec)));
        const TableLayout before = _table->GetLayout();
        ASSERT_TRUE(Model().Discard(kSeat0, T("5p")).has_value());
        ASSERT_EQ(Model().GetPhase(), Phase::Claim);
        Draw();

        // The person's claim buttons are live while the discard flies, and the frame says so
        const FlightOrigin from = MiddleHand(before, kSeat0);
        AtStartHalfAndLanding([&](float fraction) {
            const TilePose tile = InTheAir(from, Pile(kSeat0, 0), fraction);
            const float across = kItemPendingMargin * tile.upright.w / kItemWidth;
            const float along = kItemPendingMargin * tile.upright.h / kItemHeight;
            const Rect frame(tile.upright.x - across, tile.upright.y - along, tile.upright.w + 2.0f * across, tile.upright.h + 2.0f * along);
            ExpectOneRectAt(kPendingFrame, BoxOf(frame, tile), "the frame of the pending discard");
            ExpectOneRectAt(kLastDiscardMark, BoxOf(tile), "the tint of the pending discard");
        });
        EmitAction("MahjongClaimPung");  // the buttons work during a flight too: nothing refuses this one
        EXPECT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
    }

    TEST_F(MahjongTableFlightTest, TheBarOfASafeDiscardIsOnTheFlyingDrawnTileOfADeclaredHand) {
        // Seat 0 has declared; seat 3 is to discard, and the draw that follows is seat 0's: the Nw, which is no part of its shape
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ViewerDeclaredModel("Gd Rd Wd")));
        const TableLayout before = _table->GetLayout();
        ASSERT_TRUE(Model().Discard(kSeat3, T("Gd")).has_value());
        ASSERT_EQ(Model().DrawnTile(kSeat0), T("Nw"));
        Draw();

        AtStartHalfAndLanding([&](float fraction) {
            const Rect tile = BoxOf(InTheAir(LastWallStack(before), InHand(kSeat0, T("Nw")), fraction));
            const float height = kKeepsWaitingBarHeight * tile.h / kItemHeight;
            const Rect bar(tile.x, tile.y + tile.h - height, tile.w, height);
            const Vector<Rect> bars = RectsOf(kKeepsWaitingMark);
            const bool onTheFlyingTile = std::any_of(bars.begin(), bars.end(), [&](const Rect& found) { return SameRect(found, bar); });
            EXPECT_TRUE(onTheFlyingTile) << "fraction " << fraction << ": the bar of the drawn Nw is inside the bottom edge of the tile in the air";
            ExpectOneRectAt(kDrawnTileMark, tile, "the tint of the drawn tile");
            ExpectEverySlotDrawnOnce();
        });
    }

    TEST_F(MahjongTableFlightTest, TheTurnBackdropTheCallingFrameAndTheSeatPlatesAreTheSameWithAFlightAsWithout) {
        const Vector<Color> colors = {kTurnMark, Palette().seatPlate, kSeatTurnFrame, kDealerMark, kCallingFrame};
        const auto play = [&](bool flights, Vector<Vector<Rect>>& seen) {
            _table->SetTileFlightSeconds(flights ? kTileFlightSeconds : 0.0f);
            ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ViewerDeclaredModel()));
            const int drawn = IndexOf(kSeat0, T("Nw"));
            ASSERT_GE(drawn, 0);
            EXPECT_FALSE(ClickHandTile(drawn));
            Draw();
            EXPECT_EQ(_table->FlightCount() > 0u, flights);
            AdvanceTime(kHalfFlight);
            Draw();
            for (const Color& color : colors) {
                seen.push_back(RectsOf(color));
            }
        };
        Vector<Vector<Rect>> with;
        Vector<Vector<Rect>> without;
        ASSERT_NO_FATAL_FAILURE(play(true, with));
        ASSERT_NO_FATAL_FAILURE(play(false, without));
        ASSERT_EQ(with.size(), without.size());
        for (size_t i = 0; i < with.size(); ++i) {
            ASSERT_EQ(with[i].size(), without[i].size()) << "colour " << i;
            for (size_t k = 0; k < with[i].size(); ++k) {
                EXPECT_TRUE(SameRect(with[i][k], without[i][k])) << "colour " << i << " rect " << k;
            }
        }
        EXPECT_FALSE(with[4].empty()) << "the frame of the declared hand is drawn";
        EXPECT_FALSE(with[0].empty()) << "and so is the turn backdrop";
    }

    // ----- the blink of a set waits for its tiles -----

    TEST_F(MahjongTableFlightTest, TheSetBlinksOnlyAfterItsTilesHaveLandedAndThenForItsWholeTime) {
        TableLayout before;
        ASSERT_NO_FATAL_FAILURE(PungByThePerson(before));
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "the tiles are in the air";
        AdvanceTime(kHalfFlight);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 3u);
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "half way";
        AdvanceTime(kHalfFlight);
        Draw();

        ASSERT_EQ(_table->FlightCount(), 0u);
        ExpectOneRectAt(kClaimHighlight, HighlightOf(kSeat1, 0), "on at the moment of landing");
        Draw();
        EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u) << "drawing again changes nothing";
        AdvanceTime(kQuarter);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "the second half of the period";
        AdvanceTime(kQuarter);
        Draw();
        EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u) << "the next period";
        AdvanceTime(kClaimHighlightSeconds);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "gone after kClaimHighlightSeconds more";
        AdvanceTime(kQuarter);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
    }

    TEST_F(MahjongTableFlightTest, WithoutAFlightTheSetBlinksAtOnce) {
        _table->SetTileFlightSeconds(0.0f);
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        EmitAction("MahjongClaimPung");
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        ExpectOneRectAt(kClaimHighlight, HighlightOf(kSeat1, 0), "on at the moment of the move");
        AdvanceTime(kQuarter);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
    }

    TEST_F(MahjongTableFlightTest, FlightsSwitchedOffInTheAirEndAtOnceAndTheSetBlinks) {
        TableLayout before;
        ASSERT_NO_FATAL_FAILURE(PungByThePerson(before));
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
        _table->SetTileFlightSeconds(0.0f);
        AdvanceTime(0.01f);
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        ExpectOneRectAt(kClaimHighlight, HighlightOf(kSeat1, 0), "nothing is left in the air to wait for");
    }

    TEST_F(MahjongTableFlightTest, TheDelayOfTheBlinkRunsOnlyWhileTheTableIsLive) {
        for (const bool rules : {false, true}) {
            TableLayout before;
            ASSERT_NO_FATAL_FAILURE(PungByThePerson(before));
            AdvanceTime(kHalfFlight);
            Draw();
            if (rules) {
                _game->OpenRules();
            } else {
                _game->OpenSetup();
            }
            UpdateScene();  // the frame that opens the screen: the board is told to hold its moves
            AdvanceTime(5.0f);
            Draw();
            EXPECT_EQ(_table->FlightCount(), 3u) << (rules ? "rules" : "setup");
            EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
            if (rules) {
                _game->CloseRules();
            } else {
                _game->CloseSetup();
            }
            UpdateScene();
            AdvanceTime(kHalfFlight);
            Draw();
            ASSERT_EQ(_table->FlightCount(), 0u) << (rules ? "rules" : "setup");
            ExpectOneRectAt(kClaimHighlight, HighlightOf(kSeat1, 0), "on when the second half of the flight has run");
        }
    }

    TEST_F(MahjongTableFlightTest, ASecondSetLaidDuringTheFlightRestartsTheDelayOnItsOwnTiles) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p 5p");
        spec.hands[kSeat1] = "5p 5p 5p 5s 5s 5s 2p 8p 2s 8s 2m 5m 8m";
        spec.loose = "5s 9m";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(Lap(model, "9p"));  // seat 1 has drawn the fourth 5p
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));

        ASSERT_TRUE(Model().DeclareConcealedKong(kSeat1, T("5p")).has_value());
        ASSERT_EQ(Model().DrawnTile(kSeat1), T("5s"));
        Draw();
        ASSERT_GT(_table->FlightCount(), 0u);
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
        AdvanceTime(kHalfFlight);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());

        ASSERT_TRUE(Model().DeclareConcealedKong(kSeat1, T("5s")).has_value());
        ASSERT_EQ(Model().GetHand(kSeat1).melds.size(), 2u);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "the new set's tiles are in the air";
        AdvanceTime(kHalfFlight);
        Draw();
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << "the first batch would have landed by now; the second has not";
        ASSERT_GT(_table->FlightCount(), 0u);
        AdvanceTime(kHalfFlight);
        Draw();
        ASSERT_EQ(_table->FlightCount(), 0u);
        ExpectOneRectAt(kClaimHighlight, HighlightOf(kSeat1, 1), "the blink is on the second set");
    }

    // ----- a face-up flight after the cover, and a new match -----

    TEST_F(MahjongTableFlightTest, AfterRevealTheViewersConcealedKongFliesAsFourFaces) {
        FixedWallSpec own = SpecOf(kThree1pHand, "1p");
        own.loose = "9m";
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(own));
        Draw();
        ASSERT_TRUE(Session().HandoffPending());
        Session().Reveal();
        Draw();
        ASSERT_EQ(Session().Viewer(), kSeat0);

        ASSERT_TRUE(Session().PerformPerson(HandAction::MakeConcealedKong(T("1p"))).has_value());
        ASSERT_FALSE(Session().HandoffPending());
        Draw();

        ASSERT_EQ(_table->FlightCount(), 5u) << "the four of the kong and the loose tile";
        AtStartHalfAndLanding([&](float fraction) {
            // The viewer's own concealed set is no public one, and it sees all four of it
            EXPECT_EQ(FaceUpCalls(), PublicFaces() + HeldBy(kSeat0) + 4) << "fraction " << fraction;
            ExpectEverySlotDrawnOnce();
        });
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongTableFlightTest, AMatchStartedWhileTheOldOneHadNoHistoryFliesNothingEvenWhenItHasMadeMoreMovesThanWereSeen) {
        // The old match is in its first hand with no move: the table has seen none. A control `reset` starts a new one and the computers
        // play it on in the same call, so by the next draw it has more moves than were ever seen; that is not news.
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers, 11));
        Draw();
        ASSERT_TRUE(Hand().Moves().empty());
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers, 12));
        ASSERT_GT(Session().RunComputers(), 5);
        ASSERT_GT(Hand().Moves().size(), 5u);
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u) << "a new match starts without flights";
        ExpectEverySlotDrawnOnce();
        // and the batches of the new match fly as usual
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup, 13));
        Draw();
        ASSERT_TRUE(Session().PerformPerson(HandAction::MakeDiscard(Hand().GetHand(kSeat0).concealed.front(), false)).has_value());
        Draw();
        EXPECT_GT(_table->FlightCount(), 0u);
    }

    // ----- resets and the pace -----

    TEST_F(MahjongTableFlightTest, ANewHandAViewerChangeAndAResetLeaveNoFlight) {
        // A reset
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd");
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        EXPECT_FALSE(ClickHandTile(IndexOf(kSeat0, T("4s"))));
        Draw();
        ASSERT_GT(_table->FlightCount(), 0u);
        _game->Reset();
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);
        ExpectEverySlotDrawnOnce();

        // A new hand: the hand is played to its end, the next one is dealt
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        Session().RunComputers();
        Draw();
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(Session().NextHand().has_value());
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u) << "the deal of a new hand is not news";

        // A viewer change: the first person's move hands the screen to the second
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "9p")));
        Draw();
        Session().Reveal();
        Draw();
        ASSERT_EQ(_table->GetLayout().viewer, kSeat0);
        const Tile tile = Hand().GetHand(kSeat0).concealed.front();
        ASSERT_TRUE(Session().PerformPerson(HandAction::MakeDiscard(tile, false)).has_value());
        Draw();
        EXPECT_EQ(_table->GetLayout().viewer, kSeat1);
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongTableFlightTest, StepsAtThePaceFlyAndLandBeforeTheNextStep) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        // A tile starts to fly in the frame of its step and goes on in the frames after it, so the step is reached in short ones
        constexpr float kShortFrame = 1.0f / 64.0f;
        constexpr int kMostFrames = static_cast<int>(2.0f * kComputerStepSeconds / kShortFrame);
        for (int step = 0; step < kFlightSteps; ++step) {
            const size_t moves = Hand().Moves().size();
            for (int frame = 0; frame < kMostFrames && Hand().Moves().size() == moves; ++frame) {
                AdvanceTime(kShortFrame);
            }
            ASSERT_GT(Hand().Moves().size(), moves) << "step " << step;
            Draw();
            EXPECT_GT(_table->FlightCount(), 0u) << "step " << step;
            ExpectEverySlotDrawnOnce();
            AdvanceTime(kTileFlightSeconds);  // the clock of the pace has run only that far since the step
            Draw();
            EXPECT_EQ(_table->FlightCount(), 0u) << "step " << step << ": landed before the next step is due";
            ExpectEverySlotDrawnOnce();
        }
    }

}  // namespace BECore::Mahjong::Tests
