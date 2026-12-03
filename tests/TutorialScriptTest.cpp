// The scripted hand of the tutorial: the shipped file, what its reader refuses, the table that plays it, and the seam of `TableSession`
// that asks a script for the computers' actions.

#include <Common/Printers.h>
#include <Common/Require.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Table/Coach.h>
#include <tests/ComputerTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/TutorialTestSupport.h>

namespace BECore::Mahjong::Tests {

    using BECore::Tests::Require;

    namespace {

        /// The shipped text with the first @p from replaced by @p to; a text without it is a failure of the test.
        String ShippedTextWith(StringView from, StringView to) {
            String text = ShippedTutorialHandText();
            const size_t at = text.find(from.data(), 0, from.size());
            if (at == String::npos) {
                ADD_FAILURE() << "the shipped hand has no " << String(from).c_str();
                return text;
            }
            text.replace(at, from.size(), to.data(), to.size());
            return text;
        }

        void ExpectRefused(const String& text, StringView named) {
            const TutorialScriptParse parse = ParseTutorialHandText(text);
            ASSERT_FALSE(parse.Ok()) << "accepted, expected a problem with " << String(named).c_str();
            const bool found = parse.errors.front().find(named.data(), 0, named.size()) != String::npos;
            EXPECT_TRUE(found) << parse.errors.front().c_str();
        }

        Vector<HandAction> OfferedNow(const TutorialTable& table) {
            Vector<HandAction> offered = table.GetMatch().Hand().LegalActions(kTutorialPerson);
            table.Offered(offered);
            return offered;
        }

        /// A script that answers every computer with one action, or with nothing.
        struct FixedAnswer final : IComputerScript {
            Optional<HandAction> answer;
            int asked = 0;

            Optional<HandAction> Action(const HandModel&, Seat) override {
                ++asked;
                return answer;
            }
        };

    }  // namespace

