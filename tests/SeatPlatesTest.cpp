#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/UiPalette.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/ShippedTableLayout.h>
#include <tests/StringsTestSupport.h>
#include <tests/UiStyleTestSupport.h>

// The expectations are worked out here from the match and the session, not taken from the function under test.
namespace BECore::Mahjong::Tests {

    static_assert(kSeatPlateCorner == static_cast<float>(kCornerMiddle));
    static_assert(kSeatPlateBorder == static_cast<float>(kBorderWidth));
    // The turn is the gold of the other marks with an alpha of its own, and the dealer's red is not it
    static_assert(SameColor(Color{kTurnMark.r, kTurnMark.g, kTurnMark.b, kSeatTurnFrame.a}, kSeatTurnFrame));
    static_assert(kSeatTurnFrame.a > kTurnMark.a);
    static_assert(kSeatTurnFrameWidth > 0.0f);
    static_assert(!SameColor(Color{kDealerMark.r, kDealerMark.g, kDealerMark.b, kSeatTurnFrame.a}, kSeatTurnFrame));
    static_assert(kDealerMark.g < kTurnMark.g / 2);
    static_assert(kDealerMark.b < kTurnMark.b);
    static_assert(kDealerMark.a == 255);
    static_assert(kDealerMarkHeight > 0.0f && kDealerMarkHeight < kSeatPlateH);

    namespace {

        constexpr SeatSetup kTwoPeople{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};

        /// The name a plate shows: "Seat 2", in the sentence `seat.markedYou` for the person at a table with one person.
        String ExpectedName(const UIStrings& strings, Seat seat, bool you) {
            const String number = Format("{}", seat + 1);
            String name = Tr(strings, "seat.short", {{"n", number}});
            return you ? Tr(strings, "seat.markedYou", {{"name", name}}) : name;
        }

        Array<SeatPlateFacts, kSeatCount> FactsOf(const SessionTable& table) {
            return MakeSeatPlateFacts(table.session, table.match.Hand());
        }

        /// Checks the names and the turn of the four seats against the match and the session, with `bottom` the seat the table shows at
        /// the bottom.
        void ExpectPlates(const UIStrings& strings, const SessionTable& table, Seat bottom) {
            const auto plates = MakeSeatPlates(strings, table.session);
            const auto facts = FactsOf(table);
            const Seat turn = table.session.GetPhase() == SessionPhase::Playing ? table.match.Hand().CurrentSeat() : kNoSeat;
            int people = 0;
            for (const SeatKind kind : table.session.Seats()) {
                people += kind == SeatKind::Person ? 1 : 0;
            }
            int turns = 0;
            for (int position = 0; position < kSeatCount; ++position) {
                const SeatPlateText& plate = plates[static_cast<size_t>(position)];
                const Seat seat = (bottom + position) % kSeatCount;
                ASSERT_EQ(SeatAtPosition(bottom, position), seat) << "position " << position;
                const bool you = people == 1 && table.session.Seats()[static_cast<size_t>(seat)] == SeatKind::Person;
                EXPECT_EQ(plate.name, ExpectedName(strings, seat, you)) << "position " << position;
                const bool onTurn = facts[static_cast<size_t>(seat)].turn;
                EXPECT_EQ(onTurn, seat == turn) << "position " << position;
                EXPECT_EQ(plate.name.find('{'), String::npos);
                turns += onTurn ? 1 : 0;
            }
            EXPECT_EQ(turns, turn == kNoSeat ? 0 : 1);
        }

        /// The seat at the bottom, worked out here: the viewer, else the person that is to act, else the first person, else seat 0.
        Seat ExpectedBottom(const SessionTable& table) {
            if (IsSeat(table.session.Viewer())) {
                return table.session.Viewer();
            }
            if (table.session.GetPhase() == SessionPhase::Playing && table.session.ActorIsPerson()) {
                return table.session.Actor();
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (table.session.Seats()[static_cast<size_t>(seat)] == SeatKind::Person) {
                    return seat;
                }
            }
            return 0;
        }

        /// A computer table steps until `stop(table)` is true; false when the match ended or the limit was reached first.
        template <class Stop>
        bool PlayComputersUntil(SessionTable& table, Stop stop) {
            for (int actions = 0; actions < kSessionActionLimit; ++actions) {
                if (stop(table)) {
                    return true;
                }
                if (table.session.GetPhase() == SessionPhase::HandOver) {
                    EXPECT_TRUE(table.session.NextHand().has_value());
                } else if (table.session.GetPhase() == SessionPhase::MatchOver) {
                    return false;
                } else {
                    EXPECT_TRUE(table.session.StepComputer().has_value());
                }
            }
            return false;
        }

    }  // namespace

