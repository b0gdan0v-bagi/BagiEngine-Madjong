#include <BECore/Config/ConfigManager.h>
#include <BECore/UI/UIDropdown.h>
#include <BECore/UI/UIVars.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Table/MoveText.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TapSelect.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The HUD and the seat choice of the shipped scene (`Components/MahjongHudComponent.h`); both canvases pass the size matrix with the
 * longest texts of every language.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        /// A row shared by flex weights adds up to the width of the plate only to the last bit of a float.
        constexpr float kRowTolerance = 0.01f;
        constexpr int kHandsToTry = 20;
        /// The room between a row of the seat choice and what lies in it: less than a gap of the grid, because higher rows would not fit the plate.
        constexpr float kRowPadding = 4.0f;
        /// The full touch size of a control of the seat choice where there is room: the title band, which holds the close cross, and an option
        /// of a list of levels.
        constexpr float kSetupControlHeight = 56.0f;

        /// The people play the hand on, each turn the first action on offer, and the computers run, up to the end of the hand.
        void PlayTheHandAsThePeople(MahjongGame& game) {
            TableSession& session = game.GetSession();
            for (int guard = 0; guard < 600 && session.GetPhase() == SessionPhase::Playing; ++guard) {
                session.RunComputers();
                if (session.GetPhase() != SessionPhase::Playing) {
                    break;
                }
                const TableView view = MakeTableView(game.GetMatch().Hand(), session.Actor());
                ASSERT_FALSE(view.legal.empty());
                ASSERT_TRUE(session.PerformPerson(view.legal.front()).has_value());
            }
        }

    }  // namespace

    class MahjongHudTest : public MahjongTableTestBase {
    protected:
        /// The longest text each variable can have in the current language: found by code points among the real candidates (every round
        /// sentence, every wind letter, every seat with and without the mark of "you" at a table of one person), not typed in.
        static void SetWorstVars() {
            const UIStrings& strings = CoreManager::GetUIStrings();
            Vector<String> rounds;
            Vector<String> letters;
            Vector<String> names;
            for (int wind = 0; wind < kSeatCount; ++wind) {
                letters.push_back(WindLetter(strings, static_cast<Wind>(wind)));
                for (int number = 1; number <= kFullMatchHands / kRoundsPerMatch; ++number) {
                    rounds.push_back(Tr(strings, "panel.round", {{"wind", WindName(strings, static_cast<Wind>(wind))}, {"n", Format("{}", number)}}));
                }
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                SeatSetup onePerson{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
                onePerson[seat] = SeatKind::Person;
                names.push_back(SeatLabel(strings, seat, onePerson));
                names.push_back(SeatLabel(strings, seat, kAllComputers));
            }
            const String longestName = LongestText(names);
            const String longestLetter = LongestText(letters);
            UIVars& vars = CoreManager::GetUIVars();
            vars.Set("panelRound"_intern, StringView(LongestText(rounds)));
            vars.Set("panelWall"_intern, StringView(Tr(strings, "panel.wall", {{"wall", Format("{}", kTileSetSizeWithBonus)}})));
            for (int position = 0; position < kSeatCount; ++position) {
                vars.Set(PoolString::Intern(Format("plateName{}", position)), StringView(longestName));
                vars.Set(PoolString::Intern(Format("panelWind{}", position)), StringView(longestLetter));
                vars.Set(PoolString::Intern(Format("panelScore{}", position)), "-9999");
            }
        }

        String Text(const char* node, const char* element) const {
            return DropdownAwareText(Element(node, element));
        }

        /// The Russian words of the winds, written out here and not taken from the table
        static String RussianWind(Wind wind) {
            const char* const winds[] = {"Восток", "Юг", "Запад", "Север"};
            return winds[static_cast<int>(wind)];
        }

        /// The cell of the centre panel at screen position `position` on screen: "S 2000".
        String PanelSeat(int position) const {
            return Text("CenterPanel", Format("PanelSeat{}", position).c_str());
        }

        String SeatKindVar(Seat seat) const {
            return Var(Format("seatKind{}", seat).c_str());
        }

        String SeatLevelVar(Seat seat) const {
            return Var(Format("seatLevel{}", seat).c_str());
        }

        /// The row of the rules: the caption, the dropdown of the presets and the round button that opens the rules screen, as high as the
        /// choices of the other rows.
        void ExpectTheRulesRow(const UIElement& row) const {
            const UIElement& caption = Require(Element("Setup", "RulesCaption"));
            const UIElement& dropdown = Require(Element("Setup", "SetupRules"));
            const UIElement& read = Require(Element("Setup", "SetupRulesRead"));
            EXPECT_TRUE(SameColor(Require(caption.GetComponent<UITextComponent>()).textColor, PaletteColor("textMuted")));
            EXPECT_EQ(caption.rect.x, row.rect.x + kRowPadding);
            EXPECT_EQ(dropdown.rect.x, caption.rect.x + caption.rect.w + kModalGap);
            EXPECT_EQ(read.rect.x, dropdown.rect.x + dropdown.rect.w + kModalGap);
            EXPECT_NEAR(read.rect.x + read.rect.w, row.rect.x + row.rect.w - kRowPadding, kRowTolerance);
            EXPECT_EQ(read.rect.w, read.rect.h) << "a round button";
            for (const UIElement* control : {&dropdown, &read}) {
                EXPECT_EQ(control->rect.y, row.rect.y + kRowPadding);
                EXPECT_EQ(control->rect.y + control->rect.h, row.rect.y + row.rect.h - kRowPadding);
                EXPECT_TRUE(SameColor(control->color, PaletteColor("neutral")));
            }
        }

        /// Whether the dropdown of the level of `seat` is shown (not hidden by the component).
        bool SeatLevelShown(Seat seat) const {
            const UIElement* dropdown = Element("Setup", Format("SeatLevel{}", seat).c_str());
            return dropdown != nullptr && dropdown->style.visible;
        }

        String HandsChoiceVar() const {
            return Var("handsChoice");
        }

        static void ExpectSameSettings(const MahjongSettings& actual, const MahjongSettings& expected) {
            EXPECT_EQ(actual.handsPerMatch, expected.handsPerMatch);
            EXPECT_EQ(actual.flowers, expected.flowers);
            EXPECT_EQ(actual.replayDrawnHand, expected.replayDrawnHand);
            EXPECT_EQ(actual.limit, expected.limit);
            EXPECT_EQ(actual.startingScore, expected.startingScore);
        }

        MahjongHudComponent* Hud() const {
            return MahjongHudComponent::GetActive();
        }

        /// Makes the element and everything under it visible, so that every text of the canvas is asked for.
        static void ShowAll(UICanvasComponent& canvas, UIElement& element) {
            canvas.SetElementVisible(element.name, true);
            for (const auto& child : element.children) {
                ShowAll(canvas, *child);
            }
        }

        /// Plays the match to its end between computers, the person clicking `Next hand` each time.
        void PlayMatchToTheEnd() {
            for (int hand = 0; hand < kHandsToTry * 3 && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++hand) {
                _game->GetSession().RunComputers();
                ASSERT_TRUE(_game->GetSession().NextHand().has_value());
            }
            ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        }

        /// The transitions the machines of `MoveLine` and `MatchOver` have taken since the document was handed over.
        uint64_t TransitionsOfTheMachines() const {
            return MachineOf("moveLine").transitions + MachineOf("standings").transitions;
        }

        /// Whether the plate `MoveLine` is shown.
        bool MoveLineShown() const {
            const UIElement* line = Element("Hud", "MoveLine");
            return line != nullptr && line->style.visible;
        }

        /// The last move of the hand as the HUD should word it in the current language; empty when the hand has none.
        String ExpectedLastMove() const {
            if (Hand().Moves().empty()) {
                return {};
            }
            const HandMove& move = Hand().Moves().back();
            const String text = MoveText(CoreManager::GetUIStrings(), move, Hand().SeatWind(move.seat), Hand().GetSettings().rules);
            return String(text.data(), text.size());
        }

        /// Steps the computers until the last move of the hand is of `kind`; false when the hand ended first.
        bool StepUntilMove(MoveKind kind) {
            while (_game->GetSession().GetPhase() == SessionPhase::Playing) {
                if (!_game->GetSession().StepComputer().has_value()) {
                    return false;
                }
                if (!Hand().Moves().empty() && Hand().Moves().back().kind == kind) {
                    return true;
                }
            }
            return false;
        }

        /// The longest sentence that names a selected tile in the current language (every kind of tile that has a long name).
        static String LongestSelectedText() {
            const UIStrings& strings = CoreManager::GetUIStrings();
            Vector<String> candidates;
            for (const Tile tile : {T("9m"), T("Ew"), T("Rd"), T("Wd"), T("Gd"), T("F1"), T("T4"), T("5s"), T("1p")}) {
                candidates.push_back(SelectedTileText(strings, tile));
            }
            return LongestText(candidates);
        }

        /// The longest sentence of the move line in the current language: every kind of move with every seat, wind and the longest tile names.
        static String LongestMoveText() {
            const UIStrings& strings = CoreManager::GetUIStrings();
            Vector<String> candidates;
            const Tile tiles[] = {T("9m"), T("Ew"), T("Rd"), T("Wd"), T("Gd"), T("F1"), T("T4"), T("5s")};
            const RuleSet shipped[] = {{}, RiichiSettings().rules};
            for (int wind = 0; wind < kSeatCount; ++wind) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    for (const MoveKind kind : {MoveKind::Discard, MoveKind::ClaimChow, MoveKind::ClaimPung, MoveKind::ClaimKong, MoveKind::ConcealedKong, MoveKind::UpgradeKong}) {
                        for (const Tile tile : tiles) {
                            for (const bool declaring : {false, true}) {
                                for (const RuleSet& rules : shipped) {
                                    candidates.push_back(MoveText(strings, HandMove{.kind = kind, .seat = seat, .tile = tile, .declaredCalling = declaring}, static_cast<Wind>(wind), rules));
                                }
                            }
                        }
                    }
                }
            }
            return LongestText(candidates);
        }

        /// The longest word the move line says in a room, in the current language: the lost connection or a notice of the client.
        static String LongestRoomNoticeText() {
            const UIStrings& strings = CoreManager::GetUIStrings();
            Vector<String> candidates = OnlineNoticeTexts(strings);
            candidates.push_back(OnlineNoticeText(strings, kOnlineReconnectingKey));
            return LongestText(candidates);
        }
    };

    // ----- the variables and the labels -----

    TEST_F(MahjongHudTest, TheVariablesAfterAStartAreTheMatchAsItStands) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const Match& match = _game->GetMatch();
        EXPECT_EQ(Var("panelRound"), "East 1");
        EXPECT_EQ(Var("panelWall"), Format("Wall {}", Hand().GetWall().LiveCount()));
        EXPECT_EQ(Var("turn"), "") << "the turn is marked on the table, not worded in the HUD";
        for (int position = 0; position < kSeatCount; ++position) {
            // One person at seat 0: it sits at the bottom, the others follow counter-clockwise
            const Seat seat = SeatAtPosition(0, position);
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()), Format("Seat {}{}", seat + 1, seat == 0 ? " You" : "")) << "only the one person is marked, position " << position;
            const String wind = EnumUtils<Wind>::ToString(Hand().SeatWind(seat)).data();
            EXPECT_EQ(Var(Format("panelWind{}", position).c_str()), wind.substr(0, 1)) << "the wind letter, position " << position;
            EXPECT_EQ(Var(Format("panelScore{}", position).c_str()), BECore::ToString(match.Scores()[seat]));
        }
    }

    TEST_F(MahjongHudTest, ThePlatesFollowTheBottomSeatOfAPersonElsewhereAndOfASpectator) {
        for (Seat person = 0; person < kSeatCount; ++person) {
            SeatSetup seats = kAllComputers;
            seats[person] = SeatKind::Person;
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Draw();
            for (int position = 0; position < kSeatCount; ++position) {
                const Seat seat = SeatAtPosition(person, position);
                EXPECT_EQ(Var(Format("plateName{}", position).c_str()), Format("Seat {}{}", seat + 1, seat == person ? " You" : "")) << "person " << person << " position " << position;
                EXPECT_EQ(Var(Format("panelScore{}", position).c_str()), BECore::ToString(_game->GetMatch().Scores()[seat]));
            }
        }

        // A spectator sees the table from seat 0, nobody is "you"
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        for (int position = 0; position < kSeatCount; ++position) {
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()), Format("Seat {}", position + 1).c_str());
        }
    }

    TEST_F(MahjongHudTest, TheBottomPlateOfAHotSeatTableIsTheViewerAfterReveal) {
        // Seat 1 is East and to act: the cover waits for that person, who is at the bottom, so seat 1 is at position 0 and seat 2 at position 1
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "9p"), kSeat1));
        _game->GetSession().Reveal();
        Draw();
        ASSERT_EQ(BottomSeat(_game->GetSession()), kSeat1);
        EXPECT_EQ(Var("plateName0"), "Seat 2") << "nobody is 'you' at a table of two";
        EXPECT_EQ(Var("plateName1"), "Seat 3");
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(kSeat1, position);
            EXPECT_EQ(Var(Format("panelScore{}", position).c_str()), BECore::ToString(_game->GetMatch().Scores()[seat]));
            EXPECT_EQ(Var(Format("panelWind{}", position).c_str()) == "E", seat == kSeat1) << "East is the dealer's wind only";
        }
    }

    TEST_F(MahjongHudTest, NoOneIsMarkedYouWhenTwoPeoplePlayOrNobodyDoes) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Draw();
        for (int position = 0; position < kSeatCount; ++position) {
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()).find("You"), String::npos) << position;
        }

        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        for (int position = 0; position < kSeatCount; ++position) {
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()).find("You"), String::npos) << position;
        }
    }

    TEST_F(MahjongHudTest, TheVariablesFollowAnActionAndAreNotSetAgainWhileTheVersionStandsStill) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        const uint64_t varsVersion = CoreManager::GetUIVars().GetVersion();

        Draw();
        Draw();

        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), varsVersion) << "an unchanged table sets nothing";

        const uint64_t version = _game->GetSession().Version();
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        ASSERT_GT(_game->GetSession().Version(), version);
        Draw();

        EXPECT_EQ(Var("panelWall"), Format("Wall {}", Hand().GetWall().LiveCount()));
        EXPECT_NE(CoreManager::GetUIVars().GetVersion(), varsVersion);
    }

    TEST_F(MahjongHudTest, TheLabelsOnScreenShowTheScoresOfTheMatchAfterAHand) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        bool paid = false;
        for (uint32_t seed = 1; seed <= kHandsToTry && !paid; ++seed) {
            ASSERT_TRUE(_game->StartMatch(seed).has_value());
            _game->GetSession().RunComputers();
            ASSERT_TRUE(_game->GetSession().NextHand().has_value());
            paid = _game->GetMatch().Scores() != SeatScores{kExpectedStartingScore, kExpectedStartingScore, kExpectedStartingScore, kExpectedStartingScore};
        }
        ASSERT_TRUE(paid) << "one of the hands is won";

        Draw();

        const Match& match = _game->GetMatch();
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(0, position);  // a table of computers is seen from seat 0
            const String name = Text("SeatPlates", Format("PlateName{}", position).c_str());
            const String cell = PanelSeat(position);
            EXPECT_EQ(name, Format("Seat {}", seat + 1).c_str()) << "seat " << seat;
            const String wind = EnumUtils<Wind>::ToString(Hand().SeatWind(seat)).data();
            EXPECT_EQ(cell, Format("{} {}", wind.substr(0, 1), match.Scores()[seat])) << "seat " << seat;
        }
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "East 2");
        EXPECT_EQ(Text("CenterPanel", "PanelWall"), Format("Wall {}", Hand().GetWall().LiveCount()));
    }

    TEST_F(MahjongHudTest, TheVariablesAndTheLabelsAreInRussianWhenTheLanguageIsRussian) {
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        EXPECT_EQ(Var("panelRound"), "Восток 1");
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(0, position);
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()), Format("Место {}{}", seat + 1, seat == 0 ? " Вы" : "")) << "only the one person is marked, seat " << seat;
            const String wind = RussianWind(Hand().SeatWind(seat));
            EXPECT_EQ(Var(Format("panelWind{}", position).c_str()), wind.substr(0, 2)) << "one Cyrillic letter is two bytes";
            EXPECT_EQ(Var(Format("panelScore{}", position).c_str()), BECore::ToString(_game->GetMatch().Scores()[seat])) << "numbers are the same";
            EXPECT_EQ(PanelSeat(position), Format("{} {}", Var(Format("panelWind{}", position).c_str()), Var(Format("panelScore{}", position).c_str())));
        }
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "Восток 1");
        EXPECT_EQ(Text("CenterPanel", "PanelWall"), Format("Стена {}", Hand().GetWall().LiveCount()));
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "Новая игра");

        for (const SeatSetup& seats : {kTwoPeople, kAllComputers}) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Draw();
            for (int position = 0; position < kSeatCount; ++position) {
                EXPECT_EQ(Var(Format("plateName{}", position).c_str()).find("Вы"), String::npos) << "no one is 'you' at a table of " << (seats == kTwoPeople ? "two" : "no") << " people";
            }
        }
    }

    TEST_F(MahjongHudTest, TheRowsOfEachPanelLieInsideItWithThePaddingKept) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        SetWorstVars();
        static constexpr float kPanelPadding = 8.0f;  // static: cl takes no local variable as the default of the parameter below

        // The label of a seat plate is the plate's name box: it lies on the plate's lower part, so it keeps no padding at the bottom (the
        // bottom plate of the phone profile, lifted, ends where its label does)
        const auto expectInside = [&](const char* node, const char* name, const Rect& plate, float bottomPadding = kPanelPadding) {
            const UIElement* row = Element(node, name);
            ASSERT_NE(row, nullptr) << name;
            EXPECT_GE(row->rect.x, plate.x + kPanelPadding) << name;
            EXPECT_GE(row->rect.y, plate.y + kPanelPadding) << name;
            EXPECT_LE(row->rect.x + row->rect.w, plate.x + plate.w - kPanelPadding) << name;
            EXPECT_LE(row->rect.y + row->rect.h, plate.y + plate.h - bottomPadding) << name;
        };
        // The plate of a seat and the panel are painted by the table: their rectangles are the layout's (the viewer of the worst-case
        // layout is seat 0). The words of the panel lie inside it (its top, 282, is off the grid of 4, so the labels start at 284) and do not touch
        // each other
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            LayOutOnTheTable({"SeatPlates", "CenterPanel"}, window);  // in the view of the window's shape
            for (int position = 0; position < kSeatCount; ++position) {
                const Rect& plate = layout.zones.seatPlates[SeatAtPosition(layout.viewer, position)];
                expectInside("SeatPlates", Format("PlateName{}", position).c_str(), plate, 0.0f);
            }
            const char* const panelLabels[] = {"PanelRound", "PanelWall", "PanelSeat0", "PanelSeat1", "PanelSeat2", "PanelSeat3"};
            for (const char* name : panelLabels) {
                const UIElement* label = Element("CenterPanel", name);
                ASSERT_NE(label, nullptr) << name;
                EXPECT_GE(label->rect.x, layout.zones.centerPanel.x) << name;
                EXPECT_GE(label->rect.y, layout.zones.centerPanel.y) << name;
                EXPECT_LE(label->rect.x + label->rect.w, layout.zones.centerPanel.x + layout.zones.centerPanel.w) << name;
                EXPECT_LE(label->rect.y + label->rect.h, layout.zones.centerPanel.y + layout.zones.centerPanel.h) << name;
                EXPECT_FALSE(label->IsHitTestable()) << name << " takes no input";
                for (const char* other : panelLabels) {
                    if (other != name) {
                        EXPECT_TRUE(Apart(label->rect, Require(Element("CenterPanel", other)).rect)) << name << " overlaps " << other;
                    }
                }
            }
            // Each side's cell lies on that side of the panel: the top one above the middle, the bottom one below it, left and right beside it
            const Rect round = Element("CenterPanel", "PanelRound")->rect;
            EXPECT_LE(Element("CenterPanel", "PanelSeat2")->rect.y + Element("CenterPanel", "PanelSeat2")->rect.h, round.y);
            EXPECT_GE(Element("CenterPanel", "PanelSeat0")->rect.y, round.y + round.h);
            EXPECT_LE(Element("CenterPanel", "PanelSeat3")->rect.x + Element("CenterPanel", "PanelSeat3")->rect.w, round.x);
            EXPECT_GE(Element("CenterPanel", "PanelSeat1")->rect.x, round.x + round.w);
        });
    }

    TEST_F(MahjongHudTest, TheSeatPlatesLieAtTheRectanglesOfTheLayoutAndClearOfEverythingElseOnTheTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        // Everything that hides in the file is shown, so that its place is asked for
        const Vector<const char*> nodes{"Hud", "Actions", "Hints", "HintsButton", "SeatPlates", "CenterPanel"};
        for (const char* node : nodes) {
            const auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            ShowAll(*canvas, canvas->GetRoot());
            canvas->UpdateLayout(kViewWidth, kViewHeight);
        }
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            LayOutOnTheTable(nodes, window);

            // The file is by screen position and the viewer of the worst-case layout is seat 0, so position p is seat p: the label of a plate
            // names the region of its plate, so it lies inside the plate (the phone profile's lifted bottom plate included), centred on it
            // and under the ring box of the emblem (the view of a shape is its design, so a unit is one view unit)
            Vector<Rect> plates;
            for (int position = 0; position < kSeatCount; ++position) {
                const UIElement* name = Element("SeatPlates", Format("PlateName{}", position).c_str());
                ASSERT_NE(name, nullptr) << position;
                const Rect& expected = layout.zones.seatPlates[SeatAtPosition(layout.viewer, position)];
                EXPECT_GE(name->rect.x, expected.x) << position;
                EXPECT_LE(name->rect.x + name->rect.w, expected.x + expected.w) << position;
                EXPECT_NEAR(name->rect.x + name->rect.w * 0.5f, expected.x + expected.w * 0.5f, 0.5f) << position << ": centred on the plate";
                EXPECT_GE(name->rect.y, expected.y) << position;
                EXPECT_LE(name->rect.y + name->rect.h, expected.y + expected.h) << position << ": the label lies inside the plate";
                EXPECT_TRUE(Apart(name->rect, EmblemBox(expected, 1.0f))) << position << ": the label never overlaps the ring box of the emblem";
                EXPECT_FALSE(name->IsHitTestable()) << "a plate takes no input";
                plates.push_back(expected);
            }

            // The panels and the areas of the buttons that lie near: a grid unit clear of every plate
            struct Neighbour {
                const char* node;
                const char* element;
            };
            const Vector<Neighbour> neighbours{{"Hud", "MoveLine"}, {"Actions", "Hint"}, {"Actions", "ActionRow"}, {"Hints", "WaitPanel"}, {"Hints", "AdviceText"}, {"HintsButton", "HintButton"}};
            for (const Neighbour& neighbour : neighbours) {
                const UIElement* element = Element(neighbour.node, neighbour.element);
                ASSERT_NE(element, nullptr) << neighbour.element;
                ASSERT_FALSE(element->rect.IsEmpty()) << neighbour.element;
                for (size_t i = 0; i < plates.size(); ++i) {
                    EXPECT_TRUE(Apart(Grown(plates[i], kGridUnit), element->rect)) << neighbour.element << " is less than a grid unit from the plate at position " << i;
                }
                ExpectClearOfTable(element->rect, layout, neighbour.element);  // and no tile of the table as this window draws it, the phone hand included
            }

            // The hints (the corner of the removed round box) keep a grid unit from every other element of the HUD, from the plates under the
            // discard blocks and from the centre panel, which they leave free
            const Neighbour hints[] = {{"Hints", "WaitPanel"}, {"Hints", "AdviceText"}, {"HintsButton", "HintButton"}};
            Vector<Rect> others = ZonePlates(layout);
            others.push_back(layout.zones.centerPanel);
            for (const Neighbour& other : neighbours) {
                others.push_back(Element(other.node, other.element)->rect);
            }
            for (const Neighbour& hint : hints) {
                const Rect rect = Element(hint.node, hint.element)->rect;
                int equal = 0;
                for (const Rect& other : others) {
                    if (other.x == rect.x && other.y == rect.y && other.w == rect.w && other.h == rect.h) {
                        ++equal;  // the element itself (it is in the list of the neighbours)
                        continue;
                    }
                    EXPECT_TRUE(Apart(Grown(other, kGridUnit), rect)) << hint.element << " is less than a grid unit from the rect " << other.x << "," << other.y << " " << other.w << "x" << other.h;
                }
                EXPECT_EQ(equal, 1) << hint.element;
            }
        });
    }

    TEST_F(MahjongHudTest, ThePlatesSayWhoIsEastAfterTheDealMovesAndTheScoresAfterAHand) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        bool moved = false;
        for (uint32_t seed = 1; seed <= kHandsToTry && !moved; ++seed) {
            ASSERT_TRUE(_game->StartMatch(seed).has_value());
            const Seat east = _game->GetMatch().East();
            _game->GetSession().RunComputers();
            ASSERT_TRUE(_game->GetSession().NextHand().has_value());
            moved = _game->GetMatch().East() != east && _game->GetMatch().Scores() != SeatScores{kExpectedStartingScore, kExpectedStartingScore, kExpectedStartingScore, kExpectedStartingScore};
        }
        ASSERT_TRUE(moved) << "one of the hands is won by a seat that is not East";

        Draw();
        const Match& match = _game->GetMatch();
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(0, position);
            const bool east = seat == match.East();
            EXPECT_EQ(Var(Format("panelWind{}", position).c_str()) == "E", east) << "East is the seat that deals now, seat " << seat;
            EXPECT_EQ(Var(Format("panelScore{}", position).c_str()), BECore::ToString(match.Scores()[seat]));
            EXPECT_EQ(Hand().SeatWind(seat) == Wind::East, east);
        }
    }

    TEST_F(MahjongHudTest, ALanguageSwitchPutsTheWordsAgainAndNothingIsSetAgainWhileNothingChanges) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        EXPECT_EQ(Var("panelRound"), "East 1");
        const uint64_t varsVersion = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), varsVersion) << "an unchanged table sets nothing";

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();

        EXPECT_NE(CoreManager::GetUIVars().GetVersion(), varsVersion) << "the language is a change";
        EXPECT_EQ(Var("panelRound"), "Восток 1");
        EXPECT_EQ(Var("plateName0").find("Место 1 "), 0u) << Var("plateName0");
        EXPECT_EQ(Text("SeatPlates", "PlateName0").find("Место 1 "), 0u) << Text("SeatPlates", "PlateName0");
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "Восток 1");
        const uint64_t russian = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), russian) << "and unchanged again in the new language";

        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Draw();
        EXPECT_EQ(Var("panelRound"), "East 1");
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "East 1");
    }

    TEST_F(MahjongHudTest, TheSeatChoiceIsWordedInTheLanguageOfTheTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(Text("Setup", "Title"), "New game: who plays?");
        EXPECT_EQ(Text("Setup", "SeatCaption0"), "Seat 1");
        EXPECT_EQ(Text("Setup", "Seat3Computer"), "Computer");
        EXPECT_EQ(Text("Setup", "Start"), "Start");
        EXPECT_EQ(Text("Setup", "SetupTutorial"), "?");
        EXPECT_EQ(ShownTooltip(Element("Setup", "SetupTutorial")), "Tutorial");

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Text("Setup", "Title"), "Новая игра: кто играет?");
        EXPECT_EQ(Text("Setup", "SeatCaption0"), "Место 1");
        EXPECT_EQ(Text("Setup", "SeatCaption3"), "Место 4");
        EXPECT_EQ(Text("Setup", "Seat1Person"), "Человек");
        EXPECT_EQ(Text("Setup", "Seat3Computer"), "Компьютер");
        EXPECT_EQ(Text("Setup", "Start"), "Начать");
        EXPECT_EQ(ShownTooltip(Element("Setup", "SetupTutorial")), "Обучение");
        EXPECT_EQ(SeatKindVar(1), "computer") << "the values of the segments are ids, not words";
    }

    TEST_F(MahjongHudTest, NoKeyIsMissingWhenEveryCanvasOfTheSceneIsShownInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        for (const char* node :
             {"Actions", "ActionsCompact", "Hud", "SeatPlates", "CenterPanel", "HudMenu", "Handoff", "HandOver", "HandOverAction", "MatchOver", "Setup", "Consent", "Rules", "RulesAction"}) {
            UICanvasComponent::SetVisibleByName(*scene, PoolString::Intern(node), true);
            const auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            ShowAll(*canvas, canvas->GetRoot());
        }

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            Draw();
            Draw();
            for (const auto& missing : CoreManager::GetUIStrings().GetMissing()) {
                ADD_FAILURE() << "the key " << missing.key.c_str() << " has no text in " << missing.language.ToStringView().data() << " (drawn in " << language.ToStringView().data() << ")";
            }
        });
        EXPECT_TRUE(CoreManager::GetUIStrings().GetMissing().empty());
    }

    // ----- the size matrix -----

    TEST_F(MahjongHudTest, TheHudPassesTheSizeMatrixInEveryLanguageWithTheLongestTextsAndEveryWordFits) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            SetWorstVars();

            // The labels are no touch target; the one button of the HUD is in `HudMenu`, a Screen canvas with the engine's touch minimum
            const float minTouch = EngineTouchMinimum();
            ExpectPassesTheMatrix("Hud", minTouch);
            ExpectPassesTheMatrix("SeatPlates", minTouch);
            ExpectPassesTheMatrix("CenterPanel", minTouch);
            ExpectPassesTheMatrix("HudMenu", minTouch);
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("Hud", output.width, output.height, kButtonAir);
                ExpectWordsFit("SeatPlates", output.width, output.height, kButtonAir);
                ExpectWordsFit("CenterPanel", output.width, output.height, kButtonAir);
                ExpectWordsFit("HudMenu", output.width, output.height, kButtonAir);
            }
            // The same on the whole matrix, each canvas against the view of its window's shape (the portrait variants of the files)
            for (const char* node : {"Hud", "SeatPlates", "CenterPanel", "HudMenu"}) {
                const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(node)), kButtonAir);
                EXPECT_TRUE(cut.empty()) << node << ": " << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            }
            EXPECT_GE(Require(Element("HudMenu", "NewGame")).rect.h, kMinControlHeight);
            // Both buttons of the menu are shown together, the word of each in the language of the table
            Draw();  // the word of `NewGame` is a variable the HUD publishes at a draw
            ASSERT_TRUE(OnScreen("HudMenu", "Options"));
            ASSERT_TRUE(OnScreen("HudMenu", "NewGame"));
            EXPECT_GE(Element("HudMenu", "Options")->rect.h, kMinControlHeight);
            EXPECT_EQ(ShownTooltip(Element("HudMenu", "Options")), Tr(CoreManager::GetUIStrings(), "hud.options").c_str());
            EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), Tr(CoreManager::GetUIStrings(), "hud.newGame").c_str());
        });
    }

    TEST_F(MahjongHudTest, TheLeaveRoomWordFitsTheButtonOfTheMenuOnTheMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            const UIStrings& strings = CoreManager::GetUIStrings();
            CoreManager::GetUIVars().Set("newGameWord"_intern, StringView(LongestText({Tr(strings, "hud.newGame"), Tr(strings, "hud.leaveRoom")})));
            ExpectPassesTheMatrix("HudMenu", EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("HudMenu", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("HudMenu")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
    }

    TEST_F(MahjongHudTest, TheSetupPanelPassesTheSizeMatrixInEveryLanguageAndEveryWordFitsAndEverySegmentIsATouchTarget) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());

            // In the design size the controls are as high as main's anatomy has them
            Draw();
            Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (const char* kind : {"Person", "Computer"}) {
                    const UIElement* segment = Element("Setup", Format("Seat{}{}", seat, kind).c_str());
                    ASSERT_NE(segment, nullptr);
                    EXPECT_GE(segment->rect.h, kMinControlHeight) << seat << kind;
                }
            }
            for (const char* segmentName : {"Hands16", "Hands8"}) {
                const UIElement* segment = Element("Setup", segmentName);
                ASSERT_NE(segment, nullptr) << segmentName;
                EXPECT_GE(segment->rect.h, kMinControlHeight) << segmentName;
            }
            EXPECT_GE(Require(Element("Setup", "Start")).rect.h, kMinControlHeight);

            // In every window, scale mode and user scale: the engine's touch minimum, and every word whole
            ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("Setup", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Setup")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
    }

    TEST_F(MahjongHudTest, TheHomeScreenPassesTheSizeMatrixInEveryLanguageAndEveryWordFits) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        Draw();
        // The buttons of a saved match, as the HUD shows them while there is one (`MahjongHomeTest` does it with a real save)
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomeContinue"_intern, true));
        ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomePlaySmall"_intern, true));
        ASSERT_TRUE(UICanvasComponent::SetElementVisibleByName(*scene, "HomePlay"_intern, false));
        ASSERT_TRUE(CanvasShown("Home"));

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            ExpectPassesTheMatrix("Home", EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("Home", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Home")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
    }

    TEST_F(MahjongHudTest, TheRulesRowDropsNothingAndEveryPresetsNameAndLineFitInEveryWindowAndEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            for (const RulePresetWords& preset : OfferedRulePresets()) {
                SCOPED_TRACE(String(preset.preset).c_str());
                EmitAction("MahjongSetRules", String(preset.preset).c_str());
                Draw();
                ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
                // The header of a dropdown is no plain label, so it is asked by itself; the line has to be whole too
                Vector<String> narrow;
                auto setup = Canvas("Setup");
                ASSERT_TRUE(setup);
                ForEachMatrixWindow([&](const MatrixWindow& window) {
                    for (const CanvasScaleMode mode : {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize}) {
                        for (const float userScale : {1.0f, 1.5f}) {
                            const UICanvasResolved resolved = LayOutInWindow(*setup, window, mode, userScale);
                            for (const char* name : {"SetupRules", "RulesLine"}) {
                                const UIElement& element = Require(Element("Setup", name));
                                const UIContentFit fit = element.CheckContent(element.rect.w, element.rect.h, resolved.scale);
                                if (element.rect.IsEmpty() || (fit.hasContent && !fit.fits)) {
                                    narrow.push_back(String(Format("{} x{}: {} {} x {}", window.label.c_str(), userScale, name, element.rect.w, element.rect.h).c_str()));
                                }
                            }
                        }
                    }
                });
                EXPECT_TRUE(narrow.empty()) << narrow.size() << " windows cut the rules, the first: " << (narrow.empty() ? "" : narrow.front());
            }
        });
    }

    TEST_F(MahjongHudTest, TheOpenListOfTheRulesPassesTheSizeMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupRules"));
        Draw();
        const auto* dropdown = Require(Element("Setup", "SetupRules")).Cast<UIDropdown>();
        ASSERT_NE(dropdown, nullptr);
        ASSERT_TRUE(dropdown->IsPopupOpen());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Setup")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
        Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
        EXPECT_NEAR(Require(Element("Setup", "SetupRules6")).rect.h, kSetupControlHeight, 0.01f) << "the options are the full touch size in the design window";
    }

    TEST_F(MahjongHudTest, TheSeatChoiceFollowsTheModalAnatomyAndTheGridGaps) {
        constexpr float kRowHeight = 64.0f;
        constexpr float kGroupCaptionHeight = 24.0f;
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());
        Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);

        const Rect& plate = Require(Element("Setup", "Plate")).rect;
        // The header band is a row that holds the title and the close cross, higher than the other screens' so the cross is a touch target
        const UIElement* title = Element("Setup", "TitleRow");
        ASSERT_NE(title, nullptr);
        EXPECT_TRUE(SameColor(title->color, PaletteColor("header")));
        EXPECT_TRUE(SameColor(Require(Element("Setup", "Plate")).color, PaletteColor("surface")));
        EXPECT_EQ(title->rect.x, plate.x + kModalPadding);
        EXPECT_EQ(title->rect.y, plate.y + kModalPadding);
        EXPECT_EQ(title->rect.h, kSetupControlHeight);
        EXPECT_EQ(title->rect.w, plate.w - 2 * kModalPadding);

        // Two raised groups under the title band, each with a caption of its own: the four seats, then the number of hands. The rows of a group
        // lie against each other (the group is the card, a row has no colour); each row has a muted caption and a choice group.
        struct Group {
            String name, caption;
            Vector<String> rows;
        };
        const Vector<Group> groups{{"SeatsGroup", "SeatsCaption", {"SeatRow0", "SeatRow1", "SeatRow2", "SeatRow3"}}, {"MatchGroup", "MatchCaption", {"HandsRow", "RulesRow", "RulesLine"}}};
        const Rect* above = &title->rect;
        for (const Group& entry : groups) {
            SCOPED_TRACE(entry.name);
            const UIElement* group = Element("Setup", entry.name.c_str());
            ASSERT_NE(group, nullptr);
            EXPECT_TRUE(SameColor(group->color, PaletteColor("surfaceRaised")));
            EXPECT_EQ(GapBelow(*above, group->rect), kModalGap);
            above = &group->rect;
            const UIElement* heading = Element("Setup", Format("{}Row", entry.caption).c_str());
            ASSERT_NE(heading, nullptr);
            EXPECT_EQ(heading->rect.y, group->rect.y);
            EXPECT_EQ(heading->rect.h, kGroupCaptionHeight);
            const UIElement* word = Element("Setup", entry.caption.c_str());
            ASSERT_NE(word, nullptr);
            EXPECT_TRUE(SameColor(Require(word->GetComponent<UITextComponent>()).textColor, PaletteColor("textMuted")));
            EXPECT_GT(word->rect.x, heading->rect.x) << "the word is set in from the edge of the group";

            const Rect* rowAbove = &heading->rect;
            for (const String& rowName : entry.rows) {
                SCOPED_TRACE(rowName);
                const UIElement* row = Element("Setup", rowName.c_str());
                ASSERT_NE(row, nullptr);
                EXPECT_EQ(GapBelow(*rowAbove, row->rect), 0.0f) << "the rows of a group lie against each other";
                rowAbove = &row->rect;
                if (rowName == "RulesLine") {
                    continue;  // a line of text under the rules' row, not a row of a choice
                }
                EXPECT_EQ(row->rect.h, kRowHeight);
                EXPECT_EQ(row->rect.x, group->rect.x);
                EXPECT_EQ(row->rect.w, group->rect.w);

                if (rowName == "RulesRow") {
                    ExpectTheRulesRow(*row);
                    continue;
                }
                const bool hands = rowName == "HandsRow";
                const char index = rowName.back();
                const UIElement* caption = Element("Setup", hands ? "HandsCaption" : Format("SeatCaption{}", index).c_str());
                ASSERT_NE(caption, nullptr);
                EXPECT_TRUE(SameColor(Require(caption->GetComponent<UITextComponent>()).textColor, PaletteColor("textMuted")));
                EXPECT_EQ(caption->rect.x, row->rect.x + kRowPadding);
                const UIElement* choice = Element("Setup", hands ? "HandsChoice" : Format("SeatKind{}", index).c_str());
                ASSERT_NE(choice, nullptr);
                EXPECT_EQ(choice->rect.x, caption->rect.x + caption->rect.w + kModalGap);
                const UIElement* level = hands ? nullptr : Element("Setup", Format("SeatLevel{}", index).c_str());
                if (level != nullptr && !level->rect.IsEmpty()) {
                    EXPECT_EQ(choice->rect.x + choice->rect.w + kModalGap, level->rect.x) << "the dropdown of a computer seat follows its group";
                    EXPECT_EQ(level->rect.x + level->rect.w, row->rect.x + row->rect.w - kRowPadding) << "and ends inside the row's padding";
                    EXPECT_EQ(level->rect.y, row->rect.y + kRowPadding);
                    EXPECT_EQ(level->rect.y + level->rect.h, row->rect.y + row->rect.h - kRowPadding);
                    EXPECT_TRUE(SameColor(level->color, PaletteColor("neutral")));
                } else {
                    EXPECT_EQ(choice->rect.x + choice->rect.w, row->rect.x + row->rect.w - kRowPadding) << "the group ends inside the row's padding";
                }
                EXPECT_EQ(choice->rect.y, row->rect.y + kRowPadding);
                EXPECT_EQ(choice->rect.y + choice->rect.h, row->rect.y + row->rect.h - kRowPadding);

                EXPECT_FALSE(choice->children.empty());
                for (const auto& segment : choice->children) {
                    ASSERT_NE(segment, nullptr);
                    EXPECT_TRUE(SameColor(segment->selectedColor, PaletteColor("primary"))) << "the chosen segment is the confirming colour";
                    EXPECT_TRUE(SameColor(segment->color, PaletteColor("neutral"))) << "the others are neutral";
                    EXPECT_GE(segment->rect.x, choice->rect.x);
                    EXPECT_LE(segment->rect.x + segment->rect.w, choice->rect.x + choice->rect.w);
                    EXPECT_EQ(segment->rect.h, choice->rect.h);
                }
            }
            EXPECT_EQ(group->rect.y + group->rect.h, rowAbove->y + rowAbove->h) << "the group ends with its last row";
        }

        EXPECT_EQ(Element("Setup", "OptionsRow"), nullptr) << "the page Options is opened from the HUD, not from the seat choice";

        const UIElement* start = Element("Setup", "Start");
        ASSERT_NE(start, nullptr);
        EXPECT_TRUE(SameColor(start->color, PaletteColor("primary")));
        EXPECT_EQ(start->rect.h, kMainButtonHeight);
        EXPECT_EQ(GapBelow(*above, start->rect), kModalSectionGap) << "Start is set apart from the rows by 16";
        const UIElement* online = Element("Setup", "SetupOnline");
        ASSERT_NE(online, nullptr);
        EXPECT_TRUE(SameColor(online->color, PaletteColor("secondary")));
        EXPECT_EQ(online->rect.x, plate.x + kModalPadding) << "the row of Start opens with the Online button";
        EXPECT_NEAR(start->rect.x + start->rect.w, plate.x + plate.w - kModalPadding, kRowTolerance);
        EXPECT_EQ(start->rect.y + start->rect.h, plate.y + plate.h - kModalPadding) << "the plate holds Start and nothing more";
        EXPECT_LE(plate.y + plate.h, kViewHeight);
    }

    TEST_F(MahjongHudTest, TheSeatChoiceIsACardOfTwoGroupsWithACaptionEachInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
            const UIStrings& strings = CoreManager::GetUIStrings();
            EXPECT_EQ(Text("Setup", "SeatsCaption"), Tr(strings, "setup.seats").c_str());
            EXPECT_EQ(Text("Setup", "MatchCaption"), Tr(strings, "setup.match").c_str());
            EXPECT_NE(Text("Setup", "SeatsCaption"), "setup.seats") << "the key exists in this language";
            EXPECT_NE(Text("Setup", "MatchCaption"), "setup.match");

            const UIElement* seats = Element("Setup", "SeatsGroup");
            const UIElement* match = Element("Setup", "MatchGroup");
            const UIElement* plate = Element("Setup", "Plate");
            ASSERT_TRUE(seats != nullptr && match != nullptr && plate != nullptr);
            EXPECT_GT(plate->box.cornerRadius.topLeft, seats->box.cornerRadius.topLeft) << "the card is rounder than the groups on it";
            for (const UIElement* group : {seats, match}) {
                EXPECT_EQ(group->rect.x, plate->rect.x + kModalPadding);
                EXPECT_EQ(group->rect.w, plate->rect.w - 2 * kModalPadding);
                EXPECT_GT(group->box.borderWidth, 0.0f);
            }
            // Four seats in the first group, the hands in the second, and the seat rows are not in the second
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const UIElement* row = Element("Setup", Format("SeatRow{}", seat).c_str());
                ASSERT_NE(row, nullptr);
                EXPECT_GE(row->rect.y, seats->rect.y);
                EXPECT_LE(row->rect.y + row->rect.h, seats->rect.y + seats->rect.h);
            }
            for (const char* name : {"HandsRow", "RulesRow", "RulesLine"}) {
                const UIElement& row = Require(Element("Setup", name));
                EXPECT_GE(row.rect.y, match->rect.y) << name;
                EXPECT_LE(row.rect.y + row.rect.h, match->rect.y + match->rect.h) << name;
            }
        });
    }

    TEST_F(MahjongHudTest, TheSelectedSegmentIsDrawnInTheFillOfThePrimaryRole) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());

        const auto* chosen = Element("Setup", "Seat0Person");
        const auto* other = Element("Setup", "Seat0Computer");
        ASSERT_TRUE(chosen != nullptr && other != nullptr);
        ASSERT_TRUE(chosen->selected);
        ASSERT_FALSE(other->selected);
        EXPECT_TRUE(SameColor(chosen->GetStateLook().fill, PaletteColor("primary"))) << "the choice is read from the colour, not only from the bar";
        EXPECT_FALSE(SameColor(other->GetStateLook().fill, PaletteColor("primary")));
        EXPECT_TRUE(SameColor(other->GetStateLook().fill, PaletteColor("neutral")));
    }

    TEST_F(MahjongHudTest, TheHudCoversNoTileOfTheWorstTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);

            // The plates the table paints under the discard blocks and the wall ring
            const Vector<Rect> plates = ZonePlates(layout);

            // The line of the last move is hidden until a move is made: shown here, so that its place is checked too
            Require(Canvas("Hud")).SetElementVisible("MoveLine"_intern, true);

            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                Draw();
                LayOutOnTheTable({"CenterPanel", "Hud"}, window);  // and in the view of the window's shape
                // The words of the centre panel lie on the plate of the wall ring on purpose (inside the ring: no tile there); the line of the last
                // move is clear of every plate
                const auto expectClearOfTiles = [&](const char* node, const char* name) -> const UIElement* {
                    const UIElement* element = Element(node, name);
                    EXPECT_NE(element, nullptr) << name;
                    if (element == nullptr) {
                        return nullptr;
                    }
                    EXPECT_FALSE(element->rect.IsEmpty()) << name;
                    for (const TileSlot& slot : layout.slots) {
                        EXPECT_TRUE(Apart(slot.rect, element->rect)) << name << " covers role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                    }
                    return element;
                };
                for (const char* name : {"PanelRound", "PanelWall", "PanelSeat0", "PanelSeat1", "PanelSeat2", "PanelSeat3"}) {
                    expectClearOfTiles("CenterPanel", name);
                }
                if (const UIElement* line = expectClearOfTiles("Hud", "MoveLine"); line != nullptr) {
                    // A gap of one grid unit at least: panels that touch a plate edge to edge merge with it on screen
                    const Rect aired = Grown(line->rect, kGridUnit);
                    for (size_t i = 0; i < plates.size(); ++i) {
                        EXPECT_TRUE(Apart(plates[i], aired)) << "MoveLine is less than one grid unit from plate " << i;
                    }
                }
            });
        });
    }

    // ----- the move line -----

    TEST_F(MahjongHudTest, TheMoveLineIsEmptyAtTheStartAndWordsTheLastMoveAfterwards) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        EXPECT_EQ(Var("lastMove"), "");
        EXPECT_FALSE(MoveLineShown()) << "no empty plate";

        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());  // East's discard
        Draw();

        ASSERT_EQ(Hand().Moves().size(), 1u);
        const HandMove& move = Hand().Moves().back();
        EXPECT_EQ(move.kind, MoveKind::Discard);
        EXPECT_EQ(Var("lastMove"), ExpectedLastMove());
        EXPECT_EQ(Var("lastMove").find(Format("Seat {} (", move.seat + 1)), 0u) << Var("lastMove");
        EXPECT_NE(Var("lastMove").find(" discarded "), String::npos) << Var("lastMove");
        EXPECT_TRUE(MoveLineShown());
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
        EXPECT_EQ(Text("Hud", "MoveText"), Var("lastMove"));
    }

    TEST_F(MahjongHudTest, TheMoveLineWordsAClaimAndTheNextDiscardAndAnEmptyLineGoesWhenANewHandStarts) {
        bool claimed = false;
        for (uint32_t seed = 1; seed <= kHandsToTry && !claimed; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers, seed));
            claimed = StepUntilMove(MoveKind::ClaimPung);
        }
        ASSERT_TRUE(claimed) << "a pung is claimed in one of the hands";
        Draw();

        EXPECT_EQ(Var("lastMove"), ExpectedLastMove());
        EXPECT_NE(Var("lastMove").find(" claimed "), String::npos) << Var("lastMove");
        EXPECT_NE(Var("lastMove").find(" for a pung"), String::npos) << Var("lastMove");
        EXPECT_TRUE(MoveLineShown());

        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());  // the claimer discards
        Draw();
        EXPECT_EQ(Hand().Moves().back().kind, MoveKind::Discard);
        EXPECT_EQ(Var("lastMove"), ExpectedLastMove());

        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));  // a new match: no move yet
        Draw();
        EXPECT_EQ(Var("lastMove"), "");
        EXPECT_FALSE(MoveLineShown());
    }

    TEST_F(MahjongHudTest, TheMoveLineIsEmptyWhenTheHandIsOverAndTheEndScreensSpeak) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_FALSE(Hand().Moves().empty());

        Draw();

        EXPECT_EQ(Var("lastMove"), "");
        EXPECT_FALSE(MoveLineShown());
        ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        Draw();
        EXPECT_EQ(Var("lastMove"), "") << "and the next hand has no move yet";
    }

    TEST_F(MahjongHudTest, TheMoveLineIsWordedAgainInTheOtherLanguageAndNothingIsSetWhileNothingChanges) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        const String english = Var("lastMove");
        ASSERT_FALSE(english.empty());
        const uint64_t varsVersion = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), varsVersion) << "an unchanged table sets nothing";

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();

        EXPECT_NE(Var("lastMove"), english);
        EXPECT_EQ(Var("lastMove"), ExpectedLastMove());
        EXPECT_EQ(Var("lastMove").find("Место "), 0u) << Var("lastMove");
        EXPECT_NE(Var("lastMove").find(" сбросило "), String::npos) << Var("lastMove");
        EXPECT_EQ(Text("Hud", "MoveText"), Var("lastMove"));
        const uint64_t russian = CoreManager::GetUIVars().GetVersion();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), russian);

        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Draw();
        EXPECT_EQ(Var("lastMove"), english);
    }

    TEST_F(MahjongHudTest, TheMoveLineNamesNoTileOfAConcealedKong) {
        // A concealed kong is public as a fact only: the sentence names the seat and no tile
        FixedWallSpec spec;
        spec.hands[0] = "1p 1p 1p 1p 2m 4m 6m 3s 5s 7s Sw Ww Rd";  // the dealer holds four of a kind and acts first
        spec.hands[1] = "2p 5p 8p 2s 5s 8s 3m 6m 9m 4p 7s 1m Nw";
        spec.hands[2] = "3p 6p 9p 3s 6s 9s 4m 7m 5m 4s 7p 1s Wd";
        spec.hands[3] = "4p 7p 1s 4s 8m 2s 9s 5p 8p 6p 1m 2m Gd";
        spec.live = "Ew 9m";
        FixedStart position;
        position.deal = MakeFixedDeal(spec);
        MahjongSettings settings = _game->GetSettings();
        settings.flowers = false;
        _game->SetSettings(settings);
        _game->SetSeats(kDefaultSeatSetup);
        ASSERT_TRUE(_game->StartFixedMatch(kSeed, position).has_value());
        ASSERT_EQ(_game->GetSession().Actor(), 0);
        ASSERT_TRUE(_game->GetSession().ActorIsPerson());

        ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakeConcealedKong(T("1p"))).has_value());
        ASSERT_EQ(Hand().Moves().back().kind, MoveKind::ConcealedKong);
        Draw();

        EXPECT_EQ(Var("lastMove"), ExpectedLastMove());
        EXPECT_NE(Var("lastMove").find("concealed kong"), String::npos) << Var("lastMove");
        for (const char* word : {"Dots", "Bamboo", "Characters", "Dragon", "Wind"}) {
            EXPECT_EQ(Var("lastMove").find(word), String::npos) << Var("lastMove");
        }
    }

    TEST_F(MahjongHudTest, TheMoveLinePassesTheSizeMatrixInEveryLanguageWithTheLongestSentenceAndEveryWordFits) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        ASSERT_TRUE(MoveLineShown());

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            SetWorstVars();
            for (const String& longest : {LongestMoveText(), LongestRoomNoticeText()}) {
                SCOPED_TRACE(longest.c_str());
                ASSERT_FALSE(longest.empty());
                CoreManager::GetUIVars().Set("lastMove"_intern, StringView(longest));

                ExpectPassesTheMatrix("Hud", EngineTouchMinimum());
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit("Hud", output.width, output.height, kButtonAir);
                }
                const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Hud")), kButtonAir);  // in the portrait view too: the plate is narrower there
                EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            }
        });
    }

    // ----- the move line, shown by a machine of the bindings (`config/MahjongBindings.xml`) -----

    TEST_F(MahjongHudTest, TheMoveLineFollowsTheFactsOfTheTableThroughAHandAndANewHand) {
        Draw();
        EXPECT_FALSE(MoveLineShown()) << "no match yet";
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        EXPECT_FALSE(MoveLineShown()) << "no move yet";
        int steps = 0;
        while (_game->GetSession().GetPhase() == SessionPhase::Playing && _game->GetSession().StepComputer().has_value()) {
            Draw();
            ++steps;
            const bool playing = _game->GetSession().GetPhase() == SessionPhase::Playing;
            EXPECT_EQ(MoveLineShown(), playing && !Hand().Moves().empty()) << "step " << steps;
            EXPECT_EQ(MoveLineShown(), !Var("lastMove").empty()) << "the plate shows exactly while it has a text, step " << steps;
        }
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_FALSE(MoveLineShown());
        ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        Draw();
        EXPECT_FALSE(MoveLineShown()) << "a new hand has no move yet";
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        EXPECT_TRUE(MoveLineShown());
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_TRUE(MoveLineShown()) << "the language switch rewords the line and keeps the plate";
        EXPECT_EQ(MoveLineShown(), !Var("lastMove").empty());
    }

    TEST_F(MahjongHudTest, ASteadyFrameAnnouncesNoFactsAndMovesNeitherTheVariablesNorAMachine) {
        struct Heard : public SubscriptionHolder {
            int events = 0;
            Heard() {
                Subscribe<HudFactsChangedEvent, &Heard::On>(this);
            }
            void On(const HudFactsChangedEvent& /*event*/) {
                ++events;
            }
        };
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Heard heard;
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        ASSERT_TRUE(MoveLineShown());
        EXPECT_EQ(heard.events, 1);
        const uint64_t transitions = TransitionsOfTheMachines();
        const uint64_t varsVersion = CoreManager::GetUIVars().GetVersion();
        for (int frame = 0; frame < 3; ++frame) {
            UpdateScene();
            Draw();
        }
        EXPECT_EQ(heard.events, 1) << "a frame where nothing moved announces nothing";
        EXPECT_EQ(TransitionsOfTheMachines(), transitions);
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), varsVersion);

        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        EXPECT_EQ(heard.events, 1) << "a second move leaves the facts as they are";
        EXPECT_EQ(TransitionsOfTheMachines(), transitions);
        EXPECT_TRUE(MoveLineShown());
    }

    class MahjongHudNoBindingsTest : public MahjongHudTest {
    protected:
        bool HandsBindings() const override {
            return false;
        }
    };

    TEST_F(MahjongHudNoBindingsTest, WithoutTheBindingsConfigTheMoveLineAndTheStandingsStayHidden) {
        ASSERT_FALSE(CoreManager::GetConfigManager().HasConfig(kBindingsConfigName));
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        UpdateScene();
        Draw();
        ASSERT_FALSE(Var("lastMove").empty());
        EXPECT_FALSE(MoveLineShown());
        ASSERT_NO_FATAL_FAILURE(PlayMatchToTheEnd());
        UpdateScene();
        Draw();
        EXPECT_FALSE(CanvasShown("MatchOver"));
    }

    // ----- the name of the selected tile -----

    TEST_F(MahjongHudTest, TheSelectedTileLabelIsClearOfTheTableAndTheHudAndFitsInEveryLanguageAndWindow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        EXPECT_FALSE(OnScreen("Hud", "SelectedTile")) << "hidden while nothing is selected";
        // Everything that hides in the files is shown, so that its place is asked for
        const Vector<const char*> nodes{"Hud", "Actions", "Hints", "HintsButton"};
        for (const char* node : nodes) {
            const auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            ShowAll(*canvas, canvas->GetRoot());
        }

        // In the table of each shape: the design window of the landscape view, of the portrait one, of the wide one and of the narrow one
        for (const TableShape shape : {TableShape::Landscape, TableShape::Portrait, TableShape::Wide, TableShape::Narrow}) {
            const MatrixWindow window = DesignWindowOf(shape);
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            const Vector<Rect> plates = ZonePlates(layout);
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(Format("{} {}", window.label.c_str(), language.ToStringView().data()).c_str());
                const String longest = LongestSelectedText();
                ASSERT_FALSE(longest.empty());
                CoreManager::GetUIVars().Set("selectedTileText"_intern, StringView(longest));
                LayOutOnTheTable(nodes, window);

                const UIElement* label = Element("Hud", "SelectedTile");
                ASSERT_NE(label, nullptr);
                ASSERT_FALSE(label->rect.IsEmpty());
                for (const TileSlot& slot : layout.slots) {
                    EXPECT_TRUE(Apart(slot.rect, label->rect)) << "covers role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
                }
                const Rect aired = Grown(label->rect, kGridUnit);
                for (size_t i = 0; i < plates.size(); ++i) {
                    EXPECT_TRUE(Apart(plates[i], aired)) << "less than one grid unit from plate " << i;
                }
                EXPECT_TRUE(Apart(layout.zones.centerPanel, aired));
                struct Neighbour {
                    const char* node;
                    const char* element;
                };
                const Neighbour others[] = {{"Hud", "MoveLine"}, {"Actions", "Hint"}, {"Actions", "ActionRow"}, {"Hints", "WaitPanel"}, {"Hints", "AdviceText"}, {"HintsButton", "HintButton"}};
                for (const Neighbour& other : others) {
                    EXPECT_TRUE(Apart(Require(Element(other.node, other.element)).rect, label->rect)) << other.element;
                }
                // The tile, raised by its rise, does not reach the label either
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role == SlotRole::HandTile) {
                        EXPECT_TRUE(Apart(RaisedRect(slot.rect), label->rect)) << "the raised hand tile " << slot.index;
                    }
                }

                ExpectPassesTheMatrix("Hud", EngineTouchMinimum());
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit("Hud", output.width, output.height, kButtonAir);
                }
            });
        }
    }

    // ----- the language row (on the page Options) -----

    TEST_F(MahjongHudTest, TheLanguageRowShowsTheLanguageOfTheGameAndEachLanguageIsWrittenInItself) {
        _game->Start();
        _game->OpenOptions();
        Draw();
        ASSERT_TRUE(OptionsShown());

        EXPECT_EQ(Var("language"), "en");
        EXPECT_EQ(Text("Options", "LanguageCaption"), "Language");
        EXPECT_EQ(Text("Options", "LanguageEn"), "English");
        EXPECT_EQ(Text("Options", "LanguageRu"), "Русский");
        EXPECT_TRUE(Require(Element("Options", "LanguageEn")).selected);
        EXPECT_FALSE(Require(Element("Options", "LanguageRu")).selected);
        EXPECT_GE(Require(Element("Options", "LanguageEn")).rect.h, kMinControlHeight);
        EXPECT_GE(Require(Element("Options", "LanguageRu")).rect.h, kMinControlHeight);

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Text("Options", "LanguageEn"), "English") << "a language is written the same in both";
        EXPECT_EQ(Text("Options", "LanguageRu"), "Русский");
        EXPECT_EQ(Text("Options", "LanguageCaption"), "Язык");
    }

    TEST_F(MahjongHudTest, AClickOnRussianChangesTheGameAndTheWordsOfSetupAndTheHud) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        _game->OpenOptions();
        Draw();
        ASSERT_EQ(_game->GetLanguage(), "en"_intern);

        ASSERT_TRUE(ClickElement("Options", "LanguageRu"));
        Draw();

        EXPECT_EQ(_game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
        EXPECT_EQ(Var("language"), "ru");
        EXPECT_TRUE(Require(Element("Options", "LanguageRu")).selected);
        EXPECT_FALSE(Require(Element("Options", "LanguageEn")).selected);
        EXPECT_EQ(Text("Setup", "Title"), "Новая игра: кто играет?");
        EXPECT_EQ(Text("Setup", "Seat3Computer"), "Компьютер");
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "Восток 1");
        EXPECT_EQ(Var("panelRound"), "Восток 1");
        EXPECT_EQ(SeatKindVar(1), "computer") << "the seats are untouched";

        ASSERT_TRUE(ClickElement("Options", "LanguageEn"));
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "en"_intern);
        EXPECT_EQ(Text("Setup", "Title"), "New game: who plays?");
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "East 1");
    }

    TEST_F(MahjongHudTest, TheChoiceIsKeptByStartNewGameAndAControlReset) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        _game->OpenOptions();
        Draw();
        ASSERT_TRUE(ClickElement("Options", "LanguageRu"));
        ASSERT_TRUE(ClickElement("Options", "Back"));
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(OptionsShown());
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern) << "a started match speaks the language of the game";
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "Новая игра");

        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();
        EXPECT_TRUE(HomeShown());
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        _game->OpenOptions();
        Draw();
        EXPECT_EQ(Var("language"), "ru") << "the row shows the language the game has";
        EXPECT_TRUE(Require(Element("Options", "LanguageRu")).selected);
        EXPECT_EQ(Text("Setup", "Start"), "Начать");

        ASSERT_TRUE(ResetText(*_game->AsControllable(), R"({"seed": 5})").has_value());
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "ru"_intern);
        EXPECT_EQ(Text("CenterPanel", "PanelRound"), "Восток 1");
    }

    TEST_F(MahjongHudTest, AnUnknownLanguageChangesNothingAndNeitherDoesAClickWhileThePanelIsClosed) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        _game->OpenOptions();
        Draw();
        EmitAction("MahjongSetLanguage", "de");
        EmitAction("MahjongSetLanguage", "");
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "en"_intern);
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "en"_intern);
        EXPECT_EQ(Var("language"), "en") << "the variable keeps the truth";
        EXPECT_TRUE(Require(Element("Options", "LanguageEn")).selected);

        const uint64_t strings = CoreManager::GetUIStrings().GetVersion();
        _game->CloseOptions();
        Draw();
        ASSERT_TRUE(SetupShown());
        ASSERT_FALSE(OptionsShown());
        EmitAction("MahjongSetLanguage", "ru");
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "en"_intern) << "a stale click under Setup alone is ignored";
        EXPECT_EQ(CoreManager::GetUIStrings().GetVersion(), strings);

        _game->CloseSetup();
        Draw();
        ASSERT_FALSE(SetupShown());
        EmitAction("MahjongSetLanguage", "ru");
        Draw();
        EXPECT_EQ(_game->GetLanguage(), "en"_intern) << "and with both panels closed";
        EXPECT_EQ(CoreManager::GetUIStrings().GetVersion(), strings);
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "New game");
    }

    TEST_F(MahjongHudTest, TheLanguageOfTheScoreTableAndTheStandingsFollowsTheLanguageRowOfTheOptions) {
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kRoundsPerMatch;
        _game->SetSettings(settings);
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        Draw();
        EXPECT_EQ(Text("HandOverAction", "NextHand"), "Next hand");

        _game->OpenSetup();  // New game over the score table
        _game->OpenOptions();
        Draw();
        ASSERT_TRUE(ClickElement("Options", "LanguageRu"));
        Draw();
        EXPECT_EQ(Text("HandOverAction", "NextHand"), "Следующая раздача");

        _game->CloseSetup();
        ASSERT_NO_FATAL_FAILURE(PlayMatchToTheEnd());
        Draw();
        EXPECT_EQ(Text("MatchOver", "NewGame"), "Новая игра");
        EXPECT_EQ(Text("MatchOver", "Headline"), FormatStandings(CoreManager::GetUIStrings(), _game->GetMatch(), _game->GetSession().Seats()).headline.c_str());
        EXPECT_EQ(Var("standingPlace0"), "1");
        EXPECT_EQ(Var("standingName0"), FormatStandings(CoreManager::GetUIStrings(), _game->GetMatch(), _game->GetSession().Seats()).rows[0].name.c_str());
    }

    TEST_F(MahjongHudTest, TheGameStartsWithTheSeatChoiceOpenOnTheSeatsOfTheGame) {
        _game->SetSeats(kTwoPeople);
        _game->Start();
        EXPECT_TRUE(_game->IsSetupOpen());
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());

        EXPECT_TRUE(SetupShown());
        EXPECT_EQ(Hud()->PendingSeats(), kTwoPeople);
        EXPECT_EQ(SeatKindVar(0), "person");
        EXPECT_EQ(SeatKindVar(1), "person");
        EXPECT_EQ(SeatKindVar(2), "computer");
        EXPECT_EQ(SeatKindVar(3), "computer");
        EXPECT_TRUE(Require(Element("Setup", "Seat1Person")).selected) << "the group shows the person";
        EXPECT_FALSE(Require(Element("Setup", "Seat1Computer")).selected);
        EXPECT_TRUE(Require(Element("Setup", "Seat3Computer")).selected);
    }

    TEST_F(MahjongHudTest, TheSegmentsChangeThePendingSeatsAndTheVariablesAndStartBeginsAMatchWithThem) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();

        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        ASSERT_TRUE(ClickElement("Setup", "Seat0Computer"));
        Draw();

        EXPECT_EQ(SeatKindVar(2), "person");
        EXPECT_EQ(SeatKindVar(0), "computer");
        EXPECT_EQ(Hud()->PendingSeats(), (SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Person, SeatKind::Computer}));
        EXPECT_EQ(_game->GetSeats(), kDefaultSeatSetup) << "nothing is decided before Start";
        EXPECT_EQ(_game->GetSession().Version(), version);

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_GT(_game->GetSession().Version(), version) << "a new match";
        EXPECT_EQ(_game->GetSession().KindOf(0), SeatKind::Computer);
        EXPECT_EQ(_game->GetSession().KindOf(2), SeatKind::Person);
        EXPECT_EQ(_game->GetSession().PersonCount(), 1);
        EXPECT_EQ(_game->GetMatch().HandsPlayed(), 0);
    }

    TEST_F(MahjongHudTest, ARefusedStartLeavesThePanelOpen) {
        _game->Start();
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kUnplayableHandsPerMatch;
        _game->SetSettings(settings);
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_TRUE(SetupShown());
        EXPECT_EQ(_game->GetSession().Version(), version);
    }

    TEST_F(MahjongHudTest, ARefusedStartLeavesTheSettingsAsTheyWere) {
        _game->Start();
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kUnplayableHandsPerMatch;
        settings.limit = 300;
        _game->SetSettings(settings);
        const SeatSetup seats = _game->GetSeats();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(ClickElement("Setup", "Seat1Person"));

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_TRUE(SetupShown());
        ExpectSameSettings(_game->GetSettings(), settings);
        EXPECT_EQ(_game->GetSeats(), seats) << "the seats the panel offered are not taken either";
    }

    // ----- the level of each computer seat -----

    TEST_F(MahjongHudTest, ThePanelOpensOnTheLevelsOfTheGameAfterNewGameToo) {
        _game->Start();
        _game->SetLevels({ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{6}, ComputerLevel{8}});
        _game->CloseSetup();
        Draw();
        _game->OpenSetup();
        Draw();

        ASSERT_TRUE(SetupShown());
        EXPECT_EQ(Hud()->PendingLevels(), _game->GetLevels());
        EXPECT_EQ(SeatLevelVar(0), "1");
        EXPECT_EQ(SeatLevelVar(1), "3");
        EXPECT_EQ(SeatLevelVar(2), "6");
        EXPECT_EQ(SeatLevelVar(3), "8");
        EXPECT_EQ(Text("Setup", "SeatLevel3"), "8") << "the header of the dropdown shows the level";

        // A match played, the panel again from "New game": the levels of the game, not those the panel last showed
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();
        _game->SetLevels(UniformLevels(ComputerLevel{2}));
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(Hud()->PendingLevels(), UniformLevels(ComputerLevel{2}));
        EXPECT_EQ(SeatLevelVar(3), "2");
    }

    TEST_F(MahjongHudTest, ADropdownIsShownExactlyForAComputerSeatAndFollowsAClickOnTheSegments) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_EQ(_game->GetSeats(), kDefaultSeatSetup);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(SeatLevelShown(seat), kDefaultSeatSetup[seat] == SeatKind::Computer) << seat;
        }

        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        ASSERT_TRUE(ClickElement("Setup", "Seat0Computer"));
        Draw();
        EXPECT_TRUE(SeatLevelShown(0));
        EXPECT_TRUE(SeatLevelShown(1) == (Hud()->PendingSeats()[1] == SeatKind::Computer));
        EXPECT_FALSE(SeatLevelShown(2));
        EXPECT_TRUE(SeatLevelShown(3));

        // A hidden dropdown takes no room: the segments of its row run to the end of the row
        Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
        EXPECT_TRUE(Require(Element("Setup", "SeatLevel2")).rect.IsEmpty());
        const UIElement* row = Element("Setup", "SeatRow2");
        const UIElement* group = Element("Setup", "SeatKind2");
        ASSERT_TRUE(row != nullptr && group != nullptr);
        EXPECT_EQ(group->rect.x + group->rect.w, row->rect.x + row->rect.w - kRowPadding);
        EXPECT_FALSE(Require(Element("Setup", "SeatLevel3")).rect.IsEmpty());
    }

    TEST_F(MahjongHudTest, ALevelActionSetsThePendingLevelAndTheVariableAndTheGameKeepsItsOwnUntilStart) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();
        const SeatLevels before = _game->GetLevels();

        for (const ComputerLevel level : kAllLevels) {
            const String text(LevelText(level));
            EmitAction("MahjongSetSeatLevel2", text.c_str());
            EXPECT_EQ(Hud()->PendingLevels()[2], level) << text;
            EXPECT_EQ(SeatLevelVar(2), text);
        }
        EmitAction("MahjongSetSeatLevel0", "1");
        EXPECT_EQ(Hud()->PendingLevels()[0], ComputerLevel{1});
        EXPECT_EQ(Hud()->PendingLevels()[1], before[1]) << "only the seat of the action";
        EXPECT_EQ(_game->GetLevels(), before) << "nothing is decided before Start";
        EXPECT_EQ(_game->GetSession().Version(), version);
    }

    TEST_F(MahjongHudTest, ABadLevelTextAndASeatOutsideTheTableChangeNothing) {
        _game->Start();
        Draw();
        const SeatLevels pending = Hud()->PendingLevels();
        const String var = SeatLevelVar(1);

        for (const char* bad : {"hard", "easy", "normal", "", "0", "9", "10", "11", "-1", "05", " 1", "1 ", "5.0", "99999999999"}) {
            EmitAction("MahjongSetSeatLevel1", bad);
            EXPECT_EQ(Hud()->PendingLevels(), pending) << bad;
            EXPECT_EQ(SeatLevelVar(1), var) << bad;
        }
        for (const char* action :
             {"MahjongSetSeatLevel4", "MahjongSetSeatLevel9", "MahjongSetSeatLevel", "MahjongSetSeatLevel10", "MahjongSetSeatLevel/", "MahjongSetSeatLevela", "MahjongSetSeatLevel-1"}) {
            EmitAction(action, "1");
            EXPECT_EQ(Hud()->PendingLevels(), pending) << action;
        }
        EXPECT_EQ(Hud()->PendingSeats(), kDefaultSeatSetup) << "a level action is no seat action";
    }

    TEST_F(MahjongHudTest, ALevelActionWhileTheGameHasNoPanelOpenIsOutOfDate) {
        _game->Start();
        _game->CloseSetup();
        Draw();
        const SeatLevels pending = Hud()->PendingLevels();
        EmitAction("MahjongSetSeatLevel2", pending[2] == ComputerLevel{1} ? "2" : "1");
        EXPECT_EQ(Hud()->PendingLevels(), pending);
    }

    TEST_F(MahjongHudTest, StartGivesTheGameThePendingLevelsAndAPersonSeatKeepsItsLevelWhenItTurnsComputerAgain) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());

        EmitAction("MahjongSetSeatLevel0", "7");  // seat 0 is a person now
        EmitAction("MahjongSetSeatLevel2", "2");
        EmitAction("MahjongSetSeatLevel3", "8");
        ASSERT_TRUE(ClickElement("Setup", "Seat1Computer"));
        EXPECT_EQ(Hud()->PendingLevels()[0], ComputerLevel{7}) << "a person's seat keeps its level";
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        ASSERT_TRUE(ClickElement("Setup", "Seat0Computer"));
        Draw();
        EXPECT_EQ(SeatLevelVar(0), "7") << "the seat is a computer again, with the level it had";
        EXPECT_TRUE(SeatLevelShown(0));
        EXPECT_EQ(SeatLevelVar(2), "2") << "and a seat that became a person keeps its own";
        EXPECT_FALSE(SeatLevelShown(2));
        EXPECT_NE(_game->GetLevels(), Hud()->PendingLevels());

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        const SeatLevels expected{ComputerLevel{7}, kDefaultLevel, ComputerLevel{2}, ComputerLevel{8}};
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(_game->GetLevels(), expected);
        EXPECT_EQ(_game->GetSession().Levels(), expected);
        EXPECT_EQ(_game->GetSession().LevelOf(0), ComputerLevel{7});
    }

    TEST_F(MahjongHudTest, ARefusedStartPutsTheLevelsBackAsItDoesTheSeats) {
        _game->Start();
        const SeatLevels levels = _game->GetLevels();
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kUnplayableHandsPerMatch;
        _game->SetSettings(settings);
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        EmitAction("MahjongSetSeatLevel2", "1");
        ASSERT_NE(Hud()->PendingLevels(), levels);

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_TRUE(SetupShown());
        EXPECT_EQ(_game->GetLevels(), levels);
        EXPECT_EQ(Hud()->PendingLevels()[2], ComputerLevel{1}) << "the panel stays on what the player chose";
    }

    TEST_F(MahjongHudTest, ADropdownIsOpenedAndAnOptionChosenByClicks) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(ClickElement("Setup", "SeatLevel3"));
        Draw();
        const auto* dropdown = Require(Element("Setup", "SeatLevel3")).Cast<UIDropdown>();
        ASSERT_NE(dropdown, nullptr);
        ASSERT_TRUE(dropdown->IsPopupOpen());
        ASSERT_TRUE(ClickElement("Setup", "Seat3Level7"));
        Draw();

        EXPECT_FALSE(dropdown->IsPopupOpen());
        EXPECT_EQ(Hud()->PendingLevels()[3], ComputerLevel{7});
        EXPECT_EQ(SeatLevelVar(3), "7");
        EXPECT_EQ(Text("Setup", "SeatLevel3"), "7");
        EXPECT_EQ(Hud()->PendingLevels()[2], kDefaultLevel);
    }

    TEST_F(MahjongHudTest, TheLevelVariablesAreNotSetAgainWhileNothingChanges) {
        _game->Start();
        Draw();
        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
    }

    TEST_F(MahjongHudTest, TheDropdownsOfTheLevelsAreTouchTargetsWithTheWidestLevelShownInEveryWindowAndEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EmitAction(Format("MahjongSetSeatLevel{}", seat).c_str(), "8");
        }
        ASSERT_TRUE(SetupShown());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            ASSERT_TRUE(SeatLevelShown(seat)) << seat;
        }

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Setup")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());

            // The header text of a dropdown is not among the words above (it is no plain label): it keeps the whole width and shows the level
            Vector<String> narrow;
            auto setup = Canvas("Setup");
            ASSERT_TRUE(setup);
            ForEachMatrixWindow([&](const MatrixWindow& window) {
                for (const CanvasScaleMode mode : {CanvasScaleMode::ConstantPixelSize, CanvasScaleMode::ScaleWithScreen, CanvasScaleMode::ConstantPhysicalSize}) {
                    for (const float userScale : {1.0f, 1.5f}) {
                        const UICanvasResolved resolved = LayOutInWindow(*setup, window, mode, userScale);
                        for (Seat seat = 0; seat < kSeatCount; ++seat) {
                            const UIElement* header = Element("Setup", Format("SeatLevel{}", seat).c_str());
                            ASSERT_NE(header, nullptr);
                            ASSERT_FALSE(header->rect.IsEmpty());
                            EXPECT_GE(std::min(header->rect.w, header->rect.h) * resolved.scale / window.pixelDensity, EngineTouchMinimum() - 0.01f);
                            const UIContentFit fit = header->CheckContent(header->rect.w, header->rect.h, resolved.scale);
                            if (fit.hasContent && !fit.fits) {
                                narrow.push_back(String(Format("{} x{}: SeatLevel{} {}", window.label.c_str(), userScale, seat, header->rect.w).c_str()));
                            }
                        }
                    }
                }
            });
            EXPECT_TRUE(narrow.empty()) << narrow.size() << " headers cut the level, the first: " << (narrow.empty() ? "" : narrow.front());
        });
    }

    TEST_F(MahjongHudTest, TheOpenListOfTheLevelsOfAnySeatPassesTheSizeMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            SCOPED_TRACE(seat);
            ASSERT_TRUE(ClickElement("Setup", Format("SeatLevel{}", seat).c_str()));
            Draw();
            ASSERT_TRUE(Require(Require(Element("Setup", Format("SeatLevel{}", seat).c_str())).Cast<UIDropdown>()).IsPopupOpen());
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                Draw();
                ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
                const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Setup")), kButtonAir);
                EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            });
            Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
            EXPECT_NEAR(Require(Element("Setup", Format("Seat{}Level{}", seat, kMaxLevel).c_str())).rect.h, kSetupControlHeight, 0.01f) << "the options are the full touch size in the design window";
            EXPECT_EQ(Element("Setup", Format("Seat{}Level{}", seat, kMaxLevel + 1).c_str()), nullptr) << "no option beyond the scale";
            Require(Require(Element("Setup", Format("SeatLevel{}", seat).c_str())).Cast<UIDropdown>()).Close();
        }
    }

    // ----- the number of hands -----

    TEST_F(MahjongHudTest, ThePanelOpensOnTheHandsOfTheGame) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());

        ASSERT_TRUE(SetupShown());
        EXPECT_EQ(HandsChoiceVar(), "16");
        EXPECT_TRUE(Selected("Setup", "Hands16"));
        EXPECT_FALSE(Selected("Setup", "Hands8"));
        EXPECT_EQ(Hud()->PendingHands(), 16);

        _game->CloseSetup();
        Draw();
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = 8;
        _game->SetSettings(settings);
        _game->OpenSetup();
        Draw();

        EXPECT_EQ(HandsChoiceVar(), "8");
        EXPECT_FALSE(Selected("Setup", "Hands16"));
        EXPECT_TRUE(Selected("Setup", "Hands8"));
        EXPECT_EQ(Hud()->PendingHands(), 8);
    }

    TEST_F(MahjongHudTest, AnUnofferedNumberOfHandsLeavesNoSegmentSelectedAndIsKept) {
        _game->Start();
        _game->CloseSetup();
        Draw();
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = 12;
        _game->SetSettings(settings);
        _game->OpenSetup();
        Draw();

        EXPECT_EQ(HandsChoiceVar(), "12");
        EXPECT_FALSE(Selected("Setup", "Hands16"));
        EXPECT_FALSE(Selected("Setup", "Hands8"));
        EXPECT_EQ(Hud()->PendingHands(), 12);
    }

    TEST_F(MahjongHudTest, AClickOnAHandsSegmentChangesOnlyThePendingNumberAndTheVariable) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();
        const SeatSetup seats = _game->GetSeats();
        const MahjongSettings settings = _game->GetSettings();

        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        Draw();

        EXPECT_EQ(Hud()->PendingHands(), 8);
        EXPECT_EQ(HandsChoiceVar(), "8");
        EXPECT_TRUE(Selected("Setup", "Hands8"));
        EXPECT_FALSE(Selected("Setup", "Hands16"));
        EXPECT_EQ(_game->GetSettings().handsPerMatch, 16) << "nothing is decided before Start";
        ExpectSameSettings(_game->GetSettings(), settings);
        EXPECT_EQ(_game->GetSession().Version(), version);
        EXPECT_EQ(_game->GetSeats(), seats);
        EXPECT_EQ(Hud()->PendingSeats(), seats);

        ASSERT_TRUE(ClickElement("Setup", "Hands16"));
        Draw();

        EXPECT_EQ(Hud()->PendingHands(), 16);
        EXPECT_EQ(HandsChoiceVar(), "16");
        EXPECT_TRUE(Selected("Setup", "Hands16"));
        EXPECT_FALSE(Selected("Setup", "Hands8"));
    }

    TEST_F(MahjongHudTest, StartAfterTheShortGameBeginsAMatchOfEightHandsWithTheSeatsOfTheSameVisit) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();

        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        ASSERT_TRUE(ClickElement("Setup", "Seat2Person"));
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(SetupShown());
        EXPECT_GT(_game->GetSession().Version(), version);
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 8);
        EXPECT_EQ(_game->GetSettings().handsPerMatch, 8);
        EXPECT_EQ(Var("panelRound"), "East 1");
        EXPECT_EQ(_game->GetSession().KindOf(2), SeatKind::Person);
        EXPECT_EQ(_game->GetSession().PersonCount(), 2);
    }

    TEST_F(MahjongHudTest, AStartFromThePanelChangesOnlyTheNumberOfHands) {
        MahjongSettings settings;
        settings.handsPerMatch = kFullMatchHands;
        settings.flowers = true;
        settings.replayDrawnHand = false;
        settings.limit = 300;
        settings.startingScore = 1500;
        _game->SetSettings(settings);
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());

        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        const MahjongSettings after = _game->GetSettings();
        EXPECT_EQ(after.handsPerMatch, 8);
        EXPECT_TRUE(after.flowers) << "a setting of the control API is not undone";
        EXPECT_FALSE(after.replayDrawnHand);
        EXPECT_EQ(after.limit, 300);
        EXPECT_EQ(after.startingScore, 1500);
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 8);
        EXPECT_EQ(_game->GetMatch().Scores(), (SeatScores{1500, 1500, 1500, 1500})) << "the match uses the settings";
    }

    TEST_F(MahjongHudTest, ThePanelNeverTurnsTheFlowersOn) {
        _game->Start();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_FALSE(_game->GetSettings().flowers);
    }

    TEST_F(MahjongHudTest, TheChoiceOfHandsIsKeptForNewGameAndFollowsAControlReset) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(ClickElement("Setup", "Hands8"));
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();
        ASSERT_FALSE(SetupShown());

        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();

        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        EXPECT_EQ(Hud()->PendingHands(), 8);
        EXPECT_EQ(HandsChoiceVar(), "8");
        EXPECT_TRUE(Selected("Setup", "Hands8"));

        ASSERT_TRUE(ClickElement("Setup", "Start"));  // without touching the choice
        Draw();
        EXPECT_EQ(_game->GetMatch().HandsTotal(), 8);

        IControllableApp* control = _game->AsControllable();
        ASSERT_NE(control, nullptr);
        ASSERT_TRUE(ResetText(*control, R"({"hands": 16})").has_value());
        Draw();
        ASSERT_FALSE(SetupShown());
        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();

        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        EXPECT_EQ(Hud()->PendingHands(), 16);
        EXPECT_EQ(HandsChoiceVar(), "16");
        EXPECT_TRUE(Selected("Setup", "Hands16"));
    }

    TEST_F(MahjongHudTest, AValueThatIsNeitherSixteenNorEightChangesNothingAndNeitherDoesAClosedPanel) {
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(SetupShown());

        for (const char* value : {"12", "0", "-8", "08", "8 ", " 8", "eight", "16.0", ""}) {
            EmitAction("MahjongSetHands", value);
            EXPECT_EQ(Hud()->PendingHands(), 16) << "'" << value << "'";
            EXPECT_EQ(HandsChoiceVar(), "16") << "'" << value << "'";
        }

        _game->CloseSetup();
        Draw();
        ASSERT_FALSE(SetupShown());
        EmitAction("MahjongSetHands", "8");
        EXPECT_EQ(Hud()->PendingHands(), 16) << "the panel is closed";
        EXPECT_EQ(HandsChoiceVar(), "16");
    }

    TEST_F(MahjongHudTest, NewGameOpensHomeAndItsFormShowsTheSeatsOfTheLastMatch) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Draw();
        EXPECT_FALSE(SetupShown());

        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        Draw();

        EXPECT_TRUE(HomeShown());
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        EXPECT_EQ(Hud()->PendingSeats(), kTwoPeople);
        EXPECT_EQ(SeatKindVar(1), "person");
    }

    TEST_F(MahjongHudTest, AControlResetAndAControlActionCloseThePanel) {
        IControllableApp* control = _game->AsControllable();
        ASSERT_NE(control, nullptr);
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(SetupShown());

        ASSERT_TRUE(ResetText(*control, R"({"seats": "PCCC", "seed": 3})").has_value());
        Draw();
        EXPECT_FALSE(SetupShown());

        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());
        const ControlReply actions = ActionsOf(*control);
        ASSERT_TRUE(actions.View().IsArray());
        ASSERT_GT(actions.View().Size(), 0u);
        EXPECT_TRUE(SetupShown()) << "listing does not enter the game";
        ASSERT_TRUE(PerformActionText(*control, ItemAt(actions.View(), 0).Raw()).has_value());
        Draw();
        EXPECT_FALSE(SetupShown());
    }

    TEST_F(MahjongHudTest, NothingIsPlayedWhileThePanelIsOpen) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        TableSession& session = _game->GetSession();
        const uint64_t version = session.Version();

        for (int i = 0; i < 5; ++i) {
            Elapse(kComputerStepSeconds * 2.0f);
        }
        EXPECT_EQ(session.Version(), version) << "no computer steps behind the panel";

        _game->CloseSetup();
        Elapse(kComputerStepSeconds);
        EXPECT_GT(session.Version(), version) << "and one steps when it is closed";
    }

    TEST_F(MahjongHudTest, NoClickAndNoButtonReachesTheTableWhileThePanelIsOpen) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Lay(MakeModel(SpecOf(kPlainHand, "9p"), kSeat0));
        Draw();
        ASSERT_EQ(_game->GetSession().Actor(), kSeat0);
        ASSERT_NE(HandSlot(0), nullptr);
        _game->OpenSetup();  // not drawn yet: the canvas is still hidden, so the click gets as far as the table
        const String before = Snapshot(Hand());

        ClickHandTile(0);
        EmitAction("MahjongPass");
        EmitAction("MahjongWin");

        EXPECT_EQ(Snapshot(Hand()), before);
    }

    TEST_F(MahjongHudTest, ContinueIsHiddenInTheFileAndWhenThereIsNothingToContinue) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(SetupShown());
        EXPECT_FALSE(_game->CanContinue());
        ASSERT_NE(Element("Setup", "Continue"), nullptr);
        EXPECT_FALSE(OnScreen("Setup", "Continue"));
        // The Online button and Start share the whole width of the plate then
        const UIElement* start = Element("Setup", "Start");
        const UIElement* online = Element("Setup", "SetupOnline");
        const UIElement* plate = Element("Setup", "Plate");
        ASSERT_TRUE(start != nullptr && online != nullptr && plate != nullptr);
        EXPECT_EQ(online->rect.x, plate->rect.x + kModalPadding);
        EXPECT_NEAR(online->rect.x + online->rect.w + kModalGap, start->rect.x, kRowTolerance);
        EXPECT_NEAR(start->rect.x + start->rect.w, plate->rect.x + plate->rect.w - kModalPadding, kRowTolerance);

        // The action does nothing, with the panel open or closed
        const uint64_t version = _game->GetSession().Version();
        EmitAction("MahjongContinue");
        EXPECT_TRUE(_game->IsSetupOpen());
        _game->CloseSetup();
        EmitAction("MahjongContinue");
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(_game->GetSession().Version(), version);
    }

    /// The game starts on a folder that holds a saved match (a game of its own wrote it), as the executable does.
    class MahjongHudContinueTest : public MahjongHudTest {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory("BagiMahjongHudContinueTest");
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
                const ControlReply actions = ActionsOf(*saver->AsControllable());
                ASSERT_GT(actions.View().Size(), 0u);
                ASSERT_TRUE(PerformActionText(*saver->AsControllable(), ItemAt(actions.View(), 0).Raw()).has_value());
                _savedState = TableOf(*saver);
                saver->FlushSave();
            }
            ASSERT_TRUE(BECore::Tests::PathExists(MatchFile()));
            MahjongHudTest::SetUp();
        }

        void TearDown() override {
            MahjongHudTest::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        Path MatchFile() const {
            return _folder / "match.save";
        }

        /// Whether the button is not hidden by the component (a hidden canvas keeps the rects of its last layout, so `OnScreen` says nothing there).
        bool ContinueShown() const {
            const UIElement* proceed = Element("Setup", "Continue");
            return proceed != nullptr && proceed->style.visible;
        }

        String ReadMatchFile() const {
            return BECore::Tests::ReadFile(MatchFile());
        }

        static String TableOf(MahjongGame& game) {
            return JsonWithout(StateOf(*game.AsControllable()).Text(), "/version");  // two games reach one table by different numbers of steps
        }

        Path _folder;
        String _savedState;
    };

    TEST_F(MahjongHudContinueTest, ContinueIsShownBesideStartExactlyWhileASavedMatchIsOnOfferInBothLanguages) {
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(_game->CanContinue());
        ASSERT_TRUE(SetupShown());
        ASSERT_TRUE(OnScreen("Setup", "Continue"));
        EXPECT_EQ(TableOf(*_game), _savedState) << "the saved match is the table behind the panel";

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            Require(Canvas("Setup")).UpdateLayout(kViewWidth, kViewHeight);
            const UIElement* proceed = Element("Setup", "Continue");
            const UIElement* start = Element("Setup", "Start");
            const UIElement* plate = Element("Setup", "Plate");
            ASSERT_TRUE(proceed != nullptr && start != nullptr && plate != nullptr);
            EXPECT_EQ(Text("Setup", "Continue"), Tr(CoreManager::GetUIStrings(), "setup.continue").c_str());
            EXPECT_TRUE(SameColor(proceed->color, PaletteColor("secondary")));
            EXPECT_TRUE(SameColor(start->color, PaletteColor("primary")));
            // Side by side with the Online button between them, in one row of the main button's height, sharing the width, inside the plate, the gap of 8 between
            const UIElement* online = Element("Setup", "SetupOnline");
            ASSERT_NE(online, nullptr);
            EXPECT_EQ(proceed->rect.y, start->rect.y);
            EXPECT_EQ(online->rect.y, start->rect.y);
            EXPECT_EQ(proceed->rect.h, kMainButtonHeight);
            EXPECT_EQ(start->rect.h, kMainButtonHeight);
            EXPECT_EQ(proceed->rect.x, plate->rect.x + kModalPadding);
            EXPECT_NEAR(proceed->rect.x + proceed->rect.w + kModalGap, online->rect.x, kRowTolerance);
            EXPECT_NEAR(online->rect.x + online->rect.w + kModalGap, start->rect.x, kRowTolerance);
            EXPECT_NEAR(start->rect.x + start->rect.w, plate->rect.x + plate->rect.w - kModalPadding, kRowTolerance);
            EXPECT_GE(proceed->rect.h, kMinControlHeight);

            // The size matrix with both buttons there: the engine's touch minimum and every word whole
            ExpectPassesTheMatrix("Setup", EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit("Setup", output.width, output.height, kButtonAir);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas("Setup")), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Text("Setup", "Continue"), "Продолжить");
    }

    TEST_F(MahjongHudContinueTest, AClickOnContinueClosesThePanelOnTheSavedMatchAndNothingSteppedMeanwhile) {
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        const uint64_t version = _game->GetSession().Version();
        for (int i = 0; i < 3; ++i) {
            Elapse(kComputerStepSeconds * 2.0f);
        }
        EXPECT_EQ(_game->GetSession().Version(), version) << "no computer steps behind the panel";

        ASSERT_TRUE(ClickElement("Setup", "Continue"));
        Draw();
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_FALSE(SetupShown());
        EXPECT_FALSE(ContinueShown());
        EXPECT_EQ(TableOf(*_game), _savedState);
        EXPECT_EQ(_game->GetSession().Version(), version);

        EmitAction("MahjongContinue");  // out of date now
        EXPECT_EQ(_game->GetSession().Version(), version);
    }

    TEST_F(MahjongHudContinueTest, AControlResetTakesTheOfferAway) {
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(ContinueShown());
        ASSERT_TRUE(ResetText(*_game->AsControllable(), R"({"seed": 6, "seats": "PCCC", "hands": 8})").has_value());
        Draw();
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_FALSE(ContinueShown());
    }

    TEST_F(MahjongHudContinueTest, StartTakesTheOfferAwayAndOverwritesTheSaveAtTheNextFrameAndNotBefore) {
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(ContinueShown());
        const String saved = ReadMatchFile();
        Elapse(0.01f);
        EXPECT_EQ(ReadMatchFile(), saved) << "nothing changed, so a frame writes nothing";

        ASSERT_TRUE(ClickElement("Setup", "Start"));
        EXPECT_EQ(ReadMatchFile(), saved) << "the start itself writes nothing";
        Elapse(0.01f);
        EXPECT_NE(ReadMatchFile(), saved) << "the frame writes the new match";

        Draw();
        EXPECT_FALSE(_game->CanContinue());
        EXPECT_FALSE(ContinueShown());
        _game->OpenSetup();  // New game
        Draw();
        ASSERT_TRUE(SetupShown());
        EXPECT_FALSE(ContinueShown()) << "the offer is made at the start of the game only";
    }

    // ----- the page Options -----

    TEST_F(MahjongHudTest, OptionsOpensOverTheTableOnlyAndBackClosesIt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Draw();
        EmitAction("MahjongOptions");
        EXPECT_FALSE(_game->IsOptionsOpen()) << "the dim of Setup covers the HUD button: the click is out of date";

        _game->CloseSetup();
        _game->OpenRules();
        EmitAction("MahjongOptions");
        EXPECT_FALSE(_game->IsOptionsOpen()) << "the HUD is hidden behind the rules";

        _game->CloseRules();
        Draw();
        EmitAction("MahjongOptions");
        EXPECT_TRUE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_TRUE(_game->IsTablePaused());

        EmitAction("MahjongOptionsBack");
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsTablePaused());
        EmitAction("MahjongOptionsBack");  // closed already
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHudTest, ANewMatchAControlResetAndAControlActionCloseThePage) {
        IControllableApp* control = _game->AsControllable();
        ASSERT_NE(control, nullptr);
        _game->Start();
        _game->CloseSetup();
        Draw();

        EmitAction("MahjongOptions");
        ASSERT_TRUE(_game->IsOptionsOpen());
        ASSERT_TRUE(_game->StartMatch(5).has_value());
        EXPECT_FALSE(_game->IsOptionsOpen());

        EmitAction("MahjongOptions");
        ASSERT_TRUE(_game->IsOptionsOpen());
        ASSERT_TRUE(ResetText(*control, R"({"seats": "PCCC", "seed": 3})").has_value());
        EXPECT_FALSE(_game->IsOptionsOpen());

        Draw();
        EmitAction("MahjongOptions");
        ASSERT_TRUE(_game->IsOptionsOpen());
        const ControlReply actions = ActionsOf(*control);
        ASSERT_GT(actions.View().Size(), 0u);
        ASSERT_TRUE(PerformActionText(*control, ItemAt(actions.View(), 0).Raw()).has_value());
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
    }

    TEST_F(MahjongHudTest, AnUnchangedOptionsPageSetsNothingAgain) {
        _game->Start();
        _game->CloseSetup();
        Draw();
        EmitAction("MahjongOptions");
        Draw();
        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
    }

    TEST_F(MahjongHudContinueTest, TheHudButtonOptionsDoesNotTakeTheOfferAwayAndContinueKeepsTheSavedMatch) {
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(_game->CanContinue());
        EmitAction("MahjongOptions");
        EXPECT_FALSE(_game->IsOptionsOpen()) << "the dim of Setup covers the HUD button";
        EXPECT_TRUE(_game->CanContinue());

        EmitAction("MahjongContinue");
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_EQ(TableOf(*_game), _savedState);
    }

    // ----- the button Review under the score table -----

    TEST_F(MahjongHudTest, TheReviewButtonShowsExactlyWhileAHandIsOverWithADecisionOfAPersonAndOpensTheReview) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        EXPECT_FALSE(OnScreen("HandOverAction", "ReviewHand")) << "the hand is played";
        ASSERT_NO_FATAL_FAILURE(PlayTheHandAsThePeople(*_game));
        Draw();
        ASSERT_TRUE(Require(Canvas("HandOverAction")).TakesInput());
        ASSERT_TRUE(OnScreen("HandOverAction", "ReviewHand"));
        EXPECT_TRUE(OnScreen("HandOverAction", "NextHand"));
        EXPECT_EQ(DisplayText(Element("HandOverAction", "ReviewHand")), "Review");
        EXPECT_EQ(ButtonAction(Element("HandOverAction", "ReviewHand")), "MahjongReview"_intern);
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(DisplayText(Element("HandOverAction", "ReviewHand")), "Разбор");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Draw();

        ASSERT_TRUE(ClickElement("HandOverAction", "ReviewHand"));
        Draw();
        EXPECT_TRUE(_game->IsReviewOpen());
        EXPECT_TRUE(Require(Canvas("Review")).TakesInput());
        EXPECT_FALSE(Require(Canvas("HandOver")).TakesInput()) << "the score table gives way to the review";
        EXPECT_FALSE(Require(Canvas("HandOverAction")).TakesInput());
        EXPECT_FALSE(Require(Canvas("HudMenu")).TakesInput());

        ASSERT_TRUE(ClickElement("ReviewAction", "ReviewClose"));
        Draw();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_TRUE(Require(Canvas("HandOver")).TakesInput()) << "and comes back on Close";
        EXPECT_TRUE(Require(Canvas("HandOverAction")).TakesInput());
        EXPECT_TRUE(OnScreen("HandOverAction", "ReviewHand"));
        EXPECT_FALSE(Require(Canvas("HudMenu")).TakesInput()) << "the menu stays away while the score table is up";
    }

    TEST_F(MahjongHudTest, TheReviewButtonIsNotShownForAWatchedMatchAndAnEventToOpenItIsIgnored) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        Draw();
        ASSERT_TRUE(Require(Canvas("HandOverAction")).TakesInput());
        EXPECT_FALSE(OnScreen("HandOverAction", "ReviewHand"));
        EXPECT_TRUE(OnScreen("HandOverAction", "NextHand"));

        EmitAction("MahjongReview");
        Draw();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_TRUE(Require(Canvas("HandOver")).TakesInput());
    }

    TEST_F(MahjongHudTest, TheReviewIsNotOpenedUnderAnotherScreenAndNextHandClosesIt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(PlayTheHandAsThePeople(*_game));
        Draw();

        _game->OpenOptions();
        EmitAction("MahjongReview");
        Draw();
        EXPECT_FALSE(_game->IsReviewOpen()) << "an event under another screen is out of date";
        _game->CloseOptions();

        EmitAction("MahjongReview");
        Draw();
        ASSERT_TRUE(_game->IsReviewOpen());
        const size_t settled = _game->GetMatch().History().size();
        EmitAction("MahjongNextHand");
        Draw();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_FALSE(Require(Canvas("Review")).TakesInput());
        EXPECT_EQ(_game->GetMatch().History().size(), settled + 1) << "the hand was settled and the next one dealt";
        EXPECT_FALSE(Require(Canvas("HandOverAction")).TakesInput());
    }

}  // namespace BECore::Mahjong::Tests
