#include <BECore/GameManager/CoreManager.h>
#include <BECore/Rooms/RoomTestTickets.h>
#include <BECore/UI/UIVars.h>
#include <Common/Printers.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Online/Rating.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>

/**
 * The rating on the screens of a room: the seats of the lobby and the row of the standings, over a hub that takes tickets and keeps records,
 * the game's client signed in by a page of the test.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::kOtherTestAccount;
        using BECore::Tests::kTestAccount;

        constexpr const char* kOnline = "Online";
        constexpr const char* kMatchOver = "MatchOver";
        constexpr const char* kRatingRow = "MatchCoachRow";
        constexpr int kMatchFrames = 40000;

    }  // namespace

    class MahjongOnlineRatingSceneTest : public MahjongOnlineTableTestBase {
    protected:
        void SetUp() override {
            MahjongOnlineTableTestBase::SetUp();
            if (HasFatalFailure()) {
                return;
            }
            _world.KeepRecords();
            ASSERT_TRUE(_game->SetOnlineTickets(MakeUnique<HubPageTickets>(_page)));
        }

        /// The game's client hosts a room and the panel is over `Setup`, on the room's lobby.
        void HostAndOpenTheLobby() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            OnlineClient& client = _game->GetOnline();
            ASSERT_TRUE(client.Host(kUrl, kHostName, OnlineRoomOptions{kShortMatchHands, kMinLevel}));
            ASSERT_TRUE(PumpUntil([&] { return client.Stage() == OnlineStage::Lobby; }));
            _game->OpenSetup();
            _game->OpenOnline();
            Frame();
            Frame();
        }

        void Join(UniquePtr<HubPlayer> person, const char* name) {
            _others.push_back(std::move(person));
            HubPlayer& player = *_others.back();
            ASSERT_TRUE(player.Client().Join(kUrl, _game->GetOnline().Room(), name));
            ASSERT_TRUE(PumpUntil([&] { return player.Client().Stage() == OnlineStage::Lobby; }));
        }

        [[nodiscard]] String SeatText(size_t seat) const {
            return Var(Format("onlineSeat{}", seat).c_str());
        }

        /// The signed-in host plays a short match against three computers up to the standings. With @p withCoach the room allows hints and
        /// the coach has judged one move.
        void PlayARoomToItsStandings(bool withCoach) {
            if (withCoach) {
                _game->SetHintsMode(HintsMode::Coach);
            }
            ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 0, withCoach));
            if (withCoach) {
                CoachLedger& coach = _game->GetCoach();
                ASSERT_TRUE(coach.Enabled());
                ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard); }, false));
                // A move judged as the table component does it (a match played by the first listed action feeds nothing)
                const TableView view = _game->ViewerTableView(Viewer());
                ASSERT_FALSE(view.legal.empty());
                coach.OnPersonMove(view, view.legal.front(), _game->CoachContext());
                ASSERT_EQ(coach.MatchTally().moves, 1);
            }
            ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::MatchOver; }, true, kMatchFrames));
        }

        /// The row of the standings with the longest rating and tally of each language fits its plate in every window.
        void ExpectTheLongestRowFits() {
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                ASSERT_TRUE(_game->SetLanguage(language));
                Frame();
                const UIStrings& strings = CoreManager::GetUIStrings();
                const RatingRecord widest{kMaxRating, 1, -kNewAccountK, {}};
                const String tally = CoachTallyText(strings, CoachTally{}, CoachTally{999, 999}, "coach.tally.short", "coach.tally.short");
                CoreManager::GetUIVars().Set("matchOverCoach"_intern, StringView(OnlineMatchOverLine(strings, widest, tally)));
                Draw();
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit(kMatchOver, output.width, output.height, kButtonAir);
                }
                const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(kMatchOver)), kButtonAir);
                EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
                Draw();
            });
            ASSERT_TRUE(_game->SetLanguage("en"_intern));
            Frame();
        }

        // Read by the tickets of the game's client and of a second signed-in person, so both outlive the game and `_others`
        HubPage _page{String(kTestAccount)};
        HubPage _otherPage{String(kOtherTestAccount)};
    };

    TEST_F(MahjongOnlineRatingSceneTest, TheSeatsOfTheLobbyShowTheRatingsOfTheirAccountsToEverybody) {
        StoreHubRecord(_world, kTestAccount, RatingRecord{1612, 7, 12, {1200, 900, 1000, 900}});
        StoreHubRecord(_world, kOtherTestAccount, RatingRecord{1388, 30, -12, {900, 1200, 1000, 900}});
        ASSERT_NO_FATAL_FAILURE(HostAndOpenTheLobby());
        ASSERT_NO_FATAL_FAILURE(Join(MakeUnique<HubPlayer>(_world, MakeUnique<HubPageTickets>(_otherPage)), "Bo"));
        ASSERT_NO_FATAL_FAILURE(Join(MakeUnique<HubPlayer>(_world), "Cy"));

        ASSERT_TRUE(PumpUntil([&] { return SeatText(0) == "Ann (you), 1612" && SeatText(1) == "Bo, 1388" && SeatText(2) == "Cy"; }))
            << SeatText(0).c_str() << " | " << SeatText(1).c_str() << " | " << SeatText(2).c_str();
        EXPECT_EQ(SeatText(3), "Empty");

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(SeatText(0), "Ann (вы), 1612");
        EXPECT_EQ(SeatText(1), "Bo, 1388");
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineRatingSceneTest, APlayerWhoIsNotSignedInReadsOnItsOwnSeatThatItPlaysUnrated) {
        _page.account.clear();
        ASSERT_NO_FATAL_FAILURE(HostAndOpenTheLobby());
        ASSERT_NO_FATAL_FAILURE(Join(MakeUnique<HubPlayer>(_world), "Bo"));

        ASSERT_TRUE(PumpUntil([&] { return SeatText(1) == "Bo"; })) << SeatText(1).c_str();
        EXPECT_EQ(SeatText(0), "Ann (you, unrated)");

        // A signed-in account with no rated match yet has no number, and is not unrated
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Idle; }));
        _others.clear();
        _page.account = String(kTestAccount);
        ASSERT_TRUE(_game->GetOnline().Host(kUrl, kHostName, OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        _game->OpenOnline();
        ASSERT_TRUE(PumpUntil([&] { return SeatText(0) == "Ann (you)"; })) << SeatText(0).c_str();
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineRatingSceneTest, TheStandingsShowTheOwnRatingOnceTheRecordOfTheMatchHasCome) {
        ASSERT_NO_FATAL_FAILURE(PlayARoomToItsStandings(false));
        const OnlineClient& client = _game->GetOnline();
        ASSERT_FALSE(client.MatchRating().has_value()) << "the case needs the standings before the record";
        EXPECT_FALSE(OnScreen(kMatchOver, kRatingRow)) << Var("matchOverCoach").c_str();

        ASSERT_TRUE(PumpUntil([&] { return client.MatchRating().has_value(); }));
        Frame();
        const RatingRecord& record = *client.MatchRating();
        ASSERT_TRUE(OnScreen(kMatchOver, kRatingRow));
        EXPECT_EQ(Var("matchOverCoach"), Format("Rating {} ({:+})", record.rating, record.lastChange));

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Var("matchOverCoach"), Format("Рейтинг {} ({:+})", record.rating, record.lastChange));
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineRatingSceneTest, TheRatingSharesTheRowOfTheStandingsWithTheCoachsTally) {
        ASSERT_NO_FATAL_FAILURE(PlayARoomToItsStandings(true));
        const OnlineClient& client = _game->GetOnline();
        ASSERT_FALSE(client.MatchRating().has_value()) << "the case needs the standings before the record";
        const String tally = FormatCoachTally(CoreManager::GetUIStrings(), CoachTally{}, _game->GetCoach().MatchTally());
        ASSERT_FALSE(tally.empty());
        EXPECT_TRUE(OnScreen(kMatchOver, kRatingRow));
        EXPECT_EQ(Var("matchOverCoach"), tally);

        ASSERT_TRUE(PumpUntil([&] { return client.MatchRating().has_value(); }));
        Frame();
        const RatingRecord& record = *client.MatchRating();
        // The tally gives up its long words to the rating
        EXPECT_EQ(Var("matchOverCoach"), Format("Rating {} ({:+}). Coach: {} of 1", record.rating, record.lastChange, _game->GetCoach().MatchTally().agreed));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLongestRowFits());
    }

}  // namespace BECore::Mahjong::Tests
