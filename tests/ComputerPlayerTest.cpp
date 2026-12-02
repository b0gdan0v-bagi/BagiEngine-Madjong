#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/Shanten.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 7;

        /// The wall of `RedDragonWinModel` before anything is played.
        HandModel WinningWallModel() {
            return MakeModel(SpecOf(kRedDragonHand, kRedDragonLive));
        }

        // East throws a 5p; seat 1 may claim a chow of it (4p 6p) and seat 3 a pung (two 5p): a window with two pending seats, seat 2 is
        // not in it.
        HandModel WindowOfTwoModel() {
            FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd", "5p");
            spec.hands[kSeat1] = "4p 6p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
            spec.hands[kSeat3] = "5p 5p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Gd";
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        constexpr int kSearchWorlds = 1;
        constexpr int kSearchCandidates = 2;
        constexpr uint32_t kHandSeeds = 1;
        constexpr uint32_t kScanSeeds = 300;

        LevelProfile SearchProfile(int worlds = kSearchWorlds, int candidates = kSearchCandidates) {
            LevelProfile profile = kNormalProfile;
            profile.searchWorlds = worlds;
            profile.searchCandidates = candidates;
            return profile;
        }

        HandModel PlayedHandModel(uint32_t seed) {
            Match match;
            EXPECT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            return match.Hand();
        }

        /// The first view of each kind a search must leave alone, found by playing Normal hands: a win, a mahjong claim, a window of a
        /// waiting hand with something to claim (a window opens only for a seat with a claim, so one with only `Pass` does not occur).
        struct UnsearchedViews {
            Optional<TableView> win;
            Optional<TableView> mahjong;
            Optional<TableView> waitingPass;
        };

        UnsearchedViews ScanForUnsearchedViews() {
            UnsearchedViews found;
            for (uint32_t seed = 1; seed <= kScanSeeds && !(found.win && found.mahjong && found.waitingPass); ++seed) {
                HandModel hand = PlayedHandModel(seed);
                ComputerTable table(seed);
                for (int step = 0; hand.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                    const TableView view = MakeTableView(hand, ComputerTable::NextActor(hand));
                    if (view.phase == Phase::Discard && FindAction(view, ActionKind::DeclareWin) != nullptr && !found.win) {
                        found.win = view;
                    }
                    if (view.phase != Phase::Discard) {
                        if (FindMahjong(view) != nullptr) {
                            if (!found.mahjong) {
                                found.mahjong = view;
                            }
                        } else if (Shanten(CountTiles(view.own.concealed), MeldCountOf(view)) <= kWaitingShanten && !found.waitingPass) {
                            found.waitingPass = view;
                        }
                    }
                    if (!table.Step(hand).has_value()) {
                        break;
                    }
                }
            }
            return found;
        }

        /// Plays `model` to its end by `Decide` of four players seeded like a table's: what `ComputerTable::Step` must equal.
        void PlayByDecide(HandModel& model, uint32_t seed, const LevelProfile& profile) {
            Array<ComputerPlayer, kSeatCount> players = {ComputerPlayer(SeatSeed(seed, 0), profile), ComputerPlayer(SeatSeed(seed, 1), profile), ComputerPlayer(SeatSeed(seed, 2), profile),
                                                         ComputerPlayer(SeatSeed(seed, 3), profile)};
            for (int step = 0; model.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                const Seat actor = ComputerTable::NextActor(model);
                const Optional<HandAction> action = players[actor].Decide(model, actor);
                ASSERT_TRUE(action.has_value());
                ASSERT_TRUE(model.Apply(actor, *action).has_value());
            }
        }

    }  // namespace

    // ----- The level -----

    TEST(ComputerPlayerTest, ThePlayerAndTheTableReportTheirLevelAndTheDefaultIsNormal) {
        EXPECT_EQ(ComputerPlayer(kSeed).Level(), ComputerLevel::Normal);
        EXPECT_EQ(ComputerTable(kSeed).LevelOf(kSeat0), ComputerLevel::Normal);
        EXPECT_EQ(ComputerPlayer(kSeed, ComputerLevel::Easy).Level(), ComputerLevel::Easy);
        EXPECT_EQ(ComputerPlayer(kSeed, ComputerLevel::Normal).Level(), ComputerLevel::Normal);
        EXPECT_EQ(ComputerTable(kSeed, ComputerLevel::Easy).LevelOf(kSeat0), ComputerLevel::Easy);
        EXPECT_EQ(ComputerTable(kSeed, ComputerLevel::Normal).LevelOf(kSeat0), ComputerLevel::Normal);
    }

    // ----- Decide and Choose -----

    TEST(ComputerPlayerTest, DecideIsEmptyForASeatWithNothingToDoAndForANumberThatIsNoSeat) {
        const HandModel model = WinningWallModel();
        ComputerPlayer player(kSeed);

        EXPECT_TRUE(player.Decide(model, kSeat0).has_value());
        EXPECT_FALSE(player.Decide(model, kSeat1).has_value());
        EXPECT_FALSE(player.Decide(model, kSeat3).has_value());
        EXPECT_FALSE(player.Decide(model, kNoSeat).has_value());
        EXPECT_FALSE(player.Decide(model, kSeatCount).has_value());
        EXPECT_FALSE(player.Decide(HandModel{}, kSeat0).has_value());
    }

    TEST(ComputerPlayerTest, DecideAnswersWithAnElementOfTheListOnTheTurnAndInAWindow) {
        const HandModel turn = WinningWallModel();
        ComputerPlayer player(kSeed);
        const Optional<HandAction> onTurn = player.Decide(turn, kSeat0);
        ASSERT_TRUE(onTurn.has_value());
        EXPECT_TRUE(Has(turn.LegalActions(kSeat0), *onTurn));

        const HandModel window = WindowOfTwoModel();
        for (const Seat seat : window.PendingClaimSeats()) {
            const Optional<HandAction> answer = player.Decide(window, seat);
            ASSERT_TRUE(answer.has_value()) << "seat " << seat;
            EXPECT_TRUE(Has(window.LegalActions(seat), *answer)) << "seat " << seat;
        }
        EXPECT_FALSE(player.Decide(window, kSeat0).has_value()) << "the discarder has nothing to do while the window is open";
    }

    TEST(ComputerPlayerTest, ChooseSendsTheViewToTheRuleOfItsPhase) {
        const HandModel turn = WinningWallModel();
        const HandModel window = WindowOfTwoModel();
        const TableView turnView = MakeTableView(turn, kSeat0);
        const TableView windowView = MakeTableView(window, kSeat1);
        ComputerPlayer player(kSeed);
        MahjongRng rng(kSeed);

        EXPECT_EQ(player.Choose(turnView), ChooseTurnAction(turnView, rng));
        const HandAction claim = player.Choose(windowView);
        EXPECT_TRUE(claim.kind == ActionKind::Claim || claim.kind == ActionKind::Pass);
    }

    // ----- the seeds -----

    TEST(ComputerPlayerTest, SeatSeedsDifferBetweenSeatsAndBetweenTablesAndRepeat) {
        Set<uint32_t> seen;
        for (uint32_t table = 0; table < 50; ++table) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(SeatSeed(table, seat), SeatSeed(table, seat));
                seen.insert(SeatSeed(table, seat));
            }
        }
        EXPECT_EQ(seen.size(), static_cast<size_t>(50 * kSeatCount)) << "two seats of the tables share a seed";
        // The mixing is fixed: this value would change if the rule (or the rng) did.
        EXPECT_EQ(SeatSeed(1, kSeat2), MahjongRng(1 * kSeatCount + kSeat2).Below(std::numeric_limits<uint32_t>::max()));
    }

    // ----- NextActor and Step -----

    TEST(ComputerPlayerTest, NextActorIsTheSeatToDiscardTheFirstOfAWindowAndNoOneWhenFinished) {
        const HandModel turn = WinningWallModel();
        EXPECT_EQ(ComputerTable::NextActor(turn), kSeat0);

        const HandModel window = WindowOfTwoModel();
        ASSERT_EQ(window.PendingClaimSeats(), (Vector<Seat>{kSeat1, kSeat3}));
        EXPECT_EQ(ComputerTable::NextActor(window), kSeat1);

        EXPECT_EQ(ComputerTable::NextActor(HandModel{}), kNoSeat) << "a model never begun is a finished hand";
    }

    TEST(ComputerPlayerTest, NextActorMovesOnWhenTheFirstSeatOfAWindowHasDecided) {
        HandModel window = WindowOfTwoModel();
        ASSERT_TRUE(window.Pass(kSeat1).has_value());
        EXPECT_EQ(ComputerTable::NextActor(window), kSeat3);
    }

    TEST(ComputerPlayerTest, StepOnAFinishedHandIsWrongPhaseAndChangesNothing) {
        HandModel finished;
        ComputerTable table(kSeed);

        const StepResult step = table.Step(finished);

        ASSERT_FALSE(step.has_value());
        EXPECT_EQ(step.error(), HandError::WrongPhase);
        EXPECT_EQ(finished.GetPhase(), Phase::Finished);
    }

    TEST(ComputerPlayerTest, StepAppliesTheActionItReturns) {
        HandModel model = WinningWallModel();
        HandModel replay = model;
        ComputerTable table(kSeed);

        const StepResult step = table.Step(model);

        ASSERT_TRUE(step.has_value());
        ASSERT_TRUE(replay.Apply(kSeat0, *step).has_value());
        EXPECT_EQ(Snapshot(model), Snapshot(replay));
    }

    TEST(ComputerPlayerTest, TheSameTableSeedGivesTheSameActionsOnTheSameModel) {
        // A claim window decided by the rng at times: play whole hands from the same model with two tables of one seed.
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            HandModel first = match.Hand();
            HandModel second = match.Hand();
            ComputerTable tableA(seed);
            ComputerTable tableB(seed);
            for (int step = 0; first.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed << ": the hand does not end";
                const StepResult a = tableA.Step(first);
                const StepResult b = tableB.Step(second);
                ASSERT_TRUE(a.has_value());
                ASSERT_TRUE(b.has_value());
                ASSERT_EQ(*a, *b) << "seed " << seed;
            }
            EXPECT_EQ(second.GetPhase(), Phase::Finished);
            EXPECT_EQ(Snapshot(first), Snapshot(second));
        }
    }

    // ----- a hand to a win -----

    TEST(ComputerPlayerTest, FourPlayersPlayAHandToTheWinTheFirstOneDeclaredTwoTurnsEarlier) {
        HandModel model = WinningWallModel();
        ComputerTable table(kSeed);
        Vector<HandAction> eastActions;

        for (int steps = 0; model.GetPhase() != Phase::Finished; ++steps) {
            ASSERT_LT(steps, 100);
            const Seat actor = ComputerTable::NextActor(model);
            const StepResult step = table.Step(model);
            ASSERT_TRUE(step.has_value()) << Name(step.error());
            if (actor == kSeat0) {
                eastActions.push_back(*step);
            }
        }

        ASSERT_TRUE(model.Result().has_value());
        const HandResult& result = *model.Result();
        EXPECT_EQ(result.kind, ResultKind::Win);
        EXPECT_EQ(result.winner, kSeat0);
        EXPECT_EQ(result.source, WinSource::SelfDraw);
        EXPECT_EQ(result.winningTile, T("Rd"));
        ASSERT_EQ(eastActions.size(), 2u) << "East discards once (with the declaration) and wins";
        EXPECT_EQ(eastActions[0], HandAction::MakeDiscard(T("9p"), true));
        EXPECT_EQ(eastActions[1], HandAction::MakeDeclareWin());
    }

    TEST(ComputerPlayerTest, PlayHandPlaysAHandToTheEndAndIsANoOpOnAFinishedHand) {
        ComputerTable table(kSeed);
        HandModel model = WinningWallModel();
        ASSERT_TRUE(table.PlayHand(model).has_value());
        EXPECT_EQ(model.GetPhase(), Phase::Finished);

        const HandStatus again = table.PlayHand(model);
        EXPECT_TRUE(again.has_value()) << "a finished hand is already played";
    }

    // ----- Begin: a search is handed over, the rest comes back ready -----

    TEST(ComputerPlayerTest, BeginHandsASearchOverAndTheRunFinishesToWhatChooseGivesWithTheSameRngAtEveryStep) {
        const LevelProfile profile = SearchProfile();
        int searched = 0;
        int ready = 0;
        for (uint32_t seed = 1; seed <= kHandSeeds; ++seed) {
            HandModel model = PlayedHandModel(seed);
            Array<ComputerPlayer, kSeatCount> begun = {ComputerPlayer(SeatSeed(seed, 0), profile), ComputerPlayer(SeatSeed(seed, 1), profile), ComputerPlayer(SeatSeed(seed, 2), profile),
                                                       ComputerPlayer(SeatSeed(seed, 3), profile)};
            Array<ComputerPlayer, kSeatCount> chosen = begun;
            for (int step = 0; model.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                const Seat actor = ComputerTable::NextActor(model);
                const TableView view = MakeTableView(model, actor);
                PlayerDecision decision = begun[actor].Begin(view);
                const HandAction expected = chosen[actor].Choose(view);
                ASSERT_NE(decision.action.has_value(), decision.run.has_value()) << "exactly one of the two is set";
                HandAction answer = HandAction::MakePass();
                if (decision.run) {
                    ++searched;
                    while (!decision.run->Done()) {
                        decision.run->Step();
                    }
                    answer = decision.run->Result();
                } else {
                    ++ready;
                    answer = *decision.action;
                }
                // A rng that stood elsewhere after the draw would show in the tie-breaks of the later decisions of this seat, which are
                // compared in the same way on the next steps.
                ASSERT_EQ(answer, expected) << "seed " << seed << " step " << step;
                ASSERT_TRUE(model.Apply(actor, answer).has_value());
            }
        }
        EXPECT_GT(searched, 0) << "the profile searches some decision of these hands";
        EXPECT_GT(ready, 0);
    }

    TEST(ComputerPlayerTest, BeginAnswersReadyWithNoSearchProfileAndForTheDecisionsASearchLeavesAlone) {
        const UnsearchedViews views = ScanForUnsearchedViews();
        const LevelProfile profile = SearchProfile();
        const Vector<Pair<const char*, const Optional<TableView>*>> cases = {{"a win", &views.win}, {"a mahjong claim", &views.mahjong}, {"a waiting hand that passes", &views.waitingPass}};
        for (const auto& [name, view] : cases) {
            ASSERT_TRUE(view->has_value()) << name << " was not found";
            ComputerPlayer begun(kSeed, profile);
            ComputerPlayer chosen(kSeed, profile);
            const PlayerDecision decision = begun.Begin(**view);
            ASSERT_TRUE(decision.action.has_value()) << name;
            EXPECT_FALSE(decision.run.has_value()) << name;
            EXPECT_EQ(*decision.action, chosen.Choose(**view)) << name;
            // Nothing was drawn by the one and the other: the next decision of both is the same.
            const TableView next = MakeTableView(WinningWallModel(), kSeat0);
            EXPECT_EQ(begun.Choose(next), chosen.Choose(next)) << name;
        }

        // A single candidate is not searched either.
        const TableView turn = MakeTableView(WinningWallModel(), kSeat0);
        ComputerPlayer one(kSeed, SearchProfile(kSearchWorlds, 1));
        ComputerPlayer oneChosen(kSeed, SearchProfile(kSearchWorlds, 1));
        const PlayerDecision single = one.Begin(turn);
        ASSERT_TRUE(single.action.has_value());
        EXPECT_FALSE(single.run.has_value());
        EXPECT_EQ(*single.action, oneChosen.Choose(turn));

        // And a profile with no search gives a ready action on every step of a hand.
        HandModel model = PlayedHandModel(kSeed);
        ComputerPlayer normalBegun(kSeed);
        ComputerPlayer normalChosen(kSeed);
        for (int step = 0; model.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
            const Seat actor = ComputerTable::NextActor(model);
            const TableView view = MakeTableView(model, actor);
            const PlayerDecision decision = normalBegun.Begin(view);
            ASSERT_TRUE(decision.action.has_value());
            EXPECT_FALSE(decision.run.has_value());
            ASSERT_EQ(*decision.action, normalChosen.Choose(view)) << "step " << step;
            ASSERT_TRUE(model.Apply(actor, *decision.action).has_value());
        }
    }

    TEST(ComputerPlayerTest, TheTwoHalvesOfAStepPlayAHandAsDecideDoes) {
        const LevelProfile profile = SearchProfile();
        for (uint32_t seed = 1; seed <= kHandSeeds; ++seed) {
            HandModel byHalves = PlayedHandModel(seed);
            HandModel byDecide = PlayedHandModel(seed);
            ComputerTable table(seed, profile);
            int searched = 0;
            for (int step = 0; byHalves.GetPhase() != Phase::Finished && step < kHandStepLimit; ++step) {
                std::expected<ComputerTable::BegunStep, HandError> begun = table.BeginStep(byHalves);
                ASSERT_TRUE(begun.has_value());
                const HandModel before = byHalves;
                HandAction action = HandAction::MakePass();
                if (begun->decision.run) {
                    ++searched;
                    while (!begun->decision.run->Done()) {
                        begun->decision.run->Step();
                    }
                    action = begun->decision.run->Result();
                } else {
                    action = *begun->decision.action;
                }
                EXPECT_EQ(Snapshot(before), Snapshot(byHalves)) << "BeginStep changes no model";
                const StepResult applied = ComputerTable::FinishStep(byHalves, begun->actor, action);
                ASSERT_TRUE(applied.has_value());
                EXPECT_EQ(*applied, action);
            }
            EXPECT_GT(searched, 0);
            PlayByDecide(byDecide, seed, profile);
            EXPECT_EQ(Snapshot(byHalves), Snapshot(byDecide)) << "seed " << seed;
        }
    }

    TEST(ComputerPlayerTest, StepWithASearchProfileEqualsAHandPlayedByDecide) {
        const LevelProfile profile = SearchProfile();
        for (uint32_t seed = 1; seed <= kHandSeeds; ++seed) {
            HandModel byStep = PlayedHandModel(seed);
            HandModel byDecide = PlayedHandModel(seed);
            ComputerTable table(seed, profile);
            ASSERT_TRUE(table.PlayHand(byStep).has_value());
            PlayByDecide(byDecide, seed, profile);
            EXPECT_EQ(Snapshot(byStep), Snapshot(byDecide)) << "seed " << seed;
        }
    }

    TEST(ComputerPlayerTest, TheHalvesRefuseLikeStep) {
        ComputerTable table(kSeed);
        HandModel finished;
        const std::expected<ComputerTable::BegunStep, HandError> none = table.BeginStep(finished);
        ASSERT_FALSE(none.has_value());
        EXPECT_EQ(none.error(), HandError::WrongPhase);

        HandModel model = WinningWallModel();
        const Seat actor = ComputerTable::NextActor(model);
        const StepResult refused = ComputerTable::FinishStep(model, actor, HandAction::MakePass());
        ASSERT_FALSE(refused.has_value()) << "a pass on the own turn is not listed";
        EXPECT_EQ(Optional<HandError>(refused.error()), Error(model.Apply(actor, HandAction::MakePass())));
    }

    namespace {

        LevelProfile LevelSevenWithMemory() {
            LevelProfile profile = kLevel7Profile;
            profile.planMemory = true;
            return profile;
        }

        /// The profile of a seat that remembered the dealt hand as of the plan: the plan whatever the hand.
        LevelProfile LevelSevenWithThePlanAlways() {
            LevelProfile profile = kLevel7Profile;
            profile.planByHand = false;
            return profile;
        }

        /// The view of each seat's decision in the hand of `seed`, in play order, by Normal players.
        Vector<TableView> DecisionViewsOf(uint32_t seed) {
            Vector<TableView> views;
            Match match;
            EXPECT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            ComputerTable table(seed);
            HandModel& hand = match.Hand();
            while (hand.GetPhase() != Phase::Finished) {
                const Seat actor = ComputerTable::NextActor(hand);
                views.push_back(MakeTableView(hand, actor));
                if (!table.Step(hand)) {
                    ADD_FAILURE() << "a refused step";
                    break;
                }
            }
            return views;
        }

        constexpr uint32_t kFirstScanSeed = 1;
        constexpr uint32_t kViewScanSeeds = 200;

        /// A view after the seat's first discard on which the plan whatever the hand decides otherwise than level 7 (the stateless rule is
        /// off there, the seat is no longer on the dealt hand), from a fresh player with the seed `kSeed`.
        Optional<TableView> LaterViewWherePlanMatters() {
            for (uint32_t seed = kFirstScanSeed; seed < kFirstScanSeed + kViewScanSeeds; ++seed) {
                for (const TableView& view : DecisionViewsOf(seed)) {
                    if (view.own.discardCount == 0 || !view.own.melds.empty() || HandSuitsThePlan(view)) {
                        continue;
                    }
                    if (ComputerPlayer(kSeed, LevelSevenWithThePlanAlways()).Choose(view) != ComputerPlayer(kSeed, kLevel7Profile).Choose(view)) {
                        return view;
                    }
                }
            }
            return std::nullopt;
        }

        TableView EastFirstTurn(const char* hand, const char* drawn) {
            return MakeTableView(MakeModel(SpecOf(hand, drawn)), kSeat0);
        }

        constexpr const char* kFourHonours = "1p 2p 3p 5s 6s 7s 3m 4m 5m Sw Nw Rd Gd";
        constexpr const char* kScatteredHand = "1p 2p 3p 5p 6p 2s 3s 4s 6m 7m Sw 9s 1m";

    }  // namespace

    TEST(ComputerPlayerTest, TheMemoryChangesAFirstViewOnlyOfADealtClassTheStatelessRuleDoesNotPlay) {
        int moved = 0;
        for (uint32_t seed = kFirstScanSeed; seed < kFirstScanSeed + kViewScanSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            const TableView view = MakeTableView(match.Hand(), match.Hand().CurrentSeat());
            const HandAction off = ComputerPlayer(seed, kLevel7Profile).Choose(view);
            const HandAction on = ComputerPlayer(seed, LevelSevenWithMemory()).Choose(view);
            if (off == on) {
                continue;
            }
            ++moved;
            EXPECT_TRUE(DealtHandSuitsThePlan(view) && !HandSuitsThePlan(view)) << "seed " << seed;
        }
        EXPECT_GT(moved, 0) << "the memory changed no first turn in the scan";
    }

    TEST(ComputerPlayerTest, AHandsLaterDecisionsKeepTheFirstAnswerWhateverTheTilesBecome) {
        const Optional<TableView> later = LaterViewWherePlanMatters();
        ASSERT_TRUE(later.has_value());
        const TableView first = EastFirstTurn(kFourHonours, "9m");
        ASSERT_TRUE(DealtHandSuitsThePlan(first) && !HandSuitsThePlan(first));

        ComputerPlayer remembering(kSeed, LevelSevenWithMemory());
        ComputerPlayer planned(kSeed, LevelSevenWithThePlanAlways());
        ASSERT_EQ(remembering.Choose(first), planned.Choose(first));
        EXPECT_EQ(remembering.PlanMemoryState(), HandPlanMemory::State::RememberedYes);
        EXPECT_EQ(remembering.Choose(*later), planned.Choose(*later));
        EXPECT_EQ(remembering.PlanMemoryState(), HandPlanMemory::State::RememberedYes);
    }

    TEST(ComputerPlayerTest, ARememberedNoPlaysTheStatelessRuleOnALaterViewThatSuitsThePlan) {
        const TableView first = EastFirstTurn(kScatteredHand, "9m");
        ASSERT_FALSE(DealtHandSuitsThePlan(first));
        ComputerPlayer remembering(kSeed, LevelSevenWithMemory());
        ComputerPlayer stateless(kSeed, kLevel7Profile);
        ASSERT_EQ(remembering.Choose(first), stateless.Choose(first));
        EXPECT_EQ(remembering.PlanMemoryState(), HandPlanMemory::State::RememberedNo);

        const TableView suited = EastFirstTurn("1p 2p 3p 5s 6s 7s 3m 4m Ew Ew Sw Rd Gd", "9p");
        ASSERT_TRUE(HandSuitsThePlan(suited));
        EXPECT_EQ(remembering.Choose(suited), stateless.Choose(suited)) << "the stateless rule stays in force beside the memory";
    }

    TEST(ComputerPlayerTest, StartHandReadsTheNextFirstViewAgain) {
        ComputerPlayer player(kSeed, LevelSevenWithMemory());
        (void)player.Choose(EastFirstTurn(kFourHonours, "9m"));
        ASSERT_EQ(player.PlanMemoryState(), HandPlanMemory::State::RememberedYes);
        player.StartHand();
        EXPECT_EQ(player.PlanMemoryState(), HandPlanMemory::State::Unread);
        (void)player.Choose(EastFirstTurn(kScatteredHand, "9m"));
        EXPECT_EQ(player.PlanMemoryState(), HandPlanMemory::State::RememberedNo);
    }

    TEST(ComputerPlayerTest, APlayerFirstAskedAfterADiscardPlaysTheStatelessRuleWhateverItsOwnHandIs) {
        for (uint32_t seed = kFirstScanSeed; seed < kFirstScanSeed + 20; ++seed) {
            ComputerPlayer remembering(seed, LevelSevenWithMemory());
            ComputerPlayer stateless(seed, kLevel7Profile);
            const Vector<TableView> views = DecisionViewsOf(seed);
            size_t first = 0;
            while (first < views.size() && views[first].own.discardCount == 0 && views[first].own.melds.empty()) {
                ++first;
            }
            for (size_t index = first; index < views.size(); ++index) {
                ASSERT_EQ(remembering.Choose(views[index]), stateless.Choose(views[index])) << "seed " << seed << " decision " << index;
            }
            if (first < views.size()) {
                EXPECT_EQ(remembering.PlanMemoryState(), HandPlanMemory::State::Late) << "seed " << seed;
            }
        }
    }

    TEST(ComputerPlayerTest, ATableMadeAgainMidHandPlaysTheStatelessRuleToTheEndOfTheHand) {
        for (uint32_t seed = kFirstScanSeed; seed < kFirstScanSeed + 10; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            HandModel& hand = match.Hand();
            ComputerTable first(seed, kNormalProfile);
            const auto everySeatHasDiscarded = [&] {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (hand.GetHand(seat).discardCount == 0) {
                        return false;
                    }
                }
                return true;
            };
            while (hand.GetPhase() != Phase::Finished && !everySeatHasDiscarded()) {
                ASSERT_TRUE(first.Step(hand).has_value());
            }
            if (hand.GetPhase() == Phase::Finished) {
                continue;
            }
            HandModel onHand = hand;
            HandModel offHand = hand;
            ComputerTable remembering(seed + 1, LevelSevenWithMemory());
            ComputerTable stateless(seed + 1, kLevel7Profile);
            ASSERT_TRUE(remembering.PlayHand(onHand).has_value());
            ASSERT_TRUE(stateless.PlayHand(offHand).has_value());
            EXPECT_EQ(Snapshot(onHand), Snapshot(offHand)) << "seed " << seed;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_NE(remembering.PlanMemoryOf(seat), HandPlanMemory::State::RememberedYes) << "seed " << seed << " seat " << seat;
                EXPECT_NE(remembering.PlanMemoryOf(seat), HandPlanMemory::State::RememberedNo) << "seed " << seed << " seat " << seat;
            }
        }
    }

    TEST(ComputerPlayerTest, TheTableStartsAHandForEverySeatAndPlayMatchDoesAfterEachHand) {
        constexpr uint32_t kMatchSeed = 5;
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, kMatchSeed).has_value());
        ComputerTable table(kMatchSeed, LevelSevenWithMemory());
        ASSERT_TRUE(table.PlayHand(match.Hand()).has_value());
        int read = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            read += table.PlanMemoryOf(seat) == HandPlanMemory::State::Unread ? 0 : 1;
        }
        EXPECT_GT(read, 0);
        table.StartHand();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(table.PlanMemoryOf(seat), HandPlanMemory::State::Unread);
        }
        EXPECT_EQ(table.PlanMemoryOf(kNoSeat), HandPlanMemory::State::Unread);
    }

    TEST(ComputerPlayerTest, TheTableTellsEachSeatsAnswerOfItsPlanAndStartHandForgetsIt) {
        // The plan only on a hand that suits it, so a seat may never have an active view; a gap of 1 refuses most of the others.
        LevelProfile profile = kNormalProfile;
        profile.handPlan = kHandPlanOneSuit;
        profile.planByHand = true;
        profile.planDecideGap = 1;
        constexpr uint32_t kFirstTableSeed = 1;
        constexpr uint32_t kTableSeeds = 12;
        Array<int, 4> seen{};
        for (uint32_t seed = kFirstTableSeed; seed < kFirstTableSeed + kTableSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(MahjongSettings{}, seed).has_value());
            ComputerTable table(seed, profile);
            ASSERT_TRUE(table.PlayHand(match.Hand()).has_value());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                ++seen[static_cast<size_t>(table.PlanDecisionOf(seat))];
            }
            table.StartHand();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(table.PlanDecisionOf(seat), PlanDecision::State::Unread);
            }
            EXPECT_EQ(table.PlanDecisionOf(kNoSeat), PlanDecision::State::Unread);
        }
        EXPECT_GT(seen[static_cast<size_t>(PlanDecision::State::Unread)], 0);
        EXPECT_GT(seen[static_cast<size_t>(PlanDecision::State::Plays)], 0);
        EXPECT_GT(seen[static_cast<size_t>(PlanDecision::State::Refused)], 0);
        EXPECT_EQ(seen[static_cast<size_t>(PlanDecision::State::Late)], 0) << "every seat of a table is asked from the start of the hand";
    }

    TEST(ComputerPlayerTest, PlayMatchForgetsTheDealAtEachHandAndOneSeedIsOneMatchTwice) {
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        constexpr uint32_t kMatchSeed = 5;
        const auto played = [&](bool startHands) {
            Match match;
            EXPECT_TRUE(match.Start(settings, kMatchSeed).has_value());
            ComputerTable table(kMatchSeed, LevelSevenWithMemory());
            if (startHands) {
                EXPECT_TRUE(table.PlayMatch(match).has_value());
            } else {
                while (match.GetPhase() == MatchPhase::InHand) {
                    EXPECT_TRUE(table.PlayHand(match.Hand()).has_value());
                    EXPECT_TRUE(match.EndHand().has_value());
                }
            }
            return match.Scores();
        };
        const SeatScores forgetting = played(true);
        EXPECT_EQ(forgetting, played(true)) << "one seed is one match";
        EXPECT_NE(forgetting, played(false)) << "with the memory kept across hands the match goes otherwise: the call is what makes the memory per hand";
    }

    TEST(ComputerPlayerTest, PlayMatchPlaysEveryHandOfAMatchAndLeavesItFinished) {
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        Match match;
        ASSERT_TRUE(match.Start(settings, kSeed).has_value());
        ComputerTable table(kSeed);

        ASSERT_TRUE(table.PlayMatch(match).has_value());

        EXPECT_EQ(match.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(match.HandsPlayed(), kShortMatchHands);
        EXPECT_EQ(Sum(match.Scores()), kSeatCount * kExpectedStartingScore);
    }

}  // namespace BECore::Mahjong::Tests
