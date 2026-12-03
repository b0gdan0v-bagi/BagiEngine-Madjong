#include <EASTL/algorithm.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/TableBursts.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/ShippedTableLayout.h>

// Which burst an event gets, how strong and where.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kWinStrength = 1.5f;

        TableEvent Event(TableEventKind kind, Seat seat, const char* dragon = nullptr) {
            return TableEvent{kind, seat, kind == TableEventKind::Win || kind == TableEventKind::MatchWon ? kNoMeld : 0, dragon != nullptr ? T(dragon) : Tile{}};
        }

        ScoreBreakdown Winner(int score) {
            ScoreBreakdown breakdown;
            breakdown.won = true;
            breakdown.score = score;
            return breakdown;
        }

        TEST(TableBurstsTest, EachEventHasItsBurst) {
            const auto burstOf = [](const TableEvent& event) { return BurstOf(event, kNoSeat, kWinStrength); };
            EXPECT_EQ(burstOf(Event(TableEventKind::Chow, kSeat1)), std::nullopt);
            EXPECT_EQ(burstOf(Event(TableEventKind::Pung, kSeat1)), std::nullopt);
            EXPECT_EQ(burstOf(Event(TableEventKind::Kong, kSeat1)), (TableBurst{BurstKind::Kong, 1.0f}));
            EXPECT_EQ(burstOf(Event(TableEventKind::Pung, kSeat1, "Rd")), (TableBurst{BurstKind::DragonRed, 1.0f}));
            EXPECT_EQ(burstOf(Event(TableEventKind::Pung, kSeat1, "Gd")), (TableBurst{BurstKind::DragonGreen, 1.0f}));
            EXPECT_EQ(burstOf(Event(TableEventKind::Pung, kSeat1, "Wd")), (TableBurst{BurstKind::DragonWhite, 1.0f}));
            EXPECT_EQ(burstOf(Event(TableEventKind::Kong, kSeat1, "Gd")), (TableBurst{BurstKind::DragonGreen, kDragonKongStrength}));
            EXPECT_EQ(burstOf(Event(TableEventKind::Win, kSeat1)), (TableBurst{BurstKind::Win, kWinStrength}));
            EXPECT_EQ(burstOf(Event(TableEventKind::MatchWon, kSeat1)), (TableBurst{BurstKind::Confetti, 1.0f}));
        }

        TEST(TableBurstsTest, TheViewersOwnIsLouderAndNobodysIsForASpectator) {
            for (const TableEventKind kind : {TableEventKind::Kong, TableEventKind::Win, TableEventKind::MatchWon}) {
                const TableBurst others = BurstOf(Event(kind, kSeat2), kSeat0, kWinStrength).value();
                const TableBurst own = BurstOf(Event(kind, kSeat2), kSeat2, kWinStrength).value();
                EXPECT_EQ(own.kind, others.kind);
                EXPECT_FLOAT_EQ(own.strength, others.strength * kViewerBurstFactor);
                EXPECT_EQ(BurstOf(Event(kind, kSeat2), kNoSeat, kWinStrength), others);
            }
            EXPECT_EQ(BurstOf(Event(TableEventKind::Chow, kSeat0), kSeat0, kWinStrength), std::nullopt);
            // An event of no seat belongs to nobody, a spectator included
            EXPECT_FLOAT_EQ(BurstOf(Event(TableEventKind::Kong, kNoSeat), kNoSeat, kWinStrength).value().strength, 1.0f);
        }

        TEST(TableBurstsTest, AClassicWinGrowsWithItsScoreAndALimitHandStandsApart) {
            const MahjongSettings settings;
            const int cap = LimitCap(settings.limit, settings.rules.rounding);
            ASSERT_GT(cap, 0);
            float before = WinBurstStrength(Winner(0), settings);
            EXPECT_FLOAT_EQ(before, kLeastWinStrength);
            for (int score = settings.rules.rounding; score < cap; score += settings.rules.rounding) {
                const float strength = WinBurstStrength(Winner(score), settings);
                EXPECT_GT(strength, before) << score;
                EXPECT_LT(strength, kLimitBurstStrength) << score;
                before = strength;
            }
            EXPECT_FLOAT_EQ(WinBurstStrength(Winner(cap), settings), kLimitBurstStrength);
            ScoreBreakdown named = Winner(settings.rules.rounding);
            named.limitHand = ScoreKind::ThirteenOrphans;
            EXPECT_FLOAT_EQ(WinBurstStrength(named, settings), kLimitBurstStrength);
        }

        TEST(TableBurstsTest, ATableWithNoLimitGivesTheLeastBurst) {
            MahjongSettings settings;
            settings.limit = 0;
            EXPECT_FLOAT_EQ(WinBurstStrength(Winner(100), settings), kLeastWinStrength);
        }

        TEST(TableBurstsTest, AHandWithAllTheFanOfATableInFanIsALimitHand) {
            const MahjongSettings settings = HongKongSettings();
            const int capFan = CapFanOf(settings.rules, settings.limit);
            ASSERT_GT(capFan, 1);
            float before = 0.0f;
            for (int fan = 1; fan <= capFan; ++fan) {
                const int score = TotalsOf(0, fan, settings.limit, settings.rules).score;
                const float strength = WinBurstStrength(Winner(score), settings);
                EXPECT_GE(strength, before) << fan;
                if (fan < capFan) {
                    EXPECT_LT(strength, kLimitBurstStrength) << fan;
                } else {
                    EXPECT_FLOAT_EQ(strength, kLimitBurstStrength);
                }
                before = strength;
            }
            // The points of the last fan may lie under the limit in points: the fan alone makes the hand a limit hand
            MahjongSettings roomy = settings;
            roomy.limit = kMaxLimit;
            const int top = TotalsOf(0, CapFanOf(roomy.rules, roomy.limit), roomy.limit, roomy.rules).score;
            ASSERT_LT(top, LimitCap(roomy.limit, roomy.rules.rounding));
            EXPECT_FLOAT_EQ(WinBurstStrength(Winner(top), roomy), kLimitBurstStrength);
        }

        TEST(TableBurstsTest, TheCountScalesWithTheStrength) {
            EXPECT_EQ(BurstCount(40, 1.0f), 40);
            EXPECT_EQ(BurstCount(24, kDragonKongStrength), 42);
            EXPECT_EQ(BurstCount(12, kViewerBurstFactor), 24);
            EXPECT_EQ(BurstCount(0, kLimitBurstStrength), 0);
        }

        /// A table where every seat has a pung beside its hand and `winner` has won on a 5p that lies second and third in its hand.
        HandModel WonHand(Seat winner, const char* winningTile = "5p") {
            HandState state;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                Meld meld;
                meld.first = T("Ew");
                meld.from = NextSeat(seat);
                meld.fromDiscard = true;
                meld.claimed = meld.first;
                state.hands[seat].melds.push_back(meld);
                state.hands[seat].concealed.assign(10, Tile{});
            }
            state.hands[winner].concealed = {T("1p"), T("5p"), T("5p"), T("9p")};
            state.phase = Phase::Finished;
            state.result = HandResult{.kind = ResultKind::Win, .winner = winner, .winningTile = T(winningTile), .source = WinSource::SelfDraw, .from = winner};
            return HandModel::ForDisplay(state);
        }

        TableLayout LayoutOf(const HandModel& hand, Seat viewer, float width, float height) {
            TableInput input;
            input.viewer = viewer;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                input.concealedCount[seat] = static_cast<int>(hand.GetHand(seat).concealed.size());
                input.melds[seat] = hand.GetHand(seat).melds;
            }
            return MakeTableLayout(input, width, height);
        }

        TEST(TableBurstsTest, TheWinningTileIsTheLastCopyOfItsKind) {
            EXPECT_EQ(WinningTileIndex(WonHand(kSeat1)), 2);
            EXPECT_EQ(WinningTileIndex(WonHand(kSeat1, "9m")), -1);
            EXPECT_EQ(WinningTileIndex(HandModel{}), -1) << "a drawn hand";
        }

        TEST(TableBurstsTest, ABurstLiesOnItsSetOrOnTheWinningTileInEveryShapeAndSeat) {
            struct Size {
                float width;
                float height;
            };
            constexpr Size kShapes[] = {{kViewWidth, kViewHeight}, {kPortraitViewWidth, kPortraitViewHeight}, {kWideViewWidth, kViewHeight}, {kNarrowViewWidth, kNarrowViewHeight}};
            for (const Size size : kShapes) {
                for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        SCOPED_TRACE(testing::Message() << size.width << "x" << size.height << " viewer " << viewer << " seat " << seat);
                        const HandModel hand = WonHand(seat);
                        const TableLayout layout = LayoutOf(hand, viewer, size.width, size.height);

                        const Rect set = BurstPlace(layout, hand, Event(TableEventKind::Pung, seat));
                        ASSERT_FALSE(set.IsEmpty());
                        EXPECT_TRUE(SameRect(set, BoundsOfMeld(layout, seat, 0), kLayoutTolerance));

                        const Rect tile = BurstPlace(layout, hand, Event(TableEventKind::Win, seat));
                        ASSERT_FALSE(tile.IsEmpty());
                        const auto slot =
                            eastl::find_if(layout.slots.begin(), layout.slots.end(), [&](const TileSlot& each) { return each.role == SlotRole::HandTile && each.seat == seat && each.index == 2; });
                        ASSERT_NE(slot, layout.slots.end());
                        EXPECT_TRUE(SameRect(tile, slot->rect, kLayoutTolerance));

                        const HandModel unseen = WonHand(seat, "9m");
                        EXPECT_TRUE(SameRect(BurstPlace(layout, unseen, Event(TableEventKind::Win, seat)), BoundsOf(layout, SlotRole::HandTile, seat), kLayoutTolerance));

                        EXPECT_TRUE(BurstPlace(layout, hand, Event(TableEventKind::MatchWon, seat)).IsEmpty());
                    }
                }
            }
        }

        TEST(TableBurstsTest, ConfettiStartsAcrossTheUpperPartOfTheView) {
            for (const Vec2 view : {Vec2{kViewWidth, kViewHeight}, Vec2{kPortraitViewWidth, kPortraitViewHeight}}) {
                const Array<Vec2, kConfettiPointCount> points = ConfettiPoints(view.x, view.y);
                float before = 0.0f;
                for (const Vec2& point : points) {
                    EXPECT_GT(point.x, before);
                    EXPECT_LT(point.x, view.x);
                    EXPECT_GT(point.y, 0.0f);
                    EXPECT_LT(point.y, view.y / 3.0f);
                    before = point.x;
                }
                EXPECT_FLOAT_EQ(points.front().x, view.x - points.back().x) << "even across the width";
            }
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
