#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/** The JSON helpers shared by the control API, the match log, the tools and the room (`MahjongWireJson.h`). */
namespace BECore::Mahjong::Tests {

    namespace {

        /// The wire names of `table` in the order of the enum, as one text.
        template <typename TEnum, size_t N>
        String NamesOf(const NamedValue<TEnum> (&table)[N]) {
            String names;
            for (const TEnum value : EnumUtils<TEnum>::Values()) {
                const StringView name = NameOf(table, value, "?");
                names += names.empty() ? "" : " ";
                names.append(name.data(), name.size());
            }
            return names;
        }

        /// Every enumerator has exactly one row and a name reads back as its value.
        template <typename TEnum, size_t N>
        void ExpectOneRowPerEnumerator(const NamedValue<TEnum> (&table)[N]) {
            EXPECT_EQ(N, EnumUtils<TEnum>::Values().size());
            for (const TEnum value : EnumUtils<TEnum>::Values()) {
                size_t rows = 0;
                for (const NamedValue<TEnum>& row : table) {
                    rows += row.value == value ? 1 : 0;
                }
                EXPECT_EQ(rows, 1U) << static_cast<int>(value);
                const StringView name = NameOf(table, value, "?");
                EXPECT_NE(name, "?");
                EXPECT_EQ(ValueOf(table, name), value);
            }
            EXPECT_FALSE(ValueOf(table, "no such name"));
            EXPECT_FALSE(ValueOf(table, ""));
        }

        using BECore::Tests::JsonDoc;
        using BECore::Tests::JsonWithout;

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        /// The text a writer function makes, judged canonical on the way (every writer of this file has its keys in byte order).
        template <typename TWriteFn>
        String Written(TWriteFn&& fn) {
            String text = WriteToText(fn);
            ExpectCanonical(Viewed(text));
            return text;
        }

        ScoreBreakdown ABreakdown(Optional<ScoreKind> limitHand) {
            ScoreBreakdown breakdown;
            breakdown.won = true;
            breakdown.lines.push_back(ScoreLine{ScoreKind::Pung, T("5p"), 2, 0});
            breakdown.lines.push_back(ScoreLine{ScoreKind::Win, Tile{}, 20, 1});
            breakdown.points = 22;
            breakdown.doubles = 1;
            breakdown.raw = 44;
            breakdown.limitHand = limitHand;
            breakdown.score = 50;
            return breakdown;
        }

        /// One of each kind of action, a chow and a pung claim among them.
        Vector<HandAction> EveryKindOfAction() {
            return {HandAction::MakeDiscard(T("5p")),
                    HandAction::MakeDiscard(T("Ew"), true),
                    HandAction::MakeDeclareWin(),
                    HandAction::MakeConcealedKong(T("3s")),
                    HandAction::MakeUpgradeKong(T("Rd")),
                    HandAction::MakeClaim(ClaimKind::Chow, T("4m")),
                    HandAction::MakeClaim(ClaimKind::Pung),
                    HandAction::MakeClaim(ClaimKind::Kong),
                    HandAction::MakeClaim(ClaimKind::Mahjong),
                    HandAction::MakePass(),
                    HandAction::MakeAbortDraw()};
        }

        void ExpectActionRefused(const char* text, const char* message) {
            const JsonDoc doc(text);
            ASSERT_TRUE(doc.IsParsed()) << text;
            const std::expected<ControlAction, ControlError> read = ActionFromJson(doc);
            ASSERT_FALSE(read.has_value()) << text;
            EXPECT_EQ(read.error().code, ControlErrors::kInvalidParams) << text;
            EXPECT_EQ(read.error().message, message) << text;
        }

        const SeatSetup kOnePerson{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};

        /// The state of `match` for `seat` (`kNoSeat` is a spectator), with or without the lobby's `kinds` and `levels`.
        String StateText(const Match& match, Seat seat, bool withContext) {
            static const SeatLevels levels = UniformLevels(kDefaultLevel);
            const TableView view = MakeTableView(match.Hand(), seat == kNoSeat ? 0 : seat);
            StateJsonContext context{match};
            context.phase = PhaseOfMatch(match);
            context.version = 7;
            context.viewSeat = seat;
            if (withContext) {
                context.kinds = &kOnePerson;
                context.levels = &levels;
            }
            return Written([&](JsonWriter& writer) { WriteTableState(writer, context, view); });
        }

