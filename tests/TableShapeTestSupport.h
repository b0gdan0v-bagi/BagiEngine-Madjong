#pragma once

#include <Mahjong/Table/TapSelect.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/RectTestSupport.h>

/**
 * The fixture of the tests of the table in the portrait, narrow and wide views, and the checks they share. The fixture's renderer stands for
 * the window (`SetWindow`). In the design window of a shape (its view at density 1) the view is the output, so a rect of a draw call is a
 * rect of the layout; the fitted windows put bars on a pair of sides and the tests map the layout through `TableFit`. A check takes the
 * windows it is asked at and starts a match of its own in each; its messages name the window.
 */
namespace BECore::Mahjong::Tests {

    /// The fill behind a set and the frame of a declared hand reach this far past the tiles (`kActingMargin` of the component).
    inline constexpr float kActingMargin = 4.0f;
    inline constexpr float kPendingMargin = 3.0f;
    /// A tolerance for a mark carried through the fit of the window (single floats).
    inline constexpr float kPixel = 0.05f;
    inline constexpr float kHalfFlight = kTileFlightSeconds * 0.5f;

    inline bool NearRect(const Rect& a, const Rect& b) {
        return SameRect(a, b, kPixel);
    }

    /// The four bars of width `width` on the border of `rect`, inside it, as the table draws a frame.
    inline Vector<Rect> BarsOf(const Rect& rect, float width) {
        return {Rect(rect.x, rect.y, rect.w, width), Rect(rect.x, rect.y + rect.h - width, rect.w, width), Rect(rect.x, rect.y + width, width, rect.h - 2.0f * width),
                Rect(rect.x + rect.w - width, rect.y + width, width, rect.h - 2.0f * width)};
    }

    class MahjongTableShapeTestBase : public MahjongTableTestBase {
    protected:
        using MahjongTableTestBase::StartWith;

        /// A match with seat 0 holding a fixed hand (it is to discard), drawn in `window`.
        void StartIn(const MatrixWindow& window, const SeatSetup& seats = kDefaultSeatSetup) {
            StartWith(window, seats, MakeModel(SpecOf(kPlainHand, "9p"), kSeat0));
        }

        /// A match with `model` laid, drawn in `window`.
        void StartWith(const MatrixWindow& window, const SeatSetup& seats, const HandModel& model) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Lay(model);
            SetWindow(*_renderer, window);
            Draw();
        }

        /// Null when there is no scene.
        const Scene* MahjongScene() const {
            return _manager->GetSceneByName("MahjongScene"_intern);
        }

        /// A rect of the view in output pixels as the window shows it.
        static Rect Out(const MatrixWindow& window, const Rect& rect) {
            return TableFit(window).ToOutput(rect.x, rect.y, rect.w, rect.h);
        }

        /// The middle of a rect of the view in output pixels.
        static Pair<float, float> OutCentre(const MatrixWindow& window, const Rect& rect) {
            const Rect out = Out(window, rect);
            return {out.x + out.w * 0.5f, out.y + out.h * 0.5f};
        }

