#include <BECore/UI/UIImageComponent.h>
#include <Events/SDLEvents.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <tests/FixedWall.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The score table of a hand several seats win on one tile: it shows one winner at a time behind the button of the next hand.
namespace BECore::Mahjong::Tests {

    class MahjongEndScreenRonTest : public MahjongTableTestBase {
    protected:
        /// A riichi match of computers whose hand South has lost to both West (who takes the tile) and East, the score table up.
        /// East waits on the 5p with a pair and holds two of them.
        void WinTwice() {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 5p 5p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "4p 4p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p";
            spec.dora = "7p";
            MahjongSettings settings = RiichiSettings();
            // The wall of this position names plain fives only.
            settings.rules.redFives = false;
            _game->SetSettings(settings);
            _game->SetSeats(kAllComputers);
            FixedStart start;
            start.deal = MakeFixedDeal(spec);
            start.scores.fill(25000);
            ASSERT_TRUE(_game->StartFixedMatch(kSeed, start).has_value());

            HandModel& hand = _game->GetMatch().Hand();
            ASSERT_TRUE(hand.Discard(kSeat0, T("1p")).has_value());
            while (hand.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(hand.Pass(hand.PendingClaimSeats().front()).has_value());
            }
            ASSERT_TRUE(hand.Discard(kSeat1, T("5p")).has_value());
            ASSERT_TRUE(hand.Claim(kSeat2, ClaimKind::Mahjong).has_value());
            ASSERT_TRUE(hand.Claim(kSeat0, ClaimKind::Mahjong).has_value());
            ASSERT_EQ(hand.GetPhase(), Phase::Finished);
            MarkChangedAndDraw();
        }

        /// The sprites of the winning tiles on the plate.
        [[nodiscard]] Vector<PoolString> ShownTiles() const {
            Vector<PoolString> sprites;
            for (int i = 0; i < kMaxWinningTiles; ++i) {
                const String name = Format("WinTile{}", i);
                if (OnScreen("HandOver", name.c_str())) {
                    sprites.push_back(Require(Element("HandOver", name.c_str())).GetComponent<UIImageComponent>()->sprite);
                }
            }
            return sprites;
        }

        /// The plate is about `shown`: its row is the lit one, its tiles end in the winning tile, its words are the formatter's.
        void ExpectPlateOf(Seat shown, const char* button) {
            SCOPED_TRACE(static_cast<int>(shown));
            const HandSettlement settlement = SettleHand(Hand());
            const ScoreTable expected = FormatScoreTable(CoreManager::GetUIStrings(), settlement, *Hand().Result(), _game->GetMatch().ScoresOnceSettled(settlement), _game->GetSession().Seats(),
                                                         &Hand().GetHand(shown), _game->GetMatch().GetSettings(), shown);
            EXPECT_EQ(Var("handOverHeadline"), expected.headline);
            EXPECT_EQ(Var("handOverSummary"), expected.summary);
            EXPECT_EQ(Var("scoreLine0"), expected.lines.front());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(OnScreen("HandOver", Format("WinnerRow{}", seat).c_str()), seat == shown) << static_cast<int>(seat);
            }
            const Vector<PoolString> tiles = ShownTiles();
            EXPECT_EQ(tiles.size(), 14u);
            ASSERT_FALSE(tiles.empty());
            EXPECT_EQ(tiles.back(), PoolString::Intern(SpriteName(T("5p"))));
            EXPECT_EQ(Var("handOverButton"), button);
        }

        [[nodiscard]] int FivePinsShown() const {
            const Vector<PoolString> tiles = ShownTiles();
            return static_cast<int>(eastl::count(tiles.begin(), tiles.end(), PoolString::Intern(SpriteName(T("5p")))));
        }

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
            Draw();
        }
    };

    TEST_F(MahjongEndScreenRonTest, TheButtonPagesThroughTheWinnersAndThenSettlesOnce) {
        ASSERT_NO_FATAL_FAILURE(WinTwice());
        ASSERT_TRUE(CanvasShown("HandOver"));
        ExpectPlateOf(kSeat2, "Next winner");
        EXPECT_EQ(FivePinsShown(), 1);
        const String headline = Var("handOverHeadline");
        const SeatWho who(_game->GetSession());
        for (const Seat winner : {kSeat2, kSeat0}) {
            EXPECT_NE(headline.find(SeatLabel(CoreManager::GetUIStrings(), winner, who)), String::npos) << headline.c_str();
            EXPECT_NE(Var(Format("handOverCell{}_2", winner).c_str()), "-");
        }
        EXPECT_EQ(Var("handOverCell3_2"), "-");

        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        Draw();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver) << "nothing is settled while a winner is left";
        ExpectPlateOf(kSeat0, "Next hand");
        EXPECT_EQ(FivePinsShown(), 3) << "the two East holds and the one it won on";
        EXPECT_EQ(Var("handOverHeadline"), headline);

        MarkChangedAndDraw();  // as a room's view does when another player is ready
        ExpectPlateOf(kSeat0, "Next hand");

        const HandSettlement settlement = SettleHand(Hand());
        const SeatScores totals = _game->GetMatch().ScoresOnceSettled(settlement);
        SettleTransitions();
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        Draw();
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(_game->GetMatch().History().size(), 1u);
        EXPECT_EQ(_game->GetMatch().Scores(), totals);
    }

    TEST_F(MahjongEndScreenRonTest, BackActsAsTheButtonAndTheNextHandStartsOnItsFirstWinner) {
        ASSERT_NO_FATAL_FAILURE(WinTwice());
        PressEscape();
        ExpectPlateOf(kSeat0, "Next hand");
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        ExpectPlateOf(kSeat0, "Следующая раздача");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        PressEscape();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::Playing);

        ASSERT_NO_FATAL_FAILURE(WinTwice());
        ExpectPlateOf(kSeat2, "Next winner");
    }

}  // namespace BECore::Mahjong::Tests
