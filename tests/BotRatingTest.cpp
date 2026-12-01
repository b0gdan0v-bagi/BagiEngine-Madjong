#include <BECore/Values/Programs/ProgramCompiler.h>
#include <BECore/Values/Value.h>
#include <Mahjong/Game/BotFacts.h>
#include <Mahjong/Game/BotRating.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/DiscardDanger.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/HintsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kRngSeeds = 16;
        constexpr uint32_t kFirstHandSeed = 4100;
        constexpr int kComparedHands = 60;

        // Declares by discarding the 6p (waits on 4p and 7p) or the 5p (waits on 6p and Ew, fewer copies).
        constexpr const char* kTwoWaitsHand = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 6p Ew";
        // With the 5s drawn it is one step from waiting: Ww and Gd are equal in shanten and acceptance, Ww has the lower keep value.
        constexpr const char* kTwoHonoursHand = "1p 2p 3p 4p 5p 6p 7p 8p 9p 1m 2m Gd Ww";

        BotOrder Order(std::initializer_list<const char*> keys) {
            BotOrder order;
            for (const char* key : keys) {
                const auto value = CompileValue<int32_t>(key, GetBotFactsDecl().declaration);
                EXPECT_TRUE(value.has_value()) << (value.has_value() ? "" : FormatProgramError(key, value.error()).c_str());
                if (value.has_value()) {
                    order.push_back(*value);
                }
            }
            return order;
        }

        /// The orders of Normal, the wait order as the C++ ranks steps 2 and 4.
        BotRating NormalRating() {
            BotRating rating;
            rating.discard = Order({"-candidate.shanten", "accept.acceptance", "-candidate.danger", "-candidate.keep"});
            rating.wait = Order({"wait.copies", "-candidate.danger", "-candidate.keep"});
            return rating;
        }

        LevelProfile WithRating(const BotRating& rating, LevelProfile profile = kNormalProfile) {
            profile.rating = &rating;
            return profile;
        }

        HandModel TwoWaitsModel() {
            return MakeModel(SpecOf(kTwoWaitsHand, "Ew"));
        }

        HandModel TwoHonoursModel() {
            return MakeModel(SpecOf(kTwoHonoursHand, "5s"));
        }

        HandAction Decide(const HandModel& model, const LevelProfile& profile, uint32_t rngSeed = 1) {
            MahjongRng rng(rngSeed);
            return ChooseTurnAction(MakeTableView(model, model.CurrentSeat()), rng, profile);
        }

        /// How often the compared turns reached each case.
        struct Reached {
            int discards = 0;
            int declarations = 0;
            int keptUndeclared = 0;
            int keptDeclared = 0;
            int ties = 0;
            int againstDeclared = 0;
            int dangerChanged = 0;
        };

        /// Plays seeded hands by Normal and compares, at every turn of them, `data` with `cpp`: the same action, the same step and the
        /// rng left at the same position.
        Reached ExpectSameTurns(const MahjongSettings& settings, const LevelProfile& cpp, const LevelProfile& data) {
            Reached reached;
            for (uint32_t seed = kFirstHandSeed; seed < kFirstHandSeed + kComparedHands; ++seed) {
                MahjongRng wallRng(seed);
                const Seat east = static_cast<Seat>(seed % kSeatCount);
                HandModel model;
                EXPECT_TRUE(model.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
                ComputerTable table(seed);
                MahjongRng cppRng(seed);
                MahjongRng dataRng(seed);
                while (model.GetPhase() != Phase::Finished) {
                    if (model.GetPhase() == Phase::Discard) {
                        const TableView view = MakeTableView(model, model.CurrentSeat());
                        const String before = RngState(cppRng);
                        MahjongRng plainRng = cppRng;
                        const TurnDecision expected = DecideTurn(view, cppRng, cpp);
                        const TurnDecision actual = DecideTurn(view, dataRng, data);
                        EXPECT_EQ(actual.action, expected.action) << "hand " << seed << ", live " << view.liveCount;
                        EXPECT_EQ(actual.step, expected.step) << "hand " << seed << ", live " << view.liveCount;
                        EXPECT_EQ(RngState(dataRng), RngState(cppRng)) << "hand " << seed << ", live " << view.liveCount;
                        if (::testing::Test::HasFailure()) {
                            return reached;
                        }
                        reached.discards += expected.step == TurnStep::Discard ? 1 : 0;
                        reached.declarations += expected.step == TurnStep::Declare ? 1 : 0;
                        reached.keptUndeclared += expected.step == TurnStep::KeepWaiting && !view.own.callingDeclared ? 1 : 0;
                        reached.keptDeclared += expected.step == TurnStep::KeepWaiting && view.own.callingDeclared ? 1 : 0;
                        reached.ties += RngState(cppRng) != before ? 1 : 0;
                        if (HasDeclaredOpponent(view)) {
                            ++reached.againstDeclared;
                            LevelProfile blind = cpp;
                            blind.readDanger = false;
                            reached.dangerChanged += DecideTurn(view, plainRng, blind).action != expected.action ? 1 : 0;
                        }
                    }
                    if (!table.Step(model).has_value()) {
                        ADD_FAILURE() << "hand " << seed << ": the table's action was refused";
                        return reached;
                    }
                }
            }
            return reached;
        }

    }  // namespace

    // ----- Normal written as data is Normal -----

    TEST(BotRatingTest, NormalsOrdersAsDataChooseAndDrawAsNormal) {
        const BotRating rating = NormalRating();

        const Reached reached = ExpectSameTurns(MahjongSettings{}, kNormalProfile, WithRating(rating));

        EXPECT_GT(reached.discards, 0);
        EXPECT_GT(reached.declarations, 0);
        EXPECT_GT(reached.keptDeclared, 0);
        EXPECT_GT(reached.ties, 0);
        EXPECT_GT(reached.againstDeclared, 0) << "no turn where a danger read with the knob off would show";
    }

    TEST(BotRatingTest, NormalsOrdersAsDataReadTheDangerAsNormalDoes) {
        const BotRating rating = NormalRating();
        LevelProfile reading = kNormalProfile;
        reading.readDanger = true;

        const Reached reached = ExpectSameTurns(MahjongSettings{}, reading, WithRating(rating, reading));

        EXPECT_GT(reached.dangerChanged, 0);
    }

    TEST(BotRatingTest, NormalsOrdersAsDataKeepAWaitUndeclaredAsNormalDoes) {
        const BotRating rating = NormalRating();
        MahjongSettings settings;
        settings.rules.play.callingRequired = false;

        const Reached reached = ExpectSameTurns(settings, kNormalProfile, WithRating(rating));

        EXPECT_GT(reached.keptUndeclared, 0);
        EXPECT_GT(reached.discards, 0);
    }

    TEST(BotRatingTest, CandidatesEqualInEveryKeyGoToTheRngInNormalsOrder) {
        const BotRating rating = NormalRating();
        // The two dragons tie as a declaring discard (step 2), the three as a discard of step 5.
        const HandModel waits = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s Rd", "Gd"));
        const HandModel discards = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1m 2m Gd Rd", "Wd"));
        for (const HandModel* model : {&waits, &discards}) {
            const TableView view = MakeTableView(*model, kSeat0);
            Set<uint8_t> picked;
            for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
                MahjongRng cpp(seed);
                MahjongRng data(seed);
                const HandAction expected = ChooseTurnAction(view, cpp);
                EXPECT_EQ(ChooseTurnAction(view, data, WithRating(rating)), expected) << "rng seed " << seed;
                EXPECT_EQ(RngState(data), RngState(cpp)) << "rng seed " << seed;
                EXPECT_FALSE(IsUntouched(data, seed));
                picked.insert(expected.tile.Id());
            }
            EXPECT_GT(picked.size(), 1u);
        }
    }

    // ----- what the keys decide -----

    TEST(BotRatingTest, AChangedKeyOfTheWaitOrderChangesTheDeclaringDiscard) {
        BotRating rating = NormalRating();
        rating.wait = Order({"-wait.copies"});

        EXPECT_EQ(Decide(TwoWaitsModel(), kNormalProfile), HandAction::MakeDiscard(T("6p"), true));
        EXPECT_EQ(Decide(TwoWaitsModel(), WithRating(rating)), HandAction::MakeDiscard(T("5p"), true));
    }

    TEST(BotRatingTest, AChangedKeyOfTheDiscardOrderChangesTheDiscard) {
        BotRating rating = NormalRating();
        rating.discard = Order({"-candidate.shanten", "accept.acceptance", "candidate.keep"});

        EXPECT_EQ(Decide(TwoHonoursModel(), kNormalProfile), HandAction::MakeDiscard(T("Ww")));
        EXPECT_EQ(Decide(TwoHonoursModel(), WithRating(rating)), HandAction::MakeDiscard(T("Gd")));
    }

    TEST(BotRatingTest, AnOrderWithNoKeyIsTheCppOne) {
        const BotRating none;
        ExpectSameTurns(MahjongSettings{}, kNormalProfile, WithRating(none));

        BotRating discardOnly;
        discardOnly.discard = Order({"candidate.rank"});
        EXPECT_EQ(Decide(TwoWaitsModel(), WithRating(discardOnly)), HandAction::MakeDiscard(T("6p"), true));
        BotRating waitOnly;
        waitOnly.wait = Order({"-wait.copies"});
        EXPECT_EQ(Decide(TwoHonoursModel(), WithRating(waitOnly)), HandAction::MakeDiscard(T("Ww")));
    }

    TEST(BotRatingTest, AKnobThatReplacesStepFiveTakesPrecedenceOverTheDiscardOrder) {
        BotRating rating;
        rating.discard = Order({"candidate.keep"});
        LevelProfile weighted = kNormalProfile;
        weighted.weighted = true;
        LevelProfile inattentive = kNormalProfile;
        inattentive.skipAcceptancePercent = kPercentBase;

        EXPECT_EQ(Decide(TwoHonoursModel(), WithRating(rating, weighted)), HandAction::MakeDiscard(T("Ww")));
        EXPECT_EQ(Decide(TwoHonoursModel(), WithRating(rating, inattentive)), HandAction::MakeDiscard(T("Ww")));
    }

    TEST(BotRatingTest, AKeyReadsTheRulesOfTheView) {
        BotRating rating;
        rating.discard = Order({"select(candidate.suit == Dots, select(rules.play.chowAllowed, candidate.rank, -candidate.rank), -100)"});
        TableView view = MakeTableView(TwoHonoursModel(), kSeat0);
        MahjongRng rng(1);

        EXPECT_EQ(ChooseTurnAction(view, rng, WithRating(rating)), HandAction::MakeDiscard(T("9p")));
        view.rules.play.chowAllowed = false;
        EXPECT_EQ(ChooseTurnAction(view, rng, WithRating(rating)), HandAction::MakeDiscard(T("1p")));
    }

    TEST(BotRatingTest, AKeyOfTheDiscardOrderReadsTheAcceptanceAndTheWait) {
        const TableView view = MakeTableView(TwoWaitsModel(), kSeat0);
        // The declaration is always skipped, so step 5 ranks a hand that has waiting discards.
        LevelProfile profile = kNormalProfile;
        profile.skipDeclarationPercent = kPercentBase;

        BotRating smallestWait;
        smallestWait.discard = Order({"select(wait.copies > 0, -wait.copies, -1000)"});
        MahjongRng rng(1);
        EXPECT_EQ(ChooseTurnAction(view, rng, WithRating(smallestWait, profile)), HandAction::MakeDiscard(T("5p")));

        BotRating mostAcceptance;
        mostAcceptance.discard = Order({"accept.acceptance"});
        int highest = 0;
        for (const DiscardOption& option : RateDiscards(CountTiles(view.own.concealed), 0, view)) {
            highest = eastl::max(highest, option.acceptance);
        }
        const HandAction chosen = ChooseTurnAction(view, rng, WithRating(mostAcceptance, profile));
        EXPECT_EQ(MakeBotAcceptanceFacts(view, chosen.tile).acceptance, highest);
    }

    // ----- the facts -----

    TEST(BotRatingTest, TheFactsOfADiscardAreWhatTheCppPiecesGive) {
        const TableView view = MakeTableView(TwoWaitsModel(), kSeat0);
        const Vector<WaitingDiscard> waiting = WaitingDiscards(view, true);
        ASSERT_EQ(waiting.size(), 2u);

        for (const DiscardOption& option : RateDiscards(CountTiles(view.own.concealed), 0, view)) {
            const BotCandidateFacts facts = MakeBotCandidateFacts(view, option.tile, option.shanten, option.danger);
            EXPECT_EQ(facts.suit, option.tile.Suit());
            EXPECT_EQ(facts.rank, option.tile.Rank());
            EXPECT_EQ(facts.honour, option.tile.IsHonour());
            EXPECT_EQ(facts.terminal, option.tile.IsTerminal());
            EXPECT_EQ(facts.held, view.own.CountConcealed(option.tile));
            EXPECT_EQ(facts.unseen, UnseenCopies(view, option.tile));
            EXPECT_EQ(facts.keep, option.keep);
            EXPECT_EQ(MakeBotAcceptanceFacts(view, option.tile).acceptance, option.acceptance);
            int copies = 0;
            for (const WaitingDiscard& discard : waiting) {
                copies = discard.tile == option.tile ? discard.copies : copies;
            }
            EXPECT_EQ(MakeBotWaitFacts(view, option.tile).copies, copies) << ToStd(ToString(option.tile));
        }
    }

    TEST(BotRatingTest, TheFactsOfTheTableCountTheSeatAndItsOpponents) {
        const HandModel model = UpgradeModel({kSeat2, kSeat3});

        const TableView owner = MakeTableView(model, kSeat1);
        const BotTableFacts own = MakeBotTableFacts(owner);
        EXPECT_EQ(own.seatWind, Wind::South);
        EXPECT_EQ(own.roundWind, Wind::East);
        EXPECT_EQ(own.liveCount, owner.liveCount);
        EXPECT_EQ(own.discards, model.GetHand(kSeat1).discardCount);
        EXPECT_EQ(own.melds, 1);
        EXPECT_FALSE(own.callingDeclared);
        EXPECT_EQ(own.declaredOpponents, 2);
        EXPECT_EQ(own.opponentMelds, 0);

        const BotTableFacts other = MakeBotTableFacts(MakeTableView(model, kSeat2));
        EXPECT_TRUE(other.callingDeclared);
        EXPECT_EQ(other.melds, 0);
        EXPECT_EQ(other.declaredOpponents, 1);
        EXPECT_EQ(other.opponentMelds, 1);

        // Seat 1 holds a Wd that others have thrown copies of.
        int thrown = 0;
        for (const HandMove& move : model.Moves()) {
            thrown += move.kind == MoveKind::Discard && move.tile == T("Wd") ? 1 : 0;
        }
        ASSERT_GT(thrown, 0);
        EXPECT_EQ(MakeBotCandidateFacts(owner, T("Wd"), 0, 0).discarded, thrown);
    }

    TEST(BotRatingTest, ModelsThatDifferOnlyInHiddenTilesGiveOneChoice) {
        BotRating rating;
        rating.discard = Order({"-candidate.shanten", "accept.acceptance + wait.copies", "candidate.unseen - candidate.discarded", "select(table.liveCount > 0, candidate.rank, 0)"});
        rating.wait = rating.discard;
        const HandModel first = SwappedOthersModel(false);
        const HandModel second = SwappedOthersModel(true);

        for (const int skipDeclaration : {0, kPercentBase}) {
            LevelProfile profile = WithRating(rating);
            profile.skipDeclarationPercent = skipDeclaration;
            for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
                EXPECT_EQ(Decide(first, profile, seed), Decide(second, profile, seed)) << "rng seed " << seed;
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
