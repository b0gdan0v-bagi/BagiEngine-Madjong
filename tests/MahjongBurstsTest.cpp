#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/Components/ParticleEmitterComponent.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/Time/FrameDemand.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Table/TableBursts.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>
#include <tests/SessionTestSupport.h>

/**
 * The particle bursts on the table (`Components/CLAUDE.md`, "The bursts"), read from the emitters of the shipped scene: how many
 * particles are alive and where they were born. Hands are built on fixed walls.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kEmitterNames[] = {"BurstWin", "BurstDragonRed", "BurstDragonGreen", "BurstDragonWhite", "BurstKong", "BurstSalute", "Confetti0", "Confetti1", "Confetti2", "Confetti3"};
        constexpr const char* kConfettiNames[] = {"Confetti0", "Confetti1", "Confetti2", "Confetti3"};
        /// What a place worked out here may differ from the one of the component by, in view units
        constexpr float kPlaceEpsilon = 0.01f;
        /// Comfortably past a time, against the rounding of the frames
        constexpr float kPastMargin = 0.125f;
        /// Longer than any particle of the scene lives
        constexpr float kAllDead = 2.0f;
        /// Frames of the loop on demand in which whatever a change started has run out
        constexpr int kDemandRestFrames = 32;

        /// The emitter on the child `name` of the node `Bursts`; null, and a failure, when the scene has none.
        ParticleEmitterComponent* EmitterOf(Scene* scene, const char* name) {
            if (const IntrusivePtr<SceneNode> bursts = BurstsNodeOf(scene)) {
                for (const auto& child : bursts->GetChildren()) {
                    if (child->GetName() == PoolString::Intern(name)) {
                        return child->GetComponent<ParticleEmitterComponent>().Get();
                    }
                }
            }
            ADD_FAILURE() << "the scene has no emitter " << name;
            return nullptr;
        }

        size_t LiveOf(Scene* scene, const char* name) {
            const ParticleEmitterComponent* emitter = EmitterOf(scene, name);
            return emitter != nullptr ? emitter->GetLiveCount() : 0;
        }

        size_t AllLiveOf(Scene* scene) {
            size_t live = 0;
            for (const char* name : kEmitterNames) {
                live += LiveOf(scene, name);
            }
            return live;
        }

        /// The particles the emitter `name` makes of a burst of `strength`.
        size_t CountOf(Scene* scene, const char* name, float strength) {
            const ParticleEmitterComponent* emitter = EmitterOf(scene, name);
            return emitter != nullptr ? static_cast<size_t>(BurstCount(emitter->_effect.burstCount, strength)) : 0;
        }

        /// East discards what it draws, so do South and West, and North discards the dragon it drew. `claimer` (East or South) holds two
        /// of that dragon, three when `kong`.
        HandModel DragonDiscarded(Seat claimer, const char* dragon, bool kong) {
            constexpr const char* kOthers[] = {"2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p Ew", "3p 6p 9p 3s 6s 9s 3m 6m 9m Ww Nw 8p 2p", "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m"};
            FixedWallSpec spec;
            size_t other = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                spec.hands[static_cast<size_t>(seat)] = seat == claimer ? Format("{0} {0} {1} 1p 4p 7p 1s 4s 7s 1m 4m 7m Sw", dragon, kong ? dragon : "Ww") : String(kOthers[other++]);
            }
            spec.live = Format("Nw Ew Ww {} 1p 2p 3p", dragon);
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(Lap(model, "Nw Ew Ww"));
            EXPECT_TRUE(model.Discard(kSeat3, T(dragon)).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

    }  // namespace

    class MahjongBurstsTest : public MahjongTableTestBase {
    protected:
        size_t Live(const char* name) const {
            return LiveOf(TableScene(), name);
        }

        size_t AllLive() const {
            return AllLiveOf(TableScene());
        }

        size_t Count(const char* name, float strength) const {
            return CountOf(TableScene(), name, strength);
        }

        TableSession& Session() const {
            return _game->GetSession();
        }

        /// `seat` claims on the model itself, as a computer's step would, and a frame is drawn.
        void Claim(Seat seat, ClaimKind kind, Tile first = Tile{}) {
            ASSERT_TRUE(_game->GetMatch().Hand().Apply(seat, HandAction::MakeClaim(kind, first)).has_value());
            MarkChangedAndDraw();
        }

        /// Every particle of `name` was born around the middle of `place`.
        void ExpectBornAt(const char* name, const Rect& place) const {
            const ParticleEmitterComponent* emitter = EmitterOf(TableScene(), name);
            ASSERT_NE(emitter, nullptr);
            ASSERT_FALSE(place.IsEmpty()) << name;
            ASSERT_GT(emitter->GetLiveCount(), 0u) << name;
            const float reach = emitter->_effect.shapeRadius + kPlaceEpsilon;
            for (const Particle& particle : emitter->GetSimulation().GetParticles()) {
                const float x = particle.originX - (place.x + place.w * 0.5f);
                const float y = particle.originY - (place.y + place.h * 0.5f);
                ASSERT_LE(x * x + y * y, reach * reach) << name << ": born at " << particle.originX << ", " << particle.originY;
            }
        }

        Rect WinningTileRect(Seat winner) const {
            const TileSlot* slot = SlotOf(SlotRole::HandTile, winner, WinningTileIndex(Hand()));
            EXPECT_NE(slot, nullptr);
            return slot != nullptr ? slot->rect : Rect();
        }

        /// The strength of the burst of the hand that is over, for a winner who is not the viewer.
        float SettledStrength() const {
            return WinBurstStrength(SettleHand(Hand()).breakdowns[Hand().Result()->winner], _game->GetMatch().GetSettings());
        }

        /// A match at its last hand, East about to win it.
        void StartLastHand(const SeatSetup& seats, const FixedWallSpec& spec, const SeatScores& scores) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            FixedStart state;
            state.deal = MakeFixedDeal(spec);
            state.handsPlayed = kShortMatchHands - 1;
            state.scores = scores;
            ASSERT_TRUE(Session().StartMatch(ShortMatch(), kSessionSeed, seats, UniformLevels(kDefaultLevel), state).has_value());
        }

        /// The person at East wins the last hand and the match is settled; the standings are up.
        void WinTheMatch() {
            ASSERT_NO_FATAL_FAILURE(StartLastHand(kDefaultSeatSetup, LimitHandSpec(), {2000, 2000, 2000, 2000}));
            Lay(AboutToWinTheLimit());
            Draw();
            EmitAction("MahjongWin");
            Draw();
            ASSERT_TRUE(Session().NextHand().has_value());
            ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
            Draw();
        }
    };

    TEST_F(MahjongBurstsTest, ADragonPungAndADragonKongBurstInTheColourOfTheDragonOnTheirSet) {
        struct Dragon {
            const char* tile;
            const char* emitter;
        };
        for (const Dragon dragon : {Dragon{"Rd", "BurstDragonRed"}, Dragon{"Gd", "BurstDragonGreen"}, Dragon{"Wd", "BurstDragonWhite"}}) {
            for (const bool kong : {false, true}) {
                SCOPED_TRACE(Format("{} {}", dragon.tile, kong ? "kong" : "pung").c_str());
                ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, dragon.tile, kong)));
                ASSERT_EQ(AllLive(), 0u);
                ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, kong ? ClaimKind::Kong : ClaimKind::Pung));
                const size_t expected = Count(dragon.emitter, kong ? kDragonKongStrength : 1.0f);
                EXPECT_EQ(Live(dragon.emitter), expected);
                EXPECT_EQ(AllLive(), expected);
                ExpectBornAt(dragon.emitter, BoundsOfMeld(_table->GetLayout(), kSeat1, 0));
            }
        }
    }

    TEST_F(MahjongBurstsTest, TheViewersOwnSetBurstsTwiceAsStrong) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat0, "Rd", false)));
        EmitAction("MahjongClaimPung");
        Draw();
        EXPECT_EQ(Live("BurstDragonRed"), Count("BurstDragonRed", kViewerBurstFactor));
    }

    TEST_F(MahjongBurstsTest, APlainKongAndAConcealedKongOfDragonsGetThePlainBurst) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ClaimWindowModel("5p 5p 5p 4p 6p 2s 5s 8s 2m 5m 8m Ww Nw")));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Kong));
        EXPECT_EQ(Live("BurstKong"), Count("BurstKong", 1.0f));
        EXPECT_EQ(AllLive(), Live("BurstKong"));
        ExpectBornAt("BurstKong", BoundsOfMeld(_table->GetLayout(), kSeat1, 0));

        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat0] = "Rd Rd Rd 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew";
        spec.live = "Rd";
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeConcealedKong(T("Rd"))).has_value());
        MarkChangedAndDraw();
        EXPECT_EQ(Live("BurstKong"), Count("BurstKong", kViewerBurstFactor));
        EXPECT_EQ(AllLive(), Live("BurstKong")) << "its tile is not public";
    }

    TEST_F(MahjongBurstsTest, AChowAndAPlainPungBurstNothing) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(ChowSpec())));
        ASSERT_TRUE(_game->GetMatch().Hand().Discard(kSeat0, T("5p")).has_value());
        MarkChangedAndDraw();
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Chow, T("4p")));
        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(AllLive(), 0u);

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(AllLive(), 0u);
    }

    TEST_F(MahjongBurstsTest, ASelfDrawBurstsAtOnceOnTheWinningTile) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
        AdvanceTime(kTileFlightSeconds + kPastMargin);
        Draw();
        EmitAction("MahjongWin");
        Draw();
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        EXPECT_EQ(Live("BurstWin"), Count("BurstWin", kLimitBurstStrength * kViewerBurstFactor));
        ExpectBornAt("BurstWin", WinningTileRect(kSeat0));
    }

    TEST_F(MahjongBurstsTest, AWinOnADiscardBurstsOnlyOnceTheTileHasLanded) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ContestedWindow()));
        AdvanceTime(kTileFlightSeconds + kPastMargin);
        Draw();
        EmitAction("MahjongClaimChow", "0");
        AdvanceTime(kComputerStepSeconds);
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        ASSERT_EQ(Hand().Result()->winner, kSeat2);
        Draw();
        ASSERT_GT(_table->FlightCount(), 0u);
        EXPECT_EQ(Live("BurstWin"), 0u) << "the tile is in the air";
        AdvanceTime(kTileFlightSeconds + kPastMargin);
        Draw();
        EXPECT_EQ(Live("BurstWin"), Count("BurstWin", SettledStrength()));
        ExpectBornAt("BurstWin", WinningTileRect(kSeat2));
    }

    TEST_F(MahjongBurstsTest, AWinSalutesOnceOverItsScoreTableWhenThatOpens) {
        UseFlights();
        _table->SetWinHoldSeconds(kWinHoldSeconds);
        ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, AboutToWinTheLimit()));
        AdvanceTime(kTileFlightSeconds + kPastMargin);
        Draw();
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeDeclareWin()).has_value());
        MarkChangedAndDraw();
        ASSERT_GT(Live("BurstWin"), 0u);
        UpdateScene();  // the hold takes no time from a frame until an update has found no winning tile in the air
        AdvanceTime(kWinHoldSeconds - kPastMargin);
        Draw();
        ASSERT_TRUE(_table->HandOverHeld());
        EXPECT_EQ(Live("BurstSalute"), 0u) << "the score table is not there yet";

        AdvanceTime(2.0f * kPastMargin);
        Draw();
        ASSERT_TRUE(CanvasShown("HandOver"));
        EXPECT_EQ(Live("BurstSalute"), kSalutePointCount * Count("BurstSalute", SettledStrength()));
        AdvanceTime(kAllDead);
        Draw();
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "once";
    }

    TEST_F(MahjongBurstsTest, ANextHandBeforeTheScoreTableDropsTheSalute) {
        _table->SetWinHoldSeconds(kWinHoldSeconds);
        ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, AboutToWinTheLimit()));
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeDeclareWin()).has_value());
        MarkChangedAndDraw();
        ASSERT_TRUE(_table->HandOverHeld());
        _game->Reset();
        Draw();
        AdvanceTime(kWinHoldSeconds + kPastMargin);
        Draw();
        EXPECT_EQ(Live("BurstSalute"), 0u);
    }

    TEST_F(MahjongBurstsTest, ADearerHandBurstsMoreAndTheLimitMostOfAll) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, ContestedWindow()));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat0, ClaimKind::Chow, T(kContestedChowFirst)));
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat1, HandAction::MakePass()).has_value());
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat2, ClaimKind::Mahjong));
        ASSERT_EQ(Hand().GetPhase(), Phase::Finished);
        const float cheapStrength = SettledStrength();
        const size_t cheap = Live("BurstWin");
        EXPECT_LT(cheapStrength, kLimitBurstStrength);
        EXPECT_EQ(cheap, Count("BurstWin", cheapStrength));

        ASSERT_NO_FATAL_FAILURE(StartWith(kAllComputers, AboutToWinTheLimit()));
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeDeclareWin()).has_value());
        MarkChangedAndDraw();
        EXPECT_EQ(SettledStrength(), kLimitBurstStrength);
        EXPECT_EQ(Live("BurstWin"), Count("BurstWin", kLimitBurstStrength));
        EXPECT_GT(Live("BurstWin"), cheap);
    }

    TEST_F(MahjongBurstsTest, TheBurstsLieOnTheirPlaceInEveryShapeOfTheTable) {
        for (const TableShape shape : {TableShape::Landscape, TableShape::Portrait, TableShape::Wide, TableShape::Narrow}) {
            SCOPED_TRACE(EnumUtils<TableShape>::ToString(shape).data());
            SetWindow(*_renderer, DesignWindowOf(shape));
            ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Gd", false)));
            ASSERT_EQ(_table->GetLayout().shape, shape);
            ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
            ExpectBornAt("BurstDragonGreen", BoundsOfMeld(_table->GetLayout(), kSeat1, 0));

            ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
            EmitAction("MahjongWin");
            Draw();
            ExpectBornAt("BurstWin", WinningTileRect(kSeat0));
        }
    }

    TEST_F(MahjongBurstsTest, MoreFramesOfTheSameTableBurstNothingAgain) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Rd", false)));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        const size_t live = AllLive();
        ASSERT_GT(live, 0u);
        for (int frame = 0; frame < 3; ++frame) {
            MarkChangedAndDraw();
            EXPECT_EQ(AllLive(), live);
        }
    }

    TEST_F(MahjongBurstsTest, ATableJustOpenedBurstsNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        // Four computers play the hand to its end inside the call; a seed whose first hand is won
        constexpr int kResetSeeds = 20;
        bool won = false;
        for (int seed = 1; seed <= kResetSeeds && !won; ++seed) {
            ASSERT_TRUE(ResetText(*_game->AsControllable(), Format(R"({{"seed": {}, "seats": "CCCC"}})", seed)).has_value());
            won = Hand().Result()->kind == ResultKind::Win;
        }
        ASSERT_TRUE(won);
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "reset";

        SessionTable played;
        MatchLog log;
        played.session.SetLogSink(&log);
        FixedStart state;
        state.deal = MakeFixedDeal(LimitHandSpec());
        state.scores = {2000, 2000, 2000, 2000};
        ASSERT_TRUE(played.session.StartMatch(MahjongSettings{}, kSessionSeed, kAllPeople, UniformLevels(kDefaultLevel), state).has_value());
        ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDiscard(T("Gd"), true)).has_value());
        for (const char* tile : {"Wd", "1p", "9s"}) {
            ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDiscard(T(tile))).has_value()) << tile;
        }
        ASSERT_TRUE(played.session.PerformPerson(HandAction::MakeDeclareWin()).has_value());
        // What `Continue` does with a saved match
        ASSERT_TRUE(Session().ResumeMatch(log.Events(), kDefaultSeatSetup, kDefaultLevel).has_value());
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "Continue";

        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "a position of the practice";
    }

    TEST_F(MahjongBurstsTest, AnotherViewerOrWindowShapeRemovesTheLiveParticlesAndRepeatsNothing) {
        // Two people: East claims, discards, and the table turns to South
        ASSERT_NO_FATAL_FAILURE(StartWith(kTwoPeople, DragonDiscarded(kSeat0, "Rd", false)));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat0, ClaimKind::Pung));
        ASSERT_GT(AllLive(), 0u);
        const Seat bottom = _table->GetLayout().viewer;
        ASSERT_TRUE(_game->GetMatch().Hand().Discard(kSeat0, T("Sw")).has_value());
        MarkChangedAndDraw();
        ASSERT_NE(_table->GetLayout().viewer, bottom);
        EXPECT_EQ(AllLive(), 0u) << "another viewer";
        MarkChangedAndDraw();
        EXPECT_EQ(AllLive(), 0u);

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Rd", false)));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        ASSERT_GT(AllLive(), 0u);
        SetWindow(*_renderer, DesignWindowOf(TableShape::Portrait));
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "another shape";
        Draw();
        EXPECT_EQ(AllLive(), 0u);
    }

    TEST_F(MahjongBurstsTest, APausedTableStartsNoBurstAndStartsItWhenItIsLiveAgain) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Rd", false)));
        _game->OpenOptions();
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        Draw();
        EXPECT_EQ(AllLive(), 0u);
        _game->CloseOptions();
        Draw();
        EXPECT_EQ(Live("BurstDragonRed"), Count("BurstDragonRed", 1.0f));
    }

    TEST_F(MahjongBurstsTest, ANewMatchRemovesTheLiveParticlesAndWhatWaits) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Rd", false)));
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        ASSERT_GT(AllLive(), 0u);
        _game->Reset();
        Draw();
        EXPECT_EQ(AllLive(), 0u);

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat1, "Rd", false)));
        _game->OpenOptions();
        ASSERT_NO_FATAL_FAILURE(Claim(kSeat1, ClaimKind::Pung));
        _game->Reset();
        Draw();
        EXPECT_EQ(AllLive(), 0u) << "what waited belongs to the table that is gone";
    }

    TEST_F(MahjongBurstsTest, AMatchThatAPersonWonThrowsConfettiOnce) {
        ASSERT_NO_FATAL_FAILURE(WinTheMatch());
        const Array<Vec2, kConfettiPointCount> points = ConfettiPoints(_table->GetLayout().viewWidth, _table->GetLayout().viewHeight);
        for (const char* name : kConfettiNames) {
            const size_t expected = kConfettiPointCount * Count(name, kViewerBurstFactor);
            EXPECT_EQ(Live(name), expected) << name;
            for (const Particle& particle : EmitterOf(TableScene(), name)->GetSimulation().GetParticles()) {
                ASSERT_TRUE(eastl::any_of(points.begin(), points.end(), [&](const Vec2& point) { return point.x == particle.originX && point.y == particle.originY; })) << name;
            }
        }
        EXPECT_EQ(Live("BurstWin"), 0u) << "the settled hand is gone";
        const size_t live = AllLive();
        Draw();
        Draw();
        EXPECT_EQ(AllLive(), live);

        _game->Reset();
        Draw();
        EXPECT_EQ(AllLive(), 0u);
    }

    TEST_F(MahjongBurstsTest, AMatchThatAComputerWonThrowsNone) {
        const SeatSetup seats = PersonAt(kSeat1);
        ASSERT_NO_FATAL_FAILURE(StartLastHand(seats, LimitHandSpec(), {2000, 2000, 2000, 2000}));
        Lay(AboutToWinTheLimit());
        Draw();
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeDeclareWin()).has_value());
        MarkChangedAndDraw();
        ASSERT_TRUE(Session().NextHand().has_value());
        ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        Draw();
        EXPECT_EQ(AllLive(), 0u);
    }

    TEST_F(MahjongBurstsTest, AClickOverLiveParticlesReachesWhatIsUnderThem) {
        ASSERT_NO_FATAL_FAILURE(WinTheMatch());
        ASSERT_TRUE(ClickElement("MatchOver", "NewGame"));
        ASSERT_GT(AllLive(), 0u) << "the confetti outlives the motion of the standings";
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongBurstsTest, ATableAtRestDrawsAsOneWithNoBurstsNode) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, DragonDiscarded(kSeat0, "Rd", false)));
        EmitAction("MahjongClaimPung");
        Draw();
        const size_t burst = _renderer->calls.size();
        AdvanceTime(kAllDead);
        Draw();
        SettleTransitions();
        ASSERT_EQ(AllLive(), 0u);
        const size_t rest = _renderer->calls.size();
        EXPECT_LT(rest, burst) << "a live burst is a draw call";

        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        const IntrusivePtr<SceneNode> bursts = BurstsNodeOf(scene);
        ASSERT_TRUE(bursts);
        scene->GetRootNode().RemoveChild(bursts.Get());
        Draw();
        EXPECT_EQ(_renderer->calls.size(), rest);
    }

    TEST_F(MahjongBurstsTest, OnDemandTheLiveParticlesAskForFramesAndADeadBurstAsksForNone) {
        _table->SetWinHoldSeconds(kWinHoldSeconds);
        FrameDemand& demand = CoreManager::GetFrameDemand();
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        const FrameDemand::Clock::time_point now{};
        constexpr float kShortFrame = 1.0f / 32.0f;
        // One frame of the loop; whether another one is asked for after it
        const auto frame = [&] {
            static_cast<void>(demand.Plan(now, {}));
            demand.BeginFrame(now);
            AdvanceTime(kShortFrame);
            Draw();
            demand.EndFrame();
            return demand.Plan(now, {}).kind == FramePlanKind::Frame;
        };

        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, AboutToWinTheLimit()));
        for (int i = 0; i < kDemandRestFrames; ++i) {
            static_cast<void>(frame());
        }
        EXPECT_FALSE(frame()) << "the table waits for the person";

        EmitAction("MahjongWin");
        Draw();
        ASSERT_GT(AllLive(), 0u);
        constexpr int kMostFrames = kDemandRestFrames * 4;
        int frames = 0;
        while (AllLive() > 0 || _table->HandOverHeld()) {
            ASSERT_TRUE(frame()) << "the loop sleeps on a live burst after " << frames << " frames";
            ASSERT_LT(++frames, kMostFrames);
        }
        for (int i = 0; i < kDemandRestFrames; ++i) {
            static_cast<void>(frame());
        }
        EXPECT_FALSE(frame()) << "nothing moves any more";
        demand.Reset();
    }

    class MahjongBurstsTutorialTest : public MahjongTutorialSceneBase {
    protected:
        void SetUp() override {
            MahjongTutorialSceneBase::SetUp();
            if (HasFatalFailure()) {
                return;
            }
            _table->SetWinHoldSeconds(kWinHoldSeconds);
        }

        void LookAt(const Shown& shown) override {
            if (!_game->IsTutorialOpen() || _game->GetSession().GetPhase() != SessionPhase::HandOver) {
                return;
            }
            EXPECT_FALSE(_table->HandOverHeld()) << shown.step.c_str();
            EXPECT_TRUE(shown.target.has_value()) << shown.step.c_str();
            _burstOverTheScore = _burstOverTheScore || LiveOf(TableScene(), "BurstWin") > 0;
        }

        bool _burstOverTheScore = false;
    };

    TEST_F(MahjongBurstsTutorialTest, TheGuidedHandBurstsItsWinAndKeepsItsPace) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        static_cast<void>(Walk());
        Frame(kFewFrames);
        EXPECT_TRUE(_burstOverTheScore);
        EXPECT_EQ(RecordOf("firstHand"), "Completed");
        ExpectBackAtHome("the last step");
    }

    class MahjongBurstsOnlineTest : public MahjongOnlineTableTestBase {
    protected:
        /// Far more frames than a short match takes
        static constexpr int kMatchFrames = 20000;
    };

    TEST_F(MahjongBurstsOnlineTest, ARoomsWinBurstsWithTheStrengthOfTheServersSettlementAndJoiningBurstsNothing) {
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 0));
        EXPECT_EQ(AllLiveOf(TableScene()), 0u) << "joining";
        ASSERT_TRUE(PlayUntil([&] { return LiveOf(TableScene(), "BurstWin") > 0; }, true, kMatchFrames));
        ASSERT_TRUE(Table().result.has_value());
        const Seat winner = Table().result->winner;
        const float strength = WinBurstStrength(SettlementOf(Table()).breakdowns[winner], _game->GetMatch().GetSettings());
        const float factor = winner == Viewer() ? kViewerBurstFactor : 1.0f;
        EXPECT_EQ(LiveOf(TableScene(), "BurstWin"), CountOf(TableScene(), "BurstWin", strength * factor));

        // The same view shown as a table just joined
        DisplayState state;
        MakeDisplayState(Table(), _game->GetOnline().Lobby(), state);
        ShowOnlineTable(_game->GetMatch(), _game->GetSession(), state, true);
        Draw();
        EXPECT_EQ(AllLiveOf(TableScene()), 0u);
    }

    TEST_F(MahjongBurstsOnlineTest, ARoomsSetBursts) {
        // People alone take every claim on offer, so a set that bursts comes soon
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3));
        const auto setBurst = [&] { return AllLiveOf(TableScene()) > LiveOf(TableScene(), "BurstWin"); };
        ASSERT_TRUE(PlayUntil(setBurst, true, kMatchFrames));
        EXPECT_FALSE(_table->GetLayout().slots.empty());
    }

}  // namespace BECore::Mahjong::Tests