    TEST(TutorialScript, TheShippedHandPlaysMoveByMoveToItsEnd) {
        const TutorialScript script = ShippedTutorialScript();
        ASSERT_FALSE(script.moves.empty());
        TutorialTable table;
        ASSERT_TRUE(table.Open(script));
        while (PlayTutorialAction(table)) {
            // Each window of the person has a move: with none the person would be offered nothing and the hand would stand
            const HandModel& hand = table.GetMatch().Hand();
            if (hand.AwaitsClaim(kTutorialPerson)) {
                EXPECT_NE(script.DueMove(table.MovesDone(), hand, kTutorialPerson), nullptr) << "after " << table.MovesDone() << " moves";
            }
        }
        EXPECT_EQ(table.MovesDone(), script.moves.size());
        EXPECT_EQ(table.GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_EQ(table.Counts(), (TutorialCounts{.discards = 4, .pungs = 1, .chows = 1, .kongs = 1}));
        EXPECT_FALSE(table.NextPersonMove().has_value());
    }

    TEST(TutorialScript, TheCoachBlamesNoMoveOfThePerson) {
        const TutorialScript script = ShippedTutorialScript();
        TutorialTable table;
        ASSERT_TRUE(table.Open(script));
        int judged = 0;
        do {
            if (table.GetSession().ActorIsPerson()) {
                const TableView before = MakeTableView(table.GetMatch().Hand(), kTutorialPerson);
                const HandAction move = Require(table.NextPersonMove());
                ASSERT_TRUE(CanJudge(before, move)) << "after " << table.MovesDone() << " moves";
                const Optional<CoachNote> note = JudgeMove(before, move);
                EXPECT_FALSE(note.has_value()) << "after " << table.MovesDone() << " moves the coach advises tile " << (note ? note->advised.tile.Id() : 0) << ", kind "
                                               << (note ? static_cast<int>(note->advised.kind) : 0);
                ++judged;
            }
        } while (PlayTutorialAction(table));
        EXPECT_EQ(judged, eastl::count_if(script.moves.begin(), script.moves.end(), [](const TutorialMove& move) { return move.seat == kTutorialPerson; }));
    }

    TEST(TutorialScript, ThePersonWinsOnADiscardWithTheScoreTheTutorialExplains) {
        TutorialTable table;
        ASSERT_TRUE(table.Open(ShippedTutorialScript()));
        while (PlayTutorialAction(table)) {
        }
        const HandModel& hand = table.GetMatch().Hand();
        const HandResult result = Require(hand.Result());
        EXPECT_EQ(result.kind, ResultKind::Win);
        EXPECT_EQ(result.winner, kTutorialPerson);
        EXPECT_EQ(result.source, WinSource::Discard);
        EXPECT_EQ(result.winningTile, Require(TryParse("8m")));

        // The win, the pung of a dragon and the concealed kong of simples; one double for the dragons
        const HandSettlement settlement = SettleHand(hand);
        const ScoreBreakdown& winner = settlement.breakdowns[kTutorialPerson];
        EXPECT_EQ(winner.points, 20 + 4 + 16);
        EXPECT_EQ(winner.doubles, 1);
        EXPECT_EQ(winner.score, 80);
        EXPECT_FALSE(winner.limitHand.has_value());
    }

    TEST(TutorialScript, ThePersonIsOfferedAndMayTakeOnlyTheScriptedAction) {
        TutorialTable table;
        ASSERT_TRUE(table.Open(ShippedTutorialScript()));
        EXPECT_FALSE(table.Held());
        const HandAction first = HandAction::MakeDiscard(Require(TryParse("Ww")));
        EXPECT_EQ(OfferedNow(table), Vector<HandAction>{first});

        const uint64_t version = table.GetSession().Version();
        for (const HandAction& other : table.GetMatch().Hand().LegalActions(kTutorialPerson)) {
            if (other != first) {
                EXPECT_EQ(table.Perform(other), HandStatus(std::unexpected(HandError::NotYourTurn)));
            }
        }
        EXPECT_EQ(table.GetSession().Version(), version);

        table.SetHeld(true);
        EXPECT_TRUE(OfferedNow(table).empty());
        EXPECT_FALSE(table.Perform(first).has_value());
        EXPECT_EQ(table.GetSession().Version(), version);

        table.SetHeld(false);
        ASSERT_TRUE(table.Perform(first).has_value());
        EXPECT_TRUE(table.Held()) << "an accepted action holds the table";
        EXPECT_EQ(table.MovesDone(), 1U);
        table.SetHeld(false);
        EXPECT_TRUE(OfferedNow(table).empty()) << "a computer is to act";
        EXPECT_FALSE(table.Perform(first).has_value());

        // The window of the pung: no pass
        ASSERT_TRUE(table.FastForward("Pung"));
        EXPECT_EQ(OfferedNow(table), Vector<HandAction>{HandAction::MakeClaim(ClaimKind::Pung)});
        EXPECT_FALSE(table.Perform(HandAction::MakePass()).has_value());

        table.Close();
        EXPECT_TRUE(OfferedNow(table).empty());
        EXPECT_FALSE(table.Perform(HandAction::MakeClaim(ClaimKind::Pung)).has_value());
        EXPECT_FALSE(table.FastForward("Win"));
    }

    TEST(TutorialScript, FastForwardBringsTheTableToEveryMarkAsPlayWould) {
        const TutorialScript script = ShippedTutorialScript();
        for (const TutorialMark mark : EnumUtils<TutorialMark>::Values()) {
            if (mark == TutorialMark::None) {
                continue;
            }
            const StringView name = EnumUtils<TutorialMark>::ToString(mark);
            SCOPED_TRACE(String(name).c_str());
            const size_t target = Require(script.MovesBefore(mark));

            TutorialTable played;
            ASSERT_TRUE(played.Open(script));
            const auto atMark = [&] {
                const HandModel& hand = played.GetMatch().Hand();
                const Seat actor = played.GetSession().Actor();
                return played.MovesDone() >= target && (actor == kTutorialPerson || script.DueMove(played.MovesDone(), hand, actor) != nullptr);
            };
            while (!atMark() && PlayTutorialAction(played)) {
            }

            TutorialTable jumped;
            ASSERT_TRUE(jumped.Open(script));
            jumped.SetHeld(true);
            ASSERT_TRUE(jumped.FastForward(name));
            EXPECT_EQ(jumped.MovesDone(), target);
            EXPECT_EQ(jumped.Counts(), played.Counts());
            EXPECT_EQ(jumped.GetSession().GetPhase(), played.GetSession().GetPhase());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_TRUE(SameTableView(MakeTableView(jumped.GetMatch().Hand(), seat), MakeTableView(played.GetMatch().Hand(), seat)));
            }

            // A mark the table is at or past moves nothing
            const uint64_t version = jumped.GetSession().Version();
            ASSERT_TRUE(jumped.FastForward(name));
            ASSERT_TRUE(jumped.FastForward("Draw"));
            EXPECT_EQ(jumped.GetSession().Version(), version);
        }
    }

