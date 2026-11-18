#include <BECore/Control/Json.h>
#include <Common/Printers.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineTable.h>
#include <cctype>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint64_t kSeed = 11;
        constexpr int kStepLimit = 20000;
        constexpr int kCheckEvery = 9;
        constexpr int kProbedSeeds = 3;
        constexpr int kWrongNumber = 7;
        constexpr const char* kWrongText = "x";

        Json Parse(const char* text) {
            return ParseJson(text).value();
        }

        String Dump(const Json& json) {
            const String text = DumpJson(json);
            return String(text.c_str(), text.size());
        }

        MahjongSeatedGame Started(uint64_t seed = kSeed) {
            MahjongSeatedGame game;
            EXPECT_TRUE(game.Start(seed, Parse("{\"hands\": 8, \"level\": 1}")).has_value());
            return game;
        }

        bool PhaseIs(const MahjongSeatedGame& game, SessionPhase phase) {
            return PhaseOfMatch(game.GetMatch()) == phase;
        }

        bool StepOnce(MahjongSeatedGame& game) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                if (const Optional<Json> action = game.ChooseComputerAction(seat)) {
                    const auto done = game.PerformSeatAction(seat, *action);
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

        Json ViewJson(const MahjongSeatedGame& game, int seat) {
            return game.GetSeatView(seat).value();
        }

        Json ActionsJson(const MahjongSeatedGame& game, int seat) {
            return game.GetSeatActions(seat).value();
        }

        std::expected<void, OnlineViewError> ReadSeat(const MahjongSeatedGame& game, int seat, OnlineTable& table) {
            return ReadOnlineView(ViewJson(game, seat), ActionsJson(game, seat), table);
        }

        String TextOf(const OnlineViewError& error) {
            return String(error.text.c_str(), error.text.size());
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

            const Json listed = ActionsJson(game, seat);
            ASSERT_EQ(table.actions.size(), listed.size());
            for (size_t index = 0; index < listed.size(); ++index) {
                const ControlAction& action = table.actions[index];
                EXPECT_EQ(action.nextHand ? NextHandActionToJson() : ActionToJson(action.hand), listed[index]) << "actions[" << index << "]";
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
            Lap(model, "Wd Gd Nw", {kSeat2});
            EXPECT_EQ(model.CurrentSeat(), kSeat3);
            EXPECT_TRUE(model.Discard(kSeat3, T("4p")).has_value());
            return model;
        }

        HandModel ConcealedKongModel() {
            return MakeModel(SpecOf("Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd", "Ew"));
        }

        void Perform(MahjongSeatedGame& game, int seat, const char* action) {
            const auto done = game.PerformSeatAction(seat, Parse(action));
            ASSERT_TRUE(done.has_value()) << action << ": " << (done ? "" : done.error().message.c_str());
        }

        /// A finished hand with a meld in two places, a key at every level that a reader reads, and `result`.
        Json RichHandOverView() {
            MahjongSeatedGame game = Started();
            EXPECT_TRUE(PhaseIs(game, SessionPhase::Playing));
            for (int step = 0; step < kStepLimit && PhaseIs(game, SessionPhase::Playing); ++step) {
                if (!StepOnce(game)) {
                    break;
                }
            }
            Json view = ViewJson(game, 0);
            const Json meld = Parse("{\"kind\":\"pung\",\"tiles\":[\"1p\",\"1p\",\"1p\"],\"concealed\":false,\"from\":2,\"fromDiscard\":true,\"claimed\":\"1p\"}");
            view["seats"][1]["melds"].push_back(meld);
            view["result"]["seats"][0]["melds"].push_back(meld);
            view["result"]["seats"][3]["bonus"].push_back("F1");
            view["seats"][2]["bonus"].push_back("T2");
            if (view["discards"].empty()) {
                view["discards"].push_back(Parse("{\"tile\":\"9s\",\"seat\":3}"));
            }
            return view;
        }

        Json ActionsWithEverything() {
            return Parse("[{\"type\":\"discard\",\"tile\":\"1p\",\"declareCalling\":true},{\"type\":\"win\"},{\"type\":\"claim\",\"claim\":\"chow\",\"first\":\"3p\"},"
                         "{\"type\":\"pass\"},{\"type\":\"next_hand\"}]");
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

        /// The finished hand of `RichHandOverView` as a win by @p winner (a self-draw of 5p) with @p breakdown for the winner.
        Json WonView(Seat winner, const ScoreBreakdown& breakdown) {
            Json view = RichHandOverView();
            Json& result = view["result"];
            result["kind"] = "win";
            result["source"] = "self_draw";
            result["winner"] = winner;
            result["winningTile"] = "5p";
            result["seats"][static_cast<size_t>(winner)]["breakdown"] = BreakdownToJson(breakdown);
            return view;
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

        Json* At(Json& root, const String& path) {
            Json* node = &root;
            size_t start = 0;
            while (start <= path.size() && node != nullptr) {
                const size_t end = path.find('/', start);
                const String step = path.substr(start, end == String::npos ? String::npos : end - start);
                if (node->is_array()) {
                    size_t index = 0;
                    const auto parsed = std::from_chars(step.data(), step.data() + step.size(), index);
                    if (parsed.ec != std::errc()) {
                        return nullptr;
                    }
                    node = index < node->size() ? &(*node)[index] : nullptr;
                } else if (node->is_object()) {
                    const auto found = node->find(step.c_str());
                    node = found == node->end() ? nullptr : &*found;
                } else {
                    return nullptr;
                }
                if (end == String::npos) {
                    break;
                }
                start = end + 1;
            }
            return node;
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
        void ExpectRefused(const Json& view, const Json& actions, const String& key, OnlineViewErrorKind kind, const String& what) {
            SCOPED_TRACE(what);
            OnlineTable table;
            const Json good = RichHandOverView();
            ASSERT_TRUE(ReadOnlineView(good, ActionsWithEverything(), table).has_value());
            const String before = Describe(table);
            const auto read = ReadOnlineView(view, actions, table);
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
            PlayToHandOver(game, [](const MahjongSeatedGame& at) { ExpectEverySeatMatches(at); });
            ExpectEverySeatMatches(game);
            ASSERT_TRUE(game.PerformSeatAction(2, Parse("{\"type\":\"next_hand\"}")).has_value());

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

        PlayToHandOver(game, [](const MahjongSeatedGame&) {});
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
        Perform(game, kSeat0, "{\"type\":\"concealed_kong\",\"tile\":\"Ew\"}");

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

        Perform(game, kSeat0, "{\"type\":\"pass\"}");
        Perform(game, kSeat2, "{\"type\":\"pass\"}");
        Perform(game, kSeat1, "{\"type\":\"claim\",\"claim\":\"pung\"}");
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
        ASSERT_TRUE(ReadOnlineView(RichHandOverView(), ActionsWithEverything(), table).has_value());
        ASSERT_EQ(table.actions.size(), 5u);
        EXPECT_EQ(table.actions[0].hand, HandAction::MakeDiscard(T("1p"), true));
        EXPECT_EQ(table.actions[1].hand, HandAction::MakeDeclareWin());
        EXPECT_EQ(table.actions[2].hand, HandAction::MakeClaim(ClaimKind::Chow, T("3p")));
        EXPECT_EQ(table.actions[3].hand, HandAction::MakePass());
        EXPECT_TRUE(table.actions[4].nextHand);
    }

    TEST(MahjongOnlineTableTest, UnknownKeysAreIgnoredSoThatANewerServerStillReads) {
        Json view = RichHandOverView();
        view["extra"] = 1;
        view["turn"]["extra"] = Json::array();
        view["seats"][0]["extra"] = "x";
        view["seats"][1]["melds"][0]["extra"] = true;
        view["result"]["extra"] = 1;
        view["result"]["seats"][0]["breakdown"] = Json::object();
        OnlineTable table;
        const auto read = ReadOnlineView(view, ActionsWithEverything(), table);
        EXPECT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error()));
    }

    TEST(MahjongOnlineTableTest, TheRoomsHintsSettingIsReadAsTheHostChoseIt) {
        for (const bool allowed : {true, false}) {
            MahjongSeatedGame game;
            ASSERT_TRUE(game.Start(kSeed, Parse(allowed ? "{\"hands\": 8, \"level\": 1, \"hintsAllowed\": true}" : "{\"hands\": 8, \"level\": 1, \"hintsAllowed\": false}")).has_value());
            for (int seat = 0; seat < kSeatCount; ++seat) {
                OnlineTable table;
                ASSERT_TRUE(ReadSeat(game, seat, table).has_value());
                EXPECT_EQ(table.hintsAllowed, allowed) << "seat " << seat;
            }
        }
    }

    TEST(MahjongOnlineTableTest, ASettingThatIsMissingOrMalformedReadsAsNotAllowedAndTheTableIsRead) {
        MahjongSeatedGame game;
        ASSERT_TRUE(game.Start(kSeed, Parse("{\"hands\": 8, \"level\": 1, \"hintsAllowed\": true}")).has_value());
        const Json actions = ActionsJson(game, 0);
        OnlineTable table;
        OnlineTable scratch;
        ASSERT_TRUE(ReadOnlineView(ViewJson(game, 0), actions, table, scratch).has_value());
        ASSERT_TRUE(table.hintsAllowed);

        // each of these is read into the pair that held `true`: nothing of the earlier read survives
        Json missing = ViewJson(game, 0);
        missing.erase("hintsAllowed");
        Vector<Json> views{missing};
        for (const Json& wrong : {Json("true"), Json(1), Json(0), Json(nullptr), Json::array(), Json::object()}) {
            Json view = ViewJson(game, 0);
            view["hintsAllowed"] = wrong;
            views.push_back(view);
        }
        for (const Json& view : views) {
            ASSERT_TRUE(ReadOnlineView(ViewJson(game, 0), actions, table, scratch).has_value());
            ASSERT_TRUE(table.hintsAllowed);
            const auto read = ReadOnlineView(view, actions, table, scratch);
            ASSERT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error())) << " " << Dump(view["hintsAllowed"]);
            EXPECT_FALSE(table.hintsAllowed) << Dump(view);
            EXPECT_EQ(table.seat, 0);
            EXPECT_EQ(table.hand.size(), ViewJson(game, 0)["hand"].size());
        }
    }

    TEST(MahjongOnlineTableTest, TheHandActionsOfATableAreTheServersListWithoutTheReadyCheckAndKeepTheCapacity) {
        OnlineTable table;
        ASSERT_TRUE(ReadOnlineView(RichHandOverView(), ActionsWithEverything(), table).has_value());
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
        ASSERT_TRUE(ReadOnlineView(RichHandOverView(), ActionsWithEverything(), table).has_value());
        ListHandActions(table, list);
        EXPECT_EQ(list.size(), 4u);
        EXPECT_EQ(list.capacity(), capacity);
    }

    TEST(MahjongOnlineTableTest, ReadingAgainKeepsTheCapacityOfTheLists) {
        MahjongSeatedGame game = Started();
        OnlineTable table;
        OnlineTable scratch;
        const auto readOnce = [&] { ASSERT_TRUE(ReadOnlineView(ViewJson(game, 0), ActionsJson(game, 0), table, scratch).has_value()); };
        PlayToHandOver(game, [](const MahjongSeatedGame&) {});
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
        ASSERT_TRUE(ReadOnlineView(ViewJson(fresh, 0), ActionsJson(fresh, 0), table, scratch).has_value());
        EXPECT_GE(table.discards.capacity(), discardCapacity);
        EXPECT_GE(table.hand.capacity(), handCapacity);
        EXPECT_TRUE(table.discards.empty());
    }

    // ----- hostile and broken input -----

    TEST(MahjongOnlineTableTest, AFormatThatIsMissingOrNotOursIsAFormatErrorNamingTheKey) {
        const Json actions = ActionsWithEverything();
        Json missing = RichHandOverView();
        missing.erase("format");
        ExpectRefused(missing, actions, "format", OnlineViewErrorKind::Format, "missing");
        for (const Json& wrong : {Json(0), Json(kOnlineViewFormat + 1), Json("1"), Json(1.5), Json(nullptr), Json::array()}) {
            Json view = RichHandOverView();
            view["format"] = wrong;
            ExpectRefused(view, actions, "format", OnlineViewErrorKind::Format, "format " + Dump(wrong));
        }
        ExpectRefused(Json::object(), actions, "format", OnlineViewErrorKind::Format, "the view before the start");
    }

    TEST(MahjongOnlineTableTest, AViewThatIsNotAnObjectAndActionsThatAreNotAListAreRefused) {
        for (const Json& wrong : {Json(5), Json("x"), Json::array(), Json(nullptr)}) {
            ExpectRefused(wrong, ActionsWithEverything(), "view", OnlineViewErrorKind::Malformed, "view " + Dump(wrong));
        }
        for (const Json& wrong : {Json::object(), Json("x"), Json(nullptr), Json(3)}) {
            ExpectRefused(RichHandOverView(), wrong, "actions", OnlineViewErrorKind::Malformed, "actions " + Dump(wrong));
        }
    }

    TEST(MahjongOnlineTableTest, AnActionThatDoesNotParseNamesItsIndex) {
        Json actions = ActionsWithEverything();
        actions[2] = Parse("{\"type\":\"claim\",\"claim\":\"chow\"}");
        ExpectRefused(RichHandOverView(), actions, "actions[2]", OnlineViewErrorKind::Malformed, "a chow with no first tile");
        actions = ActionsWithEverything();
        actions[0] = Parse("{\"type\":\"dance\"}");
        ExpectRefused(RichHandOverView(), actions, "actions[0]", OnlineViewErrorKind::Malformed, "an unknown type");
        actions = ActionsWithEverything();
        actions[1] = 5;
        ExpectRefused(RichHandOverView(), actions, "actions[1]", OnlineViewErrorKind::Malformed, "not an object");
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
        const Json good = RichHandOverView();
        for (const char* path : kPaths) {
            const String where = path;
            const String named = NamedPath(where);
            Json copy = good;
            Json* node = At(copy, where);
            ASSERT_NE(node, nullptr) << where;
            const bool isObject = node->is_object();

            Json wrong = copy;
            *At(wrong, where) = isObject ? Json(kWrongNumber) : Json::object();
            ExpectRefused(wrong, ActionsWithEverything(), named, OnlineViewErrorKind::Malformed, "wrong type at " + where);

            const size_t cut = where.find_last_of('/');
            const String parentPath = cut == String::npos ? "" : where.substr(0, cut);
            const String last = cut == String::npos ? where : where.substr(cut + 1);
            Json* parent = parentPath.empty() ? &copy : At(copy, parentPath);
            ASSERT_NE(parent, nullptr) << where;
            if (parent->is_object()) {
                parent->erase(last.c_str());
                ExpectRefused(copy, ActionsWithEverything(), named, OnlineViewErrorKind::Malformed, "missing " + where);
            }
        }
    }

    TEST(MahjongOnlineTableTest, ABadTileASeatOutOfRangeAndANegativeCountAreRefusedWithTheKey) {
        const Json actions = ActionsWithEverything();
        const auto refuse = [&](const String& path, const Json& value) {
            Json view = RichHandOverView();
            Json* node = At(view, path);
            ASSERT_NE(node, nullptr) << path;
            *node = value;
            ExpectRefused(view, actions, NamedPath(path), OnlineViewErrorKind::Malformed, path + " = " + Dump(value));
        };
        for (const char* tile : {"9z", "", "0p", "10p", "Zz", "1P", "5p "}) {
            refuse("hand/0", tile);
            refuse("seats/2/bonus/0", tile);
            refuse("discards/0/tile", tile);
            refuse("seats/1/melds/0/tiles/2", tile);
            refuse("seats/1/melds/0/claimed", tile);
            refuse("result/seats/1/concealed/0", tile);
            refuse("turn/pendingTile", tile);
        }
        for (const Json& seat : {Json(4), Json(-1), Json(kSeatCount * 2), Json(1.5)}) {
            refuse("seat", seat);
            refuse("east", seat);
            refuse("discards/0/seat", seat);
            refuse("seats/1/melds/0/from", seat);
            refuse("turn/current", seat);
            refuse("result/from", seat);
        }
        refuse("result/winner", -1);
        for (const char* count : {"wall", "handsPlayed", "handsTotal", "version", "seats/0/concealedCount", "seats/1/concealedKongs", "seats/2/discardCount"}) {
            refuse(count, -1);
        }
        refuse("phase", "playing_on");
        refuse("turn/phase", "wait");
        refuse("seats/1/melds/0/kind", "quad");
        refuse("result/kind", "tie");
        refuse("result/source", "wish");
        refuse("seatWind", "Up");
    }

    TEST(MahjongOnlineTableTest, ListsOfTheWrongLengthAreRefusedWithTheKey) {
        const Json actions = ActionsWithEverything();
        const auto refuse = [&](const std::function<void(Json&)>& change, const String& key) {
            Json view = RichHandOverView();
            change(view);
            ExpectRefused(view, actions, key, OnlineViewErrorKind::Malformed, key);
        };
        refuse([](Json& view) { view["seats"].erase(view["seats"].begin()); }, "seats");
        refuse([](Json& view) { view["ready"].push_back(true); }, "ready");
        refuse([](Json& view) { view["result"]["seats"].erase(view["result"]["seats"].begin()); }, "result.seats");
        refuse([](Json& view) { view["result"]["scores"].push_back(0); }, "result.scores");
        refuse([](Json& view) { view["seats"][1]["melds"][0]["tiles"].push_back("1p"); }, "seats[1].melds[0].tiles");
        refuse([](Json& view) { view["seats"][1]["melds"][0]["kind"] = "kong"; }, "seats[1].melds[0].tiles");
    }

    namespace {

        void ExpectReads(const Json& view, const String& what) {
            SCOPED_TRACE(what);
            OnlineTable table;
            const auto read = ReadOnlineView(view, ActionsWithEverything(), table);
            EXPECT_TRUE(read.has_value()) << (read ? "" : TextOf(read.error()).c_str());
        }

        /// @p path set to @p value in the finished hand of `RichHandOverView`, handsTotal 16 unless the change says otherwise.
        Json WithValue(const String& path, const Json& value) {
            Json view = RichHandOverView();
            view["handsTotal"] = kFullMatchHands;
            view["handsPlayed"] = 1;
            Json* node = At(view, path);
            EXPECT_NE(node, nullptr) << path;
            if (node != nullptr) {
                *node = value;
            }
            return view;
        }

        void Grow(Json& list, size_t size, const char* tile) {
            while (list.size() < size) {
                list.push_back(tile);
            }
            while (list.size() > size) {
                list.erase(list.end() - 1);
            }
        }

    }  // namespace

    TEST(MahjongOnlineTableTest, CountsBeyondWhatTheRulesAllowAreRefusedWithTheKey) {
        const Json actions = ActionsWithEverything();
        constexpr int kMostSeen = std::numeric_limits<int>::max();
        const struct {
            const char* path;
            int bound;
        } kCounts[] = {
            {"seats/0/concealedCount", kViewMaxConcealed}, {"seats/1/concealedKongs", kViewMaxMelds}, {"seats/2/discardCount", kViewMaxPile}, {"wall", kViewMaxPile}, {"handsPlayed", kFullMatchHands}};
        for (const auto& count : kCounts) {
            ExpectReads(WithValue(count.path, count.bound), String(count.path) + " at the bound");
            for (const int beyond : {count.bound + 1, kMostSeen}) {
                ExpectRefused(WithValue(count.path, beyond), actions, NamedPath(count.path), OnlineViewErrorKind::Malformed, Format("{} = {}", count.path, beyond));
            }
        }
    }

    TEST(MahjongOnlineTableTest, AMatchHasEightOrSixteenHandsAndNoMoreAreLeftToPlayThanThat) {
        const Json actions = ActionsWithEverything();
        for (const int total : {kShortMatchHands, kFullMatchHands}) {
            Json view = WithValue("handsTotal", total);
            view["handsPlayed"] = total;
            ExpectReads(view, Format("all hands played of {}", total));
        }
        for (const int total : {0, 1, kShortMatchHands - 1, kShortMatchHands + 1, kFullMatchHands - 1, kFullMatchHands + 1, std::numeric_limits<int>::max(), -1}) {
            ExpectRefused(WithValue("handsTotal", total), actions, "handsTotal", OnlineViewErrorKind::Malformed, Format("handsTotal = {}", total));
        }
        Json past = WithValue("handsTotal", kShortMatchHands);
        past["handsPlayed"] = kShortMatchHands + 1;
        ExpectRefused(past, actions, "handsPlayed", OnlineViewErrorKind::Malformed, "more hands played than in the match");
    }

    TEST(MahjongOnlineTableTest, ListsLongerThanARoomsTableCanHoldAreRefusedWithTheKey) {
        const Json actions = ActionsWithEverything();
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
            Json atBound = RichHandOverView();
            Grow(*At(atBound, list.path), list.bound, list.item);
            if (String(list.path) == "discards") {
                for (Json& entry : atBound["discards"]) {
                    entry = Parse("{\"tile\":\"9s\",\"seat\":3}");
                }
            }
            ExpectReads(atBound, String(list.name) + " at the bound");
            Json beyond = atBound;
            Json* node = At(beyond, list.path);
            node->push_back(String(list.path) == "discards" ? Parse("{\"tile\":\"9s\",\"seat\":3}") : Json(list.item));
            ExpectRefused(beyond, actions, list.name, OnlineViewErrorKind::Malformed, String(list.name) + " beyond the bound");
        }
        const Json meld = Parse("{\"kind\":\"pung\",\"tiles\":[\"1p\",\"1p\",\"1p\"],\"concealed\":false,\"from\":2,\"fromDiscard\":true,\"claimed\":\"1p\"}");
        for (const char* path : {"seats/1/melds", "result/seats/0/melds"}) {
            Json view = RichHandOverView();
            Json& melds = *At(view, path);
            while (melds.size() < static_cast<size_t>(kViewMaxMelds)) {
                melds.push_back(meld);
            }
            ExpectReads(view, String(path) + " at the bound");
            melds.push_back(meld);
            ExpectRefused(view, actions, NamedPath(path), OnlineViewErrorKind::Malformed, String(path) + " beyond the bound");
        }
    }

    TEST(MahjongOnlineTableTest, ARunningHandNeedsTheSeatThatActsAndAFinishedTurnDoesNot) {
        MahjongSeatedGame game = Started();
        const Json good = ViewJson(game, 0);
        ASSERT_TRUE(good["turn"]["current"].is_number()) << "the start of a hand names the seat that acts";
        const Json actions = ActionsJson(game, 0);
        for (const char* phase : {"discard", "claim", "rob_kong"}) {
            Json view = good;
            view["turn"]["phase"] = phase;
            ExpectReads(view, phase);
            view["turn"]["current"] = nullptr;
            ExpectRefused(view, actions, "turn.current", OnlineViewErrorKind::Malformed, String("playing, ") + phase + ", nobody acts");
        }
        Json finished = good;
        finished["turn"]["phase"] = "finished";
        finished["turn"]["current"] = nullptr;
        ExpectReads(finished, "playing, finished");

        Json over = RichHandOverView();
        over["turn"]["phase"] = "discard";
        over["turn"]["current"] = nullptr;
        ExpectReads(over, "a view of a finished session says nothing about the turn");
    }

    TEST(MahjongOnlineTableTest, AWinOnADiscardNeedsTheWinningTileInTheWinnersHand) {
        const Json actions = ActionsWithEverything();
        Json win = RichHandOverView();
        Json& result = win["result"];
        result["kind"] = "win";
        result["source"] = "discard";
        result["winner"] = 2;
        result["winningTile"] = "7s";
        result["seats"][2]["concealed"] = Parse("[\"1p\",\"7s\",\"7s\"]");
        result["seats"][2]["breakdown"] = BreakdownToJson(ScoredWin(false));
        ExpectReads(win, "the winner holds the tile");

        Json other = win;
        other["result"]["seats"][2]["concealed"] = Parse("[\"1p\",\"8s\"]");
        ExpectRefused(other, actions, "winningTile", OnlineViewErrorKind::Malformed, "the winner lacks the winning tile");

        Json elsewhere = win;
        elsewhere["result"]["seats"][2]["concealed"] = Parse("[\"1p\"]");
        elsewhere["result"]["seats"][1]["concealed"] = Parse("[\"7s\"]");
        ExpectRefused(elsewhere, actions, "winningTile", OnlineViewErrorKind::Malformed, "another seat holds the tile");

        Json nobody = win;
        nobody["result"]["winner"] = nullptr;
        ExpectRefused(nobody, actions, "winner", OnlineViewErrorKind::Malformed, "a win with no winner");

        Json selfDraw = other;
        selfDraw["result"]["source"] = "self_draw";
        ExpectReads(selfDraw, "only a win on a discard is held to the tile");
    }

    // ----- the winner's breakdown -----

    TEST(MahjongOnlineTableTest, TheWinnersBreakdownReadsAsTheServerWroteIt) {
        for (const bool calling : {false, true}) {
            const ScoreBreakdown scored = ScoredWin(calling);
            ASSERT_EQ(CountLines(scored, ScoreKind::CallingFirstHand), calling ? 1 : 0);
            OnlineTable table;
            const auto read = ReadOnlineView(WonView(2, scored), ActionsWithEverything(), table);
            ASSERT_TRUE(read.has_value()) << TextOf(read.error());
            ExpectSameBreakdown(table.result->breakdown, scored);
        }
        const ScoreBreakdown limit = ScoredLimitHand();
        ASSERT_TRUE(limit.limitHand.has_value());
        OnlineTable table;
        const auto read = ReadOnlineView(WonView(1, limit), ActionsWithEverything(), table);
        ASSERT_TRUE(read.has_value()) << TextOf(read.error());
        ExpectSameBreakdown(table.result->breakdown, limit);
    }

    TEST(MahjongOnlineTableTest, OnlyTheWinnersBreakdownIsReadAndADrawnHandReadsNone) {
        Json view = WonView(3, ScoredWin(true));
        view["result"]["seats"][0]["breakdown"] = "not read";
        OnlineTable table;
        ASSERT_TRUE(ReadOnlineView(view, ActionsWithEverything(), table).has_value());
        EXPECT_FALSE(table.result->breakdown.lines.empty());

        Json drawn = RichHandOverView();
        drawn["result"]["kind"] = "drawn";
        drawn["result"]["winner"] = nullptr;
        drawn["result"]["winningTile"] = nullptr;
        drawn["result"]["source"] = nullptr;
        for (Json& seat : drawn["result"]["seats"]) {
            seat["breakdown"] = "not read";
        }
        ASSERT_TRUE(ReadOnlineView(drawn, ActionsWithEverything(), table).has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoreBreakdown{});
    }

    TEST(MahjongOnlineTableTest, ABreakdownThatDoesNotReadIsRefusedWithTheKeyAndTheLastGoodTableStays) {
        const Json actions = ActionsWithEverything();
        const auto refuse = [&](const char* key, const String& what, const auto& change) {
            Json view = WonView(2, ScoredWin(true));
            change(view["result"]["seats"][2]["breakdown"]);
            ExpectRefused(view, actions, key, OnlineViewErrorKind::Malformed, what);
        };
        refuse("lines[1].kind", "an unknown kind", [](Json& breakdown) { breakdown["lines"][1]["kind"] = "Bogus"; });
        refuse("lines[0].kind", "a kind that is not a string", [](Json& breakdown) { breakdown["lines"][0]["kind"] = kWrongNumber; });
        refuse("lines[0].points", "negative points", [](Json& breakdown) { breakdown["lines"][0]["points"] = -1; });
        refuse("lines[0].doubles", "negative doubles", [](Json& breakdown) { breakdown["lines"][0]["doubles"] = -1; });
        refuse("lines[0].tile", "a tile that is not one", [](Json& breakdown) { breakdown["lines"][0]["tile"] = "9z"; });
        refuse("lines[0].tile", "a tile that is missing", [](Json& breakdown) { breakdown["lines"][0].erase("tile"); });
        refuse("lines", "a list that is not one", [](Json& breakdown) { breakdown["lines"] = Json::object(); });
        refuse("lines", "too many lines", [](Json& breakdown) {
            while (breakdown["lines"].size() <= static_cast<size_t>(kViewMaxScoreLines)) {
                breakdown["lines"].push_back(breakdown["lines"][0]);
            }
        });
        refuse("points", "negative total", [](Json& breakdown) { breakdown["points"] = -1; });
        refuse("raw", "raw missing", [](Json& breakdown) { breakdown.erase("raw"); });
        refuse("score", "score of the wrong type", [](Json& breakdown) { breakdown["score"] = "x"; });
        refuse("limitHand", "an unknown limit hand", [](Json& breakdown) { breakdown["limitHand"] = "Bogus"; });
        refuse("limitHand", "limitHand missing", [](Json& breakdown) { breakdown.erase("limitHand"); });
        refuse("won", "won is false for the winner", [](Json& breakdown) { breakdown["won"] = false; });
        refuse("won", "won is not a boolean", [](Json& breakdown) { breakdown["won"] = 1; });

        Json missing = WonView(2, ScoredWin(true));
        missing["result"]["seats"][2].erase("breakdown");
        ExpectRefused(missing, actions, "seats[2].breakdown", OnlineViewErrorKind::Malformed, "no breakdown of the winner");
        Json notObject = WonView(2, ScoredWin(true));
        notObject["result"]["seats"][2]["breakdown"] = Json::array();
        ExpectRefused(notObject, actions, "seats[2].breakdown", OnlineViewErrorKind::Malformed, "a breakdown that is not an object");
    }

    TEST(MahjongOnlineTableTest, AWinWithNoWinnerIsRefusedAndTheMostLinesOfAHandRead) {
        Json nobody = WonView(2, ScoredWin(true));
        nobody["result"]["winner"] = nullptr;
        ExpectRefused(nobody, ActionsWithEverything(), "winner", OnlineViewErrorKind::Malformed, "a win with no winner");

        Json full = WonView(2, ScoredWin(true));
        Json& lines = full["result"]["seats"][2]["breakdown"]["lines"];
        while (lines.size() < static_cast<size_t>(kViewMaxScoreLines)) {
            lines.push_back(lines[0]);
        }
        OnlineTable table;
        ASSERT_TRUE(ReadOnlineView(full, ActionsWithEverything(), table).has_value());
        EXPECT_EQ(table.result->breakdown.lines.size(), static_cast<size_t>(kViewMaxScoreLines));
    }

    TEST(MahjongOnlineTableTest, AnotherReadReplacesTheLinesOfTheEarlierOne) {
        OnlineTable table;
        OnlineTable scratch;
        ASSERT_TRUE(ReadOnlineView(WonView(2, ScoredWin(true)), ActionsWithEverything(), table, scratch).has_value());
        ASSERT_TRUE(ReadOnlineView(WonView(0, ScoredLimitHand()), ActionsWithEverything(), table, scratch).has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoredLimitHand());
        ASSERT_TRUE(ReadOnlineView(WonView(1, ScoredWin(false)), ActionsWithEverything(), table, scratch).has_value());
        ExpectSameBreakdown(table.result->breakdown, ScoredWin(false));
    }

    TEST(MahjongOnlineTableTest, AFinishedHandWithoutAResultIsRefusedAndAPlayedOneIgnoresIt) {
        Json view = RichHandOverView();
        view.erase("result");
        ExpectRefused(view, ActionsWithEverything(), "result", OnlineViewErrorKind::Malformed, "hand_over without result");

        MahjongSeatedGame game = Started();
        Json playing = ViewJson(game, 0);
        playing["result"] = RichHandOverView()["result"];
        OnlineTable table;
        ASSERT_TRUE(ReadOnlineView(playing, ActionsJson(game, 0), table).has_value());
        EXPECT_FALSE(table.result.has_value()) << "a playing hand shows no result, whatever a server adds";
    }

    TEST(MahjongOnlineTableTest, ARefusedReadLeavesTheScratchUsableForTheNextGoodOne) {
        MahjongSeatedGame game = Started();
        OnlineTable table;
        OnlineTable scratch;
        Json broken = ViewJson(game, 0);
        broken["seats"][2]["melds"] = 5;
        ASSERT_FALSE(ReadOnlineView(broken, ActionsJson(game, 0), table, scratch).has_value());
        EXPECT_EQ(table.version, 0u);
        ASSERT_TRUE(ReadOnlineView(ViewJson(game, 0), ActionsJson(game, 0), table, scratch).has_value());
        ExpectMatchesModel(table, game, 0);
    }

}  // namespace BECore::Mahjong::Tests
