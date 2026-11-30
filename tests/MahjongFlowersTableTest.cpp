#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/MahjongTableTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// A deal under flowers with a bonus tile for every seat. East is dealt F1, its own and the round wind's, and T3, neither; after
        /// the loose tiles took their places it waits on the east wind, draws the 9p and the next seat draws that wind.
        FixedStart FlowersDeal() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "F1 T3 2s 3s 4s 5s 6s 7m 8m 9m 2p 3p 4p";
            spec.hands[kSeat1] = "F2 5p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
            spec.hands[kSeat2] = "T4 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd";
            spec.hands[kSeat3] = "F4 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Gd";
            spec.loose = "1s Ew 2p 3p 3p";
            spec.live = "9p Ew";
            FixedStart start;
            start.deal = MakeFixedDeal(spec);
            return start;
        }

    }  // namespace

    class MahjongFlowersTableTest : public MahjongTableTestBase {
    protected:
        /// A `classic-flowers` match on `FlowersDeal`, and a frame drawn.
        void StartFlowers(const SeatSetup& seats) {
            const RulePreset* preset = FindRulePreset("classic-flowers");
            ASSERT_NE(preset, nullptr);
            MahjongSettings settings = _game->GetSettings();
            ApplyPreset(settings, *preset);
            _game->SetSettings(settings);
            _game->SetSeats(seats);
            ASSERT_TRUE(_game->StartFixedMatch(kSeed, FlowersDeal()).has_value());
            Draw();
        }
    };

    TEST_F(MahjongFlowersTableTest, ThePersonSeesTheBonusTilesOfEverySeatAndThePointerNamesThem) {
        ASSERT_NO_FATAL_FAILURE(StartFlowers(kDefaultSeatSetup));
        ASSERT_EQ(_table->GetLayout().viewer, kSeat0);

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, kSeat0));
        const char* const dealt[] = {"F1 T3", "F2", "T4", "F4"};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            SCOPED_TRACE(static_cast<int>(seat));
            const Vector<Tile>& bonus = Hand().GetHand(seat).bonus;
            ASSERT_EQ(TileIds(bonus), TileIds(String(dealt[seat])));
            for (int index = 0; index < static_cast<int>(bonus.size()); ++index) {
                const TileSlot* found = SlotOf(SlotRole::BonusTile, seat, index);
                ASSERT_NE(found, nullptr) << index;
                const Rect rect = found->rect;  // the next draw replaces the layout
                HoverAt(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
                Draw();
                EXPECT_EQ(Var("tileHoverText"), TileName(CoreManager::GetUIStrings(), bonus[static_cast<size_t>(index)])) << index;
                EXPECT_TRUE(OnScreen("TileHover", "TileHoverPlate")) << index;
            }
        }
    }

    TEST_F(MahjongFlowersTableTest, TheScoreTableOfAWonHandNamesTheBonusLines) {
        ASSERT_NO_FATAL_FAILURE(StartFlowers(kAllPeople));
        TableSession& session = _game->GetSession();
        ASSERT_TRUE(session.PerformPerson(HandAction::MakeDiscard(T("9p"), true)).has_value());
        ASSERT_TRUE(session.PerformPerson(HandAction::MakeDiscard(T("Ew"), false)).has_value());
        ASSERT_EQ(session.Actor(), kSeat0);
        ASSERT_TRUE(session.PerformPerson(HandAction::MakeClaim(ClaimKind::Mahjong)).has_value());
        ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);

        struct Shown {
            PoolString language;
            Array<const char*, 4> lines;
        };
        const Shown shown[] = {
            {"en"_intern, {"Bonus tile (Flower 1): 4", "Bonus tile (Season 3): 4", "Own wind bonus (Flower 1): x2", "Round wind bonus (Flower 1): x2"}},
            {"ru"_intern, {"Бонусная кость (Цветок 1): 4", "Бонусная кость (Сезон 3): 4", "Бонус своего ветра (Цветок 1): x2", "Бонус ветра раунда (Цветок 1): x2"}},
        };
        for (const Shown& one : shown) {
            SCOPED_TRACE(one.language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(one.language));
            Draw();
            Vector<String> lines;
            for (int i = 0; i < kMaxScoreLines; ++i) {
                lines.push_back(Var(Format("scoreLine{}", i).c_str()));
            }
            for (const char* line : one.lines) {
                EXPECT_EQ(eastl::count(lines.begin(), lines.end(), String(line)), 1) << line;
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
