#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/RiichiTestSupport.h>

/**
 * The preset `riichi` in the game itself: a match of computers begun from `Setup`, played on the table to the standings, `Continue` of
 * its save, and the full or short length a player keeps when the rules bring other numbers. The rules of it: the `Riichi*` tests.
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

        void PickOnForm(const char* action, const char* value) {
            EmitAction(action, value);
            Draw();
        }

        /// The number of hands the live copy of the choices holds once it is flushed.
        [[nodiscard]] int StoredHands() {
            _game->FlushSave();
            FileSystem fileSystem;
            MatchSaveStore store{fileSystem};
            EXPECT_TRUE(store.Open(_folder));
            const auto prefs = store.LoadLivePrefs();
            EXPECT_TRUE(prefs.has_value());
            return prefs ? prefs->hands : 0;
        }

        /// The hand on the table played out by the computers and drawn; false when an action was refused on the way.
        [[nodiscard]] static bool PlayHandOut(MahjongGame& game) {
            game.GetSession().RunComputers();
            return game.GetSession().GetPhase() == SessionPhase::HandOver;
        }

        static MahjongHudComponent* Hud() {
            return MahjongHudComponent::GetActive();
        }

        /// What the segment named @p name of the form says.
        [[nodiscard]] String SegmentText(const char* name) {
            return DisplayText(Element("Setup", name));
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
            Array<String, kSeatCount> totals;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                totals[seat] = Var(Format("handOverCell{}_4", seat).c_str());
            }
            ASSERT_TRUE(session.NextHand().has_value()) << "deal " << deal;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(totals[seat], Format("{}", _game->GetMatch().Scores()[seat])) << "the total column, deal " << deal << " seat " << static_cast<int>(seat);
            }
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

    TEST(RiichiMatchLengthTest, AFullAndAShortMatchHaveTheHandsOfTheRulesAndBothArePlayableUnderEveryPreset) {
        EXPECT_EQ(MatchHandsOf(RiichiPreset().rules, MatchLength::Full), 8);
        EXPECT_EQ(MatchHandsOf(RiichiPreset().rules, MatchLength::Short), 4);
        EXPECT_EQ(MatchHandsOf(RuleSet{}, MatchLength::Full), 16);
        EXPECT_EQ(MatchHandsOf(RuleSet{}, MatchLength::Short), 8);
        EXPECT_FALSE(MatchLengthOf(RiichiPreset().rules, 16).has_value());
        EXPECT_FALSE(MatchLengthOf(RuleSet{}, 4).has_value());
        for (const RulePreset& preset : ShippedRulePresets()) {
            for (const MatchLength length : {MatchLength::Full, MatchLength::Short}) {
                MahjongSettings settings;
                ApplyPreset(settings, preset);
                settings.handsPerMatch = MatchHandsOf(preset.rules, length);
                EXPECT_TRUE(IsPlayable(settings)) << preset.name.ToStringView().data() << " " << settings.handsPerMatch;
                EXPECT_EQ(MatchLengthOf(preset.rules, settings.handsPerMatch), length) << preset.name.ToStringView().data();
            }
        }
    }

    TEST_F(MahjongRiichiGameTest, TheFormKeepsAFullOrAShortMatchThroughAChangeOfTheRules) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        PickOnForm("MahjongSetRules", "riichi");
        EXPECT_EQ(Hud()->PendingHands(), 4);
        EXPECT_EQ(SegmentText("Hands16"), "8");
        EXPECT_EQ(SegmentText("Hands8"), "4");
        EXPECT_TRUE(Require(Element("Setup", "Hands8")).selected);
        PickOnForm("MahjongSetRules", "classic");
        EXPECT_EQ(Hud()->PendingHands(), 8);
        EXPECT_EQ(SegmentText("Hands16"), "16");

        PickOnForm("MahjongSetRules", "riichi");
        ASSERT_TRUE(ClickElement("Setup", "Hands16"));
        EXPECT_EQ(Hud()->PendingHands(), 8);
        PickOnForm("MahjongSetRules", "classic");
        EXPECT_EQ(Hud()->PendingHands(), 16);
        EXPECT_TRUE(Require(Element("Setup", "Hands16")).selected);
    }

    TEST_F(MahjongRiichiGameTest, AShortMatchStaysShortAfterStartARestartPlayAndContinue) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        PickOnForm("MahjongSetRules", "riichi");
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 4);
        EXPECT_EQ(_game->GetSettings().handsPerMatch, 4);
        EXPECT_EQ(StoredHands(), kShortMatchHands) << "the slot names the choice as for every preset";

        IntrusivePtr<MahjongGame> second = New<MahjongGame>();
        second->Start();
        EXPECT_EQ(second->GetSettings().handsPerMatch, 4);
        ASSERT_TRUE(second->ChooseRules(kClassicRulesName));
        EXPECT_EQ(second->GetSettings().handsPerMatch, 8);
        ASSERT_TRUE(second->ContinueMatch());
        EXPECT_EQ(second->GetMatch().HandsTotal(), 4) << "the saved match plays its own";
        EXPECT_EQ(second->GetSettings().handsPerMatch, 8) << "the choice, in the hands of the chosen rules";
        second->Stop();
    }

    TEST_F(MahjongRiichiGameTest, PlayFromHomeBeginsTheShortMatchOfTheChosenRules) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kShortMatchHands;
        _game->SetSettings(settings);
        ASSERT_TRUE(_game->ChooseRules("riichi"));
        _game->OpenHome();
        Draw();
        EmitAction("MahjongPlay", "");
        Draw();
        ASSERT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 4);
    }

}  // namespace BECore::Mahjong::Tests