    TEST(SeatPlatesTest, CompileTimeChecks) {
        // The static_asserts above are the checks; the case makes them show up in the report.
        SUCCEED();
    }

    TEST(SeatPlatesTest, ThePersonOfAOnePersonTableIsAtTheBottomWithTheWordYou) {
        for (Seat person = 0; person < kSeatCount; ++person) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.StartShort(PersonAt(person)));
            EXPECT_EQ(BottomSeat(table.session), person);
            ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, person));
            const auto plates = MakeSeatPlates(ShippedWords(), table.session);
            EXPECT_EQ(plates[0].name, ExpectedName(ShippedWords(), person, true));
            for (int position = 0; position < kSeatCount; ++position) {
                const bool hasYou = plates[static_cast<size_t>(position)].name == ExpectedName(ShippedWords(), person, true);
                EXPECT_EQ(hasYou, position == 0) << "person " << person << " position " << position;
            }
        }
    }

    TEST(SeatPlatesTest, ASpectatorSeesSeatZeroAtTheBottomAndNoYou) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.StartShort(kAllComputers));
        EXPECT_EQ(BottomSeat(table.session), 0);
        ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, 0));
        const String mark = Tr(ShippedWords(), "seat.markedYou", {{"name", ""}});
        for (const SeatPlateText& plate : MakeSeatPlates(ShippedWords(), table.session)) {
            EXPECT_EQ(plate.name.find(mark), String::npos) << plate.name;
        }
    }

    TEST(SeatPlatesTest, WithTwoPeopleThePlatesFollowTheViewerAndHaveNoYou) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.StartShort(kTwoPeople));
        MahjongRng rng(kSessionSeed);
        Set<Seat> bottoms;
        int covered = 0;
        for (int actions = 0; actions < kSessionActionLimit && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
            if (!table.session.ActorIsPerson()) {
                ASSERT_TRUE(table.session.StepComputer().has_value());
                continue;
            }
            // Under the cover the table waits for the person who is to act: that seat is at the bottom, and it is the same after Reveal
            if (table.session.HandoffPending()) {
                ++covered;
                EXPECT_EQ(table.session.Viewer(), kNoSeat);
                ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, table.session.Actor()));
                table.session.Reveal();
            }
            EXPECT_EQ(BottomSeat(table.session), table.session.Actor());
            ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, ExpectedBottom(table)));
            bottoms.insert(BottomSeat(table.session));
            ASSERT_TRUE(table.session.PerformPerson(Choose(table.match.Hand().LegalActions(table.session.Actor()), Mode::NeverWin, rng)).has_value());
        }
        EXPECT_GT(covered, 0);
        EXPECT_EQ(bottoms.size(), 2u) << "the bottom seat never moved to the other person";
        for (const SeatPlateText& plate : MakeSeatPlates(ShippedWords(), table.session)) {
            EXPECT_EQ(plate.name.find("You"), String::npos);
        }
    }

    TEST(SeatPlatesTest, TheTurnIsOnTheSeatWhoseTurnItIsAndOnTheDiscarderInAClaimWindow) {
        int claimWindows = 0;
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.StartShort(kAllComputers, seed));
            for (int actions = 0; actions < kSessionActionLimit && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
                const HandModel& hand = table.match.Hand();
                ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, 0));
                const auto facts = FactsOf(table);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    EXPECT_EQ(facts[static_cast<size_t>(seat)].turn, seat == hand.CurrentSeat());
                }
                if (hand.GetPhase() == Phase::Claim) {
                    ++claimWindows;
                    // The turn is the discarder's, never the seat that is asked first to claim
                    const Seat asked = table.session.Actor();
                    ASSERT_NE(asked, hand.CurrentSeat());
                    EXPECT_FALSE(facts[static_cast<size_t>(asked)].turn);
                    EXPECT_TRUE(facts[static_cast<size_t>(hand.CurrentSeat())].turn);
                }
                ASSERT_TRUE(table.session.StepComputer().has_value());
            }
        }
        EXPECT_GT(claimWindows, 0) << "no claim window seen";
    }

    TEST(SeatPlatesTest, NoPlateHasTheTurnWhenTheHandOrTheMatchIsOver) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.StartShort(kAllComputers));
        ASSERT_TRUE(PlayComputersUntil(table, [](const SessionTable& t) { return t.session.GetPhase() == SessionPhase::HandOver; }));
        ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, 0));
        for (const SeatPlateFacts& facts : FactsOf(table)) {
            EXPECT_FALSE(facts.turn);
        }
        EXPECT_EQ(TurnSeat(table.session, table.match.Hand()), kNoSeat);
        EXPECT_FALSE(PlayComputersUntil(table, [](const SessionTable& t) { return false; }));
        ASSERT_EQ(table.session.GetPhase(), SessionPhase::MatchOver);
        ASSERT_NO_FATAL_FAILURE(ExpectPlates(ShippedWords(), table, 0));
        for (const SeatPlateFacts& facts : FactsOf(table)) {
            EXPECT_FALSE(facts.turn);
        }
    }

    TEST(SeatPlatesTest, TheKindOfAPlateIsTheKindOfItsSeatAtEverySetup) {
        const SeatSetup setups[] = {kAllComputers, kTwoPeople, PersonAt(0), PersonAt(3), {SeatKind::Computer, SeatKind::Person, SeatKind::Person, SeatKind::Person}};
        for (const SeatSetup& setup : setups) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.StartShort(setup));
            const auto facts = FactsOf(table);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(facts[static_cast<size_t>(seat)].kind, setup[static_cast<size_t>(seat)]) << "seat " << seat;
            }
        }
    }

    TEST(SeatPlatesTest, TheLevelOfAPlateIsTheLevelOfItsSeat) {
        const SeatLevels levelSets[] = {{{{1}, {4}, {7}, {10}}}, {{{10}, {9}, {2}, {5}}}, UniformLevels(ComputerLevel{3})};
        for (const SeatLevels& levels : levelSets) {
            for (Seat person = 0; person < kSeatCount; ++person) {
                SessionTable table;
                ASSERT_NO_FATAL_FAILURE(table.StartShort(PersonAt(person), levels));
                const auto facts = FactsOf(table);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    EXPECT_EQ(LevelNumber(facts[static_cast<size_t>(seat)].level), LevelNumber(levels[static_cast<size_t>(seat)])) << "person " << person << " seat " << seat;
                }
            }
        }
    }

    TEST(SeatPlatesTest, CallingIsOnTheSeatsThatDeclaredAndStaysAtTheEndOfTheHand) {
        int declaredPlates = 0;
        int seatsWithout = 0;
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.StartShort(kAllComputers, seed));
            for (int actions = 0; actions < kSessionActionLimit && table.session.GetPhase() != SessionPhase::MatchOver; ++actions) {
                const auto facts = FactsOf(table);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const bool calling = facts[static_cast<size_t>(seat)].calling;
                    EXPECT_EQ(calling, table.match.Hand().GetHand(seat).callingDeclared) << "seed " << seed << " seat " << seat;
                    declaredPlates += calling ? 1 : 0;
                    seatsWithout += calling ? 0 : 1;
                }
                if (table.session.GetPhase() == SessionPhase::HandOver) {
                    ASSERT_TRUE(table.session.NextHand().has_value());
                } else {
                    ASSERT_TRUE(table.session.StepComputer().has_value());
                }
            }
        }
        EXPECT_GT(declaredPlates, 0) << "no seat ever declared";
        EXPECT_GT(seatsWithout, 0);
    }

    TEST(SeatPlatesTest, AtTheHandsEndTheCallingStaysOnTheSeatThatDeclared) {
        bool seen = false;
        for (uint32_t seed = 1; seed <= 12 && !seen; ++seed) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.StartShort(kAllComputers, seed));
            ASSERT_TRUE(PlayComputersUntil(table, [](const SessionTable& t) { return t.session.GetPhase() == SessionPhase::HandOver; }));
            const auto facts = FactsOf(table);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const bool calling = facts[static_cast<size_t>(seat)].calling;
                EXPECT_EQ(calling, table.match.Hand().GetHand(seat).callingDeclared);
                seen = seen || calling;
            }
        }
        EXPECT_TRUE(seen) << "no hand ended with a declared seat";
    }

    TEST(SeatPlatesTest, TheEmblemBoxAndTheNameBoxLieInsideEveryPlateOfEveryShapeAndApart) {
        const TableLayoutSpec& spec = ShippedTableLayoutSpec();
        const ViewSize views[] = {
            {kViewWidth, kViewHeight}, {kWideViewWidth, kViewHeight}, {kNarrowViewWidth, kNarrowViewHeight}, {kPortraitViewWidth, kPortraitViewHeight}, {1000.0f, 400.0f}, {640.0f, 480.0f},
            {390.0f, 844.0f}};
        for (const ViewSize& view : views) {
            const float unit = LayoutScale(view.width, view.height);
            for (Seat viewer = 0; viewer < kSeatCount; ++viewer) {
                TableInput input;
                input.viewer = viewer;
                const TableLayout layout = MakeTableLayout(input, spec, view.width, view.height);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const Rect& plate = layout.zones.seatPlates[static_cast<size_t>(seat)];
                    ASSERT_GT(plate.w, 0.0f) << view.width << "x" << view.height;
                    const Rect emblem = EmblemBox(plate, unit);
                    const Rect name = NameBox(plate, unit);
                    for (const Rect& box : {emblem, name}) {
                        EXPECT_GE(box.x, plate.x - kLayoutTolerance);
                        EXPECT_GE(box.y, plate.y - kLayoutTolerance);
                        EXPECT_LE(box.x + box.w, plate.x + plate.w + kLayoutTolerance);
                        EXPECT_LE(box.y + box.h, plate.y + plate.h + kLayoutTolerance);
                    }
                    EXPECT_LE(emblem.y + emblem.h, name.y + kLayoutTolerance) << view.width << "x" << view.height << " seat " << seat;
                    EXPECT_GE(emblem.y, plate.y + kDealerMarkHeight * unit - kLayoutTolerance);
                    EXPECT_TRUE(OnGridWithin((emblem.y - plate.y) / unit, kLayoutTolerance));
                    EXPECT_TRUE(OnGridWithin((name.y - plate.y) / unit, kLayoutTolerance));
                    EXPECT_TRUE(OnGridWithin(emblem.h / unit, kLayoutTolerance));
                    EXPECT_TRUE(OnGridWithin(name.h / unit, kLayoutTolerance));
                }
            }
        }
    }

    TEST(SeatPlatesTest, TheWordsFollowTheLanguageOfTheTable) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.StartShort(PersonAt(2)));
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        Set<String> names;
        ForEachLanguage(strings, [&](PoolString language) {
            ASSERT_NO_FATAL_FAILURE(ExpectPlates(strings, table, 2));
            for (const SeatPlateText& plate : MakeSeatPlates(strings, table.session)) {
                EXPECT_FALSE(plate.name.empty()) << language.ToStringView().data();
                names.insert(plate.name);
            }
        });
        EXPECT_EQ(names.size(), 2u * kSeatCount);
    }

    TEST(SeatPlatesTest, InARoomAPersonIsCalledByTheNameAComputerByItsNumberAndTheViewerAloneIsYou) {
        SessionTable source;
        ASSERT_NO_FATAL_FAILURE(source.StartShort(kAllComputers));
        Match match;
        TableSession session{match};
        match.ShowRemote(source.match.GetSettings(), MatchPhase::InHand, 0, source.match.East(), source.match.Scores(), HandModel::ForDisplay(source.match.Hand().Capture()));
        // Seats 0 and 2 are people, seat 3 is a person who has no name; the viewer is seat 2
        const SeatSetup seats{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Person};
        const SeatNames names{String("Ann"), String(), String("Cy"), String()};
        session.ShowRemote(seats, UniformLevels(kDefaultLevel), names, 2, kNoSeat, true);

        const auto plates = MakeSeatPlates(ShippedWords(), session);
        EXPECT_EQ(BottomSeat(session), 2);
        EXPECT_EQ(plates[0].name, "Cy You") << "the viewer, though several people sit";
        EXPECT_EQ(plates[1].name, "Seat 4") << "a person with no name has a number";
        EXPECT_EQ(plates[2].name, "Ann");
        EXPECT_EQ(plates[3].name, "Seat 2") << "a computer keeps its number";

        EXPECT_EQ(SeatLabel(ShippedWords(), 0, Wind::South, SeatWho(session)), "Ann (South)");
        EXPECT_EQ(SeatLabel(ShippedWords(), 2, Wind::East, SeatWho(session)), "Cy (East) You");
        EXPECT_EQ(SeatLabel(ShippedWords(), 1, Wind::West, SeatWho(session)), "Seat 2 (West)");
        const StandingsTable standings = FormatStandings(ShippedWords(), match, SeatWho(session));
        EXPECT_EQ(standings.headline, "Tied for first: Ann, Seat 2, Cy You, Seat 4");

        const SeatSetup local{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        EXPECT_EQ(SeatLabel(ShippedWords(), 0, SeatWho(local)), "Seat 1 You");
    }

}  // namespace BECore::Mahjong::Tests
