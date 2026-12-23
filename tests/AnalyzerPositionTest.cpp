#include <Mahjong/Analyzer/AnalyzerPosition.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/MatchLog.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        using Analyzer::LogPosition;

        constexpr uint32_t kSeedA = 41;
        constexpr uint32_t kSeedB = 77;
        constexpr uint32_t kSeedC = 123;
        constexpr int kFarHand = 99;
        constexpr int kFarAction = 9999;
        constexpr Seat kFarSeat = 7;
        constexpr uint32_t kRngSeed = 3;

        // LogPosition holds a view, a seat, who played it, an action and two numbers: never a model.
        void CheckMembers(const LogPosition& position) {
            const auto& [view, seat, by, logged, hand, actionIndex, rulesName] = position;
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(view)>, TableView>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(seat)>, Seat>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(by)>, SeatKind>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(logged)>, HandAction>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(hand)>, int>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(actionIndex)>, int>);
            static_assert(std::is_same_v<std::remove_cvref_t<decltype(rulesName)>, PoolString>);
        }

        int HandCount(const Vector<MatchLogEvent>& events) {
            int settlements = 0;
            for (const MatchLogEvent& event : events) {
                settlements += event.kind == MatchLogKind::Settlement ? 1 : 0;
            }
            return settlements;
        }

        int ActionCount(const Vector<MatchLogEvent>& events, int hand) {
            int count = 0;
            int current = 1;
            for (const MatchLogEvent& event : events) {
                if (event.kind == MatchLogKind::Settlement) {
                    ++current;
                } else if (event.kind == MatchLogKind::Action && current == hand) {
                    ++count;
                }
            }
            return count;
        }

        /// The view before action number `index` of hand number `hand`, by playing the match by hand: no replay function involved.
        TableView ViewPlayedByHand(const Vector<MatchLogEvent>& events, int hand, int index) {
            Match match;
            int current = 1;
            int count = 0;
            for (const MatchLogEvent& event : events) {
                switch (event.kind) {
                    case MatchLogKind::Start:
                        EXPECT_TRUE(match.Start(event.settings, event.seed).has_value());
                        break;
                    case MatchLogKind::Action:
                        if (current == hand && count == index) {
                            return MakeTableView(match.Hand(), event.seat);
                        }
                        count += current == hand ? 1 : 0;
                        EXPECT_TRUE(match.Hand().Apply(event.seat, event.action).has_value());
                        break;
                    case MatchLogKind::Settlement:
                        EXPECT_TRUE(match.EndHand().has_value());
                        ++current;
                        break;
                    case MatchLogKind::Hand:
                    case MatchLogKind::End:
                        break;
                }
            }
            ADD_FAILURE() << "no action " << index << " in hand " << hand;
            return {};
        }

        TableView ViewOfLog(const Vector<MatchLogEvent>& events, int hand, int index) {
            const std::expected<LogPosition, String> position = Analyzer::PositionFromLog(events, hand, index);
            EXPECT_TRUE(position.has_value()) << (position.has_value() ? "" : position.error().c_str());
            return position.has_value() ? position->view : TableView{};
        }

        String PositionError(const Vector<MatchLogEvent>& events, int hand, int index) {
            const std::expected<LogPosition, String> position = Analyzer::PositionFromLog(events, hand, index);
            EXPECT_FALSE(position.has_value()) << "hand " << hand << " action " << index << " should have been refused";
            return position.has_value() ? String() : position.error();
        }

        size_t IndexOfKind(const Vector<MatchLogEvent>& events, MatchLogKind kind, size_t from = 0) {
            for (size_t index = from; index < events.size(); ++index) {
                if (events[index].kind == kind) {
                    return index;
                }
            }
            return events.size();
        }

        size_t IndexOfFirstAction(const Vector<MatchLogEvent>& events, size_t from = 0) {
            return IndexOfKind(events, MatchLogKind::Action, from);
        }

        bool Mentions(const String& text, const char* part) {
            return String(text.c_str()).find(part) != String::npos;
        }

        TableView Parse(const String& text) {
            const std::expected<TableView, String> view = Analyzer::ParsePosition(text, MahjongSettings{});
            EXPECT_TRUE(view.has_value()) << (view.has_value() ? "" : view.error().c_str());
            return view.has_value() ? *view : TableView{};
        }

        String ParseError(const String& text) {
            const std::expected<TableView, String> view = Analyzer::ParsePosition(text, MahjongSettings{});
            EXPECT_FALSE(view.has_value()) << "the position should have been refused";
            return view.has_value() ? String() : view.error();
        }

        String WithCrlf(const String& text) {
            String result;
            for (const char symbol : text) {
                if (symbol == '\n') {
                    result.push_back('\r');
                }
                result.push_back(symbol);
            }
            return result;
        }

        // East has 14 tiles and can declare the calling hand with a 5p or a 6p.
        constexpr const char* kDiscardPosition = "hand 1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 6p Ew Ew\n";

        // Seat 0 answers a 5p of seat 3 with a pung or a chow.
        constexpr const char* kClaimPosition = "seat 0\n"
                                               "phase claim\n"
                                               "hand 1p 2p 3p 4p 6p 4s 5s 6s 7m 8m 9m 5p 5p\n"
                                               "discards 3 Ww\n"
                                               "pending 5p from 3\n";

        // Seat 1 (South) has a pung of Rd taken from seat 0; seat 3 has declared.
        constexpr const char* kTablePosition = "# a table with some history\n"
                                               "seat 1\n"
                                               "east 0\n"
                                               "round South\n"
                                               "hand 2p 3p 4p 5s 6s 7s 3m 4m 5m 8m 8m\n"
                                               "meld 1 pung Rd from 0\n"
                                               "discards 0 1p 9s\n"
                                               "discards 2 Ww\n"
                                               "calling 3\n";

    }  // namespace

    TEST(AnalyzerPositionTest, TheViewOfALogPositionIsTheViewOfAMatchPlayedByHandToTheSamePoint) {
        for (const uint32_t seed : {kSeedA, kSeedB, kSeedC}) {
            const Vector<MatchLogEvent> events = PlayLog({.seed = seed});
            ASSERT_GE(HandCount(events), kShortMatchHands);
            for (const int hand : {1, 2, 3}) {
                const int actions = ActionCount(events, hand);
                ASSERT_GT(actions, 2) << "seed " << seed << " hand " << hand;
                for (const int index : {0, 1, actions / 2, actions - 1}) {
                    EXPECT_TRUE(SameTableView(ViewOfLog(events, hand, index), ViewPlayedByHand(events, hand, index))) << "seed " << seed << " hand " << hand << " action " << index;
                }
            }
        }
    }

    TEST(AnalyzerPositionTest, ALogPositionNamesTheSeatTheHandTheIndexAndTheLoggedAction) {
        const Vector<MatchLogEvent> events = PlayLog({.seed = kSeedA});
        const std::expected<LogPosition, String> first = Analyzer::PositionFromLog(events, 1, 0);
        ASSERT_TRUE(first.has_value());
        CheckMembers(*first);
        EXPECT_EQ(first->hand, 1);
        EXPECT_EQ(first->actionIndex, 0);
        const size_t firstAction = IndexOfFirstAction(events);
        ASSERT_LT(firstAction, events.size());
        EXPECT_EQ(first->seat, events[firstAction].seat);
        EXPECT_EQ(first->view.seat, first->seat);
        EXPECT_TRUE(Has(first->view.legal, first->logged));

        const std::expected<LogPosition, String> second = Analyzer::PositionFromLog(events, 2, 0);
        ASSERT_TRUE(second.has_value());
        EXPECT_EQ(second->hand, 2);
        EXPECT_EQ(second->view.phase, Phase::Discard);
        const size_t afterSettlement = IndexOfFirstAction(events, IndexOfKind(events, MatchLogKind::Settlement));
        ASSERT_LT(afterSettlement, events.size());
        EXPECT_EQ(second->logged, events[afterSettlement].action);
        EXPECT_EQ(second->seat, events[afterSettlement].seat);
    }

    TEST(AnalyzerPositionTest, AClaimWindowActionOfASeatThatIsNotFirstToDecideIsFound) {
        bool found = false;
        for (const uint32_t seed : {kSeedA, kSeedB, kSeedC}) {
            const Vector<MatchLogEvent> events = PlayLog({.seed = seed});
            for (int hand = 1; hand <= HandCount(events) && !found; ++hand) {
                const int actions = ActionCount(events, hand);
                for (int index = 1; index < actions && !found; ++index) {
                    const std::expected<LogPosition, String> position = Analyzer::PositionFromLog(events, hand, index);
                    const std::expected<LogPosition, String> before = Analyzer::PositionFromLog(events, hand, index - 1);
                    ASSERT_TRUE(position.has_value() && before.has_value());
                    // The window of the previous action is the same one: the earlier seat has decided, this one is next.
                    if (position->view.phase == Phase::Claim && before->view.phase == Phase::Claim && position->seat != before->seat && before->view.pendingTile == position->view.pendingTile) {
                        found = true;
                        EXPECT_TRUE(Has(position->view.legal, position->logged));
                        EXPECT_TRUE(Has(position->view.legal, HandAction::MakePass()));
                        EXPECT_TRUE(SameTableView(ViewOfLog(events, hand, index), ViewPlayedByHand(events, hand, index)));
                    }
                }
            }
        }
        EXPECT_TRUE(found) << "no claim window with two deciders in the three matches";
    }

    TEST(AnalyzerPositionTest, TheDecisionsOfASeatAreListedInLogOrderAndEqualTheSinglePositions) {
        const Vector<MatchLogEvent> events = PlayLog({.seed = kSeedB});
        for (const int hand : {1, 2}) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const std::expected<Vector<LogPosition>, String> positions = Analyzer::PositionsOfSeat(events, hand, seat);
                ASSERT_TRUE(positions.has_value()) << positions.error().c_str();
                // The indexes are those of the seat's Action events among the hand's, in order.
                Vector<int> expected;
                int current = 1;
                int index = 0;
                for (const MatchLogEvent& event : events) {
                    if (event.kind == MatchLogKind::Settlement) {
                        ++current;
                    } else if (event.kind == MatchLogKind::Action && current == hand) {
                        if (event.seat == seat) {
                            expected.push_back(index);
                        }
                        ++index;
                    }
                }
                ASSERT_EQ(positions->size(), expected.size());
                for (size_t i = 0; i < expected.size(); ++i) {
                    const LogPosition& position = (*positions)[i];
                    EXPECT_EQ(position.actionIndex, expected[i]);
                    EXPECT_EQ(position.hand, hand);
                    EXPECT_EQ(position.seat, seat);
                    EXPECT_TRUE(Has(position.view.legal, position.logged));
                    EXPECT_TRUE(SameTableView(position.view, ViewOfLog(events, hand, expected[i]))) << "hand " << hand << " seat " << seat << " action " << expected[i];
                }
            }
        }
    }

    TEST(AnalyzerPositionTest, ALogWithoutItsHandAndEndEventsGivesTheSameViewsAndTheSameNumbers) {
        const Vector<MatchLogEvent> events = PlayLog({.seed = kSeedA});
        Vector<MatchLogEvent> bare;
        for (const MatchLogEvent& event : events) {
            if (event.kind != MatchLogKind::Hand && event.kind != MatchLogKind::End) {
                bare.push_back(event);
            }
        }
        ASSERT_LT(bare.size(), events.size());
        for (const int hand : {1, 2, 3}) {
            const int actions = ActionCount(events, hand);
            EXPECT_EQ(ActionCount(bare, hand), actions);
            for (const int index : {0, actions / 2, actions - 1}) {
                EXPECT_TRUE(SameTableView(ViewOfLog(bare, hand, index), ViewOfLog(events, hand, index))) << "hand " << hand << " action " << index;
            }
        }
    }

    TEST(AnalyzerPositionTest, APositionOutOfRangeOrOfALogThatDoesNotReplayIsAnErrorThatSaysSo) {
        const Vector<MatchLogEvent> events = PlayLog({.seed = kSeedA});
        EXPECT_TRUE(Mentions(PositionError(events, 0, 0), "hand 0"));
        EXPECT_TRUE(Mentions(PositionError(events, kFarHand, 0), "hand 99"));
        EXPECT_TRUE(Mentions(PositionError(events, 1, -1), "action -1"));
        EXPECT_TRUE(Mentions(PositionError(events, 1, kFarAction), "action 9999"));
        EXPECT_FALSE(Analyzer::PositionFromLog({}, 1, 0).has_value());
        EXPECT_FALSE(Analyzer::PositionsOfSeat(events, 1, kFarSeat).has_value());
        EXPECT_FALSE(Analyzer::PositionsOfSeat(events, kFarHand, kSeat0).has_value());

        Vector<MatchLogEvent> broken = events;
        const size_t firstAction = IndexOfFirstAction(broken);
        ASSERT_LT(firstAction, broken.size());
        broken[firstAction].action = HandAction::MakeDiscard(T("F4"));
        const std::expected<LogPosition, String> refused = Analyzer::PositionFromLog(broken, 1, 1);
        ASSERT_FALSE(refused.has_value());
        EXPECT_TRUE(Mentions(refused.error(), "does not replay"));
        EXPECT_TRUE(Mentions(refused.error(), "ActionRefused"));
        EXPECT_FALSE(Analyzer::PositionsOfSeat(broken, 1, kSeat0).has_value());
    }

    TEST(AnalyzerPositionTest, ASeatWithoutADecisionInTheHandIsAnErrorThatNamesIt) {
        const Vector<MatchLogEvent> events = PlayLog({.seed = kSeedA});
        const size_t firstAction = IndexOfFirstAction(events);
        ASSERT_LT(firstAction, events.size());
        // The log ends after the first action: only one seat has decided.
        const Vector<MatchLogEvent> cut(events.begin(), events.begin() + static_cast<ptrdiff_t>(firstAction + 1));
        const Seat decided = events[firstAction].seat;
        const Seat idle = decided == kSeat0 ? kSeat1 : kSeat0;
        const std::expected<Vector<LogPosition>, String> none = Analyzer::PositionsOfSeat(cut, 1, idle);
        ASSERT_FALSE(none.has_value());
        EXPECT_TRUE(Mentions(none.error(), "no decision"));
        const std::expected<Vector<LogPosition>, String> one = Analyzer::PositionsOfSeat(cut, 1, decided);
        ASSERT_TRUE(one.has_value());
        EXPECT_EQ(one->size(), 1U);
    }

    TEST(AnalyzerPositionTest, ADiscardPositionListsTheDiscardsAndTheDeclarations) {
        const TableView view = Parse(kDiscardPosition);
        EXPECT_EQ(view.seat, kSeat0);
        EXPECT_EQ(view.phase, Phase::Discard);
        EXPECT_EQ(view.currentSeat, kSeat0);
        EXPECT_EQ(view.seatWind, Wind::East);
        EXPECT_EQ(view.roundWind, Wind::East);
        EXPECT_EQ(view.own.concealed.size(), 14U);
        EXPECT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("5p"))));
        EXPECT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("5p"), true)));
        EXPECT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("6p"), true)));
        EXPECT_FALSE(Has(view.legal, HandAction::MakeDiscard(T("Ew"), true)));
        EXPECT_FALSE(Has(view.legal, HandAction::MakeDeclareWin()));

        // The unseen tiles are dealt in a fixed order, so the same text is the same view; and the world sampler accepts the view.
        EXPECT_TRUE(SameTableView(Parse(kDiscardPosition), view));
        MahjongRng rng(kRngSeed);
        EXPECT_TRUE(SampleWorld(view, rng).has_value());
    }

    TEST(AnalyzerPositionTest, AClaimPositionListsThePungAndTheChowsAndAPass) {
        const TableView view = Parse(kClaimPosition);
        EXPECT_EQ(view.phase, Phase::Claim);
        EXPECT_EQ(view.currentSeat, kSeat3);
        EXPECT_EQ(view.pendingTile, T("5p"));
        EXPECT_EQ(view.own.concealed.size(), 13U);
        EXPECT_TRUE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Pung)));
        EXPECT_TRUE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Chow, T("3p"))));
        EXPECT_TRUE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
        EXPECT_TRUE(Has(view.legal, HandAction::MakePass()));
        EXPECT_FALSE(Has(view.legal, HandAction::MakeClaim(ClaimKind::Kong)));
        EXPECT_EQ(view.legal.size(), 4U);
        EXPECT_EQ(view.seats[kSeat3].discardCount, 2);
        MahjongRng rng(kRngSeed);
        EXPECT_TRUE(SampleWorld(view, rng).has_value());
    }

    TEST(AnalyzerPositionTest, TheVisibleTilesAndTheWallComeFromTheTextAlone) {
        const TableView view = Parse(kTablePosition);
        EXPECT_EQ(view.seat, kSeat1);
        EXPECT_EQ(view.seatWind, Wind::South);
        EXPECT_EQ(view.roundWind, Wind::South);
        EXPECT_EQ(view.own.melds.size(), 1U);
        EXPECT_TRUE(view.seats[kSeat3].callingDeclared);
        EXPECT_FALSE(view.seats[kSeat0].callingDeclared);
        // The pung was taken from seat 0: its two pile tiles and the claimed one are its three discards.
        EXPECT_EQ(view.seats[kSeat0].discardCount, 3);
        EXPECT_EQ(view.seats[kSeat2].discardCount, 1);

        // Own 11 tiles, the pung of Rd (3), the pile 1p 9s Ww: nothing else is visible.
        int total = 0;
        for (const uint8_t copies : view.visible) {
            total += copies;
        }
        EXPECT_EQ(total, 11 + 3 + 3);
        EXPECT_EQ(view.visible[T("1p").Id()], 1);
        EXPECT_EQ(view.visible[T("9s").Id()], 1);
        EXPECT_EQ(view.visible[T("Ww").Id()], 1);
        EXPECT_EQ(view.visible[T("Rd").Id()], 3);
        EXPECT_EQ(view.visible[T("8m").Id()], 2);
        EXPECT_EQ(view.visible[T("Ew").Id()], 0);

        // 136 tiles less the 17 named and the three hands of 13 leave 80 for the wall: 14 dead, 2 loose, 64 live.
        EXPECT_EQ(view.liveCount, 64);
        EXPECT_EQ(Parse(Format("{}wall 66\n", kTablePosition)).liveCount, 66);
    }

    TEST(AnalyzerPositionTest, AWallThatTheTilesNamedCannotLeaveIsRefusedWithItsLine) {
        const String error = ParseError(Format("{}wall 60\n", kTablePosition));
        EXPECT_TRUE(Mentions(error, "line 10")) << error.c_str();
        EXPECT_TRUE(Mentions(error, "64..66")) << error.c_str();
    }

    TEST(AnalyzerPositionTest, CrlfLineEndsReadAsLfOnesAndKeepTheLineNumbers) {
        EXPECT_TRUE(SameTableView(Parse(WithCrlf(kTablePosition)), Parse(kTablePosition)));
        const String error = ParseError(WithCrlf("# a position\n\nseat 0\nbanana 3\n"));
        EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
    }

    TEST(AnalyzerPositionTest, ASelfDrawWinNeedsTheDeclarationAndTheDrawnTile) {
        const String winning = "hand 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd Rd\ncalling 0\n";
        EXPECT_TRUE(Has(Parse(winning).legal, HandAction::MakeDeclareWin()));
        EXPECT_TRUE(Has(Parse(winning + "drew Rd\n").legal, HandAction::MakeDeclareWin()));
        EXPECT_FALSE(Has(Parse(winning + "drew none\n").legal, HandAction::MakeDeclareWin())) << "a hand taken by a claim did not draw";
        EXPECT_FALSE(Has(Parse("hand 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd Rd\n").legal, HandAction::MakeDeclareWin())) << "not declared";
    }

    TEST(AnalyzerPositionTest, BonusTilesMeldsFromAClaimAndADeclaredFirstDiscardAreRead) {
        const TableView view = Parse("seat 2\n"
                                     "east 1\n"
                                     "hand 3p 4p 5p 6s 7s 8s 2m 3m 4m 9m 9m\n"
                                     "meld 2 chow 3s from 1\n"
                                     "discards 2 Nw\n"
                                     "bonus 0 F1 T2\n"
                                     "calling 2 first\n");
        EXPECT_EQ(view.seatWind, Wind::South) << "seat 1 is East, so seat 2 is South";
        EXPECT_EQ(view.seats[kSeat0].bonusCount, 2);
        EXPECT_EQ(view.own.melds.size(), 1U);
        EXPECT_EQ(view.own.callingAtDiscardCount, 0);
        EXPECT_TRUE(view.own.callingDeclared);
        EXPECT_EQ(view.seats[kSeat1].discardCount, 1) << "the chow was taken from its discard";
    }

    TEST(AnalyzerPositionTest, APositionThatCannotExistIsRefusedWithAnErrorThatNamesTheLine) {
        // A comment and a blank line first: the line numbers count them.
        const String head = "# a position\n\nseat 0\n";
        {
            const String error = ParseError(Format("{}hand 1p 1p 1p 1p 1p 2p 3p 4s 5s 6s 7m 8m 9m 9m\n", head));
            EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
            EXPECT_TRUE(Mentions(error, "1p")) << error.c_str();
        }
        {
            const String error = ParseError(Format("{}hand 1p 2p 3p 4s 5s 6s 7m 8m 9m 9m\n", head));
            EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
            EXPECT_TRUE(Mentions(error, "10")) << error.c_str();
        }
        {
            const String error = ParseError(Format("{}banana 3\n", head));
            EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
            EXPECT_TRUE(Mentions(error, "banana")) << error.c_str();
        }
        {
            const String error = ParseError(Format("{}hand 1p 2x 3p 4s 5s 6s 7m 8m 9m 9m 9s 9s 1m 2m\n", head));
            EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
            EXPECT_TRUE(Mentions(error, "2x")) << error.c_str();
        }
        {
            const String error = ParseError(Format("{}seat 1\n", head));
            EXPECT_TRUE(Mentions(error, "line 4")) << error.c_str();
        }
        EXPECT_TRUE(Mentions(ParseError("seat 0\n"), "hand")) << "no hand line";
        EXPECT_TRUE(Mentions(ParseError(Format("{}pending 5p from 3\n", kDiscardPosition)), "line 2"));
        EXPECT_TRUE(Mentions(ParseError("phase claim\nhand 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Rd Rd\n"), "pending"));
        EXPECT_TRUE(Mentions(ParseError("phase robkong\nhand 1p\n"), "line 1"));
        EXPECT_TRUE(Mentions(ParseError(Format("{}meld 1 chow 3s from 3\n", kDiscardPosition)), "line 2")) << "a chow comes from the seat before";
        EXPECT_TRUE(Mentions(ParseError(Format("{}drew 9p\n", kDiscardPosition)), "line 2")) << "the drawn tile is not in the hand";
    }

    TEST(AnalyzerPositionTest, AClaimWindowTheSeatCannotAnswerIsRefused) {
        // Seat 0 holds nothing that claims a Ww of seat 3: the window would not have opened for it.
        const String error = ParseError("phase claim\n"
                                        "hand 1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd\n"
                                        "pending Ww from 3\n");
        EXPECT_FALSE(error.empty());
        EXPECT_TRUE(Mentions(error, "claim")) << error.c_str();
    }

    TEST(AnalyzerPositionTest, OwnDiscardsAndTheOnesTakenByOthersForbidTheRonUnderFuriten) {
        MahjongSettings settings;
        settings.rules.play.callingRequired = false;
        // Waits on the 5s, which is pending, and on the 6s.
        const String position = "hand 2p 3p 4p 5p 6p 7p 7m 8m 9m 5s 5s 6s 6s\nphase claim\npending 5s from 1\n";
        for (const char* gone : {"discards 0 6s\n", "meld 1 chow 6s from 0\n"}) {
            for (const bool furiten : {false, true}) {
                settings.rules.furiten = furiten;
                const std::expected<TableView, String> view = Analyzer::ParsePosition(position + gone, settings);
                ASSERT_TRUE(view.has_value()) << view.error().c_str();
                EXPECT_EQ(Has(view->legal, HandAction::MakeClaim(ClaimKind::Mahjong)), !furiten) << gone;
                EXPECT_EQ(view->seats[kSeat0].discardedKinds[T("6s").Id()], furiten ? 1 : 0) << gone;
                EXPECT_EQ(view->seats[kSeat1].discardedKinds[T("5s").Id()], furiten ? 1 : 0) << "the pending tile is a discard of its seat";
            }
        }
    }

    TEST(AnalyzerPositionTest, ADiscardAfterAChowBarsItsTilesUnderKuikae) {
        MahjongSettings settings;
        // Seat 0 has just taken the 4m from seat 3 and still holds the 4m and the 7m.
        const String position = "hand 4m 7m 1p 2p 3p 4s 5s 6s Ew Ew 9s\nmeld 0 chow 4m from 3\ndrew none\n";
        for (const bool noKuikae : {false, true}) {
            settings.rules.noKuikae = noKuikae;
            const std::expected<TableView, String> view = Analyzer::ParsePosition(position, settings);
            ASSERT_TRUE(view.has_value()) << view.error().c_str();
            EXPECT_EQ(Has(view->legal, HandAction::MakeDiscard(T("4m"))), !noKuikae);
            EXPECT_EQ(Has(view->legal, HandAction::MakeDiscard(T("7m"))), !noKuikae);
            EXPECT_TRUE(Has(view->legal, HandAction::MakeDiscard(T("9s"))));
            EXPECT_EQ(view->barredDiscards, noKuikae ? (BarredTiles{T("4m"), T("7m")}) : BarredTiles{});
            MahjongRng rng(kRngSeed);
            EXPECT_TRUE(SampleWorld(*view, rng).has_value());
        }
    }

    TEST(AnalyzerPositionTest, TheDoraLineIsRequiredAndReadUnderRulesWithIndicatorsAndRefusedElsewhere) {
        MahjongSettings settings;
        settings.rules.doraWall = true;
        const auto parse = [&settings](const String& text) { return Analyzer::ParsePosition(text, settings); };
        const auto refusal = [&parse](const String& text) {
            const std::expected<TableView, String> view = parse(text);
            EXPECT_FALSE(view.has_value()) << "the position should have been refused";
            return view.has_value() ? String() : view.error();
        };

        const std::expected<TableView, String> view = parse(Format("{}dora 9s\n", kTablePosition));
        ASSERT_TRUE(view.has_value()) << view.error().c_str();
        ASSERT_EQ(view->doraIndicators.size(), 1U);
        EXPECT_EQ(view->doraIndicators[0], T("9s"));
        EXPECT_EQ(view->visible[T("9s").Id()], 2) << "the pile's and the indicator";
        // 118 tiles are unseen, the other hands take 39 and the hidden dead wall 9: 70 are left, 4 of them the reserve.
        EXPECT_EQ(view->liveCount, 66);
        EXPECT_TRUE(parse(Format("{}dora 9s\nwall 70\n", kTablePosition)).has_value());
        MahjongRng rng(kRngSeed);
        EXPECT_TRUE(SampleWorld(*view, rng).has_value());

        // A kong on the table: one indicator more may be named; a second one that is not named still waits.
        const String kong = Format("{}meld 2 ckong 2s\n", kTablePosition);
        for (const char* dora : {"dora 9s 1m\n", "dora 9s\n"}) {
            const std::expected<TableView, String> withKong = parse(Format("{}{}", kong, dora));
            ASSERT_TRUE(withKong.has_value()) << withKong.error().c_str();
            EXPECT_TRUE(SampleWorld(*withKong, rng).has_value()) << dora;
        }

        EXPECT_TRUE(Mentions(refusal(kTablePosition), "dora"));
        const String tooMany = refusal(Format("{}dora 9s 1m\n", kTablePosition));
        EXPECT_TRUE(Mentions(tooMany, "line 10")) << tooMany.c_str();
        EXPECT_TRUE(Mentions(refusal(Format("{}dora 9s\nbonus 0 F1\n", kTablePosition)), "bonus"));
        const String classic = ParseError(Format("{}dora 9s\n", kTablePosition));
        EXPECT_TRUE(Mentions(classic, "line 10")) << classic.c_str();
    }

    namespace {

        constexpr SeatSetup kTwoPersons{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};
        constexpr uint32_t kSeedsToSearch = 40;

        /// `events` with, after each decision that settles a claim window, a pass of every seat that was still to be asked (the old rule's log).
        Vector<MatchLogEvent> WithPassesOfSettledWindows(const Vector<MatchLogEvent>& events, int& added) {
            Vector<MatchLogEvent> old;
            Match scratch;
            for (const MatchLogEvent& event : events) {
                old.push_back(event);
                if (event.kind == MatchLogKind::Start) {
                    EXPECT_TRUE(scratch.Start(event.settings, event.seed).has_value());
                } else if (event.kind == MatchLogKind::Settlement) {
                    EXPECT_TRUE(scratch.EndHand().has_value());
                } else if (event.kind == MatchLogKind::Action) {
                    const Vector<Seat> waiting = scratch.Hand().PendingClaimSeats();
                    EXPECT_TRUE(scratch.Hand().Apply(event.seat, event.action).has_value());
                    if (waiting.empty() || !IsDecisionOfASettledWindow(scratch, HandAction::MakePass())) {
                        continue;
                    }
                    for (const Seat seat : waiting) {
                        if (seat != event.seat) {
                            MatchLogEvent pass = event;
                            pass.seat = seat;
                            pass.action = HandAction::MakePass();
                            old.push_back(pass);
                            ++added;
                        }
                    }
                }
            }
            return old;
        }

        /// `PositionsOfPersons` holds, for every (hand, seat) with a person decision, the person decisions of `PositionsOfSeat` one for one.
        /// Returns the number of positions compared.
        size_t ExpectTheSamePositionsAsPerSeat(const Vector<MatchLogEvent>& events) {
            const std::expected<Vector<LogPosition>, String> all = Analyzer::PositionsOfPersons(events);
            EXPECT_TRUE(all.has_value()) << (all.has_value() ? "" : all.error().c_str());
            if (!all.has_value()) {
                return 0;
            }
            size_t compared = 0;
            Vector<Pair<int, Seat>> turns;
            for (const LogPosition& position : *all) {
                EXPECT_EQ(position.by, SeatKind::Person);
                const Pair<int, Seat> turn(position.hand, position.seat);
                if (eastl::find(turns.begin(), turns.end(), turn) == turns.end()) {
                    turns.push_back(turn);
                }
            }
            for (const auto& [hand, seat] : turns) {
                const std::expected<Vector<LogPosition>, String> single = Analyzer::PositionsOfSeat(events, hand, seat);
                EXPECT_TRUE(single.has_value()) << (single.has_value() ? "" : single.error().c_str());
                if (!single.has_value()) {
                    continue;
                }
                Vector<const LogPosition*> wanted;
                for (const LogPosition& position : *single) {
                    if (position.by == SeatKind::Person) {
                        wanted.push_back(&position);
                    }
                }
                Vector<const LogPosition*> got;
                for (const LogPosition& position : *all) {
                    if (position.hand == hand && position.seat == seat) {
                        got.push_back(&position);
                    }
                }
                EXPECT_EQ(got.size(), wanted.size()) << "hand " << hand << " seat " << seat;
                for (size_t i = 0; i < eastl::min(got.size(), wanted.size()); ++i) {
                    EXPECT_EQ(got[i]->actionIndex, wanted[i]->actionIndex);
                    EXPECT_EQ(got[i]->logged, wanted[i]->logged);
                    EXPECT_TRUE(SameTableView(got[i]->view, wanted[i]->view)) << "hand " << hand << " seat " << seat << " action " << wanted[i]->actionIndex;
                    ++compared;
                }
            }
            return compared;
        }

    }  // namespace

    TEST(AnalyzerPositionTest, TheDecisionsOfThePersonsOfOneReplayEqualThoseOfEachSeatAndHand) {
        size_t compared = 0;
        for (const uint32_t seed : {kSeedA, kSeedB, kSeedC}) {
            for (const SeatSetup& seats : {kLogPersonFirst, kTwoPersons, kAllPeople}) {
                LogSpec spec;
                spec.seed = seed;
                spec.seats = seats;
                spec.levels = UniformLevels(ComputerLevel{1});
                spec.profiles = SeatProfiles{&kEasyProfile, &kEasyProfile, &kEasyProfile, &kEasyProfile};
                compared += ExpectTheSamePositionsAsPerSeat(PlayLog(spec));
            }
        }
        EXPECT_GT(compared, 0u);

        // The positions come in log order, each with the numbers the command line takes.
        LogSpec spec;
        spec.seats = kAllPeople;
        const Vector<MatchLogEvent> events = PlayLog(spec);
        const std::expected<Vector<LogPosition>, String> all = Analyzer::PositionsOfPersons(events);
        ASSERT_TRUE(all.has_value());
        EXPECT_EQ(static_cast<int>(all->size()), CountEvents(events, MatchLogKind::Action));
        for (size_t i = 1; i < all->size(); ++i) {
            const LogPosition& before = (*all)[i - 1];
            const LogPosition& after = (*all)[i];
            EXPECT_TRUE(before.hand < after.hand || (before.hand == after.hand && before.actionIndex < after.actionIndex)) << "position " << i;
        }
    }

    TEST(AnalyzerPositionTest, TheDecisionsOfASettledWindowAreSkippedAsPerSeatDoes) {
        for (uint32_t seed = kSeedA; seed < kSeedA + kSeedsToSearch; ++seed) {
            LogSpec spec;
            spec.seed = seed;
            spec.seats = kAllPeople;
            int added = 0;
            const Vector<MatchLogEvent> old = WithPassesOfSettledWindows(PlayLog(spec), added);
            if (added == 0) {
                continue;
            }
            ExpectTheSamePositionsAsPerSeat(old);
            const std::expected<Vector<LogPosition>, String> all = Analyzer::PositionsOfPersons(old);
            ASSERT_TRUE(all.has_value());
            EXPECT_EQ(static_cast<int>(all->size()) + added, CountEvents(old, MatchLogKind::Action));
            return;
        }
        FAIL() << "no match of " << kSeedsToSearch << " seeds had a window settled early";
    }

    TEST(AnalyzerPositionTest, ARobbedKongWindowIsAPersonPositionToo) {
        for (uint32_t seed = kSeedA; seed < kSeedA + kSeedsToSearch; ++seed) {
            LogSpec spec;
            spec.seed = seed;
            spec.seats = kAllPeople;
            const Vector<MatchLogEvent> events = PlayLog(spec);
            const std::expected<Vector<LogPosition>, String> all = Analyzer::PositionsOfPersons(events);
            ASSERT_TRUE(all.has_value());
            for (const LogPosition& position : *all) {
                if (position.view.phase == Phase::RobKong) {
                    EXPECT_GT(ExpectTheSamePositionsAsPerSeat(events), 0u);
                    return;
                }
            }
        }
        GTEST_SKIP() << "no robbed-kong window in " << kSeedsToSearch << " seeds";
    }

    TEST(AnalyzerPositionTest, ALogThatDoesNotReplayIsTheSameErrorForThePersonsAndForTheSeat) {
        LogSpec spec;
        spec.seats = kLogPersonFirst;
        const Vector<MatchLogEvent> events = PlayLog(spec);
        const std::expected<Vector<LogPosition>, String> none = Analyzer::PositionsOfPersons({});
        ASSERT_FALSE(none.has_value());
        EXPECT_TRUE(Mentions(none.error(), "does not replay"));

        Vector<MatchLogEvent> broken = events;
        const size_t firstAction = IndexOfFirstAction(broken);
        ASSERT_LT(firstAction, broken.size());
        broken[firstAction].action = HandAction::MakeDiscard(T("F4"));
        const std::expected<Vector<LogPosition>, String> refused = Analyzer::PositionsOfPersons(broken);
        ASSERT_FALSE(refused.has_value());
        const std::expected<Vector<LogPosition>, String> single = Analyzer::PositionsOfSeat(broken, 1, broken[firstAction].seat);
        ASSERT_FALSE(single.has_value());
        EXPECT_EQ(refused.error(), single.error());
        EXPECT_TRUE(Mentions(refused.error(), "ActionRefused"));
    }

    TEST(AnalyzerPositionTest, ALogWithNoPersonGivesNoPositionAndNoError) {
        const std::expected<Vector<LogPosition>, String> all = Analyzer::PositionsOfPersons(PlayLog({.seed = kSeedA}));
        ASSERT_TRUE(all.has_value());
        EXPECT_TRUE(all->empty());
    }

}  // namespace BECore::Mahjong::Tests
