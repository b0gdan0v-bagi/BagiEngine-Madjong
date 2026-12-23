#include <Common/Require.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerExplain.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandAim.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/DangerMarks.h>
#include <Mahjong/Table/HintCard.h>
#include <Mahjong/Table/Hints.h>
#include <Mahjong/Table/MoveText.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The hints and the coach under the preset `riichi`: the advice, the numbers it names and the words of its card.
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        constexpr Array<const char*, 2> kLanguages = {"en", "ru"};

        const UIStrings& WordsOf(StringView language) {
            return language == "ru" ? ShippedWords("ru"_intern) : ShippedWords("en"_intern);
        }

        /// No text is a key the table lacks or keeps a placeholder, no steps are the distance of a hand with no route, and no line speaks
        /// of a minimum of fan.
        void ExpectWords(const UIStrings& strings, const HintCard& card, const String& where) {
            const String noRoute = Format("{}", kNoRouteDistance);
            Vector<String> texts{card.title, card.now};
            for (const CardRow& row : card.rows) {
                texts.insert(texts.end(), {row.who, row.move, row.steps, row.useful});
                EXPECT_NE(row.steps, noRoute) << where.c_str();
            }
            texts.insert(texts.end(), card.footer.begin(), card.footer.end());
            for (const StringView other : {StringView("ready hand"), StringView("заявк")}) {
                for (const String& text : texts) {
                    EXPECT_EQ(text.find(other.data(), 0, other.size()), String::npos) << where.c_str() << ": " << text.c_str();
                }
            }
            EXPECT_NE(card.now, Tr(strings, "hints.card.now", {{"now", noRoute}})) << where.c_str();
            for (const String& text : texts) {
                for (const StringView bad : {StringView("hints."), StringView("coach."), StringView("{")}) {
                    EXPECT_EQ(text.find(bad.data(), 0, bad.size()), String::npos) << where.c_str() << ": " << text.c_str();
                }
                EXPECT_EQ(text.find(" fan"), String::npos) << where.c_str() << ": " << text.c_str();
                EXPECT_EQ(text.find(" фан"), String::npos) << where.c_str() << ": " << text.c_str();
            }
        }

        /// The shanten and the acceptance of `option` are those the aim of the seat gives the hand without its tile.
        void ExpectAimNumbers(const TableView& view, const TurnOption& option, const String& where) {
            const HandAim aim(view, kNormalProfile);
            TileCounts counts = CountTiles(view.own.concealed);
            --counts[option.tile.Id()];
            EXPECT_EQ(option.shanten, aim.Distance(counts, MeldCountOf(view))) << where.c_str() << " " << ToStd(ToString(option.tile));
            EXPECT_EQ(option.acceptance, AcceptanceOf(view, counts, MeldCountOf(view), aim)) << where.c_str() << " " << ToStd(ToString(option.tile));
        }

        void ExpectTurnNumbers(const TableView& view, const TurnExplanation& turn, const String& where) {
            const HandAim aim(view, kNormalProfile);
            const TileCounts counts = CountTiles(view.own.concealed);
            if (turn.step == TurnStep::Discard || turn.step == TurnStep::Fold) {
                EXPECT_EQ(turn.shantenBefore, aim.Distance(counts, MeldCountOf(view))) << where.c_str();
                ExpectAimNumbers(view, turn.chosen, where);
                for (const TurnOption& option : turn.alternatives) {
                    ExpectAimNumbers(view, option, where);
                }
            } else if (turn.step == TurnStep::Declare || turn.step == TurnStep::KeepWaiting) {
                // A complete shape that is no win (no yaku) is below a waiting hand.
                EXPECT_EQ(turn.shantenBefore, eastl::min(aim.Distance(counts, MeldCountOf(view)), kWaitingShanten)) << where.c_str();
                int copies = 0;
                for (const TileCopies& wait : turn.waits) {
                    copies += wait.unseen;
                }
                EXPECT_EQ(turn.chosen.waitCopies, copies) << where.c_str();
            } else if (turn.step == TurnStep::Kong) {
                const DiscardRating current = RatingBesideKong(view, counts, aim);
                const DiscardRating after = RateKong(view, counts, turn.action, aim);
                EXPECT_EQ(turn.shantenBefore, current.shanten) << where.c_str();
                EXPECT_EQ(turn.kongAcceptanceBefore, current.acceptance) << where.c_str();
                EXPECT_EQ(turn.kongShantenAfter, after.shanten) << where.c_str();
                EXPECT_EQ(turn.kongAcceptanceAfter, after.acceptance) << where.c_str();
            }
        }

        void ExpectClaimNumbers(const TableView& view, const ClaimExplanation& claim, const String& where) {
            const HandAim aim(view, kNormalProfile);
            const int distance = aim.Distance(CountTiles(view.own.concealed), MeldCountOf(view));
            const bool waits = claim.step == ClaimStep::WaitingHand;
            EXPECT_EQ(claim.shantenBefore, waits ? eastl::min(distance, kWaitingShanten) : distance) << where.c_str();
            Vector<RatedClaim> shown = claim.alternatives;
            if (claim.chosen.has_value()) {
                shown.push_back(*claim.chosen);
            }
            for (const RatedClaim& option : shown) {
                const DiscardRating rated = RateClaim(view, option.action, ValueTilesOf(view), aim);
                EXPECT_EQ(option.after.shanten, rated.shanten) << where.c_str();
                EXPECT_EQ(option.after.acceptance, rated.acceptance) << where.c_str();
            }
        }

        /// What one position shows: the advice is `AdviceFor`'s, its numbers are the chooser's, the card has words for it in both
        /// languages and the coach has nothing to say against it. With `everyMove` the coach's note of each other action has words too.
        void ExpectHintsHold(const TableView& view, bool everyMove, const String& where) {
            const Explanation explained = Require(ExplainAdvice(view));
            EXPECT_EQ(Require(AdviceFor(view)), explained.Action()) << where.c_str();
            EXPECT_FALSE(JudgeMove(view, explained.Action()).has_value()) << where.c_str();
            if (explained.turn.has_value()) {
                ExpectTurnNumbers(view, *explained.turn, where);
            } else {
                ExpectClaimNumbers(view, *explained.claim, where);
            }
            for (const char* language : kLanguages) {
                const UIStrings& strings = WordsOf(language);
                ExpectWords(strings, MakeAdviceCard(strings, view, explained, {}), where);
            }
            if (!everyMove) {
                return;
            }
            for (const HandAction& action : view.legal) {
                if (const Optional<CoachNote> note = JudgeMove(view, action)) {
                    for (const char* language : kLanguages) {
                        const UIStrings& strings = WordsOf(language);
                        ExpectWords(strings, MakeNoteCard(strings, *note, {}), where);
                    }
                }
            }
        }

        const HandAction* FirstClaim(const Vector<HandAction>& actions) {
            const auto found = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) { return action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong; });
            return found == actions.end() ? nullptr : &*found;
        }

        /// East's turn under riichi with the tiles `hand`; the caller says what is listed.
        TableView RiichiView(const char* hand) {
            TableView view = MakeView(hand);
            view.rules = RiichiPreset().rules;
            return view;
        }

    }  // namespace

    TEST(RiichiHintsTest, OverWholeHandsTheHintsAndTheCoachFollowTheComputer) {
        constexpr uint32_t kSeeds = 2;
        /// Every this many positions the coach is asked of every legal action.
        constexpr int kNotedStride = 11;
        /// The seat that takes every claim it is offered, as a person may: its hand can end up with no route to a yaku.
        constexpr Seat kEager = kSeat0;
        Set<TurnStep> turns;
        Set<ClaimStep> claims;
        int positions = 0;
        int noRoute = 0;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(RiichiSettings(), seed).has_value());
            ComputerTable table(seed);
            while (match.GetPhase() == MatchPhase::InHand) {
                HandModel& hand = match.Hand();
                for (int step = 0; hand.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                    const Seat actor = ComputerTable::NextActor(hand);
                    const TableView view = MakeTableView(hand, actor);
                    const String where = Format("seed {} position {} seat {}", seed, positions, actor);
                    ASSERT_NO_FATAL_FAILURE(ExpectHintsHold(view, positions % kNotedStride == 0, where));
                    ++positions;
                    const Explanation explained = Require(ExplainAdvice(view));
                    if (explained.turn.has_value()) {
                        turns.insert(explained.turn->step);
                    } else {
                        claims.insert(explained.claim->step);
                    }
                    noRoute += HandAim(view, kNormalProfile).Distance(CountTiles(view.own.concealed), MeldCountOf(view)) >= kNoRouteDistance ? 1 : 0;
                    if (const HandAction* claim = actor == kEager ? FirstClaim(view.legal) : nullptr) {
                        ASSERT_TRUE(hand.Apply(actor, *claim).has_value()) << where.c_str();
                    } else {
                        ASSERT_TRUE(table.Step(hand).has_value()) << where.c_str();
                    }
                }
                ASSERT_TRUE(match.EndHand());
                table.StartHand();
            }
        }
        for (const TurnStep step : {TurnStep::Discard, TurnStep::Declare, TurnStep::Kong, TurnStep::KeepWaiting, TurnStep::Fold, TurnStep::DeclareWin}) {
            EXPECT_TRUE(turns.contains(step)) << ToStd(EnumUtils<TurnStep>::ToString(step));
        }
        for (const ClaimStep step : {ClaimStep::Claim, ClaimStep::NoGain, ClaimStep::WaitingHand, ClaimStep::Fold, ClaimStep::Mahjong}) {
            EXPECT_TRUE(claims.contains(step)) << ToStd(EnumUtils<ClaimStep>::ToString(step));
        }
        EXPECT_GT(noRoute, 0) << "the eager seat reaches a hand with no route";
    }

    TEST(RiichiHintsTest, TheDeclarationIsSaidAsRiichiInEverySentence) {
        const HandAction declaring = HandAction::MakeDiscard(T("5p"), true);
        const HandMove move{.kind = MoveKind::Discard, .seat = 1, .tile = T("5p"), .declaredCalling = true};
        const RuleSet riichi = RiichiPreset().rules;
        ASSERT_EQ(CallingNameOf(riichi), CallingName::Riichi);
        EXPECT_EQ(CallingNameOf(RuleSet{}), CallingName::ReadyHand);

        const UIStrings& en = WordsOf("en");
        EXPECT_EQ(AdviceText(en, Tile{}, declaring, CallingName::Riichi), "Discard 5 Dots and declare riichi.");
        EXPECT_EQ(AdviceText(en, Tile{}, declaring, CallingName::ReadyHand), "Discard 5 Dots and declare the ready hand.");
        EXPECT_EQ(Tr(en, DangerHoverKey(DangerMark::Dangerous, CallingName::Riichi)), "Red bar: a dangerous discard, an opponent is in riichi");
        EXPECT_EQ(MoveText(en, move, Wind::South, riichi), "Seat 2 (South) discarded 5 Dots and declared riichi");

        const UIStrings& ru = WordsOf("ru");
        EXPECT_EQ(AdviceText(ru, Tile{}, declaring, CallingName::Riichi), "Сбросьте Круги 5 и объявите риичи.");
        EXPECT_EQ(Tr(ru, DangerHoverKey(DangerMark::Dangerous, CallingName::Riichi)), "Красная полоса: опасный сброс, у соперника риичи");
        EXPECT_EQ(MoveText(ru, move, Wind::South, riichi), "Место 2 (Юг) сбросило Круги 5 и объявило риичи");
    }

    TEST(RiichiHintsTest, TheCardAndTheNoteSayRiichiAndAYakuWhereTheClassicSaysAReadyHandAndADouble) {
        TableView view = RiichiView("2m 2m 2m 2m 3m 5m 7p 8p 9p 7s 8s 9s 5s 5s");
        TurnExplanation turn;
        turn.step = TurnStep::Declare;
        turn.action = HandAction::MakeDiscard(T("5m"), true);
        turn.chosen = TurnOption{.tile = T("5m")};
        Explanation discard;
        discard.turn = turn;
        turn.declaredOpponents = 1;
        turn.chosen.danger = Danger::Low;
        Explanation against;
        against.turn = turn;
        ClaimExplanation claim;
        claim.step = ClaimStep::Claim;
        claim.action = HandAction::MakeClaim(ClaimKind::Pung);
        claim.chosen = RatedClaim{claim.action, DiscardRating{T("Rd"), 1, 4}, 0, true};
        Explanation pung;
        pung.claim = claim;
        CoachNote note;
        note.advised = turn.action;
        note.taken = HandAction::MakeDiscard(T("5m"));
        note.calling = CallingName::Riichi;

        for (const char* language : kLanguages) {
            SCOPED_TRACE(language);
            const UIStrings& strings = WordsOf(language);
            const HintCard card = MakeAdviceCard(strings, view, discard, {});
            ASSERT_FALSE(card.rows.empty());
            EXPECT_EQ(card.rows.front().move, Tr(strings, "hints.card.declare.riichi"));
            ASSERT_FALSE(card.footer.empty());
            EXPECT_EQ(card.footer.front(), Tr(strings, "hints.why.minimum.han"));
            const HintCard danger = MakeAdviceCard(strings, view, against, {});
            ASSERT_FALSE(danger.footer.empty());
            EXPECT_EQ(danger.footer.front(), Tr(strings, "hints.why.danger.low.riichi"));
            const HintCard value = MakeAdviceCard(strings, view, pung, {});
            ASSERT_FALSE(value.footer.empty());
            EXPECT_EQ(value.footer.front(), Tr(strings, "hints.why.claim.value.han"));
            const HintCard noted = MakeNoteCard(strings, note, {});
            ASSERT_FALSE(noted.footer.empty());
            EXPECT_EQ(noted.footer.front(), Tr(strings, "coach.undeclared.riichi"));
            ExpectWords(strings, card, "declare");
            ExpectWords(strings, danger, "danger");
            ExpectWords(strings, value, "value");
            ExpectWords(strings, noted, "note");
        }
    }

    TEST(RiichiHintsTest, AHandWithNoRouteSaysSoInsteadOfACountOfSteps) {
        // Two chows with terminals in two suits: no value set, not all simples, not one suit.
        TableView view = RiichiView("1p 4p 7s 8s Ew Sw Gd Rd");
        for (const char* first : {"1m", "7p"}) {
            Meld chow;
            chow.kind = MeldKind::Chow;
            chow.first = T(first);
            view.own.melds.push_back(chow);
            for (int part = 0; part < MeldTileCount(chow.kind); ++part) {
                ++view.visible[MeldTileAt(chow, part).Id()];
            }
        }
        ListDiscards(view);

        const Explanation explained = Require(ExplainAdvice(view));
        for (const char* language : kLanguages) {
            const UIStrings& strings = WordsOf(language);
            const HintCard card = MakeAdviceCard(strings, view, explained, {});
            const String none = Tr(strings, "hints.card.noYaku");
            EXPECT_EQ(card.now, Tr(strings, "hints.card.now", {{"now", none}}));
            ASSERT_FALSE(card.rows.empty());
            for (const CardRow& row : card.rows) {
                EXPECT_EQ(row.steps, none);
            }
            ExpectWords(strings, card, "no route");
        }
    }

    TEST(RiichiHintsTest, TheKongOfADeclaredHandIsComparedWithTheDiscardOfTheDrawnTile) {
        // Declared on 4m, the fourth 2m drawn. Throwing the 5m instead would wait on 1m and 4m, but a locked hand may not.
        TableView view = RiichiView("2m 2m 2m 2m 3m 5m 7p 8p 9p 7s 8s 9s 5s 5s");
        view.own.callingDeclared = true;
        view.drawnTile = T("2m");
        view.legal = {HandAction::MakeConcealedKong(T("2m")), HandAction::MakeDiscard(T("2m"))};

        const Explanation explained = Require(ExplainAdvice(view));

        ASSERT_TRUE(explained.turn.has_value());
        const TurnExplanation& turn = *explained.turn;
        ASSERT_EQ(turn.step, TurnStep::Kong);
        EXPECT_EQ(turn.kongAcceptanceBefore, UnseenCopies(view, T("4m")));
        EXPECT_EQ(turn.kongAcceptanceAfter, UnseenCopies(view, T("4m")));
        // The discard the lock leaves rates as the kong does, so the coach does not blame it
        EXPECT_FALSE(JudgeMove(view, HandAction::MakeDiscard(T("2m"))).has_value());
    }

}  // namespace BECore::Mahjong::Tests
