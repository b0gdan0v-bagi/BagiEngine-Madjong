#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineTable.h>
#include <cctype>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint64_t kSeed = 11;
        constexpr int kStepLimit = 20000;
        constexpr int kCheckEvery = 9;
        constexpr int kProbedSeeds = 3;
        constexpr int kWrongNumber = 7;
        constexpr StringView kShortMatch = R"({"hands":8,"level":1})";
        constexpr StringView kHintsAllowed = R"({"hands":8,"hintsAllowed":true,"level":1})";
        constexpr StringView kHintsRefused = R"({"hands":8,"hintsAllowed":false,"level":1})";
        constexpr StringView kPungMeld = R"({"claimed":"1p","concealed":false,"from":2,"fromDiscard":true,"kind":"pung","tiles":["1p","1p","1p"]})";
        constexpr StringView kNineOfBamboo = R"({"seat":3,"tile":"9s"})";

        MahjongSeatedGame Started(uint64_t seed = kSeed) {
            return StartedGame(seed, kShortMatch);
        }

        bool PhaseIs(const MahjongSeatedGame& game, SessionPhase phase) {
            return PhaseOfMatch(game.GetMatch()) == phase;
        }

        bool StepOnce(MahjongSeatedGame& game) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                if (const Optional<String> action = ComputerActionText(game, seat)) {
                    const auto done = PerformSeatText(game, seat, *action);
                    EXPECT_TRUE(done.has_value());
                    return done.has_value();
                }
            }
            return false;
        }

        /// Plays until the hand is over; the callback sees the game every `kCheckEvery` steps.
        template <typename TLook>
        void PlayToHandOver(MahjongSeatedGame& game, TLook&& look) {
            for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
                if (step % kCheckEvery == 0) {
                    look(game);
                }
                ASSERT_TRUE(StepOnce(game));
            }
            ASSERT_TRUE(PhaseIs(game, SessionPhase::HandOver));
        }

        std::expected<void, OnlineViewError> ReadTexts(StringView view, StringView actions, OnlineTable& table, OnlineTable& scratch) {
            const ParsedDoc viewDoc(view);
            const ParsedDoc actionsDoc(actions);
            return ReadOnlineView(viewDoc, actionsDoc, table, scratch);
        }

        std::expected<void, OnlineViewError> ReadTexts(StringView view, StringView actions, OnlineTable& table) {
            const ParsedDoc viewDoc(view);
            const ParsedDoc actionsDoc(actions);
            return ReadOnlineView(viewDoc, actionsDoc, table);
        }

        std::expected<void, OnlineViewError> ReadSeat(const MahjongSeatedGame& game, int seat, OnlineTable& table) {
            return ReadTexts(ViewTextOf(game, seat), ActionsTextOf(game, seat), table);
        }

        String TextOf(const OnlineViewError& error) {
            return String(error.text.c_str(), error.text.size());
        }

        String Quoted(StringView text) {
            return Format("\"{}\"", String(text));
        }

        // ----- a document with one defect: the paths are the keys joined by `/` (`seats/2/melds/0`), no leading slash -----

        String PointerOf(StringView path) {
            String pointer = "/";
            pointer.append(path.data(), path.size());
            return pointer;
        }

        String SetAt(const String& doc, StringView path, StringView raw) {
            return JsonWith(doc, PointerOf(path), raw);
        }

        String EraseAt(const String& doc, StringView path) {
            return JsonWithout(doc, PointerOf(path));
        }

        String PushAt(const String& doc, StringView path, StringView raw) {
            return JsonWith(doc, PointerOf(path) + "/-", raw);
        }

        /// The value at @p path; a view that is not valid when there is none.
        JsonView NodeAt(JsonView root, StringView path) {
            JsonView node = root;
            while (node.IsValid()) {
                const size_t slash = path.find('/');
                const StringView step = path.substr(0, slash);
                if (node.IsObject()) {
                    node = Member(node, step);
                } else if (node.IsArray()) {
                    size_t index = 0;
                    const auto parsed = std::from_chars(step.data(), step.data() + step.size(), index);
                    node = parsed.ec == std::errc() ? ItemAt(node, index) : JsonView();
                } else {
                    return JsonView();
                }
                if (slash == StringView::npos) {
                    break;
                }
                path.remove_prefix(slash + 1);
            }
            return node;
        }

        /// The list at @p path with @p size items: the ones it has first, then @p item (a copy of its first item when empty); one that has more is cut.
        String ResizedList(const String& doc, StringView path, size_t size, StringView item = StringView()) {
            const ParsedDoc parsed(doc);
            const JsonView list = NodeAt(parsed, path);
            EXPECT_TRUE(list.IsArray()) << String(path).c_str();
            const StringView padding = item.empty() ? ItemAt(list, 0).Raw() : item;
            const String grown = WriteToText([&](JsonWriter& writer) {
                writer.BeginArray();
                size_t count = 0;
                for (const JsonView existing : list.Items()) {
                    if (count == size) {
                        break;
                    }
                    writer.Raw(existing.Raw());
                    ++count;
                }
                for (; count < size; ++count) {
                    writer.Raw(padding);
                }
                writer.EndArray();
            });
            return SetAt(doc, path, grown);
        }

        // ----- the comparison with the model -----

        void ExpectMeld(const Meld& read, const Meld& want, const String& where) {
            EXPECT_EQ(read.kind, want.kind) << where;
            EXPECT_EQ(read.concealed, want.concealed) << where;
            EXPECT_EQ(read.first, want.first) << where;
            if (want.concealed) {
                EXPECT_EQ(read.from, kNoSeat) << where;
                EXPECT_FALSE(read.claimed.IsValid()) << where;
            } else {
                EXPECT_EQ(read.from, want.from) << where;
                EXPECT_EQ(read.fromDiscard, want.fromDiscard) << where;
                EXPECT_EQ(read.claimed, want.claimed) << where;
            }
        }

        void ExpectMelds(const Vector<Meld>& read, const Vector<Meld>& want, const String& where) {
            ASSERT_EQ(read.size(), want.size()) << where;
            for (size_t index = 0; index < want.size(); ++index) {
                ExpectMeld(read[index], want[index], Format("{}.melds[{}]", where, index));
            }
        }

        void ExpectTiles(const Vector<Tile>& read, const Vector<Tile>& want, const String& where) {
            ASSERT_EQ(read.size(), want.size()) << where;
            for (size_t index = 0; index < want.size(); ++index) {
                EXPECT_EQ(read[index], want[index]) << where << "[" << index << "]";
            }
        }

        void ExpectSameBreakdown(const ScoreBreakdown& read, const ScoreBreakdown& want) {
            EXPECT_EQ(read.won, want.won);
            EXPECT_EQ(read.points, want.points);
            EXPECT_EQ(read.doubles, want.doubles);
            EXPECT_EQ(read.raw, want.raw);
            EXPECT_EQ(read.score, want.score);
            EXPECT_EQ(read.limitHand, want.limitHand);
            ASSERT_EQ(read.lines.size(), want.lines.size());
            for (size_t index = 0; index < want.lines.size(); ++index) {
                EXPECT_EQ(read.lines[index].kind, want.lines[index].kind) << "lines[" << index << "]";
                EXPECT_EQ(read.lines[index].tile, want.lines[index].tile) << "lines[" << index << "]";
                EXPECT_EQ(read.lines[index].points, want.lines[index].points) << "lines[" << index << "]";
                EXPECT_EQ(read.lines[index].doubles, want.lines[index].doubles) << "lines[" << index << "]";
            }
        }

        void ExpectResult(const OnlineResult& read, const HandModel& hand) {
            ASSERT_TRUE(hand.Result().has_value());
            const HandResult& want = *hand.Result();
            const HandSettlement settlement = SettleHand(hand);
            EXPECT_EQ(read.kind, want.kind);
            EXPECT_EQ(read.winner, settlement.winner);
            EXPECT_EQ(read.winningTile, want.kind == ResultKind::Win ? want.winningTile : Tile{});
            if (want.kind == ResultKind::Win) {
                EXPECT_EQ(read.source, want.source);
            }
            EXPECT_EQ(read.from, want.from);
            EXPECT_EQ(read.loose, want.loose);
            EXPECT_EQ(read.lastLiveTile, want.lastLiveTile);
            EXPECT_EQ(read.scores, settlement.scores);
            EXPECT_EQ(read.deltas, settlement.deltas);
            if (want.kind == ResultKind::Win) {
                ExpectSameBreakdown(read.breakdown, settlement.breakdowns[static_cast<size_t>(settlement.winner)]);
            } else {
                ExpectSameBreakdown(read.breakdown, ScoreBreakdown{});
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& tiles = hand.GetHand(seat);
                const OnlineResultSeat& shown = read.seats[static_cast<size_t>(seat)];
                const String where = Format("result.seats[{}]", seat);
                ExpectTiles(shown.concealed, tiles.concealed, where + ".concealed");
                ExpectMelds(shown.melds, tiles.melds, where);
                ExpectTiles(shown.bonus, tiles.bonus, where + ".bonus");
            }
        }

        /// Every fact of @p table equals what the adapter was given for @p seat: the view of `MakeTableView` and the public table.
        void ExpectMatchesModel(const OnlineTable& table, const MahjongSeatedGame& game, int seat) {
            SCOPED_TRACE(Format("seat {}, version {}", seat, game.GetStateVersion()).c_str());
            const Match& match = game.GetMatch();
            const HandModel& hand = match.Hand();
            const TableView view = MakeTableView(hand, seat);

            EXPECT_EQ(table.format, kOnlineViewFormat);
            EXPECT_FALSE(table.hintsAllowed);
            EXPECT_EQ(table.phase, PhaseOfMatch(match));
            EXPECT_EQ(table.seat, seat);
            EXPECT_EQ(table.seatWind, view.seatWind);
            EXPECT_EQ(table.roundWind, view.roundWind);
            EXPECT_EQ(table.east, hand.East());
            ExpectTiles(table.hand, view.own.concealed, "hand");
            EXPECT_EQ(table.turn.phase, view.phase);
            EXPECT_EQ(table.turn.current, view.phase == Phase::Finished ? kNoSeat : view.currentSeat);
            EXPECT_EQ(table.turn.pendingTile, view.pendingTile);
            EXPECT_EQ(table.turn.yourTurn, !view.legal.empty());

            for (Seat other = 0; other < kSeatCount; ++other) {
                const OnlineSeat& shown = table.seats[static_cast<size_t>(other)];
                const PublicSeat& open = view.seats[static_cast<size_t>(other)];
                const String where = Format("seats[{}]", other);
                EXPECT_EQ(shown.wind, hand.SeatWind(other)) << where;
                EXPECT_EQ(shown.score, match.Scores()[static_cast<size_t>(other)]) << where;
                EXPECT_EQ(shown.concealedCount, static_cast<int>(hand.GetHand(other).concealed.size())) << where;
                ExpectMelds(shown.melds, other == seat ? view.own.melds : open.openMelds, where);
                EXPECT_EQ(shown.concealedKongs, open.concealedKongs) << where;
                ExpectTiles(shown.bonus, open.bonus, where + ".bonus");
                EXPECT_EQ(shown.discardCount, open.discardCount) << where;
                EXPECT_EQ(shown.calling, open.callingDeclared) << where;
            }

            ASSERT_EQ(table.discards.size(), hand.Discards().size());
            for (size_t index = 0; index < hand.Discards().size(); ++index) {
                EXPECT_EQ(table.discards[index].tile, hand.Discards()[index].tile) << "discards[" << index << "]";
                EXPECT_EQ(table.discards[index].seat, hand.Discards()[index].seat) << "discards[" << index << "]";
            }
            EXPECT_EQ(table.wall, view.liveCount);
            EXPECT_EQ(table.handsPlayed, match.HandsPlayed());
            EXPECT_EQ(table.handsTotal, match.HandsTotal());
            EXPECT_EQ(table.version, game.GetStateVersion());

            const String listedText = ActionsTextOf(game, seat);
            const ParsedDoc listed(listedText);
            ASSERT_EQ(table.actions.size(), listed.Root().Size());
            size_t index = 0;
            for (const JsonView item : listed.Root().Items()) {
                const ControlAction& action = table.actions[index];
                EXPECT_EQ(action.nextHand ? NextHandText() : ActionText(action.hand), String(item.Raw())) << "actions[" << index << "]";
                ++index;
            }

            EXPECT_EQ(table.result.has_value(), PhaseOfMatch(match) != SessionPhase::Playing);
            if (table.result) {
                ExpectResult(*table.result, hand);
            }
        }

        void ExpectEverySeatMatches(const MahjongSeatedGame& game) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                OnlineTable table;
                const auto read = ReadSeat(game, seat, table);
                ASSERT_TRUE(read.has_value()) << TextOf(read.error());
                ExpectMatchesModel(table, game, seat);
            }
        }

        // ----- positions with a pung, a concealed kong and a claim window -----

        /// Seat 3 discarded 4p: seat 0 can chow it, seat 1 pung it, seat 2 has declared a calling hand that waits on it.
        HandModel PriorityWindow() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "3p 5p 1s 4s 7s 1m 4m 7m 2s 8s Sw Ww Gd";
            spec.hands[kSeat1] = "4p 4p 7p 1s 4s 7s 2m 5m 8m Sw Ww Rd 9p";
            spec.hands[kSeat2] = "3p 5p 4s 5s 6s 7m 8m 9m Ew Ew Ew 1m 1m";
            spec.hands[kSeat3] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Wd Nw 9s";
            spec.live = "Wd Gd Nw 4p";
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(Lap(model, "Wd Gd Nw", {kSeat2}));
            EXPECT_EQ(model.CurrentSeat(), kSeat3);
            EXPECT_TRUE(model.Discard(kSeat3, T("4p")).has_value());
            return model;
        }

        HandModel ConcealedKongModel() {
            return MakeModel(SpecOf("Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd", "Ew"));
        }

        void Perform(MahjongSeatedGame& game, int seat, const char* action) {
            const auto done = PerformSeatText(game, seat, action);
            ASSERT_TRUE(done.has_value()) << action << ": " << (done ? "" : done.error().message.c_str());
        }

        /// A finished hand with a meld in two places, a key at every level that a reader reads, and `result`.
        String RichHandOverView() {
            MahjongSeatedGame game = Started();
            EXPECT_TRUE(PhaseIs(game, SessionPhase::Playing));
            for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
                if (!StepOnce(game)) {
                    break;
                }
            }
            String view = ViewTextOf(game, 0);
            view = PushAt(view, "seats/1/melds", kPungMeld);
            view = PushAt(view, "result/seats/0/melds", kPungMeld);
            view = PushAt(view, "result/seats/3/bonus", "\"F1\"");
            view = PushAt(view, "seats/2/bonus", "\"T2\"");
            if (Member(ParsedDoc(view), "discards").Size() == 0) {
                view = PushAt(view, "discards", kNineOfBamboo);
            }
            return view;
        }

        String ActionsWithEverything() {
            return R"([{"declareCalling":true,"tile":"1p","type":"discard"},{"type":"win"},{"claim":"chow","first":"3p","type":"claim"},{"type":"pass"},{"type":"next_hand"}])";
        }

        /// A scored winner's hand, the first-hand calling doubling on request.
        ScoreBreakdown ScoredWin(bool callingFirstHand) {
            ScoreInput input = MakeWinnerInput("1p 2p 3p 7m 8m 9m 4s 5s 6s Rd Rd Rd 5p 5p", "5p");
            input.hand.callingDeclared = callingFirstHand;
            input.hand.callingAtDiscardCount = 0;
            return ScoreSeat(input);
        }

        ScoreBreakdown ScoredLimitHand() {
            return ScoreSeat(MakeWinnerInput("Ew Ew Ew Sw Sw Sw Rd Rd Rd Wd Wd Wd Gd Gd", "Gd"));
        }

        String BreakdownText(const ScoreBreakdown& breakdown) {
            return WriteToText([&](JsonWriter& writer) { WriteBreakdown(writer, breakdown); });
        }

        /// The finished hand of `RichHandOverView` as a win by @p winner (a self-draw of 5p) with @p breakdown for the winner.
        String WonView(Seat winner, const ScoreBreakdown& breakdown) {
            String view = RichHandOverView();
            view = SetAt(view, "result/kind", "\"win\"");
            view = SetAt(view, "result/source", "\"self_draw\"");
            view = SetAt(view, "result/winner", Format("{}", winner));
            view = SetAt(view, "result/winningTile", "\"5p\"");
            return SetAt(view, Format("result/seats/{}/breakdown", winner), BreakdownText(breakdown));
        }

        /// The path "seats/2/melds/0/kind" in the text a failure names: "seats[2].melds[0].kind".
        String NamedPath(const String& path) {
            String named;
            size_t start = 0;
            while (start <= path.size()) {
                const size_t end = path.find('/', start);
                const String step = path.substr(start, end == String::npos ? String::npos : end - start);
                if (!step.empty() && std::isdigit(static_cast<unsigned char>(step[0]))) {
                    named += "[" + step + "]";
                } else {
                    named += (named.empty() ? "" : ".") + step;
                }
                if (end == String::npos) {
                    break;
                }
                start = end + 1;
            }
            return named;
        }

        /// What the reader makes of a table, as text: the fields a failed read must not have changed.
        String Describe(const OnlineTable& table) {
            String text = Format("{}/{}/{}/{}/", table.format, table.version, table.seat, table.wall);
            for (const Tile tile : table.hand) {
                AppendFormat(text, "{},", ToString(tile));
            }
            AppendFormat(text, "/{}/{}/{}", table.discards.size(), table.actions.size(), (table.result ? "result" : "none"));
            for (const OnlineSeat& seat : table.seats) {
                AppendFormat(text, "/{}:{}", seat.score, seat.melds.size());
            }
            return text;
        }

        /// A bad text is refused with an error that names @p key, of the kind @p kind, and leaves a table that had a good read as it was.
        void ExpectRefused(const String& view, const String& actions, const String& key, OnlineViewErrorKind kind, const String& what) {
            SCOPED_TRACE(what);
            OnlineTable table;
            ASSERT_TRUE(ReadTexts(RichHandOverView(), ActionsWithEverything(), table).has_value());
            const String before = Describe(table);
            const auto read = ReadTexts(view, actions, table);
            ASSERT_FALSE(read.has_value());
            EXPECT_EQ(read.error().kind, kind);
            EXPECT_NE(TextOf(read.error()).find(key), String::npos) << TextOf(read.error()) << " should name " << key;
            EXPECT_EQ(Describe(table), before) << "a refused view must leave the table as it was";
        }

    }  // namespace

    // ----- the reader against the writer -----

    TEST(MahjongOnlineTableTest, AHandPlayedToTheEndReadsAsTheModelForEverySeatAtEveryProbe) {
        for (int index = 0; index < kProbedSeeds; ++index) {
            MahjongSeatedGame game = Started(kSeed + static_cast<uint64_t>(index));
            ASSERT_NO_FATAL_FAILURE(PlayToHandOver(game, [](const MahjongSeatedGame& at) { ExpectEverySeatMatches(at); }));
            ExpectEverySeatMatches(game);
            ASSERT_TRUE(PerformSeatText(game, 2, R"({"type":"next_hand"})").has_value());

            OnlineTable table;
            ASSERT_TRUE(ReadSeat(game, 0, table).has_value());
            EXPECT_EQ(table.ready, (Array<bool, kSeatCount>{false, false, true, false}));
            ExpectEverySeatMatches(game);
        }
    }

    TEST(MahjongOnlineTableTest, AFinishedHandHasAResultAndAPlayedOneHasNone) {
        MahjongSeatedGame game = Started();
        OnlineTable table;
        ASSERT_TRUE(ReadSeat(game, 1, table).has_value());
        EXPECT_FALSE(table.result.has_value());
        EXPECT_EQ(table.phase, SessionPhase::Playing);

        ASSERT_NO_FATAL_FAILURE(PlayToHandOver(game, [](const MahjongSeatedGame&) {}));
        ASSERT_TRUE(ReadSeat(game, 1, table).has_value());
        ASSERT_TRUE(table.result.has_value());
        EXPECT_EQ(table.phase, SessionPhase::HandOver);
        ASSERT_EQ(table.actions.size(), 1u);
        EXPECT_TRUE(table.actions[0].nextHand) << "a client sends next_hand like any listed action";
    }

    TEST(MahjongOnlineTableTest, AConcealedKongIsListedForItsOwnerAndOnlyCountedForTheOthers) {
        MahjongSeatedGame game = Started();
        game.GetMatch().Hand() = ConcealedKongModel();
        ExpectEverySeatMatches(game);
        ASSERT_NO_FATAL_FAILURE(Perform(game, kSeat0, R"({"tile":"Ew","type":"concealed_kong"})"));

        OnlineTable own;
        ASSERT_TRUE(ReadSeat(game, kSeat0, own).has_value());
        ASSERT_EQ(own.seats[0].melds.size(), 1u);
        EXPECT_TRUE(own.seats[0].melds[0].concealed);
        EXPECT_EQ(own.seats[0].melds[0].kind, MeldKind::Kong);
        EXPECT_EQ(own.seats[0].melds[0].first, T("Ew"));
        EXPECT_EQ(own.seats[0].concealedKongs, 1);

        OnlineTable other;
        ASSERT_TRUE(ReadSeat(game, kSeat1, other).has_value());
        EXPECT_TRUE(other.seats[0].melds.empty());
        EXPECT_EQ(other.seats[0].concealedKongs, 1);
        ExpectEverySeatMatches(game);
    }

    TEST(MahjongOnlineTableTest, AClaimWindowAndTheOpenPungAfterItReadAsTheModel) {
        MahjongSeatedGame game = Started();
        game.GetMatch().Hand() = PriorityWindow();
        ASSERT_EQ(game.GetMatch().Hand().GetPhase(), Phase::Claim);
        ExpectEverySeatMatches(game);

        OnlineTable window;
        ASSERT_TRUE(ReadSeat(game, kSeat1, window).has_value());
        EXPECT_EQ(window.turn.phase, Phase::Claim);
        EXPECT_EQ(window.turn.pendingTile, T("4p"));
        EXPECT_EQ(window.turn.current, kSeat3);
        EXPECT_FALSE(window.actions.empty());

        ASSERT_NO_FATAL_FAILURE(Perform(game, kSeat0, R"({"type":"pass"})"));
        ASSERT_NO_FATAL_FAILURE(Perform(game, kSeat2, R"({"type":"pass"})"));
        ASSERT_NO_FATAL_FAILURE(Perform(game, kSeat1, R"({"claim":"pung","type":"claim"})"));
        ExpectEverySeatMatches(game);

        OnlineTable after;
        ASSERT_TRUE(ReadSeat(game, kSeat0, after).has_value());
        ASSERT_EQ(after.seats[1].melds.size(), 1u);
        EXPECT_EQ(after.seats[1].melds[0].kind, MeldKind::Pung);
        EXPECT_FALSE(after.seats[1].melds[0].concealed);
        EXPECT_EQ(after.seats[1].melds[0].from, kSeat3);
        EXPECT_TRUE(after.seats[1].melds[0].fromDiscard);
        EXPECT_EQ(after.seats[1].melds[0].claimed, T("4p"));
    }

    TEST(MahjongOnlineTableTest, ActionsKeepTheOrderOfTheServer) {
        OnlineTable table;
        ASSERT_TRUE(ReadTexts(RichHandOverView(), ActionsWithEverything(), table).has_value());
        ASSERT_EQ(table.actions.size(), 5u);
        EXPECT_EQ(table.actions[0].hand, HandAction::MakeDiscard(T("1p"), true));
        EXPECT_EQ(table.actions[1].hand, HandAction::MakeDeclareWin());
        EXPECT_EQ(table.actions[2].hand, HandAction::MakeClaim(ClaimKind::Chow, T("3p")));
        EXPECT_EQ(table.actions[3].hand, HandAction::MakePass());
        EXPECT_TRUE(table.actions[4].nextHand);
    }

    TEST(MahjongOnlineTableTest, UnknownKeysAreIgnoredSoThatANewerServerStillReads) {
        String view = RichHandOverView();
        view = SetAt(view, "extra", "1");
        view = SetAt(view, "turn/extra", "[]");
        view = SetAt(view, "seats/0/extra", "\"x\"");
        view = SetAt(view, "seats/1/melds/0/extra", "true");
        view = SetAt(view, "result/extra", "1");
        view = SetAt(view, "result/seats/0/breakdown", "{}");
        OnlineTable table;
        const auto read = ReadTexts(view, ActionsWithEverything(), table);
        EXPECT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error()));
    }

    TEST(MahjongOnlineTableTest, TheRoomsHintsSettingIsReadAsTheHostChoseIt) {
        for (const bool allowed : {true, false}) {
            MahjongSeatedGame game = StartedGame(kSeed, allowed ? kHintsAllowed : kHintsRefused);
            for (int seat = 0; seat < kSeatCount; ++seat) {
                OnlineTable table;
                ASSERT_TRUE(ReadSeat(game, seat, table).has_value());
                EXPECT_EQ(table.hintsAllowed, allowed) << "seat " << seat;
            }
        }
    }

    TEST(MahjongOnlineTableTest, ASettingThatIsMissingOrMalformedReadsAsNotAllowedAndTheTableIsRead) {
        MahjongSeatedGame game = StartedGame(kSeed, kHintsAllowed);
        const String actions = ActionsTextOf(game, 0);
        const String good = ViewTextOf(game, 0);
        OnlineTable table;
        OnlineTable scratch;
        ASSERT_TRUE(ReadTexts(good, actions, table, scratch).has_value());
        ASSERT_TRUE(table.hintsAllowed);
        const size_t handSize = Member(ParsedDoc(good), "hand").Size();

        // each of these is read into the pair that held `true`: nothing of the earlier read survives
        Vector<String> views{EraseAt(good, "hintsAllowed")};
        for (const char* wrong : {"\"true\"", "1", "0", "null", "[]", "{}"}) {
            views.push_back(SetAt(good, "hintsAllowed", wrong));
        }
        for (const String& view : views) {
            ASSERT_TRUE(ReadTexts(good, actions, table, scratch).has_value());
            ASSERT_TRUE(table.hintsAllowed);
            const auto read = ReadTexts(view, actions, table, scratch);
            ASSERT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error())) << " " << view;
            EXPECT_FALSE(table.hintsAllowed) << view;
            EXPECT_EQ(table.seat, 0);
            EXPECT_EQ(table.hand.size(), handSize);
        }
    }

    TEST(MahjongOnlineTableTest, TheHandActionsOfATableAreTheServersListWithoutTheReadyCheckAndKeepTheCapacity) {
        OnlineTable table;
        ASSERT_TRUE(ReadTexts(RichHandOverView(), ActionsWithEverything(), table).has_value());
        Vector<HandAction> list;
        ListHandActions(table, list);
        ASSERT_EQ(list.size(), 4u);
        EXPECT_EQ(list[0], HandAction::MakeDiscard(T("1p"), true));
        EXPECT_EQ(list[1], HandAction::MakeDeclareWin());
        EXPECT_EQ(list[2], HandAction::MakeClaim(ClaimKind::Chow, T("3p")));
        EXPECT_EQ(list[3], HandAction::MakePass());

        const size_t capacity = list.capacity();
        table.actions.clear();
        ListHandActions(table, list);
        EXPECT_TRUE(list.empty()) << "an earlier list is not kept";
        EXPECT_EQ(list.capacity(), capacity);
        ASSERT_TRUE(ReadTexts(RichHandOverView(), ActionsWithEverything(), table).has_value());
        ListHandActions(table, list);
        EXPECT_EQ(list.size(), 4u);
        EXPECT_EQ(list.capacity(), capacity);
    }

    TEST(MahjongOnlineTableTest, ReadingAgainKeepsTheCapacityOfTheLists) {
        MahjongSeatedGame game = Started();
        OnlineTable table;
        OnlineTable scratch;
        const auto readOnce = [&] { ASSERT_TRUE(ReadTexts(ViewTextOf(game, 0), ActionsTextOf(game, 0), table, scratch).has_value()); };
        ASSERT_NO_FATAL_FAILURE(PlayToHandOver(game, [](const MahjongSeatedGame&) {}));
        readOnce();
        readOnce();
        const size_t handCapacity = table.hand.capacity();
        const size_t discardCapacity = table.discards.capacity();
        const size_t actionCapacity = table.actions.capacity();
        ASSERT_GT(discardCapacity, 0u);
        for (int index = 0; index < 3; ++index) {
            readOnce();
            EXPECT_EQ(table.hand.capacity(), handCapacity);
            EXPECT_EQ(table.discards.capacity(), discardCapacity);
            EXPECT_EQ(table.actions.capacity(), actionCapacity);
        }

        // a smaller view read into the same pair does not give the capacity back
        MahjongSeatedGame fresh = Started();
        ASSERT_TRUE(ReadTexts(ViewTextOf(fresh, 0), ActionsTextOf(fresh, 0), table, scratch).has_value());
        EXPECT_GE(table.discards.capacity(), discardCapacity);
        EXPECT_GE(table.hand.capacity(), handCapacity);
        EXPECT_TRUE(table.discards.empty());
    }

    // ----- hostile and broken input -----

    TEST(MahjongOnlineTableTest, AFormatThatIsMissingOrNotOursIsAFormatErrorNamingTheKey) {
        const String actions = ActionsWithEverything();
        ExpectRefused(EraseAt(RichHandOverView(), "format"), actions, "format", OnlineViewErrorKind::Format, "missing");
        for (const String& wrong : {String("0"), Format("{}", kOnlineViewFormat + 1), String("\"1\""), String("1.5"), String("null"), String("[]")}) {
            ExpectRefused(SetAt(RichHandOverView(), "format", wrong), actions, "format", OnlineViewErrorKind::Format, "format " + wrong);
        }
        ExpectRefused("{}", actions, "format", OnlineViewErrorKind::Format, "the view before the start");
    }

    TEST(MahjongOnlineTableTest, AViewThatIsNotAnObjectAndActionsThatAreNotAListAreRefused) {
        for (const char* wrong : {"5", "\"x\"", "[]", "null"}) {
            ExpectRefused(wrong, ActionsWithEverything(), "view", OnlineViewErrorKind::Malformed, String("view ") + wrong);
        }
        for (const char* wrong : {"{}", "\"x\"", "null", "3"}) {
            ExpectRefused(RichHandOverView(), wrong, "actions", OnlineViewErrorKind::Malformed, String("actions ") + wrong);
        }
    }

    TEST(MahjongOnlineTableTest, AnActionThatDoesNotParseNamesItsIndex) {
        ExpectRefused(RichHandOverView(), JsonWith(ActionsWithEverything(), "/2", R"({"claim":"chow","type":"claim"})"), "actions[2]", OnlineViewErrorKind::Malformed, "a chow with no first tile");
        ExpectRefused(RichHandOverView(), JsonWith(ActionsWithEverything(), "/0", R"({"type":"dance"})"), "actions[0]", OnlineViewErrorKind::Malformed, "an unknown type");
        ExpectRefused(RichHandOverView(), JsonWith(ActionsWithEverything(), "/1", "5"), "actions[1]", OnlineViewErrorKind::Malformed, "not an object");
    }

    TEST(MahjongOnlineTableTest, EveryKeyOfTheSchemaIsRequiredAndOfItsTypeAtEveryLevel) {
        const char* const kPaths[] = {"phase",
                                      "seat",
                                      "seatWind",
                                      "roundWind",
                                      "east",
                                      "hand",
                                      "turn",
                                      "turn/phase",
                                      "turn/current",
                                      "turn/pendingTile",
                                      "turn/yourTurn",
                                      "seats",
                                      "seats/0/wind",
                                      "seats/1/score",
                                      "seats/2/concealedCount",
                                      "seats/3/melds",
                                      "seats/1/melds/0",
                                      "seats/1/melds/0/kind",
                                      "seats/1/melds/0/tiles",
                                      "seats/1/melds/0/tiles/1",
                                      "seats/1/melds/0/concealed",
                                      "seats/1/melds/0/from",
                                      "seats/1/melds/0/fromDiscard",
                                      "seats/1/melds/0/claimed",
                                      "seats/0/concealedKongs",
                                      "seats/2/bonus",
                                      "seats/2/bonus/0",
                                      "seats/3/discardCount",
                                      "seats/0/calling",
                                      "discards",
                                      "discards/0",
                                      "discards/0/tile",
                                      "discards/0/seat",
                                      "wall",
                                      "handsPlayed",
                                      "handsTotal",
                                      "version",
                                      "ready",
                                      "ready/2",
                                      "result",
                                      "result/kind",
                                      "result/winner",
                                      "result/winningTile",
                                      "result/source",
                                      "result/from",
                                      "result/loose",
                                      "result/lastLiveTile",
                                      "result/seats",
                                      "result/seats/0",
                                      "result/seats/0/concealed",
                                      "result/seats/1/melds",
                                      "result/seats/0/melds/0",
                                      "result/seats/0/melds/0/kind",
                                      "result/seats/0/melds/0/tiles",
                                      "result/seats/0/melds/0/concealed",
                                      "result/seats/0/melds/0/from",
                                      "result/seats/0/melds/0/fromDiscard",
                                      "result/seats/0/melds/0/claimed",
                                      "result/seats/3/bonus",
                                      "result/seats/3/bonus/0",
                                      "result/scores",
                                      "result/scores/1",
                                      "result/deltas",
                                      "result/deltas/3"};
        const String good = RichHandOverView();
        const ParsedDoc goodDoc(good);
        for (const char* path : kPaths) {
            const String where = path;
            const String named = NamedPath(where);
            const JsonView node = NodeAt(goodDoc, where);
            ASSERT_TRUE(node.IsValid()) << where;
            const bool isObject = node.IsObject();

            const String wrong = SetAt(good, where, isObject ? Format("{}", kWrongNumber) : String("{}"));
            ExpectRefused(wrong, ActionsWithEverything(), named, OnlineViewErrorKind::Malformed, "wrong type at " + where);

            const size_t cut = where.find_last_of('/');
            const String parentPath = cut == String::npos ? "" : where.substr(0, cut);
            const String last = cut == String::npos ? where : where.substr(cut + 1);
            const JsonView parent = parentPath.empty() ? goodDoc.Root() : NodeAt(goodDoc, parentPath);
            ASSERT_TRUE(parent.IsValid()) << where;
            if (parent.IsObject()) {
                ExpectRefused(EraseAt(good, where), ActionsWithEverything(), named, OnlineViewErrorKind::Malformed, "missing " + where);
            }
        }
    }

    TEST(MahjongOnlineTableTest, ABadTileASeatOutOfRangeAndANegativeCountAreRefusedWithTheKey) {
        const String actions = ActionsWithEverything();
        const String good = RichHandOverView();
        const ParsedDoc goodDoc(good);
        const auto refuse = [&](const String& path, const String& raw) {
            ASSERT_TRUE(NodeAt(goodDoc, path).IsValid()) << path;
            ExpectRefused(SetAt(good, path, raw), actions, NamedPath(path), OnlineViewErrorKind::Malformed, path + " = " + raw);
        };
        for (const char* tile : {"9z", "", "0p", "10p", "Zz", "1P", "5p "}) {
            const String quoted = Quoted(tile);
            refuse("hand/0", quoted);
            refuse("seats/2/bonus/0", quoted);
            refuse("discards/0/tile", quoted);
            refuse("seats/1/melds/0/tiles/2", quoted);
            refuse("seats/1/melds/0/claimed", quoted);
            refuse("result/seats/1/concealed/0", quoted);
            refuse("turn/pendingTile", quoted);
        }
        for (const String& seat : {String("4"), String("-1"), Format("{}", kSeatCount * 2), String("1.5")}) {
            refuse("seat", seat);
            refuse("east", seat);
            refuse("discards/0/seat", seat);
            refuse("seats/1/melds/0/from", seat);
            refuse("turn/current", seat);
            refuse("result/from", seat);
        }
        refuse("result/winner", "-1");
        for (const char* count : {"wall", "handsPlayed", "handsTotal", "version", "seats/0/concealedCount", "seats/1/concealedKongs", "seats/2/discardCount"}) {
            refuse(count, "-1");
        }
        refuse("phase", "\"playing_on\"");
        refuse("turn/phase", "\"wait\"");
        refuse("seats/1/melds/0/kind", "\"quad\"");
        refuse("result/kind", "\"tie\"");
        refuse("result/source", "\"wish\"");
        refuse("seatWind", "\"Up\"");
    }

    TEST(MahjongOnlineTableTest, ListsOfTheWrongLengthAreRefusedWithTheKey) {
        const String actions = ActionsWithEverything();
        const auto refuse = [&](const String& view, const String& key) { ExpectRefused(view, actions, key, OnlineViewErrorKind::Malformed, key); };
        refuse(EraseAt(RichHandOverView(), "seats/0"), "seats");
        refuse(PushAt(RichHandOverView(), "ready", "true"), "ready");
        refuse(EraseAt(RichHandOverView(), "result/seats/0"), "result.seats");
        refuse(PushAt(RichHandOverView(), "result/scores", "0"), "result.scores");
        refuse(PushAt(RichHandOverView(), "seats/1/melds/0/tiles", "\"1p\""), "seats[1].melds[0].tiles");
        refuse(SetAt(RichHandOverView(), "seats/1/melds/0/kind", "\"kong\""), "seats[1].melds[0].tiles");
    }

    namespace {

        void ExpectReads(const String& view, const String& what) {
            SCOPED_TRACE(what);
            OnlineTable table;
            const auto read = ReadTexts(view, ActionsWithEverything(), table);
            EXPECT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error()).c_str());
        }

        /// @p path set to @p raw in the finished hand of `RichHandOverView`, handsTotal 16 unless the change says otherwise.
        String WithValue(const String& path, const String& raw) {
            String view = RichHandOverView();
            view = SetAt(view, "handsTotal", Format("{}", kFullMatchHands));
            view = SetAt(view, "handsPlayed", "1");
            EXPECT_TRUE(NodeAt(ParsedDoc(view), path).IsValid()) << path;
            return SetAt(view, path, raw);
        }

    }  // namespace

    TEST(MahjongOnlineTableTest, CountsBeyondWhatTheRulesAllowAreRefusedWithTheKey) {
        const String actions = ActionsWithEverything();
        constexpr int kMostSeen = std::numeric_limits<int>::max();
        const struct {
            const char* path;
            int bound;
        } kCounts[] = {
            {"seats/0/concealedCount", kViewMaxConcealed}, {"seats/1/concealedKongs", kViewMaxMelds}, {"seats/2/discardCount", kViewMaxPile}, {"wall", kViewMaxPile}, {"handsPlayed", kFullMatchHands}};
        for (const auto& count : kCounts) {
            ExpectReads(WithValue(count.path, Format("{}", count.bound)), String(count.path) + " at the bound");
            for (const int beyond : {count.bound + 1, kMostSeen}) {
                ExpectRefused(WithValue(count.path, Format("{}", beyond)), actions, NamedPath(count.path), OnlineViewErrorKind::Malformed, Format("{} = {}", count.path, beyond));
            }
        }
    }

    TEST(MahjongOnlineTableTest, AMatchHasEightOrSixteenHandsAndNoMoreAreLeftToPlayThanThat) {
        const String actions = ActionsWithEverything();
        for (const int total : {kShortMatchHands, kFullMatchHands}) {
            const String view = SetAt(WithValue("handsTotal", Format("{}", total)), "handsPlayed", Format("{}", total));
            ExpectReads(view, Format("all hands played of {}", total));
        }
        for (const int total : {0, 1, kShortMatchHands - 1, kShortMatchHands + 1, kFullMatchHands - 1, kFullMatchHands + 1, std::numeric_limits<int>::max(), -1}) {
            ExpectRefused(WithValue("handsTotal", Format("{}", total)), actions, "handsTotal", OnlineViewErrorKind::Malformed, Format("handsTotal = {}", total));
        }
        const String past = SetAt(WithValue("handsTotal", Format("{}", kShortMatchHands)), "handsPlayed", Format("{}", kShortMatchHands + 1));
        ExpectRefused(past, actions, "handsPlayed", OnlineViewErrorKind::Malformed, "more hands played than in the match");
    }

    TEST(MahjongOnlineTableTest, ListsLongerThanARoomsTableCanHoldAreRefusedWithTheKey) {
        const String actions = ActionsWithEverything();
        const struct {
            const char* path;
            const char* name;
            size_t bound;
            const char* item;
        } kLists[] = {{"hand", "hand", kViewMaxConcealed, "1p"},
                      {"result/seats/0/concealed", "result.seats[0].concealed", kViewMaxConcealed, "1p"},
                      {"seats/2/bonus", "seats[2].bonus", kViewMaxBonus, "F1"},
                      {"result/seats/3/bonus", "result.seats[3].bonus", kViewMaxBonus, "T1"},
                      {"discards", "discards", kViewMaxPile, "1p"}};
        for (const auto& list : kLists) {
            const bool isDiscards = String(list.path) == "discards";
            const String item = isDiscards ? String(kNineOfBamboo) : Quoted(list.item);
            // every discard of the list is an entry, so a list at the bound has only good ones
            String atBound = RichHandOverView();
            if (isDiscards) {
                atBound = ResizedList(atBound, list.path, 0);
            }
            atBound = ResizedList(atBound, list.path, list.bound, item);
            ExpectReads(atBound, String(list.name) + " at the bound");
            ExpectRefused(PushAt(atBound, list.path, item), actions, list.name, OnlineViewErrorKind::Malformed, String(list.name) + " beyond the bound");
        }
        for (const char* path : {"seats/1/melds", "result/seats/0/melds"}) {
            String view = ResizedList(RichHandOverView(), path, static_cast<size_t>(kViewMaxMelds), kPungMeld);
            ExpectReads(view, String(path) + " at the bound");
            view = PushAt(view, path, kPungMeld);
            ExpectRefused(view, actions, NamedPath(path), OnlineViewErrorKind::Malformed, String(path) + " beyond the bound");
        }
    }

    TEST(MahjongOnlineTableTest, ARunningHandNeedsTheSeatThatActsAndAFinishedTurnDoesNot) {
        MahjongSeatedGame game = Started();
        const String good = ViewTextOf(game, 0);
        ASSERT_TRUE(NodeAt(ParsedDoc(good), "turn/current").IsNumber()) << "the start of a hand names the seat that acts";
        const String actions = ActionsTextOf(game, 0);
        for (const char* phase : {"discard", "claim", "rob_kong"}) {
            String view = SetAt(good, "turn/phase", Quoted(phase));
            ExpectReads(view, phase);
            view = SetAt(view, "turn/current", "null");
            ExpectRefused(view, actions, "turn.current", OnlineViewErrorKind::Malformed, String("playing, ") + phase + ", nobody acts");
        }
        String finished = SetAt(good, "turn/phase", "\"finished\"");
        finished = SetAt(finished, "turn/current", "null");
        ExpectReads(finished, "playing, finished");

        String over = SetAt(RichHandOverView(), "turn/phase", "\"discard\"");
        over = SetAt(over, "turn/current", "null");
        ExpectReads(over, "a view of a finished session says nothing about the turn");
    }

    TEST(MahjongOnlineTableTest, AWinOnADiscardNeedsTheWinningTileInTheWinnersHand) {
        const String actions = ActionsWithEverything();
        String win = RichHandOverView();
        win = SetAt(win, "result/kind", "\"win\"");
        win = SetAt(win, "result/source", "\"discard\"");
        win = SetAt(win, "result/winner", "2");
        win = SetAt(win, "result/winningTile", "\"7s\"");
        win = SetAt(win, "result/seats/2/concealed", R"(["1p","7s","7s"])");
        win = SetAt(win, "result/seats/2/breakdown", BreakdownText(ScoredWin(false)));
        ExpectReads(win, "the winner holds the tile");

        const String other = SetAt(win, "result/seats/2/concealed", R"(["1p","8s"])");
        ExpectRefused(other, actions, "winningTile", OnlineViewErrorKind::Malformed, "the winner lacks the winning tile");

        String elsewhere = SetAt(win, "result/seats/2/concealed", R"(["1p"])");
        elsewhere = SetAt(elsewhere, "result/seats/1/concealed", R"(["7s"])");
        ExpectRefused(elsewhere, actions, "winningTile", OnlineViewErrorKind::Malformed, "another seat holds the tile");

        ExpectRefused(SetAt(win, "result/winner", "null"), actions, "winner", OnlineViewErrorKind::Malformed, "a win with no winner");

        const String selfDraw = SetAt(other, "result/source", "\"self_draw\"");
        ExpectReads(selfDraw, "only a win on a discard is held to the tile");
    }

    // ----- the winner's breakdown -----

    TEST(MahjongOnlineTableTest, TheWinnersBreakdownReadsAsTheServerWroteIt) {
        for (const bool calling : {false, true}) {
            const ScoreBreakdown scored = ScoredWin(calling);
            ASSERT_EQ(CountLines(scored, ScoreKind::CallingFirstHand), calling ? 1 : 0);
            OnlineTable table;
            const auto read = ReadTexts(WonView(2, scored), ActionsWithEverything(), table);
            ASSERT_TRUE(read.has_value()) << TextOf(read.error());
            ASSERT_TRUE(table.result.has_value());
            ExpectSameBreakdown(table.result->breakdown, scored);
        }
        const ScoreBreakdown limit = ScoredLimitHand();
        ASSERT_TRUE(limit.limitHand.has_value());
        OnlineTable table;
        const auto read = ReadTexts(WonView(1, limit), ActionsWithEverything(), table);
        ASSERT_TRUE(read.has_value()) << TextOf(read.error());
        ASSERT_TRUE(table.result.has_value());
        ExpectSameBreakdown(table.result->breakdown, limit);
    }

    TEST(MahjongOnlineTableTest, OnlyTheWinnersBreakdownIsReadAndADrawnHandReadsNone) {
        const String view = SetAt(WonView(3, ScoredWin(true)), "result/seats/0/breakdown", "\"not read\"");
        OnlineTable table;
        ASSERT_TRUE(ReadTexts(view, ActionsWithEverything(), table).has_value());
        ASSERT_TRUE(table.result.has_value());
        EXPECT_FALSE(table.result->breakdown.lines.empty());

        String drawn = RichHandOverView();
        drawn = SetAt(drawn, "result/kind", "\"drawn\"");
        drawn = SetAt(drawn, "result/winner", "null");
        drawn = SetAt(drawn, "result/winningTile", "null");
        drawn = SetAt(drawn, "result/source", "null");
        for (int seat = 0; seat < kSeatCount; ++seat) {
            drawn = SetAt(drawn, Format("result/seats/{}/breakdown", seat), "\"not read\"");
        }
        ASSERT_TRUE(ReadTexts(drawn, ActionsWithEverything(), table).has_value());
        ASSERT_TRUE(table.result.has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoreBreakdown{});
    }

    TEST(MahjongOnlineTableTest, ABreakdownThatDoesNotReadIsRefusedWithTheKeyAndTheLastGoodTableStays) {
        const String actions = ActionsWithEverything();
        const String won = WonView(2, ScoredWin(true));
        const auto inside = [](StringView member) {
            String path = "result/seats/2/breakdown";
            if (!member.empty()) {
                path += "/";
                path.append(member.data(), member.size());
            }
            return path;
        };
        const auto refuse = [&](const char* key, const String& what, const String& view) { ExpectRefused(view, actions, key, OnlineViewErrorKind::Malformed, what); };
        const auto set = [&](StringView member, StringView raw) { return SetAt(won, inside(member), raw); };
        const auto erase = [&](StringView member) { return EraseAt(won, inside(member)); };
        refuse("lines[1].kind", "an unknown kind", set("lines/1/kind", "\"Bogus\""));
        refuse("lines[0].kind", "a kind that is not a string", set("lines/0/kind", Format("{}", kWrongNumber)));
        refuse("lines[0].points", "negative points", set("lines/0/points", "-1"));
        refuse("lines[0].doubles", "negative doubles", set("lines/0/doubles", "-1"));
        refuse("lines[0].tile", "a tile that is not one", set("lines/0/tile", "\"9z\""));
        refuse("lines[0].tile", "a tile that is missing", erase("lines/0/tile"));
        refuse("lines", "a list that is not one", set("lines", "{}"));
        refuse("lines", "too many lines", ResizedList(won, inside("lines"), static_cast<size_t>(kViewMaxScoreLines) + 1));
        refuse("points", "negative total", set("points", "-1"));
        refuse("raw", "raw missing", erase("raw"));
        refuse("score", "score of the wrong type", set("score", "\"x\""));
        refuse("limitHand", "an unknown limit hand", set("limitHand", "\"Bogus\""));
        refuse("limitHand", "limitHand missing", erase("limitHand"));
        refuse("won", "won is false for the winner", set("won", "false"));
        refuse("won", "won is not a boolean", set("won", "1"));

        refuse("seats[2].breakdown", "no breakdown of the winner", erase(""));
        refuse("seats[2].breakdown", "a breakdown that is not an object", set("", "[]"));
    }

    TEST(MahjongOnlineTableTest, AWinWithNoWinnerIsRefusedAndTheMostLinesOfAHandRead) {
        ExpectRefused(SetAt(WonView(2, ScoredWin(true)), "result/winner", "null"), ActionsWithEverything(), "winner", OnlineViewErrorKind::Malformed, "a win with no winner");

        const String full = ResizedList(WonView(2, ScoredWin(true)), "result/seats/2/breakdown/lines", static_cast<size_t>(kViewMaxScoreLines));
        OnlineTable table;
        ASSERT_TRUE(ReadTexts(full, ActionsWithEverything(), table).has_value());
        ASSERT_TRUE(table.result.has_value());
        EXPECT_EQ(table.result->breakdown.lines.size(), static_cast<size_t>(kViewMaxScoreLines));
    }

    TEST(MahjongOnlineTableTest, AnotherReadReplacesTheLinesOfTheEarlierOne) {
        OnlineTable table;
        OnlineTable scratch;
        ASSERT_TRUE(ReadTexts(WonView(2, ScoredWin(true)), ActionsWithEverything(), table, scratch).has_value());
        ASSERT_TRUE(ReadTexts(WonView(0, ScoredLimitHand()), ActionsWithEverything(), table, scratch).has_value());
        ASSERT_TRUE(table.result.has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoredLimitHand());
        ASSERT_TRUE(ReadTexts(WonView(1, ScoredWin(false)), ActionsWithEverything(), table, scratch).has_value());
        ASSERT_TRUE(table.result.has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoredWin(false));
    }

    TEST(MahjongOnlineTableTest, AFinishedHandWithoutAResultIsRefusedAndAPlayedOneIgnoresIt) {
        ExpectRefused(EraseAt(RichHandOverView(), "result"), ActionsWithEverything(), "result", OnlineViewErrorKind::Malformed, "hand_over without result");

        MahjongSeatedGame game = Started();
        const String finishedView = RichHandOverView();
        const String playing = SetAt(ViewTextOf(game, 0), "result", String(NodeAt(ParsedDoc(finishedView), "result").Raw()));
        OnlineTable table;
        ASSERT_TRUE(ReadTexts(playing, ActionsTextOf(game, 0), table).has_value());
        EXPECT_FALSE(table.result.has_value()) << "a playing hand shows no result, whatever a server adds";
    }

    TEST(MahjongOnlineTableTest, ARefusedReadLeavesTheScratchUsableForTheNextGoodOne) {
        MahjongSeatedGame game = Started();
        OnlineTable table;
        OnlineTable scratch;
        const String broken = SetAt(ViewTextOf(game, 0), "seats/2/melds", "5");
        ASSERT_FALSE(ReadTexts(broken, ActionsTextOf(game, 0), table, scratch).has_value());
        EXPECT_EQ(table.version, 0u);
        ASSERT_TRUE(ReadTexts(ViewTextOf(game, 0), ActionsTextOf(game, 0), table, scratch).has_value());
        ExpectMatchesModel(table, game, 0);
    }

}  // namespace BECore::Mahjong::Tests
