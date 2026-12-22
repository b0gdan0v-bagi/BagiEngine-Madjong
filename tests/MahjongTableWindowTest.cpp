#include <Mahjong/Table/UiPalette.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The claim window on the table (`Components/MahjongTableComponent.h`): the mark and the frame on the discard do not tell a person that a
 * computer holds a claim, and the pause after a discard is one pause whether or not a window opened.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// A fraction of the pause per event: three of them are more than a pause, two are less.
        constexpr float kPauseFraction = 0.4f;

    }  // namespace

    /// A match where East discards a 5p: with `claimable` seat 1 holds a claim on it, otherwise nobody does.
    class MahjongTableWindowTest : public MahjongTableTestBase {
    protected:
        FixedWallSpec FiveSpec(bool claimable) const {
            FixedWallSpec spec = SpecOf(kPlainHand, "5p");
            if (claimable) {
                spec.hands[kSeat1] = kPairOfFivesHand;
            }
            return spec;
        }

        /// The person (East) discards the 5p by a click.
        void PersonDiscardsFive(bool claimable) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            Lay(MakeModel(FiveSpec(claimable)));
            Draw();
            ASSERT_GE(IndexOf(kSeat0, T("5p")), 0);
            ClickHandTile(IndexOf(kSeat0, T("5p")));
            Draw();
        }

        /// The computer East discards the 5p; the person at seat 1 is shown the table.
        void ComputerDiscardsFive(bool claimable) {
            ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
            Lay(MakeModel(FiveSpec(claimable)));
            ASSERT_TRUE(_game->GetMatch().Hand().Discard(kSeat0, T("5p")).has_value());
            Draw();
        }

        /// Where the mark lies when it is behind the hand of `seat`.
        Rect MarkOf(Seat seat) const {
            const Rect bounds = BoundsOf(_table->GetLayout(), SlotRole::HandTile, seat);
            return Rect(bounds.x - kActingMargin, bounds.y - kActingMargin, bounds.w + 2.0f * kActingMargin, bounds.h + 2.0f * kActingMargin);
        }
    };

    TEST_F(MahjongTableWindowTest, WhileAComputerMayClaimTheMarkStaysOnTheDiscarderAndNotOnThatComputer) {
        ASSERT_NO_FATAL_FAILURE(PersonDiscardsFive(true));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1) << "the computer with the claim is the one asked first";

        // Two tints of the turn: behind the hand of the discarder and over its seat plate; nothing on seat 1, which holds the first claim
        const Vector<Rect> marks = RectsOf(kTurnMark);

        ASSERT_EQ(marks.size(), 2u);
        const Rect expected = MarkOf(kSeat0);
        const Rect plate = _table->GetLayout().zones.seatPlates[kSeat0];
        EXPECT_TRUE(SameBox(marks[0], plate) || SameBox(marks[1], plate));
        EXPECT_TRUE(SameRect(marks[0], expected) || SameRect(marks[1], expected));
        const Rect other = _table->GetLayout().zones.seatPlates[kSeat1];
        EXPECT_FALSE(SameBox(marks[0], other) || SameBox(marks[1], other));
    }

    TEST_F(MahjongTableWindowTest, TheFrameOnTheDiscardIsNotDrawnWhenOnlyAComputerMayClaim) {
        ASSERT_NO_FATAL_FAILURE(PersonDiscardsFive(true));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        ASSERT_EQ(Hand().PendingClaimSeats(), (Vector<Seat>{kSeat1})) << "the only seat that may claim is a computer";

        EXPECT_TRUE(RectsOf(kPendingFrame).empty()) << "a frame would tell the person that a computer holds a claim";
    }

    TEST_F(MahjongTableWindowTest, TheFrameOnTheDiscardIsDrawnForAViewerWhoMayClaimIt) {
        ASSERT_NO_FATAL_FAILURE(ComputerDiscardsFive(true));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        ASSERT_EQ(Hand().PendingClaimSeats(), (Vector<Seat>{kSeat1}));
        ASSERT_EQ(_table->GetLayout().viewer, kSeat1);

        const Vector<Rect> frames = RectsOf(kPendingFrame);

        ASSERT_EQ(frames.size(), 1u);
        const int last = static_cast<int>(Hand().Discards().size()) - 1;
        const auto slot = std::find_if(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end(), [last](const TileSlot& s) { return s.role == SlotRole::DiscardTile && s.index == last; });
        ASSERT_NE(slot, _table->GetLayout().slots.end());
        EXPECT_LT(frames[0].x, slot->rect.x);
        EXPECT_GT(frames[0].x + frames[0].w, slot->rect.x + slot->rect.w);
    }

    TEST_F(MahjongTableWindowTest, TheShadowOfThePendingDiscardLiesUnderItsFrameSoTheGoldIsEven) {
        ASSERT_NO_FATAL_FAILURE(ComputerDiscardsFive(true));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);

        const int last = static_cast<int>(Hand().Discards().size()) - 1;
        const auto slot = std::find_if(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end(), [last](const TileSlot& s) { return s.role == SlotRole::DiscardTile && s.index == last; });
        ASSERT_NE(slot, _table->GetLayout().slots.end());
        // The shadows of the item scale with it
        const Vec2 scale = ItemScaleOf(*slot);
        const Vec2 offset{kTileShadowOffset * scale.x, kTileShadowOffset * scale.y};
        const Rect shadow(slot->rect.x + offset.x, slot->rect.y + offset.y, slot->rect.w, slot->rect.h);
        int shadowAt = -1;
        int softAt = -1;
        int frameAt = -1;
        for (size_t i = 0; i < _renderer->calls.size(); ++i) {
            const DrawCall& call = _renderer->calls[i];
            if (call.kind == DrawKind::Rect && SameColor(call.color, kPendingFrame)) {
                frameAt = static_cast<int>(i);
            } else if (SameColor(call.color, kTileShadow) && SameRect(call.rect, shadow, kSlotTolerance)) {
                shadowAt = static_cast<int>(i);
            } else if (SameColor(call.color, kTileShadowSoft) && call.rect.x < shadow.x && call.rect.x + call.rect.w > shadow.x + shadow.w && call.rect.y < shadow.y &&
                       call.rect.y + call.rect.h > shadow.y + shadow.h) {
                softAt = static_cast<int>(i);
            }
        }
        ASSERT_GE(frameAt, 0);
        ASSERT_GE(shadowAt, 0);
        ASSERT_GE(softAt, 0);
        EXPECT_LT(softAt, frameAt) << "the wide layer is under the frame too";
        EXPECT_LT(shadowAt, frameAt) << "a shadow drawn over the frame would eat its right and bottom edge";
    }

    TEST_F(MahjongTableWindowTest, TheFrameIsGoneWhenNobodyMayClaimOrTheViewerHasDecided) {
        ASSERT_NO_FATAL_FAILURE(ComputerDiscardsFive(false));
        EXPECT_NE(Hand().GetPhase(), Phase::Claim) << "no seat holds a claim, so no window opens";
        EXPECT_TRUE(RectsOf(kPendingFrame).empty());

        ASSERT_NO_FATAL_FAILURE(ComputerDiscardsFive(true));
        ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakePass()).has_value());
        Draw();
        EXPECT_TRUE(RectsOf(kPendingFrame).empty()) << "the viewer passed; the window is not theirs any more";
    }

    TEST_F(MahjongTableWindowTest, OnePauseSettlesTheWindowAndPlaysTheNextDiscardLikeAnUnclaimedDiscard) {
        ASSERT_NO_FATAL_FAILURE(PersonDiscardsFive(false));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);
        const size_t pile = Hand().Discards().size();
        Elapse(kComputerStepSeconds);
        const size_t plainSteps = Hand().Discards().size() - pile;

        ASSERT_NO_FATAL_FAILURE(PersonDiscardsFive(true));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        const size_t windowPile = Hand().Discards().size();
        Elapse(kComputerStepSeconds * kPauseFraction);
        EXPECT_EQ(Hand().GetPhase(), Phase::Claim) << "nothing before the pause is over";
        Elapse(kComputerStepSeconds * kPauseFraction);
        Elapse(kComputerStepSeconds * kPauseFraction);

        EXPECT_EQ(plainSteps, 1u);
        EXPECT_EQ(Hand().Discards().size() - windowPile, plainSteps) << "the same one discard after the same one pause";
        EXPECT_NE(Hand().GetPhase(), Phase::Claim);
    }

    TEST_F(MahjongTableWindowTest, AComputerThatClaimsAlsoDiscardsWithinThePause) {
        // Seat 1 holds a pair of red dragons and a hand that a pung of them brings no further from winning: it claims (ComputerClaimTest)
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        FixedWallSpec spec = SpecOf(kPlainHand, "Rd");
        spec.hands[kSeat1] = "3p 4p 6p 7p 3s 4s 6s 7s 1m 9m Nw Rd Rd";
        Lay(MakeModel(spec));
        Draw();
        ClickHandTile(IndexOf(kSeat0, T("Rd")));
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        const size_t pile = Hand().Discards().size();

        Elapse(kComputerStepSeconds);

        const PlayerHand& seat1 = Hand().GetHand(kSeat1);
        ASSERT_FALSE(seat1.melds.empty()) << "seat 1 claimed the red dragon";
        EXPECT_EQ(seat1.melds.front().first, T("Rd"));
        EXPECT_NE(Hand().GetPhase(), Phase::Claim);
        EXPECT_EQ(Hand().Discards().size(), pile) << "the claim took one tile from the pile, the discard added one";
        EXPECT_NE(Hand().CurrentSeat(), kSeat1) << "the turn has gone on to the next seat";
    }

}  // namespace BECore::Mahjong::Tests