        const OnlineViewParts kOnlineParts{{true, false, true, false}, 2, true};

        /// The three members only the online view has.
        const char* const kOnlineMembers[] = {"/format", "/hintsAllowed", "/ready"};

        /// The state of `match` for `seat` as the room's view writes it: `kinds`, `levels` and `theme` absent, the online part given.
        String OnlineStateText(const Match& match, Seat seat) {
            const TableView view = MakeTableView(match.Hand(), seat == kNoSeat ? 0 : seat);
            StateJsonContext context{match};
            context.phase = PhaseOfMatch(match);
            context.version = 7;
            context.viewSeat = seat;
            context.online = &kOnlineParts;
            return Written([&](JsonWriter& writer) { WriteTableState(writer, context, view); });
        }

        /// The online part of a state is its three members in their places and nothing else.
        void ExpectOnlineStateShape(const Match& match, Seat seat) {
            const String online = OnlineStateText(match, seat);
            const String plain = StateText(match, seat, false);
            String stripped = online;
            for (const char* pointer : kOnlineMembers) {
                stripped = JsonWithout(Viewed(stripped), pointer);
            }
            EXPECT_EQ(stripped, plain) << online.c_str();

            const JsonDoc doc(Viewed(online));
            ASSERT_TRUE(doc.IsParsed()) << online.c_str();
            EXPECT_EQ(Member(doc.Root(), "format").AsInt64(), 2);
            EXPECT_TRUE(Member(doc.Root(), "hintsAllowed").IsBool());
            ASSERT_EQ(Member(doc.Root(), "ready").Size(), static_cast<size_t>(kSeatCount));
        }

        /// What the keys of a state promise, for the table as `match` stands now.
        void ExpectStateShape(const Match& match, Seat seat, bool withContext, int& wins, int& draws) {
            const String text = StateText(match, seat, withContext);
            const JsonDoc doc(Viewed(text));
            ASSERT_TRUE(doc.IsParsed()) << text.c_str();
            const JsonView state = doc.Root();
            const SessionPhase phase = PhaseOfMatch(match);
            const bool spectator = seat == kNoSeat;

            EXPECT_EQ(Member(state, "phase").Text(), PhaseName(phase));
            EXPECT_EQ(Member(state, "version").AsInt64(), 7);
            EXPECT_EQ(Member(state, "result").IsObject(), phase != SessionPhase::Playing) << text.c_str();
            EXPECT_EQ(Member(state, "level").IsValid(), withContext);
            EXPECT_EQ(Member(state, "levels").IsValid(), withContext);
            const JsonView seats = Member(state, "seats");
            ASSERT_EQ(seats.Size(), static_cast<size_t>(kSeatCount));
            for (const JsonView entry : seats.Items()) {
                EXPECT_EQ(Member(entry, "kind").IsValid(), withContext);
                EXPECT_EQ(entry.Size(), withContext ? 9U : 8U);
            }

            // A spectator has no seat and no own tiles; the keys are there, with null and `[]`.
            EXPECT_EQ(Member(state, "seat").IsNull(), spectator);
            EXPECT_EQ(Member(state, "seatWind").IsNull(), spectator);
            ASSERT_TRUE(Member(state, "hand").IsArray());
            EXPECT_EQ(Member(state, "hand").Size() == 0, spectator);
            if (!spectator) {
                EXPECT_EQ(Member(state, "seat").AsInt64(), seat);
            }

            const JsonView turn = Member(state, "turn");
            EXPECT_EQ(Member(turn, "current").IsNull(), match.Hand().GetPhase() == Phase::Finished);
            EXPECT_TRUE(Member(turn, "pendingTile").IsValid());

            if (phase == SessionPhase::Playing) {
                return;
            }
            const JsonView result = Member(state, "result");
            const bool won = Member(result, "kind").TextEquals("win");
            (won ? wins : draws) += 1;
            // The members that are null for a drawn hand are written, not left out.
            EXPECT_EQ(Member(result, "winner").IsNull(), !won);
            EXPECT_EQ(Member(result, "winningTile").IsNull(), !won);
            EXPECT_TRUE(Member(result, "winningTile").IsValid());
            EXPECT_EQ(Member(result, "source").IsNull(), !won);
            EXPECT_TRUE(Member(result, "source").IsValid());
            EXPECT_EQ(Member(result, "from").IsNull(), !won);
            ASSERT_EQ(Member(result, "seats").Size(), static_cast<size_t>(kSeatCount));
            for (const JsonView entry : Member(result, "seats").Items()) {
                EXPECT_TRUE(Member(Member(entry, "breakdown"), "limitHand").IsValid());
            }
        }