        /// A click point of the hand tile `index` of the viewer in `window`.
        Pair<float, float> HandTilePoint(const MatrixWindow& window, int index) const {
            const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, index);
            EXPECT_NE(slot, nullptr) << index;
            return slot != nullptr ? OutCentre(window, slot->rect) : Pair<float, float>{0.0f, 0.0f};
        }

        /// How many of `expected` (view units, carried through the fit of the window) are among the rects drawn in `color`.
        int CountDrawn(const MatrixWindow& window, const Color& color, const Vector<Rect>& expected) const {
            const Vector<Rect> drawn = RectsOf(color);
            int found = 0;
            for (const Rect& want : expected) {
                const Rect out = Out(window, want);
                found += std::any_of(drawn.begin(), drawn.end(), [&](const Rect& rect) { return NearRect(rect, out); }) ? 1 : 0;
            }
            return found;
        }

        /// Every draw call of a tile lies inside the output.
        void ExpectEveryTileInsideTheOutput(const MatrixWindow& window, const char* what) const {
            for (const DrawCall& call : TileCalls()) {
                EXPECT_GE(call.rect.x, -kPixel) << window.label.c_str() << " " << what;
                EXPECT_GE(call.rect.y, -kPixel) << window.label.c_str() << " " << what;
                EXPECT_LE(call.rect.x + call.rect.w, window.outputWidth + kPixel) << window.label.c_str() << " " << what;
                EXPECT_LE(call.rect.y + call.rect.h, window.outputHeight + kPixel) << window.label.c_str() << " " << what;
            }
        }

        /// The canvas on `node` is the one on screen: shown and taking input.
        bool Shown(const char* node) const {
            const auto canvas = Canvas(node);
            return canvas && canvas->TakesInput();
        }

        /// Every tile is drawn at its slot, and the hands and melds of the side seats are turned. `windows` are design windows: a draw call is
        /// compared with its slot exactly.
        void ExpectEveryTileAtItsSlotAndTheSideSeatsTurned(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, kSeat0)) << window.label.c_str();
                const TableLayout& layout = _table->GetLayout();
                // The seat on the right (seat 1 for the viewer at seat 0) is turned 270, the seat on the left 90, the top and the bottom not at all
                int turnedLeft = 0;
                int turnedRight = 0;
                for (const TileSlot& slot : layout.slots) {
                    const bool handOrMeld = slot.role == SlotRole::HandTile || slot.role == SlotRole::MeldTile;
                    if (!handOrMeld || slot.seat == layout.viewer || SeatPosition(layout.viewer, slot.seat) == 2) {
                        continue;
                    }
                    const int position = SeatPosition(layout.viewer, slot.seat);
                    EXPECT_EQ(slot.rotation, position == 1 ? 270.0f : 90.0f) << window.label.c_str() << " seat " << slot.seat;
                    (position == 1 ? turnedRight : turnedLeft)++;
                }
                EXPECT_EQ(turnedRight, kDealtTiles) << window.label.c_str();
                EXPECT_EQ(turnedLeft, kDealtTiles) << window.label.c_str();
                size_t turns = 0;
                for (size_t i = 0; i < _renderer->calls.size(); ++i) {
                    turns += _renderer->TurnOf(i) != nullptr ? 1 : 0;
                }
                EXPECT_GE(turns, static_cast<size_t>(2 * kDealtTiles)) << window.label.c_str() << ": the side seats' tiles are drawn turned in the record";
            }
        }

        /// The felt covers the view of the window, and the rim is the four bars of `kRimWidth` units on its border.
        void ExpectFeltAndRimFillTheView(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                const float viewWidth = ViewOf(window).width;
                const float viewHeight = ViewOf(window).height;
                const Rect view = Out(window, Rect(0.0f, 0.0f, viewWidth, viewHeight));
                bool felt = false;
                for (const DrawCall& call : _renderer->calls) {
                    felt = felt || (call.kind == DrawKind::Texture && call.texture != _atlasTexture && NearRect(call.rect, view));
                }
                EXPECT_TRUE(felt) << window.label.c_str() << ": the felt covers the view";
                float area = 0.0f;
                for (const Rect& rect : RectsOf(Palette().feltRim)) {
                    area += rect.w * rect.h;
                }
                const float scale = TableFit(window).scale;
                const float inner = (viewWidth - 2.0f * kRimWidth) * (viewHeight - 2.0f * kRimWidth);
                EXPECT_NEAR(area, (viewWidth * viewHeight - inner) * scale * scale, view.w * view.h * 1e-4f) << window.label.c_str();
            }
        }

        /// The bar of a claimed tile and the frame of a declared hand lie on the screen rectangles of their slots.
        void ExpectMarksOnTheSlots(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                // Seat 1 has pung East's 5p (the bar on the claimed tile), seat 2 has declared its calling hand (the frame round its hand), seat 1 is to act
                ASSERT_NO_FATAL_FAILURE(StartWith(window, kDefaultSeatSetup, OpenPungModel(kSeat1Hand, kSeat2Waits, kSeat3Waits, {kSeat2})));
                const TableLayout& layout = _table->GetLayout();

                const TileSlot* claimed = nullptr;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.claimEdge != Edge::None) {
                        ASSERT_EQ(claimed, nullptr) << "one claimed tile";
                        claimed = &slot;
                    }
                }
                ASSERT_NE(claimed, nullptr) << window.label.c_str();
                EXPECT_EQ(claimed->seat, kSeat1);
                EXPECT_EQ(claimed->claimEdge, Edge::Bottom) << "seat 1 is on the right, the claimed tile came from seat 0 below it";
                EXPECT_EQ(CountDrawn(window, kClaimedEdge, {BarOf(claimed->rect, Edge::Bottom)}), 1) << window.label.c_str();

                const Rect hand = BoundsOf(layout, SlotRole::HandTile, kSeat2);
                EXPECT_EQ(CountDrawn(window, kCallingFrame, BarsOf(Grown(hand, kActingMargin), kCallingFrameWidth)), 4) << window.label.c_str() << ": the frame of the hand at the top";
                EXPECT_EQ(RectsOf(kCallingFrame).size(), 4u) << window.label.c_str() << ": only that hand is framed";
            }
        }

        /// The frame of a hovered chow lies on the two tiles it takes. A window of the compact row is skipped: its buttons have no hover.
        void ExpectChowFrameOnTheTakenTiles(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartWith(window, kPersonAtSeat1, ClaimWindowModel()));
                ASSERT_EQ(_game->GetSession().Actor(), kSeat1);
                if (IsCompactWindow(window)) {
                    continue;
                }
                const auto canvas = Canvas("Actions");
                const UIElement* chow = Element("Actions", "Chow0");
                ASSERT_TRUE(canvas && chow) << window.label.c_str();
                const auto [x, y] = OutputCenterOf(*canvas, *chow);
                SDL_MouseMotionEvent motion{};
                motion.type = SDL_EVENT_MOUSE_MOTION;
                motion.x = x;
                motion.y = y;
                CoreManager::GetUIInput().DispatchMouseMotion(motion);
                Draw();

                const ChowTakes& takes = _table->GetChowTakes();
                ASSERT_EQ(takes.count, 2) << window.label.c_str();
                Vector<Rect> expected;
                for (int k = 0; k < takes.count; ++k) {
                    const int index = IndexOf(kSeat1, takes.tiles[static_cast<size_t>(k)]);
                    const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat1, index);
                    ASSERT_NE(slot, nullptr);
                    for (const Rect& bar : BarsOf(slot->rect, kPendingMargin)) {
                        expected.push_back(bar);
                    }
                }
                EXPECT_EQ(CountDrawn(window, kPendingFrame, expected), static_cast<int>(expected.size())) << window.label.c_str();
            }
        }

        /// A tapped hand tile rises over its slot and is drawn last; in the fullest table of the viewer no raised hand tile covers a tile of
        /// the viewer's bonus and meld rows. `windows` are windows where a tap selects.
        void ExpectSelectedTileRisesClearOfTheRows(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                const int index = 5;
                const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, index);
                ASSERT_NE(slot, nullptr);
                const Rect slotRect = slot->rect;
                const auto [x, y] = OutCentre(window, slotRect);
                Tap(x, y);
                Draw();
                ASSERT_EQ(_table->SelectedHandIndex(), index) << window.label.c_str() << ": tap-to-select is on";
                const Rect raised = RaisedRect(slotRect);
                EXPECT_FLOAT_EQ(raised.y, slotRect.y - kSelectedTileRise);
                const Vector<DrawCall> calls = TileCalls();
                ASSERT_FALSE(calls.empty());
                EXPECT_TRUE(NearRect(calls.back().rect, Out(window, raised))) << window.label.c_str() << ": the raised tile is drawn last, at its raised rect";

                const TableLayout worst = MakeWorstCaseTableLayout(0, window);
                for (const TileSlot& hand : worst.slots) {
                    if (hand.role != SlotRole::HandTile || hand.seat != worst.viewer) {
                        continue;
                    }
                    const Rect up = RaisedRect(hand.rect);
                    for (const TileSlot& other : worst.slots) {
                        if (other.seat == worst.viewer && (other.role == SlotRole::BonusTile || other.role == SlotRole::MeldTile)) {
                            EXPECT_FALSE(Intersects(up, other.rect)) << window.label.c_str() << ": hand tile " << hand.index << " raised over a slot of role " << static_cast<int>(other.role);
                        }
                    }
                }
            }
        }

        /// Every hand tile of the viewer in turn: a first tap selects it and a second one discards it.
        void ExpectTapSelectsThenDiscards(const Vector<MatrixWindow>& windows) {
            for (const MatrixWindow& window : windows) {
                for (int index = 0; index < kDealtTiles + 1; ++index) {
                    ASSERT_NO_FATAL_FAILURE(StartIn(window));
                    const Tile tile = Hand().GetHand(kSeat0).concealed[static_cast<size_t>(index)];
                    const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, index);
                    ASSERT_NE(slot, nullptr);
                    const auto [x, y] = OutCentre(window, slot->rect);
                    EXPECT_FALSE(Tap(x, y));
                    EXPECT_TRUE(Hand().Discards().empty()) << window.label.c_str() << " tile " << index << ": the first tap only selects";
                    Draw();
                    EXPECT_EQ(_table->SelectedHandIndex(), index) << window.label.c_str();
                    EXPECT_FALSE(Tap(x, y));
                    ASSERT_FALSE(Hand().Discards().empty()) << window.label.c_str() << " tile " << index;
                    EXPECT_EQ(Hand().Discards().front().tile, tile) << window.label.c_str() << " tile " << index;
                }
            }
        }

        /// Three steps of the computers in `window`, every tile in the air inside the output: seat 1, on the right, draws and discards in the
        /// second. Three steps of one flight each stay short of the computers' pause on the clock of the table; a fourth would reach it, and the
        /// component would step on its own. One window to a test: a new match keeps the pause the computers have spent on that clock, so in a
        /// second run in the same fixture the component would step on its own.
        void FlyThreeSteps(const MatrixWindow& window) {
            UseFlights();
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            SetWindow(*_renderer, window);
            Draw();
            bool sideSeatMoved = false;
            for (int step = 0; step < 3; ++step) {
                ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
                const Seat mover = Hand().Moves().empty() ? kNoSeat : Hand().Moves().back().seat;
                sideSeatMoved = sideSeatMoved || mover == kSeat1 || mover == kSeat3;
                Draw();
                ExpectEveryTileInsideTheOutput(window, "at the start of a flight");
                AdvanceTime(kHalfFlight);
                Draw();
                ExpectEveryTileInsideTheOutput(window, "half way");
                AdvanceTime(kHalfFlight);
                Draw();
                EXPECT_EQ(_table->FlightCount(), 0u) << window.label.c_str() << " step " << step;
            }
            EXPECT_TRUE(sideSeatMoved) << window.label.c_str();
        }
    };

}  // namespace BECore::Mahjong::Tests
