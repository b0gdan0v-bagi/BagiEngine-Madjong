#include <Common/LogRecorder.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/UiPalette.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongOnlineRiichiSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>

/**
 * A room under `riichi` through the scene: a match hosted from the form and played to its end, and positions laid in the server's
 * match, shown on a guest's table and played there through the buttons. The hub judges every text, and no case may log an
 * error other than of the content the test environment does not mount.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kMatchFrames = 100000;
        /// The seat of a game's client that joins a room of three people
        constexpr Seat kGuest = kSeat3;

        /// The guest deals and waits on the 5p; its first draw, a 9s, completes nothing, and neither does its next one.
        FixedWallSpec GuestWaitSpec() {
            FixedWallSpec spec = RiichiRooms::KongSpec();
            spec.hands[kGuest] = "1m 1m 1m Rd Rd Rd 4p 6p 1s 2s 3s Nw Nw";
            spec.hands[kSeat0] = "0p 5p 5p 2m 4m 7m 1s 4s 7s Ew Sw Ww Gd";
            spec.hands[kSeat1] = RiichiRooms::KongSpec().hands[kSeat1];
            spec.hands[kSeat2] = RiichiRooms::KongSpec().hands[kSeat2];
            spec.live = "9s 2m 8p 9m Gd 1p 1p 2p 7p";
            return spec;
        }

        /// `RiichiRooms::KongSpec` with the guest as its East: it holds the four 1m and waits on the 5p once it has made the kong.
        FixedWallSpec GuestKongSpec() {
            const FixedWallSpec east = RiichiRooms::KongSpec();
            FixedWallSpec spec = east;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                spec.hands[(kGuest + seat) % kSeatCount] = east.hands[seat];
            }
            return spec;
        }

        /// An error the test environment logs for the content it does not mount.
        bool IsOfUnmountedContent(const String& message) {
            const StringView text(message.data(), message.size());
            return text.find("assets/") != StringView::npos || text.find("TextureLibrary") != StringView::npos || text.find("'MahjongBindings'") != StringView::npos;
        }

        /// The guest deals and holds nine different terminals and honours.
        FixedWallSpec GuestTerminalsSpec() {
            FixedWallSpec spec = RiichiRooms::KongSpec();
            spec.hands[kGuest] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 6p";
            spec.hands[kSeat0] = RiichiRooms::KongSpec().hands[kSeat1];
            spec.hands[kSeat1] = RiichiRooms::KongSpec().hands[kSeat2];
            spec.hands[kSeat2] = RiichiRooms::KongSpec().hands[kSeat3];
            spec.live = "3p";
            return spec;
        }

    }  // namespace

    class MahjongOnlineRiichiSceneTest : public MahjongOnlineTableTestBase {
    protected:
        void TearDown() override {
            LogEvent::Flush();
            for (const String& message : _log.Messages(LogLevel::Error, {})) {
                EXPECT_TRUE(IsOfUnmountedContent(message)) << message.c_str();
            }
            MahjongOnlineTableTestBase::TearDown();
        }

        MahjongSeatedGame& Server() {
            return BECore::Tests::Require(_world.Game());
        }

        String Text(const char* node, const char* element) const {
            return DisplayText(Element(node, element));
        }

        /// Three other people host and join a room under `riichi`; the game's client joins last and so sits at `kGuest`.
        void JoinRiichiRoom() {
            for (const char* name : {"Ann", "Bo", "Cy"}) {
                _others.push_back(MakeUnique<HubPlayer>(_world));
                HubPlayer& player = *_others.back();
                if (_others.size() == 1) {
                    OnlineRoomOptions options{kShortMatchHands, kMinLevel};
                    options.rules = "riichi"_intern;
                    ASSERT_TRUE(player.Client().Host(kUrl, name, options));
                } else {
                    ASSERT_TRUE(player.Client().Join(kUrl, _others.front()->Client().Room(), name));
                }
                ASSERT_TRUE(PumpUntil([&] { return player.Client().Stage() == OnlineStage::Lobby; }));
            }
            OnlineClient& client = _game->GetOnline();
            ASSERT_TRUE(client.Join(kUrl, _others.front()->Client().Room(), "Di"));
            ASSERT_TRUE(PumpUntil([&] { return _others.front()->Client().Lobby().canStart && client.Stage() == OnlineStage::Lobby; }));
            ASSERT_TRUE(_others.front()->Client().Start());
            ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }));
            ASSERT_EQ(Viewer(), kGuest);
        }

        /// Frames until the game's client shows the server's state.
        void Catch() {
            ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Game && Table().version == Server().GetStateVersion(); }));
            Frame();
        }

        /// What the test did on the server's match reaches the clients.
        void Announce() {
            Server().AnnounceChange();
            Catch();
        }

        /// Lays @p spec, dealt by @p dealer, in the server's match as the hand after @p handsPlayed.
        void Lay(const FixedWallSpec& spec, Seat dealer, int handsPlayed = 0) {
            FixedStart start = MakeSamplePosition(dealer, handsPlayed, spec);
            start.scores = {RiichiRooms::kStartScore, RiichiRooms::kStartScore, RiichiRooms::kStartScore, RiichiRooms::kStartScore};
            start.honba = RiichiRooms::kHonba;
            start.tableStakes = RiichiRooms::kStakes;
            const MahjongSettings settings = Server().GetMatch().GetSettings();
            ASSERT_TRUE(Server().GetMatch().Start(settings, RiichiRooms::kSeed, start).has_value());
            Announce();
        }

        /// Clicks the first tile of the own hand that is @p tile and waits for the server's answer.
        void ClickOwnTile(const char* tile) {
            const int index = IndexOf(Viewer(), T(tile));
            ASSERT_GE(index, 0) << tile;
            Draw();
            ClickHandTile(index);
            Catch();
        }

        const ButtonState& Button(ButtonKind kind) const {
            return _table->GetButtons()[kind];
        }

        void Press(ButtonKind kind) {
            ASSERT_TRUE(Button(kind).shown) << static_cast<int>(kind);
            EmitAction(SpecOf(kind).action, SpecOf(kind).value);
            Catch();
        }

        /// The claim button that takes the red five (@p takesRed) or leaves it, none when there is no such button.
        Optional<ButtonKind> PungButton(bool takesRed) const {
            for (const ButtonKind kind : {ButtonKind::ClaimPung, ButtonKind::ClaimPung1}) {
                if (Button(kind).shown && Button(kind).action.takesRed == takesRed) {
                    return kind;
                }
            }
            return std::nullopt;
        }

        /// The other three say they have read the score table, the game's client having said so, and the next hand is dealt.
        void SettleWithTheOthers() {
            ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::Playing; }, false));
        }

        size_t Veiled() const {
            return RectsOf(kVeil).size();
        }

        /// What no case may see: an offence of the judge, a word of a client about a refused request (`stale_action` makes none).
        void ExpectNothingRefused() {
            ExpectJudgedClean(_world.Judge());
            EXPECT_EQ(_game->GetOnline().Notice().serial, 0u) << _game->GetOnline().Notice().key.data();
            for (const UniquePtr<HubPlayer>& other : _others) {
                EXPECT_EQ(other->Client().Notice().serial, 0u) << other->Client().Notice().key.data();
            }
        }

        BECore::Tests::LogRecorder _log;
    };

    TEST_F(MahjongOnlineRiichiSceneTest, ARoomHostedFromTheFormWithOneMorePersonAndTwoComputersIsPlayedToItsEnd) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Frame();
        for (const char* element : {"OnlineMenuHost", "OnlineRules", "OnlineRules6", "OnlineHands8", "OnlineLevel", "OnlineLevel1", "OnlineCreate"}) {
            ASSERT_TRUE(ClickElement("Online", element)) << element;
            Frame();
        }
        OnlineClient& client = _game->GetOnline();
        ASSERT_TRUE(PumpUntil([&] { return client.Stage() == OnlineStage::Lobby; }));
        _others.push_back(MakeUnique<HubPlayer>(_world));
        ASSERT_TRUE(_others.back()->Client().Join(kUrl, client.Room(), "Bo"));
        ASSERT_TRUE(PumpUntil([&] { return client.Lobby().humans == 2 && client.Lobby().canStart; }));
        Frame();
        ASSERT_TRUE(ClickElement("Online", "OnlineStart"));
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }));
        EXPECT_EQ(Server().GetMatch().GetSettings().handsPerMatch, 4);
        EXPECT_EQ(RulesNameOf(Server().GetMatch().GetSettings()), "riichi");
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 4);

        ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::MatchOver; }, true, kMatchFrames));
        Frame();
        EXPECT_TRUE(Require(Canvas("MatchOver")).TakesInput());
        EXPECT_EQ(Server().GetMatch().GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(_game->GetMatch().Scores(), Server().GetMatch().Scores());
        ExpectNothingRefused();
    }

    TEST_F(MahjongOnlineRiichiSceneTest, AGuestTakesADiscardWithItsRedFiveOrKeepsItByTheButtons) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(JoinRiichiRoom());
        int handsPlayed = 0;
        for (const bool takesRed : {true, false}) {
            SCOPED_TRACE(takesRed);
            ASSERT_NO_FATAL_FAILURE(Lay(RiichiRooms::KongSpec(), kSeat0, handsPlayed++));
            RiichiRooms::KongThenSouthDraws(Server(), false);
            RiichiRooms::Discard(Server(), "5p");
            RiichiRooms::Perform(Server(), kSeat0, HandAction::MakePass());
            RiichiRooms::Perform(Server(), kSeat2, HandAction::MakePass());
            ASSERT_NO_FATAL_FAILURE(Announce());

            const Optional<ButtonKind> button = PungButton(takesRed);
            ASSERT_TRUE(button.has_value());
            ASSERT_NO_FATAL_FAILURE(Press(*button));

            const Vector<Meld>& melds = Server().GetMatch().Hand().GetHand(kGuest).melds;
            ASSERT_EQ(melds.size(), 1u);
            EXPECT_EQ(melds.back().red, takesRed);
            ASSERT_EQ(Hand().GetHand(kGuest).melds.size(), 1u);
            EXPECT_EQ(Hand().GetHand(kGuest).melds.back(), melds.back()) << "the guest's table shows the set as the server has it";
        }
        ExpectNothingRefused();
    }

    TEST_F(MahjongOnlineRiichiSceneTest, AGuestCallsNineTerminalsAndATenpaiDrawReachesItsScreens) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(JoinRiichiRoom());

        ASSERT_NO_FATAL_FAILURE(Lay(GuestTerminalsSpec(), kGuest));
        ASSERT_NO_FATAL_FAILURE(Press(ButtonKind::AbortDraw));
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(Table().result.has_value());
        EXPECT_EQ(Table().result->draw, DrawnKind::NineTerminals);
        EXPECT_EQ(Text("HandOver", "Headline"), "Drawn hand: nine terminals");
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        ASSERT_NO_FATAL_FAILURE(SettleWithTheOthers());

        ASSERT_NO_FATAL_FAILURE(Lay(RiichiRooms::LastTilesSpec("3p 6m"), kSeat0, 1));
        RiichiRooms::Discard(Server(), "3p");
        RiichiRooms::PassRest(Server());
        RiichiRooms::Discard(Server(), "6m");
        RiichiRooms::PassRest(Server());
        ASSERT_NO_FATAL_FAILURE(Announce());
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(Table().result.has_value());
        EXPECT_EQ(Table().result->draw, DrawnKind::Exhaustive);
        EXPECT_EQ(Table().result->waiting, (Array<bool, kSeatCount>{true, true, true, false}));
        EXPECT_EQ(Text("HandOverAction", "NextHand"), "Next hand");
        EXPECT_EQ(Var("handOverCell3_3"), "-3000") << "who does not wait pays those who do";
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        ASSERT_NO_FATAL_FAILURE(SettleWithTheOthers());
        ExpectNothingRefused();
    }

    TEST_F(MahjongOnlineRiichiSceneTest, TheWinnerPagesOfADoubleRonTurnOnTheGuestAndTheFourReadyDealTheNextHand) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(JoinRiichiRoom());

        ASSERT_NO_FATAL_FAILURE(Lay(GuestKongSpec(), kGuest));
        ASSERT_NO_FATAL_FAILURE(Press(ButtonKind::ConcealedKong0));
        ASSERT_NO_FATAL_FAILURE(ClickOwnTile("9s"));
        RiichiRooms::PassRest(Server());
        // South declares with the 5p the guest and West wait on
        RiichiRooms::Discard(Server(), "5p", true);
        RiichiRooms::Perform(Server(), kSeat1, HandAction::MakeClaim(ClaimKind::Mahjong));
        ASSERT_NO_FATAL_FAILURE(Announce());
        ASSERT_NO_FATAL_FAILURE(Press(ButtonKind::ClaimMahjong));
        RiichiRooms::PassRest(Server());
        ASSERT_NO_FATAL_FAILURE(Announce());
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(Table().result.has_value());
        EXPECT_EQ(eastl::count(Table().result->alsoWon.begin(), Table().result->alsoWon.end(), true), 1) << "two winners";

        const uint64_t version = Server().GetStateVersion();
        const String headline = Var("handOverHeadline");
        EXPECT_EQ(Text("HandOverAction", "NextHand"), "Next winner");
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        Frame();
        EXPECT_EQ(Server().GetStateVersion(), version) << "a page of the screen is no action";
        EXPECT_EQ(Text("HandOverAction", "NextHand"), "Next hand");
        EXPECT_EQ(Var("handOverHeadline"), headline);

        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        ASSERT_TRUE(PumpUntil([&] { return Table().ready[static_cast<size_t>(kGuest)]; }));
        Frame();
        EXPECT_EQ(Text("HandOver", "HandCoachRow"), "Ready for the next hand: 1 of 4");
        ASSERT_NO_FATAL_FAILURE(SettleWithTheOthers());
        Frame();
        EXPECT_FALSE(Require(Canvas("HandOver")).TakesInput());
        ExpectNothingRefused();
    }

    TEST_F(MahjongOnlineRiichiSceneTest, AGuestDeclaresRiichiAndItsLockedHandStaysVeiledOverAReconnect) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(JoinRiichiRoom());

        ASSERT_NO_FATAL_FAILURE(Lay(GuestWaitSpec(), kGuest));
        ASSERT_TRUE(Button(ButtonKind::Declare).shown);
        EmitAction(SpecOf(ButtonKind::Declare).action, SpecOf(ButtonKind::Declare).value);
        ASSERT_NO_FATAL_FAILURE(ClickOwnTile("9s"));
        ASSERT_TRUE(Server().GetMatch().Hand().GetHand(kGuest).callingDeclared);
        EXPECT_TRUE(Hand().GetHand(kGuest).callingDeclared);

        RiichiRooms::PassRest(Server());
        for (const char* tile : {"2m", "8p", "9m"}) {
            RiichiRooms::Discard(Server(), tile);
            RiichiRooms::PassRest(Server());
        }
        ASSERT_NO_FATAL_FAILURE(Announce());
        ASSERT_EQ(Hand().CurrentSeat(), kGuest);
        const size_t locked = Hand().GetHand(kGuest).concealed.size() - 1;
        EXPECT_EQ(Veiled(), locked) << "only the drawn tile can go";

        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Reconnecting; }));
        Frame();
        EXPECT_EQ(Veiled(), 0u) << "nothing is refused while nothing can be done";
        ASSERT_NO_FATAL_FAILURE(Catch());
        Frame();
        EXPECT_EQ(Veiled(), locked) << "the server's list reached the table again";

        const size_t piled = Server().GetMatch().Hand().Discards().size();
        ASSERT_NO_FATAL_FAILURE(ClickOwnTile("Gd"));
        ASSERT_EQ(Server().GetMatch().Hand().Discards().size(), piled + 1);
        EXPECT_EQ(Server().GetMatch().Hand().Discards().back().tile, T("Gd"));
        ExpectNothingRefused();
    }

}  // namespace BECore::Mahjong::Tests