        /// Plays a match of four hands with random legal actions and calls `check` for the table at the start, after each hand is
        /// finished (before it is settled) and when the match is over.
        template <typename TCheck>
        void ForEveryStateOfAMatch(Mode mode, uint32_t seed, TCheck&& check) {
            MahjongSettings settings;
            settings.handsPerMatch = 4;
            // A drawn hand that is dealt again would never end a match played without a win.
            settings.replayDrawnHand = false;
            Match match;
            ASSERT_TRUE(match.Start(settings, seed).has_value());
            MahjongRng rng(seed);
            check(match);
            for (int hands = 0; match.GetPhase() == MatchPhase::InHand && hands < kHandStepLimit; ++hands) {
                ASSERT_NO_FATAL_FAILURE(PlayHand(match, mode, rng));
                check(match);
                ASSERT_TRUE(match.EndHand().has_value());
            }
            ASSERT_NE(match.GetPhase(), MatchPhase::InHand);
            check(match);
        }

    }  // namespace

    TEST(MahjongWireJsonTest, TheWireNamesAreTheOnesTheClientsKnow) {
        EXPECT_EQ(NamesOf(kTurnPhaseNames), "discard claim rob_kong finished");
        EXPECT_EQ(NamesOf(kMeldKindNames), "chow pung kong");
        EXPECT_EQ(NamesOf(kResultKindNames), "win drawn");
        EXPECT_EQ(NamesOf(kDrawnKindNames), "exhaustive nine_terminals four_winds four_declarations four_kongs three_wins");
        EXPECT_EQ(NamesOf(kWinSourceNames), "discard self_draw robbed_kong");
        EXPECT_EQ(NamesOf(kSessionPhaseNames), "playing hand_over match_over");
    }

    TEST(MahjongWireJsonTest, EveryEnumeratorHasOneNameAndReadsBack) {
        ExpectOneRowPerEnumerator(kTurnPhaseNames);
        ExpectOneRowPerEnumerator(kMeldKindNames);
        ExpectOneRowPerEnumerator(kResultKindNames);
        ExpectOneRowPerEnumerator(kDrawnKindNames);
        ExpectOneRowPerEnumerator(kWinSourceNames);
        ExpectOneRowPerEnumerator(kSessionPhaseNames);
    }

    TEST(MahjongWireJsonTest, AValueTheTableLacksGetsTheFallback) {
        EXPECT_EQ(NameOf(kMeldKindNames, static_cast<MeldKind>(99), "pung"), "pung");
        EXPECT_EQ(PhaseName(static_cast<SessionPhase>(99)), "playing");
    }