    TEST(TutorialScript, FastForwardRefusesAPlaceTheScriptHasNot) {
        TutorialScript script = ShippedTutorialScript();
        TutorialTable table;
        ASSERT_TRUE(table.Open(script));
        const uint64_t version = table.GetSession().Version();
        EXPECT_FALSE(table.FastForward("None"));
        EXPECT_FALSE(table.FastForward("Pong"));
        EXPECT_FALSE(table.FastForward(""));

        script.moves.back().mark = TutorialMark::None;
        ASSERT_TRUE(table.Open(script));
        EXPECT_FALSE(table.FastForward("Win"));
        EXPECT_EQ(table.MovesDone(), 0U);
        EXPECT_GT(table.GetSession().Version(), version);
    }

    TEST(TutorialScript, EveryOpeningIsANewTable) {
        const TutorialScript script = ShippedTutorialScript();
        TutorialTable table;
        ASSERT_TRUE(table.Open(script));
        ASSERT_TRUE(table.FastForward("End"));
        const uint64_t starts = table.GetSession().StartCount();
        table.Close();
        ASSERT_TRUE(table.Open(script));
        EXPECT_GT(table.GetSession().StartCount(), starts);
        EXPECT_EQ(table.MovesDone(), 0U);
        EXPECT_EQ(table.Counts(), TutorialCounts{});
        EXPECT_EQ(table.GetSession().GetPhase(), SessionPhase::Playing);
        EXPECT_FALSE(table.Held());

        TutorialScript broken = script;
        broken.start.deal.hands[1].clear();
        const uint64_t before = table.GetSession().StartCount();
        EXPECT_FALSE(table.Open(broken));
        EXPECT_EQ(table.GetSession().StartCount(), before);
    }

    TEST(TutorialScript, TheReaderRefusesATileThatDoesNotRead) {
        ExpectRefused(ShippedTextWith("Rd Rd 2s", "Rx Rd 2s"), "hands[0]: cannot read");
        ExpectRefused(ShippedTextWith("live=\"Ww", "live=\"Wx"), "live: cannot read");
        ExpectRefused(ShippedTextWith("loose=\"7m", "loose=\"7z"), "loose: cannot read");
        ExpectRefused(ShippedTextWith("tile=\"Ww\" mark", "tile=\"Wx\" mark"), "moves[0].tile");
        ExpectRefused(ShippedTextWith("chow=\"2s\"", "chow=\"\""), "moves[8].chow");
    }

    TEST(TutorialScript, TheReaderRefusesABadMarkSeatOrKey) {
        ExpectRefused(ShippedTextWith("mark=\"Pung\"", "mark=\"Pong\""), "Pong");
        ExpectRefused(ShippedTextWith("mark=\"AfterDraw\"", "mark=\"Draw\""), "an earlier move carries 'Draw'");
        ExpectRefused(ShippedTextWith("mark=\"Win\"", "mark=\"End\""), "no move carries it");
        ExpectRefused(ShippedTextWith("seat=\"1\" action=\"Discard\" tile=\"Wd\"", "seat=\"4\" action=\"Discard\" tile=\"Wd\""), "is not a seat");
        ExpectRefused(ShippedTextWith("mark=\"Draw\"", "marc=\"Draw\""), "marc");
        ExpectRefused(ShippedTextWith("seat=\"0\" action=\"Discard\" tile=\"Ww\"", "seat=\"0\" tile=\"Ww\""), "action");
    }

