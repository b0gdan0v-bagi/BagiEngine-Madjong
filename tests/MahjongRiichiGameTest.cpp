#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/Match.h>
#include <tests/MahjongTableTestSupport.h>

/**
 * The preset `riichi` in the game itself: a match of computers begun from `Setup`, played on the table to the standings, and `Continue`
 * of its save. The rules of it: the `Riichi*` tests.
 */
namespace BECore::Mahjong::Tests {

    class MahjongRiichiGameTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory("BagiMahjongRiichiGameTest");
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            MahjongTableTestBase::SetUp();
        }

        void TearDown() override {
            MahjongTableTestBase::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        /// A match of four computers begun by `Start` of the form with `riichi` picked there.
        void StartRiichiFromSetup() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->OpenSetup();
            Draw();
            EmitAction("MahjongSetRules", "riichi");
            Draw();
            ASSERT_TRUE(ClickElement("Setup", "Start"));
            Draw();
            ASSERT_FALSE(_game->IsSetupOpen());
            ASSERT_EQ(RulesNameOf(_game->GetMatch().GetSettings()), "riichi");
        }

        /// The hand on the table played out by the computers and drawn; false when an action was refused on the way.
        [[nodiscard]] static bool PlayHandOut(MahjongGame& game) {
            game.GetSession().RunComputers();
            return game.GetSession().GetPhase() == SessionPhase::HandOver;
        }

    private:
        Path _folder;
    };

    TEST_F(MahjongRiichiGameTest, AMatchBegunFromSetupIsPlayedToTheStandings) {
        ASSERT_NO_FATAL_FAILURE(StartRiichiFromSetup());
        TableSession& session = _game->GetSession();
        for (int deal = 0; deal < kMaxDealsPerMatch && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++deal) {
            ASSERT_TRUE(PlayHandOut(*_game)) << "deal " << deal;
            Draw();
            ASSERT_TRUE(session.NextHand().has_value()) << "deal " << deal;
            Draw();
        }
        EXPECT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
    }

    TEST_F(MahjongRiichiGameTest, ASaveOfTheMatchContinuesUnderItsRules) {
        ASSERT_NO_FATAL_FAILURE(StartRiichiFromSetup());
        ASSERT_TRUE(PlayHandOut(*_game));
        ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::InHand);
        _game->FlushSave();
        const SeatScores scores = _game->GetMatch().Scores();
        const int played = _game->GetMatch().HandsPlayed();
        const int total = _game->GetMatch().HandsTotal();

        IntrusivePtr<MahjongGame> second = New<MahjongGame>();
        second->Start();
        EXPECT_EQ(second->GetChosenRules(), "riichi");
        ASSERT_TRUE(second->ContinueMatch());
        EXPECT_EQ(RulesNameOf(second->GetMatch().GetSettings()), "riichi");
        EXPECT_EQ(second->GetMatch().Scores(), scores);
        EXPECT_EQ(second->GetMatch().HandsPlayed(), played);
        EXPECT_EQ(second->GetMatch().HandsTotal(), total);
        EXPECT_TRUE(PlayHandOut(*second));
        second->Stop();
    }

}  // namespace BECore::Mahjong::Tests