    TEST(MahjongWireJsonTest, ATileIsItsNotationAndAnInvalidOneIsNull) {
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteTile(writer, T("5p")); }), "\"5p\"");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteTile(writer, Tile{}); }), "null");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteTiles(writer, {T("Ew"), T("1s")}); }), "[\"Ew\",\"1s\"]");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteTiles(writer, {}); }), "[]");
    }

    TEST(MahjongWireJsonTest, ASeatIsANumberAndNoSeatIsNull) {
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteSeatOrNull(writer, 3); }), "3");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteSeatOrNull(writer, kNoSeat); }), "null");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteSeatOrNull(writer, kSeatCount); }), "null");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteSeatScores(writer, SeatScores{2000, -40, 0, 90}); }), "[2000,-40,0,90]");
    }

    TEST(MahjongWireJsonTest, ABreakdownWritesItsKeysInByteOrderAndANullLimitHand) {
        const ScoreBreakdown plain = ABreakdown(std::nullopt);
        EXPECT_EQ(Written([&](JsonWriter& writer) { WriteBreakdown(writer, plain); }),
                  "{\"doubles\":1,\"limitHand\":null,\"lines\":[{\"doubles\":0,\"kind\":\"Pung\",\"points\":2,\"tile\":\"5p\"},"
                  "{\"doubles\":1,\"kind\":\"Win\",\"points\":20,\"tile\":null}],\"points\":22,\"raw\":44,\"score\":50,\"won\":true}");
        const ScoreBreakdown limit = ABreakdown(ScoreKind::HonoursOnly);
        const String text = Written([&](JsonWriter& writer) { WriteBreakdown(writer, limit); });
        EXPECT_NE(text.find("\"limitHand\":\"HonoursOnly\""), String::npos) << text.c_str();
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteBreakdown(writer, ScoreBreakdown{}); }), "{\"doubles\":0,\"limitHand\":null,\"lines\":[],\"points\":0,\"raw\":0,\"score\":0,\"won\":false}");
    }

    TEST(MahjongWireJsonTest, EveryActionKindHasItsKeys) {
        const auto text = [](const HandAction& action) { return Written([&](JsonWriter& writer) { WriteAction(writer, action); }); };
        EXPECT_EQ(text(HandAction::MakeDiscard(T("5p"))), "{\"declareCalling\":false,\"tile\":\"5p\",\"type\":\"discard\"}");
        EXPECT_EQ(text(HandAction::MakeDiscard(T("Ew"), true)), "{\"declareCalling\":true,\"tile\":\"Ew\",\"type\":\"discard\"}");
        EXPECT_EQ(text(HandAction::MakeDeclareWin()), "{\"type\":\"win\"}");
        EXPECT_EQ(text(HandAction::MakeConcealedKong(T("3s"))), "{\"tile\":\"3s\",\"type\":\"concealed_kong\"}");
        EXPECT_EQ(text(HandAction::MakeUpgradeKong(T("Rd"))), "{\"tile\":\"Rd\",\"type\":\"upgrade_kong\"}");
        EXPECT_EQ(text(HandAction::MakeClaim(ClaimKind::Chow, T("4m"))), "{\"claim\":\"chow\",\"first\":\"4m\",\"type\":\"claim\"}");
        EXPECT_EQ(text(HandAction::MakeClaim(ClaimKind::Pung)), "{\"claim\":\"pung\",\"type\":\"claim\"}");
        EXPECT_EQ(text(HandAction::MakePass()), "{\"type\":\"pass\"}");
        EXPECT_EQ(text(HandAction::MakeAbortDraw()), "{\"type\":\"abort_draw\"}");
        EXPECT_EQ(Written([](JsonWriter& writer) { WriteNextHandAction(writer); }), "{\"type\":\"next_hand\"}");
    }

    TEST(MahjongWireJsonTest, AnActionReadsBackAsItWasWritten) {
        for (const HandAction& action : EveryKindOfAction()) {
            const String text = Written([&](JsonWriter& writer) { WriteAction(writer, action); });
            const JsonDoc doc(Viewed(text));
            const std::expected<ControlAction, ControlError> read = ActionFromJson(doc);
            ASSERT_TRUE(read.has_value()) << text.c_str();
            EXPECT_FALSE(read->nextHand);
            EXPECT_EQ(read->hand, action) << text.c_str();
        }
        const std::expected<ControlAction, ControlError> next = ActionFromJson(JsonDoc(R"({"type":"next_hand"})"));
        ASSERT_TRUE(next.has_value());
        EXPECT_TRUE(next->nextHand);
    }

    TEST(MahjongWireJsonTest, AnActionIgnoresWhatItsKindDoesNotUse) {
        const std::expected<ControlAction, ControlError> win = ActionFromJson(JsonDoc(R"({"type":"win","tile":"nonsense","first":3})"));
        ASSERT_TRUE(win.has_value());
        EXPECT_EQ(win->hand, HandAction::MakeDeclareWin());
        const std::expected<ControlAction, ControlError> pung = ActionFromJson(JsonDoc(R"({"type":"claim","claim":"pung","first":"nonsense"})"));
        ASSERT_TRUE(pung.has_value());
        EXPECT_EQ(pung->hand, HandAction::MakeClaim(ClaimKind::Pung));
        const std::expected<ControlAction, ControlError> discard = ActionFromJson(JsonDoc(R"({"type":"discard","tile":"5p"})"));
        ASSERT_TRUE(discard.has_value());
        EXPECT_EQ(discard->hand, HandAction::MakeDiscard(T("5p")));
    }

    TEST(MahjongWireJsonTest, AMalformedActionIsRefusedWithTheMemberNamed) {
        const char* const typeText = "'type' has to be a string: discard, win, concealed_kong, upgrade_kong, claim, pass, abort_draw or next_hand";
        ExpectActionRefused("[1]", typeText);
        ExpectActionRefused("{}", typeText);
        ExpectActionRefused(R"({"type":3})", typeText);
        ExpectActionRefused(R"({"type":null})", typeText);
        ExpectActionRefused(R"({"type":"dance"})", "unknown action type 'dance'");
        const char* const tileText = "'tile' has to be a string with a tile such as \"5p\", \"Ew\", \"Rd\"";
        ExpectActionRefused(R"({"type":"discard"})", tileText);
        ExpectActionRefused(R"({"type":"discard","tile":5})", tileText);
        ExpectActionRefused(R"({"type":"upgrade_kong","tile":null})", tileText);
        ExpectActionRefused(R"({"type":"discard","tile":"zz"})", "'tile' is not a tile: \"zz\"");
        ExpectActionRefused(R"({"type":"concealed_kong","tile":""})", "'tile' is not a tile: \"\"");
        ExpectActionRefused(R"({"type":"discard","tile":"5p","declareCalling":1})", "'declareCalling' has to be true or false");
        ExpectActionRefused(R"({"type":"discard","tile":"5p","declareCalling":null})", "'declareCalling' has to be true or false");
        const char* const claimText = "'claim' has to be \"chow\", \"pung\", \"kong\" or \"mahjong\"";
        ExpectActionRefused(R"({"type":"claim"})", claimText);
        ExpectActionRefused(R"({"type":"claim","claim":"eat"})", claimText);
        ExpectActionRefused(R"({"type":"claim","claim":"chow"})", "'first' has to be a string with a tile such as \"5p\", \"Ew\", \"Rd\"");
        ExpectActionRefused(R"({"type":"claim","claim":"chow","first":"9z"})", "'first' is not a tile: \"9z\"");
    }

    TEST(MahjongWireJsonTest, ATileOrAMemberWithAnEscapeReadsRight) {
        const std::expected<ControlAction, ControlError> read = ActionFromJson(JsonDoc(R"({"ty\u0070e":"d\u0069scard","tile":"\u0035p"})"));
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->hand, HandAction::MakeDiscard(T("5p")));
    }

    TEST(MahjongWireJsonTest, EveryTableStateOfAPlayedMatchHasItsKeysInOrderAndItsNulls) {
        int wins = 0;
        int draws = 0;
        for (const Mode mode : {Mode::SeekWin, Mode::NeverWin}) {
            for (uint32_t seed = 11; seed < 13; ++seed) {
                ForEveryStateOfAMatch(mode, seed, [&](const Match& match) {
                    for (const Seat seat : {0, 1, 3, kNoSeat}) {
                        for (const bool withContext : {false, true}) {
                            ExpectStateShape(match, seat, withContext, wins, draws);
                        }
                        ExpectOnlineStateShape(match, seat);
                    }
                });
            }
        }
        // Both kinds of result were met, so the null members of a drawn hand were looked at.
        EXPECT_GT(wins, 0);
        EXPECT_GT(draws, 0);
    }

    TEST(MahjongWireJsonTest, ATableStateNamesTheThemeBetweenItsSeatsAndItsTurnOnlyWhenGiven) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 3).has_value());
        const TableView view = MakeTableView(match.Hand(), 0);
        const auto write = [&](StringView theme) {
            StateJsonContext context{match};
            context.viewSeat = 0;
            context.theme = theme;
            return Written([&](JsonWriter& writer) { WriteTableState(writer, context, view); });
        };

        const String themed = write("classic");
        const size_t seats = themed.find("\"seats\":[");
        const size_t theme = themed.find(",\"theme\":\"classic\",\"turn\":{");
        ASSERT_NE(seats, String::npos) << themed.c_str();
        ASSERT_NE(theme, String::npos) << themed.c_str();
        EXPECT_LT(seats, theme);
        EXPECT_EQ(themed.find("\"theme\"", theme + 2), String::npos);

        EXPECT_EQ(write("").find("\"theme\""), String::npos);
    }

    // The literal is the object the documented format gives for this position, dumped by `python3 -c 'import json; print(json.dumps(obj,
    // sort_keys=True, separators=(",", ":"), ensure_ascii=False))'`: the tiles are the position's (`MakeSamplePosition`: seat 1 holds the
    // winds and the man tiles), the wall is 136 less 53 dealt and 16 in the loose reserve. The old DOM wrote exactly these bytes, `null`
    // of `pendingTile` included.
    TEST(MahjongWireJsonTest, TheOnlineViewOfOneFixedPositionIsThisText) {
        Match match;
        ASSERT_TRUE(match.Start(MahjongSettings{}, 5, MakeSamplePosition()).has_value());
        EXPECT_EQ(OnlineStateText(match, 1), R"({"discards":[],"east":0,"format":2,"hand":["1m","2m","3m","4m","5m","6m","7m","8m","9m","Ew","Sw","Ww","Nw"],)"
                                             R"("handsPlayed":0,"handsTotal":16,"hintsAllowed":true,"phase":"playing","ready":[true,false,true,false],)"
                                             R"("roundWind":"East","rules":{"hash":"c54865f1b66b5faf","name":"classic"},"seat":1,"seatWind":"South","seats":[)"
                                             R"({"bonus":[],"calling":false,"concealedCount":14,"concealedKongs":0,"discardCount":0,"melds":[],"score":250,"wind":"East"},)"
                                             R"({"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":120,"wind":"South"},)"
                                             R"({"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":-40,"wind":"West"},)"
                                             R"({"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"melds":[],"score":900,"wind":"North"}],)"
                                             R"("turn":{"current":0,"pendingTile":null,"phase":"discard","yourTurn":false},"version":7,"wall":67})");
    }

    TEST(MahjongWireJsonTest, ASettlementAndMeldsKeepTheirNulls) {
        HandSettlement drawn;
        drawn.kind = ResultKind::Drawn;
        drawn.winner = kNoSeat;
        drawn.scores = SeatScores{2000, 2000, 2000, 2000};
        EXPECT_EQ(Written([&](JsonWriter& writer) { WriteSettlement(writer, drawn); }), "{\"deltas\":[0,0,0,0],\"kind\":\"drawn\",\"scores\":[2000,2000,2000,2000],\"winner\":null}");

        Meld concealed;
        concealed.kind = MeldKind::Kong;
        concealed.first = T("3s");
        concealed.concealed = true;
        Meld claimed;
        claimed.kind = MeldKind::Chow;
        claimed.first = T("4m");
        claimed.from = 2;
        claimed.fromDiscard = true;
        claimed.claimed = T("5m");
        EXPECT_EQ(Written([&](JsonWriter& writer) { WriteMelds(writer, {concealed, claimed}); }),
                  "[{\"claimed\":null,\"concealed\":true,\"from\":null,\"fromDiscard\":false,\"kind\":\"kong\",\"tiles\":[\"3s\",\"3s\",\"3s\",\"3s\"]},"
                  "{\"claimed\":\"5m\",\"concealed\":false,\"from\":2,\"fromDiscard\":true,\"kind\":\"chow\",\"tiles\":[\"4m\",\"5m\",\"6m\"]}]");
    }

}  // namespace BECore::Mahjong::Tests