    TEST(TutorialScript, TheReaderRefusesADealTheWallRefuses) {
        ExpectRefused(ShippedTextWith("<hand value=\"Rd Rd 2s 3s 8p 8p 8p 6m 3p 3p Sw Nw Gd\" />", ""), "hands: needs the hands of 4 seats");
        ExpectRefused(ShippedTextWith("loose=\"7m\"", "loose=\"8p\""), "uses more copies of 8p");
        ExpectRefused(ShippedTextWith("east=\"0\"", "east=\"7\""), "east");
    }

    TEST(TutorialScript, TheReaderRefusesMovesThatDoNotFinishTheHand) {
        // A discard of a tile the seat does not hold
        ExpectRefused(ShippedTextWith("tile=\"Wd\"", "tile=\"Gd\""), "moves[1]: seat 1 is refused");
        // A window of the person with no move, and a hand the moves do not finish
        ExpectRefused(ShippedTextWith("<move seat=\"0\" action=\"Claim\" claim=\"Pung\" mark=\"Pung\" />", ""), "moves[3]: seat 0 has to act");
        ExpectRefused(ShippedTextWith("<move seat=\"0\" action=\"Claim\" claim=\"Mahjong\" mark=\"Win\" />", ""), "moves[17]: seat 0 has to act");
        ExpectRefused(ShippedTextWith("<move seat=\"2\" action=\"Discard\" tile=\"8m\" />", ""), "moves[16]: seat 2 has to act");
        // A move after the hand
        ExpectRefused(ShippedTextWith("</moves>", "<move seat=\"1\" action=\"Discard\" tile=\"1p\" /></moves>"), "moves[18]: the hand is over");
    }

    TEST(TutorialScript, ASessionAsksItsScriptForTheComputersAndFallsBackToTheirPlayers) {
        SessionTable plain;
        SessionTable silent;
        ASSERT_NO_FATAL_FAILURE(plain.StartShort(kAllComputers));
        FixedAnswer nothing;
        silent.session.SetComputerScript(&nothing);
        ASSERT_NO_FATAL_FAILURE(silent.StartShort(kAllComputers));
        MatchLog plainLog;
        MatchLog silentLog;
        plain.session.SetLogSink(&plainLog);
        silent.session.SetLogSink(&silentLog);
        EXPECT_EQ(plain.session.RunComputers(), silent.session.RunComputers());
        EXPECT_GT(nothing.asked, 0);
        EXPECT_EQ(plainLog.Events(), silentLog.Events()) << "a script with no answer leaves the play as it is";

        SessionTable scripted;
        ASSERT_NO_FATAL_FAILURE(scripted.StartShort(kAllComputers));
        const Seat actor = scripted.session.Actor();
        FixedAnswer answer;
        answer.answer = scripted.match.Hand().LegalActions(actor).front();
        scripted.session.SetComputerScript(&answer);
        const Optional<ComputerStepJob> job = scripted.session.BeginComputerStep();
        ASSERT_TRUE(job.has_value());
        EXPECT_TRUE(job->Ready());
        EXPECT_EQ(job->Actor(), actor);
        EXPECT_EQ(job->Action(), *answer.answer);
        MatchLog log;
        scripted.session.SetLogSink(&log);
        const uint64_t version = scripted.session.Version();
        const Optional<StepResult> finished = scripted.session.FinishComputerStep(*job);
        ASSERT_TRUE(finished.has_value() && finished->has_value());
        EXPECT_GT(scripted.session.Version(), version);
        ASSERT_EQ(log.Events().size(), 1U);
        EXPECT_EQ(log.Events().front().seat, actor);
        EXPECT_EQ(log.Events().front().by, SeatKind::Computer);

        // An answer the rules refuse is refused as a player's would be
        answer.answer = HandAction::MakeDeclareWin();
        const uint64_t refusedAt = scripted.session.Version();
        EXPECT_FALSE(scripted.session.StepComputer().has_value());
        EXPECT_EQ(scripted.session.Version(), refusedAt);
    }

}  // namespace BECore::Mahjong::Tests
