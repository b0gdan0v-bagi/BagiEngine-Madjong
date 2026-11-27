#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongGameControl.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongHubTransport.h>
#include <tests/ShippedThemes.h>
#include <tests/StringsTestSupport.h>

/**
 * `MahjongGameControl` (`MahjongGameControl.h`) driven only through the adapter, with no scene and no `GameManager`; the fixed walls
 * a test lays into the hand in progress (`Match::Hand()`) say what a seat holds.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr int kSeedsToSearch = 200;
        constexpr int kActionLimitPerMatch = 20000;
        constexpr int kHandLimitPerMatch = 200;
        constexpr int kStepsToAClaimWindow = 300;
        constexpr int kMovesChecked = 12;
        constexpr int64_t kMaxSeed = 4294967295;
        constexpr const char* kFlowerTile = "F1";

        /// The text of a state or an outcome without its `version`, which counts the changes since the game was built: two runs of the same moves differ in it.
        String WithoutVersion(StringView text) {
            return JsonWithout(text, "/version");
        }

        /// The seats whose tiles the client must not see, kinds that seat holds and the viewer does not.
        Set<uint8_t> KindsOnlyOthersHold(const HandModel& hand, Seat viewer) {
            Set<uint8_t> mine;
            for (const Tile tile : hand.GetHand(viewer).concealed) {
                mine.insert(tile.Id());
            }
            for (const Meld& meld : hand.GetHand(viewer).melds) {  // the viewer sees its own concealed kongs
                for (int offset = 0; offset < (meld.kind == MeldKind::Chow ? 3 : 1); ++offset) {
                    mine.insert(static_cast<uint8_t>(meld.first.Id() + offset));
                }
            }
            Set<uint8_t> hidden;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat == viewer) {
                    continue;
                }
                for (const Tile tile : hand.GetHand(seat).concealed) {
                    if (mine.count(tile.Id()) == 0) {
                        hidden.insert(tile.Id());
                    }
                }
            }
            return hidden;
        }

        /// The actions played to get to a state, to build it again.
        struct Trace {
            String options;
            Vector<String> actions;
        };

        /// Starts the match of `trace` again and plays its actions.
        void Rebuild(IControllableGame& control, const Trace& trace) {
            ASSERT_TRUE(ResetText(control, trace.options).has_value());
            for (const String& action : trace.actions) {
                ASSERT_TRUE(PerformActionText(control, action).has_value()) << action.c_str();
            }
        }

        /// Whether `perform_action` accepts exactly what `list_actions` lists, for every canonical action, at the state `trace` leads to.
        ::testing::AssertionResult ApiAcceptsExactlyWhatIsListed(MahjongGame& game, const Trace& trace) {
            IControllableGame& control = *game.AsControllable();
            Rebuild(control, trace);
            const ControlReply listed = ActionsOf(control);
            for (const HandAction& candidate : EveryCanonicalAction()) {
                if (candidate.kind == ActionKind::Claim && candidate.claim == ClaimKind::Chow && !candidate.chowFirst.IsValid()) {
                    continue;  // a chow without its first tile has no JSON form: it is invalid_params, not an action
                }
                Rebuild(control, trace);
                const String text = ActionText(candidate);
                const auto outcome = PerformActionText(control, text);
                const bool accepted = outcome.has_value();
                if (!accepted && ErrorCodeOf(outcome.error()) != "illegal_action") {
                    return ::testing::AssertionFailure() << text.c_str() << " was refused with " << ErrorCodeOf(outcome.error()).c_str();
                }
                if (accepted != IsListed(listed.View(), text)) {
                    return ::testing::AssertionFailure() << text.c_str() << (accepted ? " is accepted but not listed" : " is listed but refused");
                }
            }
            return ::testing::AssertionSuccess();
        }

        class MahjongGameControlTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                game = New<MahjongGame>();
                control = game->AsControllable();
            }

            void TearDown() override {
                CoreManager::GetUIThemes().Clear();
            }

            /// The state and the actions are owned replies: a view of one is valid while the reply is, so a test keeps the reply in a local.
            ControlReply State() const {
                return StateOf(*control);
            }

            ControlReply Actions() const {
                return ActionsOf(*control);
            }

            /// The `phase` of the state, and the `phase` of its `turn`.
            String Phase() const {
                return Str(Required(State().View(), "phase"));
            }

            String TurnPhase() const {
                return Str(Required(Required(State().View(), "turn"), "phase"));
            }

            /// A started match from options such as {"seed": 7, "seats": "PCCC"}.
            void Reset(StringView options) {
                const auto reset = ResetText(*control, options);
                ASSERT_TRUE(reset.has_value()) << ErrorCodeOf(reset.error()).c_str() << ": " << reset.error().message.c_str();
            }

            /// Starts a match in which seat 0 holds East (the first seed that gives it), so that a person at seat 0 acts first.
            void ResetWithEastAtSeat0(const char* seats = "PCCC", const char* extra = "") {
                for (int seed = 1; seed <= kSeedsToSearch; ++seed) {
                    const String options = Format("{{\"seed\": {}, \"seats\": \"{}\"{}}}", seed, seats, extra);
                    ASSERT_NO_FATAL_FAILURE(Reset(options));
                    if (game->GetMatch().East() == kSeat0) {
                        return;
                    }
                }
                FAIL() << "no seed gives East to seat 0";
            }

            /// Performs `action` (its text) and expects it to go through.
            ControlReply Perform(StringView action) {
                return PerformOf(*control, action);
            }

            /// Every person seat that has to decide a claim window passes, until the hand asks for a discard again (or is over).
            void PassTheWindow() {
                for (int guard = 0; guard < kSeatCount; ++guard) {
                    if (Phase() != "playing" || TurnPhase() == "discard") {
                        return;
                    }
                    Perform(ActionText(HandAction::MakePass()));
                }
                FAIL() << "the window does not close";
            }

            /// Lays the hand of `model` in place of the hand in progress; the match and the session go on from there.
            void Lay(const HandModel& model) {
                game->GetMatch().Hand() = model;
            }

            /// The action the "seek win" chooser takes from the listed ones, as the text a client sends; empty when there is none.
            String Choose(MahjongRng& rng) const {
                const ControlReply listed = Actions();
                Vector<HandAction> hands;
                for (const JsonView item : listed.View().Items()) {
                    const auto parsed = ActionFromJson(item);
                    EXPECT_TRUE(parsed.has_value());
                    if (parsed && !parsed->nextHand) {
                        hands.push_back(parsed->hand);
                    }
                }
                EXPECT_FALSE(hands.empty());
                return hands.empty() ? String() : ActionText(Tests::Choose(hands, Mode::SeekWin, rng));
            }

            /// The state and the actions name no tile that only another seat holds (unless it lies open in the pile or in a set).
            void ExpectNoTileOfAnotherHand(uint32_t seed, int moves) const {
                const HandModel& hand = game->GetMatch().Hand();
                const ControlReply state = State();
                const ControlReply actions = Actions();
                const Seat viewer = static_cast<Seat>(IntMember(state.View(), "seat"));
                const String text = Format("{}{}", String(state.Text()), String(actions.Text()));
                for (const uint8_t id : KindsOnlyOthersHold(hand, viewer)) {
                    const String quoted = Format("\"{}\"", ToString(Tile{id}));
                    // The piles and the open sets are public, so a kind that only others hold can be there only when it lies open.
                    bool lies_open = false;
                    for (const DiscardEntry& entry : hand.Discards()) {
                        lies_open = lies_open || entry.tile.Id() == id;
                    }
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        for (const Meld& meld : hand.GetHand(seat).melds) {
                            const bool inSet = meld.kind == MeldKind::Chow ? meld.first.Id() <= id && id <= meld.first.Id() + 2 : meld.first.Id() == id;
                            lies_open = lies_open || (!meld.concealed && inSet);
                        }
                    }
                    if (!lies_open) {
                        EXPECT_EQ(text.find(quoted), String::npos) << "seed " << seed << ", after " << moves << " moves: " << quoted << " is held only by another seat";
                    }
                }
            }

            /// The state without the version, to compare two states.
            String Stable(const ControlReply& state) const {
                return WithoutVersion(state.Text());
            }

            IntrusivePtr<MahjongGame> game;
            IControllableGame* control = nullptr;
        };

        /// The `levels` of a state: four numbers.
        Array<int, kSeatCount> LevelsOf(JsonView state) {
            const JsonView list = Required(state, "levels");
            Array<int, kSeatCount> levels{};
            EXPECT_TRUE(list.IsArray() && list.Size() == kSeatCount);
            for (size_t seat = 0; seat < kSeatCount && seat < list.Size(); ++seat) {
                levels[seat] = static_cast<int>(ItemAt(list, seat).AsInt64().value_or(-1));
            }
            return levels;
        }

        /// The points of the four seats of a state.
        int PointsOnTheTable(JsonView state) {
            int total = 0;
            for (const JsonView seat : Required(state, "seats").Items()) {
                total += IntMember(seat, "score");
            }
            return total;
        }

        /// The sorted tile ids of a "hand" list.
        Vector<int> HandIds(JsonView hand) {
            Vector<int> ids;
            for (const JsonView item : hand.Items()) {
                const auto tile = TryParse(Str(item));
                ids.push_back(tile ? tile->Id() : -1);
            }
            return ids;
        }

    }  // namespace

    // ----- the conversions -----

    TEST(MahjongGameControlConversionTest, EveryActionKindSurvivesTheRoundTrip) {
        Vector<HandAction> samples = {HandAction::MakeDiscard(T("5p")),
                                      HandAction::MakeDiscard(T("Rd"), true),
                                      HandAction::MakeDeclareWin(),
                                      HandAction::MakeConcealedKong(T("3s")),
                                      HandAction::MakeUpgradeKong(T("Ew")),
                                      HandAction::MakePass(),
                                      HandAction::MakeClaim(ClaimKind::Pung),
                                      HandAction::MakeClaim(ClaimKind::Kong),
                                      HandAction::MakeClaim(ClaimKind::Mahjong),
                                      HandAction::MakeClaim(ClaimKind::Chow, T("2p")),
                                      HandAction::MakeClaim(ClaimKind::Chow, T("7m"))};
        for (const HandAction& sample : samples) {
            const String text = ActionText(sample);
            const auto read = ActionFromJson(ParsedDoc(text));
            ASSERT_TRUE(read.has_value()) << text.c_str();
            EXPECT_FALSE(read->nextHand);
            EXPECT_EQ(read->hand, sample) << text.c_str();
        }
        const auto next = ActionFromJson(ParsedDoc(NextHandText()));
        ASSERT_TRUE(next.has_value());
        EXPECT_TRUE(next->nextHand);
    }

    TEST(MahjongGameControlConversionTest, TheJsonOfAnActionIsTheDocumentedShape) {
        EXPECT_EQ(ActionText(HandAction::MakeDiscard(T("5p"), true)), String("{\"declareCalling\":true,\"tile\":\"5p\",\"type\":\"discard\"}"));
        EXPECT_EQ(ActionText(HandAction::MakeClaim(ClaimKind::Chow, T("2p"))), String("{\"claim\":\"chow\",\"first\":\"2p\",\"type\":\"claim\"}"));
        EXPECT_EQ(ActionText(HandAction::MakeClaim(ClaimKind::Pung)), String("{\"claim\":\"pung\",\"type\":\"claim\"}"));
        EXPECT_EQ(ActionText(HandAction::MakeDeclareWin()), String("{\"type\":\"win\"}"));
        EXPECT_EQ(WriteToText([](JsonWriter& writer) { WriteTile(writer, T("Ew")); }), String("\"Ew\""));
        EXPECT_EQ(WriteToText([](JsonWriter& writer) { WriteTile(writer, Tile{}); }), String("null"));
    }

    TEST(MahjongGameControlConversionTest, ADiscardWithoutTheDeclarationFieldDoesNotDeclare) {
        const auto read = ActionFromJson(ParsedDoc("{\"type\": \"discard\", \"tile\": \"5p\"}"));
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(read->hand, HandAction::MakeDiscard(T("5p"), false));
    }

    TEST(MahjongGameControlConversionTest, FieldsAKindIgnoresAreIgnored) {
        const auto pung = ActionFromJson(ParsedDoc("{\"type\": \"claim\", \"claim\": \"pung\", \"first\": \"2p\", \"tile\": \"9s\"}"));
        ASSERT_TRUE(pung.has_value());
        EXPECT_EQ(pung->hand, HandAction::MakeClaim(ClaimKind::Pung));
        const auto pass = ActionFromJson(ParsedDoc("{\"type\": \"pass\", \"tile\": \"9s\"}"));
        ASSERT_TRUE(pass.has_value());
        EXPECT_EQ(pass->hand, HandAction::MakePass());
    }

    TEST(MahjongGameControlConversionTest, MalformedActionsAreInvalidParams) {
        const char* const bad[] = {
            "{}",
            "[]",
            "5",
            "null",
            "\"discard\"",
            "{\"type\": 5}",
            "{\"type\": \"bogus\"}",
            "{\"type\": \"discard\"}",
            "{\"type\": \"discard\", \"tile\": \"zz\"}",
            "{\"type\": \"discard\", \"tile\": \"\"}",
            "{\"type\": \"discard\", \"tile\": 5}",
            "{\"type\": \"discard\", \"tile\": null}",
            "{\"type\": \"discard\", \"tile\": \"5p\", \"declareCalling\": \"yes\"}",
            "{\"type\": \"discard\", \"tile\": \"5p\", \"declareCalling\": 1}",
            "{\"type\": \"concealed_kong\"}",
            "{\"type\": \"upgrade_kong\", \"tile\": 3}",
            "{\"type\": \"claim\"}",
            "{\"type\": \"claim\", \"claim\": 5}",
            "{\"type\": \"claim\", \"claim\": \"sit\"}",
            "{\"type\": \"claim\", \"claim\": \"chow\"}",
            "{\"type\": \"claim\", \"claim\": \"chow\", \"first\": \"?\"}",
            "{\"type\": \"claim\", \"claim\": \"chow\", \"first\": 2}",
        };
        for (const char* text : bad) {
            const auto read = ActionFromJson(ParsedDoc(text));
            ASSERT_FALSE(read.has_value()) << text;
            EXPECT_EQ(ErrorCodeOf(read.error()), "invalid_params") << text;
        }
    }

    // ----- the state -----

    TEST_F(MahjongGameControlTest, BeforeTheFirstMatchEveryMethodAnswersNoActiveModel) {
        EXPECT_EQ(CodeOf(StateText(*control)), "no_active_model");
        EXPECT_EQ(CodeOf(ActionsText(*control)), "no_active_model");
        EXPECT_EQ(CodeOf(PerformActionText(*control, "{\"type\": \"pass\"}")), "no_active_model");
        EXPECT_EQ(control->GetStateVersion(), 0u);
    }

    TEST_F(MahjongGameControlTest, TheStateOfAFreshMatchIsTheViewOfThePersonWhoActs) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const ControlReply reply = State();
        const JsonView state = reply.View();

        EXPECT_EQ(Str(Required(state, "phase")), "playing");
        EXPECT_EQ(IntMember(state, "seat"), kSeat0);
        EXPECT_EQ(Str(Required(state, "seatWind")), "East");
        EXPECT_EQ(Str(Required(state, "roundWind")), "East");
        EXPECT_EQ(IntMember(state, "east"), kSeat0);
        EXPECT_EQ(IntMember(state, "level"), LevelNumber(ComputerLevel::Normal)) << "the level of the match, Normal until a reset says otherwise";
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{5, 5, 5, 5})) << "a level per seat";
        EXPECT_EQ(IntMember(state, "handsPlayed"), 0);
        EXPECT_EQ(IntMember(state, "handsTotal"), kFullMatchHands);
        EXPECT_EQ(UIntMember(state, "version"), control->GetStateVersion());
        EXPECT_GT(IntMember(state, "wall"), 0);
        EXPECT_FALSE(state.Find("result").has_value()) << "no result while the hand is played";
        EXPECT_TRUE(IsEmptyList(Required(state, "discards")));

        const JsonView hand = Required(state, "hand");
        ASSERT_EQ(hand.Size(), static_cast<size_t>(kDealtTiles + 1)) << "East holds one tile more than the others";
        const Vector<int> ids = HandIds(hand);
        EXPECT_TRUE(std::is_sorted(ids.begin(), ids.end()));
        EXPECT_EQ(std::count(ids.begin(), ids.end(), -1), 0);

        const JsonView turn = Required(state, "turn");
        EXPECT_EQ(Str(Required(turn, "phase")), "discard");
        EXPECT_EQ(IntMember(turn, "current"), kSeat0);
        EXPECT_TRUE(Required(turn, "pendingTile").IsNull());
        EXPECT_TRUE(BoolMember(turn, "yourTurn"));

        const JsonView seats = Required(state, "seats");
        ASSERT_EQ(seats.Size(), 4u);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const JsonView entry = ItemAt(seats, static_cast<size_t>(seat));
            EXPECT_EQ(Str(Required(entry, "kind")), seat == kSeat0 ? "person" : "computer");
            EXPECT_EQ(IntMember(entry, "score"), kExpectedStartingScore);
            EXPECT_EQ(IntMember(entry, "concealedCount"), seat == kSeat0 ? kDealtTiles + 1 : kDealtTiles);
            EXPECT_TRUE(IsEmptyList(Required(entry, "melds")));
            EXPECT_EQ(IntMember(entry, "concealedKongs"), 0);
            EXPECT_TRUE(IsEmptyList(Required(entry, "bonus")));
            EXPECT_EQ(IntMember(entry, "discardCount"), 0);
            EXPECT_FALSE(BoolMember(entry, "calling"));
            EXPECT_EQ(Str(Required(entry, "wind")), String(EnumUtils<Wind>::ToString(MakeSeatWinds(kSeat0)[static_cast<size_t>(seat)]).data()));
        }
    }

    TEST_F(MahjongGameControlTest, TheStateNamesTheThemeOfTheGame) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        EXPECT_EQ(Str(Required(State().View(), "theme")), "classic");
        ASSERT_TRUE(game->SetTheme("navy"_intern));
        EXPECT_EQ(Str(Required(State().View(), "theme")), "navy");
    }

    TEST_F(MahjongGameControlTest, ThePersonSeatIsOtherThanZeroWhenItIsTheOneToAct) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 7, \"seats\": \"CCPC\"}"));
        const ControlReply reply = State();
        const JsonView state = reply.View();
        // Seat 2 is the only person: the view is its view whoever acts, and the computers answered up to its turn.
        EXPECT_EQ(IntMember(state, "seat"), kSeat2);
        EXPECT_TRUE(BoolMember(Required(state, "turn"), "yourTurn"));
        EXPECT_EQ(HandIds(Required(state, "hand")).size(), game->GetMatch().Hand().GetHand(kSeat2).concealed.size());
    }

    TEST_F(MahjongGameControlTest, TheSameSeedGivesTheSameState) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 5, \"seats\": \"PCCC\"}"));
        const String first = Stable(State());
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 6, \"seats\": \"PCCC\"}"));
        const String other = Stable(State());
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 5, \"seats\": \"PCCC\"}"));
        EXPECT_EQ(Stable(State()), first);
        EXPECT_NE(other, first);
    }

    TEST_F(MahjongGameControlTest, TheOutputIsTheSameInEveryLanguage) {
        UIStrings& strings = CoreManager::GetUIStrings();
        ASSERT_TRUE(LoadShippedStrings(strings).empty());

        // The same seed, the same moves: the state, the listed actions and the outcome of what a client does
        const auto play = [&](const char* language) {
            EXPECT_TRUE(game->SetLanguage(PoolString::Intern(language))) << language;
            ResetWithEastAtSeat0();
            // The version counts the changes of the game since it was built, so the second run does not start at the same number
            Vector<String> seen;
            for (int move = 0; move < kMovesChecked && Phase() == "playing"; ++move) {
                seen.push_back(WithoutVersion(State().Text()));
                const ControlReply actions = Actions();
                seen.push_back(String(actions.Text()));
                if (actions.View().Size() == 0) {
                    break;
                }
                seen.push_back(WithoutVersion(Perform(ItemAt(actions.View(), 0).Raw()).Text()));
            }
            seen.push_back(WithoutVersion(State().Text()));
            return seen;
        };
        const Vector<String> english = play("en");
        const Vector<String> russian = play("ru");

        ASSERT_GT(english.size(), 6u) << "a few moves were played";
        EXPECT_EQ(russian, english) << "ids, tile notation and the keys of the JSON are not translated";
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
        strings.Clear();
    }

    TEST_F(MahjongGameControlTest, TheStateAndTheActionsAreTheSameInEveryHintsMode) {
        const auto play = [&](HintsMode mode) {
            game->SetHintsMode(mode);
            ResetWithEastAtSeat0();
            Vector<String> seen;
            for (int move = 0; move < kMovesChecked && Phase() == "playing"; ++move) {
                seen.push_back(WithoutVersion(State().Text()));
                const ControlReply actions = Actions();
                seen.push_back(String(actions.Text()));
                if (actions.View().Size() == 0) {
                    break;
                }
                seen.push_back(WithoutVersion(Perform(ItemAt(actions.View(), 0).Raw()).Text()));
            }
            return seen;
        };
        const Vector<String> off = play(HintsMode::Off);
        ASSERT_GT(off.size(), 6u) << "a few moves were played";
        EXPECT_EQ(play(HintsMode::Hints), off);
        EXPECT_EQ(play(HintsMode::Coach), off) << "the coach judges the moves and tells the API nothing";
    }

    TEST_F(MahjongGameControlTest, NoTileOfAnotherHandIsInTheStateOrTheActions) {
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": {}, \"seats\": \"PCCC\"}}", seed)));
            // The fresh deal and the states after some moves of the person (the computers answer each time).
            for (int moves = 0; moves <= kMovesChecked; ++moves) {
                if (Phase() != "playing") {
                    break;
                }
                ASSERT_NO_FATAL_FAILURE(ExpectNoTileOfAnotherHand(seed, moves));
                const ControlReply actions = Actions();
                ASSERT_GT(actions.View().Size(), 0u);
                Perform(ItemAt(actions.View(), 0).Raw());
            }
        }
    }

    TEST_F(MahjongGameControlTest, ASpectatorSeesNoConcealedTileWhileTheHandIsPlayed) {
        // No person seat: a scene paces the computers, so a match started by the game waits at its first action.
        game->SetSeats(SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        ASSERT_TRUE(game->StartMatch(4).has_value());
        ASSERT_EQ(game->GetSession().GetPhase(), SessionPhase::Playing);
        for (int step = 0; step < kMovesChecked; ++step) {
            const ControlReply reply = State();
            const JsonView state = reply.View();
            EXPECT_TRUE(Required(state, "seat").IsNull());
            EXPECT_TRUE(Required(state, "seatWind").IsNull());
            EXPECT_TRUE(IsEmptyList(Required(state, "hand")));
            EXPECT_FALSE(BoolMember(Required(state, "turn"), "yourTurn"));
            EXPECT_TRUE(IsEmptyList(Actions().View()));
            // Only the counts of the concealed tiles; the open sets and the pile are public.
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(static_cast<size_t>(IntMember(ItemAt(Required(state, "seats"), static_cast<size_t>(seat)), "concealedCount")), game->GetMatch().Hand().GetHand(seat).concealed.size());
            }
            if (game->GetSession().GetPhase() != SessionPhase::Playing) {
                break;
            }
            ASSERT_TRUE(game->GetSession().StepComputer().has_value());
        }
    }

    TEST_F(MahjongGameControlTest, ABonusTileIsPublicAndAComputersTurnListsNoActions) {
        // Seat 0 (East) is a computer, seat 1 the only person; the computers have played up to seat 1, then a fixed hand is laid.
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("CPCC", ", \"flowers\": true"));
        FixedWallSpec spec;
        spec.hands[kSeat0] = Format("{} 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", kFlowerTile);
        spec.hands[kSeat1] = kQuiet1;
        spec.hands[kSeat2] = kQuiet2;
        spec.hands[kSeat3] = kQuiet3;
        spec.live = "9p Wd";
        spec.loose = "1p";
        ASSERT_NO_FATAL_FAILURE(Lay(MakeModel(spec, kSeat0, Wind::East, true)));
        ASSERT_EQ(game->GetSession().Actor(), kSeat0);

        const ControlReply reply = State();
        const JsonView state = reply.View();
        // The view is of the person, the actor is a computer: the flower of seat 0 lies open and nobody has actions.
        EXPECT_EQ(IntMember(state, "seat"), kSeat1);
        const JsonView seats = Required(state, "seats");
        EXPECT_EQ(Strings(Required(ItemAt(seats, 0), "bonus")), Vector<String>{kFlowerTile});
        EXPECT_TRUE(IsEmptyList(Required(ItemAt(seats, 1), "bonus")));
        EXPECT_FALSE(BoolMember(Required(state, "turn"), "yourTurn"));
        EXPECT_EQ(Required(state, "hand").Size(), static_cast<size_t>(kDealtTiles));
        EXPECT_TRUE(IsEmptyList(Actions().View()));
        const uint64_t version = control->GetStateVersion();
        EXPECT_EQ(CodeOf(PerformActionText(*control, ActionText(HandAction::MakePass()))), "illegal_action");
        EXPECT_EQ(control->GetStateVersion(), version);
    }

    // ----- the actions -----

    TEST_F(MahjongGameControlTest, TheListedActionsAreTheLegalActionsOfTheActor) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const ControlReply reply = Actions();
        const JsonView actions = reply.View();
        const Vector<HandAction> legal = game->GetMatch().Hand().LegalActions(kSeat0);

        ASSERT_EQ(actions.Size(), legal.size());
        for (size_t index = 0; index < legal.size(); ++index) {
            const JsonView item = ItemAt(actions, index);
            const auto read = ActionFromJson(item);
            ASSERT_TRUE(read.has_value());
            EXPECT_EQ(read->hand, legal[index]);
            EXPECT_EQ(String(item.Raw()), ActionText(legal[index]));
        }
    }

    TEST_F(MahjongGameControlTest, ActionsAreAcceptedExactlyWhenListedAtTheStartAndInAClaimWindow) {
        Trace trace;
        trace.options = "{\"seed\": 11, \"seats\": \"PCCC\"}";
        EXPECT_TRUE(ApiAcceptsExactlyWhatIsListed(*game, trace));

        // Play on (discarding) until the person is asked about a discard: a window with claims and a pass.
        MahjongRng rng(1);
        bool reached = false;
        for (uint32_t seed = 1; seed <= 40 && !reached; ++seed) {
            trace.options = Format("{{\"seed\": {}, \"seats\": \"PCCC\"}}", seed);
            trace.actions.clear();
            ASSERT_NO_FATAL_FAILURE(Rebuild(*control, trace));
            for (int step = 0; step < kStepsToAClaimWindow && !reached; ++step) {
                const ControlReply reply = State();
                const JsonView state = reply.View();
                if (Str(Required(state, "phase")) != "playing") {
                    break;
                }
                if (Str(Required(Required(state, "turn"), "phase")) == "claim" && BoolMember(Required(state, "turn"), "yourTurn")) {
                    reached = Actions().View().Size() >= 2;
                    break;
                }
                const String action = Choose(rng);
                ASSERT_TRUE(PerformActionText(*control, action).has_value());
                trace.actions.push_back(action);
            }
        }
        ASSERT_TRUE(reached) << "no claim window for the person in 40 matches";
        const ControlReply listed = Actions();
        EXPECT_TRUE(IsListed(listed.View(), ActionText(HandAction::MakePass())));
        EXPECT_TRUE(ApiAcceptsExactlyWhatIsListed(*game, trace));
    }

    TEST_F(MahjongGameControlTest, ADiscardMovesTheTurnAndTheComputersAnswer) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const uint64_t version = control->GetStateVersion();
        const String tile = Str(ItemAt(Required(State().View(), "hand"), 0));

        const ControlReply outcomeReply = Perform(Format("{{\"type\": \"discard\", \"tile\": \"{}\", \"declareCalling\": false}}", tile));
        const JsonView outcome = outcomeReply.View();

        EXPECT_EQ(Str(Required(Required(outcome, "applied"), "type")), "discard");
        EXPECT_EQ(Str(Required(outcome, "phase")), "playing");
        EXPECT_GT(UIntMember(outcome, "version"), version);
        EXPECT_EQ(UIntMember(outcome, "version"), control->GetStateVersion());

        const ControlReply afterReply = State();
        const JsonView after = afterReply.View();
        EXPECT_EQ(UIntMember(after, "version"), control->GetStateVersion());
        EXPECT_TRUE(BoolMember(Required(after, "turn"), "yourTurn")) << "the computers played up to the person's next decision";
        EXPECT_EQ(IntMember(ItemAt(Required(after, "seats"), 0), "discardCount"), 1);
        int computerDiscards = 0;
        for (size_t seat = 1; seat < kSeatCount; ++seat) {
            computerDiscards += IntMember(ItemAt(Required(after, "seats"), seat), "discardCount");
        }
        EXPECT_GE(computerDiscards, 1) << "the computers answered";
        EXPECT_FALSE(IsEmptyList(Required(after, "discards")));
    }

    TEST_F(MahjongGameControlTest, AClaimWindowIsSeenByAPersonSeat) {
        MahjongRng rng(2);
        bool seen = false;
        for (uint32_t seed = 1; seed <= 60 && !seen; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": {}, \"seats\": \"PCCC\"}}", seed)));
            for (int step = 0; step < kStepsToAClaimWindow; ++step) {
                const ControlReply reply = State();
                const JsonView state = reply.View();
                if (Str(Required(state, "phase")) != "playing") {
                    break;
                }
                const JsonView turn = Required(state, "turn");
                if (Str(Required(turn, "phase")) == "claim" && BoolMember(turn, "yourTurn")) {
                    seen = true;
                    // The pending tile is the last of the pile, the discarder is not the viewer, and the actions are claims and a pass.
                    const JsonView discards = Required(state, "discards");
                    ASSERT_GT(discards.Size(), 0u);
                    const JsonView lastDiscard = ItemAt(discards, discards.Size() - 1);
                    EXPECT_EQ(String(Required(turn, "pendingTile").Raw()), String(Required(lastDiscard, "tile").Raw()));
                    EXPECT_EQ(String(Required(turn, "current").Raw()), String(Required(lastDiscard, "seat").Raw()));
                    EXPECT_NE(IntMember(turn, "current"), IntMember(state, "seat"));
                    bool hasPass = false;
                    const ControlReply listed = Actions();
                    for (const JsonView action : listed.View().Items()) {
                        const String type = Str(Required(action, "type"));
                        EXPECT_TRUE(type == "claim" || type == "pass") << type.c_str();
                        hasPass = hasPass || type == "pass";
                    }
                    EXPECT_TRUE(hasPass);
                    break;
                }
                Perform(Choose(rng));
            }
        }
        EXPECT_TRUE(seen) << "no claim window for the person in 60 matches";
    }

    TEST_F(MahjongGameControlTest, ActionsOfEveryKindAreAcceptedWhenPlayedThroughTheApi) {
        // Over many matches the person takes the claims, kongs, declarations and wins that the chooser prefers; between them every kind
        // that random play reaches is accepted. (The kongs and the robbery have their own tests on fixed walls.)
        Set<String> played;
        MahjongRng rng(3);
        for (uint32_t seed = 1; seed <= 40; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": {}, \"seats\": \"PCCC\", \"hands\": 8}}", seed)));
            for (int step = 0; step < kActionLimitPerMatch; ++step) {
                const String phase = Phase();
                if (phase == "match_over") {
                    break;
                }
                if (phase == "hand_over") {
                    Perform(NextHandText());
                    continue;
                }
                const String action = Choose(rng);
                const ParsedDoc parsed(action);
                String name = Str(Required(parsed.Root(), "type"));
                if (name == "claim") {
                    name += ":" + Str(Required(parsed.Root(), "claim"));
                } else if (name == "discard" && BoolMember(parsed.Root(), "declareCalling")) {
                    name = "discard:declaring";
                }
                played.insert(name);
                Perform(action);
            }
        }
        for (const char* wanted : {"discard", "discard:declaring", "win", "claim:chow", "claim:pung", "claim:mahjong"}) {
            EXPECT_EQ(played.count(wanted), 1u) << wanted << " never came up";
        }
    }

    // ----- errors -----

    TEST_F(MahjongGameControlTest, ALegalLookingActionOfTheWrongTurnIsIllegalAndChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const String state = String(State().Text());
        const uint64_t version = control->GetStateVersion();
        const PlayerHand& own = game->GetMatch().Hand().GetHand(kSeat0);
        Tile missing;
        for (uint8_t id = 0; id < kKindCount && !missing.IsValid(); ++id) {
            if (own.CountConcealed(Tile{id}) == 0) {
                missing = Tile{id};
            }
        }
        ASSERT_TRUE(missing.IsValid());

        const String tile(ToString(missing));
        const String illegal[] = {
            Format("{{\"type\": \"discard\", \"tile\": \"{}\"}}", tile),
            "{\"type\": \"discard\", \"tile\": \"F1\"}",
            "{\"type\": \"win\"}",
            "{\"type\": \"pass\"}",
            "{\"type\": \"next_hand\"}",
            "{\"type\": \"claim\", \"claim\": \"pung\"}",
            "{\"type\": \"claim\", \"claim\": \"mahjong\"}",
            "{\"type\": \"claim\", \"claim\": \"chow\", \"first\": \"2p\"}",
            Format("{{\"type\": \"concealed_kong\", \"tile\": \"{}\"}}", tile),
            Format("{{\"type\": \"upgrade_kong\", \"tile\": \"{}\"}}", tile),
        };
        for (const String& text : illegal) {
            const auto outcome = PerformActionText(*control, text);
            ASSERT_FALSE(outcome.has_value()) << text.c_str();
            EXPECT_EQ(ErrorCodeOf(outcome.error()), "illegal_action") << text.c_str();
            EXPECT_EQ(control->GetStateVersion(), version) << text.c_str();
            EXPECT_EQ(String(State().Text()), state) << text.c_str();
        }
    }

    TEST_F(MahjongGameControlTest, MalformedActionsAreInvalidParamsAndChangeNothing) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const String state = String(State().Text());
        const uint64_t version = control->GetStateVersion();
        const char* const bad[] = {"{}",
                                   "{\"type\": \"bogus\"}",
                                   "{\"type\": \"discard\"}",
                                   "{\"type\": \"discard\", \"tile\": 5}",
                                   "{\"type\": \"discard\", \"tile\": \"5p\", \"declareCalling\": \"yes\"}",
                                   "{\"type\": \"claim\", \"claim\": \"chow\"}",
                                   "[]",
                                   "5"};
        for (const char* text : bad) {
            EXPECT_EQ(CodeOf(PerformActionText(*control, text)), "invalid_params") << text;
            EXPECT_EQ(control->GetStateVersion(), version) << text;
            EXPECT_EQ(String(State().Text()), state) << text;
        }
    }

    TEST_F(MahjongGameControlTest, ResetOptionsAreCheckedAndAnInvalidOneChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 9, \"seats\": \"PCCC\"}"));
        const Json state = State();
        const uint64_t version = control->GetStateVersion();
        const SeatSetup seats = game->GetSeats();
        const char* const bad[] = {
            "{\"seats\": \"PCC\"}",
            "{\"seats\": \"PCCX\"}",
            "{\"seats\": \"PCCCC\"}",
            "{\"seats\": \"pccc\"}",
            "{\"seats\": 4}",
            "{\"hands\": 12}",
            "{\"hands\": \"8\"}",
            "{\"hands\": 8.5}",
            "{\"hands\": 0}",
            "{\"seed\": -1}",
            "{\"seed\": 4294967296}",
            "{\"seed\": \"1\"}",
            "{\"seed\": 1.5}",
            "{\"seed\": null}",
            "{\"flowers\": \"yes\"}",
            "{\"flowers\": 1}",
            "{\"level\": \"hard\"}",
            "{\"level\": \"easy\"}",
            "{\"level\": \"normal\"}",
            "{\"level\": \"3\"}",
            "{\"level\": \"\"}",
            "{\"level\": 0}",
            "{\"level\": 11}",
            "{\"level\": -1}",
            "{\"level\": 2.5}",
            "{\"level\": true}",
            "{\"level\": null}",
            "{\"level\": [3]}",
            "{\"levels\": [1, 2, 3]}",
            "{\"levels\": [1, 2, 3, 4, 5]}",
            "{\"levels\": []}",
            "{\"levels\": [0, 5, 5, 5]}",
            "{\"levels\": [5, 5, 5, 11]}",
            "{\"levels\": [5, 5, -1, 5]}",
            "{\"levels\": [5, 5, 2.5, 5]}",
            "{\"levels\": [\"5\", 5, 5, 5]}",
            "{\"levels\": [true, 5, 5, 5]}",
            "{\"levels\": [null, 5, 5, 5]}",
            "{\"levels\": [[5], 5, 5, 5]}",
            "{\"levels\": 5}",
            "{\"levels\": \"5555\"}",
            "{\"levels\": {\"0\": 5}}",
            "{\"levels\": null}",
            "{\"levels\": [1, 2, 3, 4], \"level\": 3}",
            "{\"level\": 3, \"levels\": [1, 2, 3, 4]}",
            "{\"levels\": [1, 2, 3, 4], \"seats\": \"XXXX\"}",
            "{\"level\": 1, \"seats\": \"XXXX\"}",
            "{\"level\": 1, \"hands\": 12}",
            "{\"hands\": 8, \"seats\": \"XXXX\"}",
        };
        for (const char* text : bad) {
            const auto reset = control->Reset(Parse(text));
            ASSERT_FALSE(reset.has_value()) << text;
            EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params") << text;
            EXPECT_EQ(control->GetStateVersion(), version) << text;
            EXPECT_EQ(State(), state) << text;
            EXPECT_EQ(game->GetSeats(), seats) << text;
            EXPECT_EQ(game->GetSettings().handsPerMatch, kFullMatchHands) << text;
            EXPECT_EQ(game->GetLevels(), UniformLevels(ComputerLevel::Normal)) << text;
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel::Normal)) << text;
        }
        // The limits of a seed are accepted.
        EXPECT_TRUE(control->Reset(Parse("{\"seed\": 0}")).has_value());
        EXPECT_TRUE(control->Reset(Parse(Format("{{\"seed\": {}}}", kMaxSeed).c_str())).has_value());
    }

    TEST_F(MahjongGameControlTest, ResetKeepsWhatItLeavesOutAndStoresWhatItSets) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 4, \"seats\": \"CCCC\", \"hands\": 8, \"flowers\": true}"));
        EXPECT_EQ(game->GetSeats(), (SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}));
        EXPECT_EQ(game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_TRUE(game->GetSettings().flowers);
        const Json first = Stable(State());

        ASSERT_NO_FATAL_FAILURE(Reset("{}"));  // the seed of the last reset, the seats and the settings as they were
        EXPECT_EQ(Stable(State()), first);
        const Json again = State();
        EXPECT_EQ(Member(again, "handsTotal").get<int>(), kShortMatchHands);
    }

    TEST_F(MahjongGameControlTest, ResetSetsTheLevelAndTheStateSaysIt) {
        for (const ComputerLevel level : kAllLevels) {
            const int number = LevelNumber(level);
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": 8, \"seats\": \"PCCC\", \"level\": {}}}", number).c_str()));
            EXPECT_EQ(game->GetLevels()[0], level) << number;
            EXPECT_EQ(game->GetLevels(), UniformLevels(level)) << number;
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(level)) << number;
            EXPECT_EQ(Member(State(), "level").get<int>(), number);
            EXPECT_EQ(LevelsOf(State()), (Array<int, kSeatCount>{number, number, number, number}));

            // What is left out keeps the level of the game, also when the next reset changes other things
            ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 9}"));
            EXPECT_EQ(game->GetLevels()[0], level) << number;
            EXPECT_EQ(Member(State(), "level").get<int>(), number);
        }
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        EXPECT_EQ(Member(State(), "level").get<int>(), kMaxLevel) << "the last level set";
    }

    TEST_F(MahjongGameControlTest, ResetSetsALevelPerSeatAndTheStateSaysThemAndTheLowestComputerSeatsOne) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"CCCC\", \"levels\": [2, 6, 10, 1]}"));
        const SeatLevels want{ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{10}, ComputerLevel{1}};
        EXPECT_EQ(game->GetLevels(), want);
        EXPECT_EQ(game->GetSession().Levels(), want);
        EXPECT_EQ(LevelsOf(State()), (Array<int, kSeatCount>{2, 6, 10, 1}));
        EXPECT_EQ(Member(State(), "level").get<int>(), 2) << "the lowest computer seat is seat 0";

        // A person's seat keeps its level (it plays again when the seat becomes a computer); `level` is the first computer seat's
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PCPC\"}"));
        EXPECT_EQ(game->GetSession().Levels(), want) << "a reset without levels keeps those of the game";
        EXPECT_EQ(LevelsOf(State()), (Array<int, kSeatCount>{2, 6, 10, 1}));
        EXPECT_EQ(Member(State(), "level").get<int>(), 6);
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PPPP\"}"));
        EXPECT_EQ(Member(State(), "level").get<int>(), LevelNumber(kDefaultLevel)) << "no computer seat";

        // `level` sets all four, over what `levels` set before
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PCCC\", \"level\": 3}"));
        EXPECT_EQ(LevelsOf(State()), (Array<int, kSeatCount>{3, 3, 3, 3}));
        EXPECT_EQ(Member(State(), "level").get<int>(), 3);
        EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel{3}));
    }

    TEST_F(MahjongGameControlTest, ABadLevelsNamesTheKey) {
        for (const char* text : {"{\"levels\": [1, 2, 3]}", "{\"levels\": [1, 2, 3, 11]}", "{\"levels\": \"1234\"}"}) {
            const auto reset = control->Reset(Parse(text));
            ASSERT_FALSE(reset.has_value()) << text;
            EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params") << text;
            const String message = reset.error().message.c_str();
            EXPECT_NE(message.find("'levels'"), String::npos) << message;
            EXPECT_NE(message.find("1..10"), String::npos) << message;
        }
        const auto both = control->Reset(Parse("{\"level\": 3, \"levels\": [1, 2, 3, 4]}"));
        ASSERT_FALSE(both.has_value());
        const String message = both.error().message.c_str();
        EXPECT_NE(message.find("'level'"), String::npos) << message;
        EXPECT_NE(message.find("'levels'"), String::npos) << message;
    }

    TEST_F(MahjongGameControlTest, AWholeMatchOfSeatsAtDifferentLevelsEndsLegallyWithAllThePoints) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 5, \"seats\": \"CCCC\", \"hands\": 8, \"levels\": [1, 4, 5, 10]}"));
        int hands = 0;
        for (; hands < kHandLimitPerMatch && Str(Member(State(), "phase")) != "match_over"; ++hands) {
            ASSERT_EQ(Str(Member(State(), "phase")), "hand_over");
            EXPECT_EQ(LevelsOf(State()), (Array<int, kSeatCount>{1, 4, 5, 10}));
            Perform(NextHandActionToJson());
            EXPECT_EQ(PointsOnTheTable(State()), kSeatCount * kExpectedStartingScore);
        }
        ASSERT_LT(hands, kHandLimitPerMatch);
        EXPECT_EQ(Member(State(), "handsPlayed").get<int>(), kShortMatchHands);
    }

    TEST_F(MahjongGameControlTest, ABadLevelNamesTheRange) {
        const auto reset = control->Reset(Parse("{\"level\": \"easy\"}"));
        ASSERT_FALSE(reset.has_value());
        EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params");
        const String message = reset.error().message.c_str();
        EXPECT_NE(message.find("'level'"), String::npos) << message;
        EXPECT_NE(message.find("1..10"), String::npos) << message;
    }

    TEST_F(MahjongGameControlTest, AWholeMatchAtEveryLevelEndsLegallyWithAllThePoints) {
        for (const ComputerLevel level : kAllLevels) {
            const String name(LevelText(level));
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": 5, \"seats\": \"CCCC\", \"hands\": 8, \"level\": {}}}", name).c_str()));
            int hands = 0;
            for (; hands < kHandLimitPerMatch && Str(Member(State(), "phase")) != "match_over"; ++hands) {
                ASSERT_EQ(Str(Member(State(), "phase")), "hand_over") << name;
                EXPECT_EQ(Member(State(), "level").get<int>(), LevelNumber(level));
                Perform(NextHandActionToJson());
                EXPECT_EQ(PointsOnTheTable(State()), kSeatCount * kExpectedStartingScore) << name;
            }
            ASSERT_LT(hands, kHandLimitPerMatch) << name;
            const Json end = State();
            EXPECT_EQ(Member(end, "handsPlayed").get<int>(), kShortMatchHands) << name;
            EXPECT_EQ(PointsOnTheTable(end), kSeatCount * kExpectedStartingScore) << name;
            EXPECT_EQ(Member(end, "level").get<int>(), LevelNumber(level));
        }
    }

    // ----- the end of a hand and of a match -----

    TEST_F(MahjongGameControlTest, WithNoPersonAResetPlaysTheHandAndNextHandGoesOnToTheEndOfTheMatch) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));

        uint64_t version = control->GetStateVersion();
        int hands = 0;
        for (; hands < kHandLimitPerMatch; ++hands) {
            const Json state = State();
            const String phase = Str(Member(state, "phase"));
            if (phase == "match_over") {
                break;
            }
            ASSERT_EQ(phase, "hand_over");
            // The hand is over: all four hands and breakdowns, next_hand is the only action, and a play action is illegal.
            const Json& result = Member(state, "result");
            ASSERT_EQ(Member(result, "seats").size(), 4u);
            for (const Json& entry : Member(result, "seats")) {
                EXPECT_TRUE(Member(entry, "concealed").is_array());
                EXPECT_TRUE(Member(entry, "melds").is_array());
                EXPECT_TRUE(Member(entry, "bonus").is_array());
                EXPECT_TRUE(Member(Member(entry, "breakdown"), "lines").is_array());
                EXPECT_TRUE(Member(entry, "breakdown").is_object());
            }
            EXPECT_EQ(Member(result, "scores").size(), 4u);
            EXPECT_EQ(Member(result, "deltas").size(), 4u);
            EXPECT_EQ(Member(Member(state, "turn"), "phase"), Json("finished"));
            EXPECT_FALSE(Member(Member(state, "turn"), "yourTurn").get<bool>());
            const Json actions = Actions();
            ASSERT_EQ(actions.size(), 1u);
            EXPECT_EQ(actions[0], NextHandActionToJson());
            EXPECT_EQ(CodeOf(control->PerformAction(Parse("{\"type\": \"pass\"}"))), "illegal_action");

            const Json outcome = Perform(NextHandActionToJson());
            const Json& settlement = Member(outcome, "settlement");
            EXPECT_EQ(Member(settlement, "kind"), Member(result, "kind"));
            EXPECT_EQ(Member(settlement, "winner"), Member(result, "winner"));
            EXPECT_EQ(Member(settlement, "scores"), Member(result, "scores"));
            EXPECT_EQ(Member(settlement, "deltas"), Member(result, "deltas"));
            EXPECT_GT(Member(outcome, "version").get<uint64_t>(), version) << "the version grows with every hand";
            version = Member(outcome, "version").get<uint64_t>();
            EXPECT_EQ(PointsOnTheTable(State()), kSeatCount * kExpectedStartingScore);
        }
        ASSERT_LT(hands, kHandLimitPerMatch);

        const Json end = State();
        EXPECT_EQ(Str(Member(end, "phase")), "match_over");
        EXPECT_EQ(Member(end, "handsPlayed").get<int>(), kShortMatchHands);
        EXPECT_EQ(Member(end, "handsTotal").get<int>(), kShortMatchHands);
        EXPECT_TRUE(Member(end, "result").is_object());
        EXPECT_TRUE(Actions().empty());
        EXPECT_EQ(CodeOf(control->PerformAction(NextHandActionToJson())), "illegal_action");
        EXPECT_EQ(control->GetStateVersion(), version);
    }

    TEST_F(MahjongGameControlTest, APersonWhoSeeksTheWinPlaysAWholeMatch) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 21, \"seats\": \"PCCC\", \"hands\": 8}"));
        MahjongRng rng(4);
        uint64_t version = control->GetStateVersion();
        int steps = 0;
        for (; steps < kActionLimitPerMatch; ++steps) {
            const Json state = State();
            const String phase = Str(Member(state, "phase"));
            if (phase == "match_over") {
                break;
            }
            Json outcome;
            if (phase == "hand_over") {
                outcome = Perform(NextHandActionToJson());
                EXPECT_EQ(PointsOnTheTable(State()), kSeatCount * kExpectedStartingScore);
            } else {
                ASSERT_TRUE(Member(Member(state, "turn"), "yourTurn").get<bool>()) << "the computers stop only where the person decides";
                ASSERT_FALSE(Actions().empty());
                outcome = Perform(Choose(rng));
            }
            const uint64_t now = Member(outcome, "version").get<uint64_t>();
            EXPECT_GT(now, version) << "the version grows with every change";
            EXPECT_EQ(now, control->GetStateVersion());
            version = now;
        }
        ASSERT_LT(steps, kActionLimitPerMatch);
        const Json end = State();
        EXPECT_EQ(Str(Member(end, "phase")), "match_over");
        EXPECT_EQ(PointsOnTheTable(end), kSeatCount * kExpectedStartingScore);
        EXPECT_EQ(Member(end, "handsPlayed").get<int>(), kShortMatchHands);
    }

    // ----- fixed walls: the kongs, the win and the robbery -----

    TEST_F(MahjongGameControlTest, AConcealedKongIsListedAndLaysAMeld) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        FixedWallSpec spec = SpecOf("1p 1p 1p 1p 4s 5s 6s 7m 8m 9m Ew Ew Ew", "9p");
        spec.loose = "1m";
        ASSERT_NO_FATAL_FAILURE(Lay(MakeModel(spec, kSeat0)));

        const Json actions = Actions();
        EXPECT_TRUE(IsListed(actions, Parse("{\"type\": \"concealed_kong\", \"tile\": \"1p\"}")));
        const Json before = State();
        const size_t handSize = Member(before, "hand").size();

        const Json outcome = Perform("{\"type\": \"concealed_kong\", \"tile\": \"1p\"}");

        EXPECT_EQ(Str(Member(Member(outcome, "applied"), "type")), "concealed_kong");
        const Json after = State();
        const Json& mine = Member(after, "seats")[0];
        EXPECT_EQ(Member(mine, "concealedKongs").get<int>(), 1);
        ASSERT_EQ(Member(mine, "melds").size(), 1u);
        const Json& meld = Member(mine, "melds")[0];
        EXPECT_EQ(Str(Member(meld, "kind")), "kong");
        EXPECT_TRUE(Member(meld, "concealed").get<bool>());
        EXPECT_EQ(Strings(Member(meld, "tiles")), (Vector<String>{"1p", "1p", "1p", "1p"}));
        EXPECT_EQ(Member(after, "hand").size(), handSize - 4 + 1) << "four tiles laid, one loose tile drawn";
        EXPECT_EQ(Str(Member(Member(after, "turn"), "phase")), "discard");
        EXPECT_TRUE(Member(Member(after, "turn"), "yourTurn").get<bool>());
    }

    TEST_F(MahjongGameControlTest, ADeclaredHandWinsBySelfDrawAndNextHandSettlesIt) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        constexpr Seat east = kSeat0;
        // East waits on the red dragon and is dealt a lap of tiles: it draws 9p, then the others draw one each, then East draws the Rd.
        FixedWallSpec spec;
        spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
        spec.hands[kSeat1] = "1m 3m 5m 7m 9m 2s 4s 6s 8s 1p 3p 5p 7p";
        spec.hands[kSeat2] = "2m 4m 6m 8m 1s 3s 5s 7s 9s 2p 4p 6p 8p";
        spec.hands[kSeat3] = "9p 1m 3m 5m 7m 9m 2s 4s 6s 8s Sw Ww Nw";
        spec.live = "9p 4m 6m 8p Rd";
        ASSERT_NO_FATAL_FAILURE(Lay(MakeModel(spec, east)));

        // East declares with its first discard (the listed discard that leaves a waiting hand), the others discard what they drew.
        ASSERT_TRUE(IsListed(Actions(), Parse("{\"type\": \"discard\", \"tile\": \"9p\", \"declareCalling\": true}")));
        Perform("{\"type\": \"discard\", \"tile\": \"9p\", \"declareCalling\": true}");
        for (const char* tile : {"4m", "6m", "8p"}) {
            ASSERT_NO_FATAL_FAILURE(PassTheWindow());
            Perform(Format("{{\"type\": \"discard\", \"tile\": \"{}\"}}", tile).c_str());
        }
        ASSERT_NO_FATAL_FAILURE(PassTheWindow());

        ASSERT_TRUE(IsListed(Actions(), Parse("{\"type\": \"win\"}")));
        const Json outcome = Perform("{\"type\": \"win\"}");
        EXPECT_EQ(Str(Member(outcome, "phase")), "hand_over");

        const Json state = State();
        EXPECT_EQ(Str(Member(state, "phase")), "hand_over");
        const Json& result = Member(state, "result");
        EXPECT_EQ(Str(Member(result, "kind")), "win");
        EXPECT_EQ(Member(result, "winner").get<int>(), east);
        EXPECT_EQ(Str(Member(result, "winningTile")), "Rd");
        EXPECT_EQ(Str(Member(result, "source")), "self_draw");
        EXPECT_EQ(Member(result, "from").get<int>(), east);
        const Json& winner = Member(result, "seats")[static_cast<size_t>(east)];
        const Json& breakdown = Member(winner, "breakdown");
        EXPECT_TRUE(Member(breakdown, "won").get<bool>());
        EXPECT_GT(Member(breakdown, "score").get<int>(), 0);
        ASSERT_FALSE(Member(breakdown, "lines").empty());
        EXPECT_EQ(Str(Member(Member(breakdown, "lines")[0], "kind")), "Win");
        int sum = 0;
        for (const Json& delta : Member(result, "deltas")) {
            sum += delta.get<int>();
        }
        EXPECT_EQ(sum, 0) << "the payments are zero-sum";
        EXPECT_GT(Member(result, "deltas")[static_cast<size_t>(east)].get<int>(), 0) << "the winner is paid";

        const Json settled = Perform("{\"type\": \"next_hand\"}");
        EXPECT_EQ(Member(Member(settled, "settlement"), "winner").get<int>(), east);
        EXPECT_EQ(Str(Member(settled, "phase")), "playing");
        const Json next = State();
        EXPECT_EQ(Member(next, "handsPlayed").get<int>(), 1);
    }

    TEST_F(MahjongGameControlTest, AnUpgradedKongIsRobbedThroughTheApi) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        ASSERT_NO_FATAL_FAILURE(Lay(UpgradeModel({kSeat2})));
        ASSERT_EQ(game->GetSession().Actor(), kSeat1);

        const Json state = State();
        EXPECT_EQ(Member(state, "seat").get<int>(), kSeat1);
        EXPECT_TRUE(IsListed(Actions(), Parse("{\"type\": \"upgrade_kong\", \"tile\": \"5p\"}")));
        const Json& seat1 = Member(state, "seats")[1];
        ASSERT_EQ(Member(seat1, "melds").size(), 1u);
        const Json& pung = Member(seat1, "melds")[0];
        EXPECT_EQ(Str(Member(pung, "kind")), "pung");
        EXPECT_FALSE(Member(pung, "concealed").get<bool>());
        EXPECT_TRUE(Member(pung, "fromDiscard").get<bool>());
        EXPECT_EQ(Member(pung, "from").get<int>(), kSeat0);
        EXPECT_EQ(Str(Member(pung, "claimed")), "5p");

        Perform("{\"type\": \"upgrade_kong\", \"tile\": \"5p\"}");

        // Seat 2 has declared a hand that the 5p completes: the window is its, mahjong or pass only.
        const Json window = State();
        EXPECT_EQ(Member(window, "seat").get<int>(), kSeat2);
        EXPECT_EQ(Str(Member(Member(window, "turn"), "phase")), "rob_kong");
        EXPECT_EQ(Str(Member(Member(window, "turn"), "pendingTile")), "5p");
        EXPECT_EQ(Member(Member(window, "turn"), "current").get<int>(), kSeat1);
        EXPECT_TRUE(Member(Member(window, "turn"), "yourTurn").get<bool>());
        const Json actions = Actions();
        ASSERT_EQ(actions.size(), 2u);
        EXPECT_TRUE(IsListed(actions, Parse("{\"type\": \"claim\", \"claim\": \"mahjong\"}")));
        EXPECT_TRUE(IsListed(actions, Parse("{\"type\": \"pass\"}")));

        Perform("{\"type\": \"claim\", \"claim\": \"mahjong\"}");

        const Json over = State();
        const Json& result = Member(over, "result");
        EXPECT_EQ(Str(Member(result, "source")), "robbed_kong");
        EXPECT_EQ(Member(result, "winner").get<int>(), kSeat2);
        EXPECT_EQ(Member(result, "from").get<int>(), kSeat1);
        EXPECT_EQ(Str(Member(result, "winningTile")), "5p");
    }

    TEST_F(MahjongGameControlTest, AnUpgradedKongIsCompletedWhenNobodyRobsIt) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        ASSERT_NO_FATAL_FAILURE(Lay(UpgradeModel({kSeat2})));

        Perform("{\"type\": \"upgrade_kong\", \"tile\": \"5p\"}");
        Perform("{\"type\": \"pass\"}");

        const Json state = State();
        EXPECT_EQ(Member(state, "seat").get<int>(), kSeat1);
        EXPECT_EQ(Str(Member(Member(state, "turn"), "phase")), "discard");
        const Json& meld = Member(Member(state, "seats")[1], "melds")[0];
        EXPECT_EQ(Str(Member(meld, "kind")), "kong");
        EXPECT_EQ(Strings(Member(meld, "tiles")), (Vector<String>{"5p", "5p", "5p", "5p"}));
    }

    // ----- set_state with a fixed deal -----

    namespace {

        constexpr uint32_t kSetStateSeed = 12;
        constexpr int kLastHandIndex = kFullMatchHands - 1;
        constexpr int kDealtHandsOfAFullMatch = kFullMatchHands;
        constexpr const char* kAllPeople = "PPPP";
        constexpr uint32_t kLogSeed = 41;
        constexpr int kHandsBeforeTheCut = 3;
        constexpr int kActionsIntoTheHand = 7;
        constexpr int kOlderFormatVersion = 5;

        /// Seat 1 has the pung of 5p from seat 0's discard and draws the fourth 5p; seat 3 waits on 5p (and 2p) and declares with its
        /// discard on the way. Every discard on the way is a tile nobody can claim, and the live tiles are the ones each seat draws.
        FixedDeal RobbingDeal() {
            FixedWallSpec spec;
            spec.hands[0] = "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw";
            spec.hands[1] = "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd";
            spec.hands[2] = "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww";
            spec.hands[3] = "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd";
            spec.live = "1s 9s Nw Gd 5p";
            return MakeFixedDeal(spec);
        }

        /// Seat 0 holds four pungs of honours and waits on Nw, which it draws after one round of discards of the others.
        FixedDeal LimitHandDeal() {
            FixedWallSpec spec;
            spec.hands[0] = "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw";
            spec.hands[1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m";
            spec.hands[2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m";
            spec.hands[3] = "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m";
            spec.live = "Gd Wd 1p 9s Nw";
            return MakeFixedDeal(spec);
        }

        Json DealRequest(const FixedDeal& deal, const char* options = "{}") {
            Json request = Parse(options);
            request["deal"] = FixedDealToJson(deal);
            return request;
        }

        class MahjongGameSetStateTest : public MahjongGameControlTest {
        protected:
            /// `set_state` that has to be accepted.
            void Set(const Json& request) {
                const auto set = control->SetState(request);
                ASSERT_TRUE(set.has_value()) << ErrorCodeOf(set.error()) << ": " << set.error().message.c_str() << " for " << DumpJson(request).c_str();
            }

            void PerformAll(std::initializer_list<const char*> actions) {
                for (const char* action : actions) {
                    ASSERT_TRUE(IsListed(Actions(), Parse(action))) << action << " is not listed in " << DumpJson(Actions()).c_str();
                    Perform(action);
                }
            }

            /// The hand a seat holds as the match has it, for a comparison of two games.
            Vector<Tile> HandOf(const MahjongGame& other, Seat seat) const {
                return other.GetLocalMatch().Hand().GetHand(seat).concealed;
            }
        };

    }  // namespace

    TEST_F(MahjongGameSetStateTest, AFixedDealReachesARobbingWindowByTheActionsOfTheTable) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(RobbingDeal(), R"({"seats": "PPPP"})")));
        EXPECT_EQ(Str(Member(State(), "phase")), "playing");
        EXPECT_EQ(Member(State(), "seat").get<int>(), kSeat0);

        ASSERT_NO_FATAL_FAILURE(PerformAll({R"({"type": "discard", "tile": "5p", "declareCalling": false})"}));
        EXPECT_EQ(Str(Member(Member(State(), "turn"), "phase")), "claim");
        ASSERT_NO_FATAL_FAILURE(
            PerformAll({R"({"type": "claim", "claim": "pung"})", R"({"type": "discard", "tile": "Gd", "declareCalling": false})", R"({"type": "discard", "tile": "9s", "declareCalling": false})",
                        R"({"type": "discard", "tile": "Nw", "declareCalling": true})", R"({"type": "discard", "tile": "Gd", "declareCalling": false})"}));
        EXPECT_EQ(Member(State(), "seat").get<int>(), kSeat1);
        ASSERT_NO_FATAL_FAILURE(PerformAll({R"({"type": "upgrade_kong", "tile": "5p"})"}));

        const Json state = State();
        EXPECT_EQ(Str(Member(Member(state, "turn"), "phase")), "rob_kong");
        EXPECT_EQ(Member(state, "seat").get<int>(), kSeat3);
        EXPECT_TRUE(IsListed(Actions(), Parse(R"({"type": "claim", "claim": "mahjong"})")));

        Perform(R"({"type": "claim", "claim": "mahjong"})");
        const Json over = State();
        EXPECT_EQ(Str(Member(over, "phase")), "hand_over");
        const Json& result = Member(over, "result");
        EXPECT_EQ(Str(Member(result, "kind")), "win");
        EXPECT_EQ(Member(result, "winner").get<int>(), kSeat3);
        EXPECT_EQ(Str(Member(result, "source")), "robbed_kong");
    }

    TEST_F(MahjongGameSetStateTest, ALimitHandIsScoredAtTheLimitOfTheCall) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), R"({"seats": "PPPP", "settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(PerformAll({R"({"type": "discard", "tile": "Gd", "declareCalling": true})", R"({"type": "discard", "tile": "Wd", "declareCalling": false})",
                                            R"({"type": "discard", "tile": "1p", "declareCalling": false})", R"({"type": "discard", "tile": "9s", "declareCalling": false})", R"({"type": "win"})"}));

        const Json state = State();
        EXPECT_EQ(Str(Member(state, "phase")), "hand_over");
        const Json& breakdown = Member(Member(Member(state, "result"), "seats")[0], "breakdown");
        EXPECT_EQ(Str(Member(breakdown, "limitHand")), "HonoursOnly");
        EXPECT_EQ(Member(breakdown, "score").get<int>(), 300);
    }

    TEST_F(MahjongGameSetStateTest, TheLastHandOfAMatchEndsTheMatch) {
        const String handsPlayed = Format("{{\"seats\": \"{}\", \"handsPlayed\": {}}}", kAllPeople, kLastHandIndex);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), handsPlayed.c_str())));
        EXPECT_EQ(Member(State(), "handsPlayed").get<int>(), kLastHandIndex);
        EXPECT_EQ(Str(Member(State(), "roundWind")), "North");
        ASSERT_NO_FATAL_FAILURE(PerformAll({R"({"type": "discard", "tile": "Gd", "declareCalling": true})", R"({"type": "discard", "tile": "Wd", "declareCalling": false})",
                                            R"({"type": "discard", "tile": "1p", "declareCalling": false})", R"({"type": "discard", "tile": "9s", "declareCalling": false})", R"({"type": "win"})"}));
        EXPECT_EQ(Str(Member(State(), "phase")), "hand_over");

        const Json settled = Perform(R"({"type": "next_hand"})");
        EXPECT_EQ(Str(Member(settled, "phase")), "match_over");
        EXPECT_EQ(Member(State(), "handsPlayed").get<int>(), kDealtHandsOfAFullMatch);
        EXPECT_TRUE(Actions().empty());
    }

    TEST_F(MahjongGameSetStateTest, ThePositionIsWhatTheStateSays) {
        const FixedStart position = MakeSamplePosition(2, 5);
        Json request = DealRequest(position.deal, R"({"seats": "PCCC", "levels": [1, 2, 3, 4], "scores": [250, 120, -40, 900], "handsPlayed": 5})");
        request["settings"] = Parse(R"({"flowers": false})");
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const uint64_t version = control->GetStateVersion();
        const uint64_t starts = game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Set(request));

        const Json state = State();
        EXPECT_EQ(Str(Member(state, "phase")), "playing");
        EXPECT_EQ(Member(state, "handsPlayed").get<int>(), 5);
        EXPECT_EQ(Str(Member(state, "roundWind")), "South");
        EXPECT_EQ(Member(state, "east").get<int>(), 2);
        EXPECT_EQ(Member(state, "seat").get<int>(), kSeat0);
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{1, 2, 3, 4}));
        const Vector<int> scores = {250, 120, -40, 900};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(Member(Member(state, "seats")[seat], "score").get<int>(), scores[seat]);
        }
        EXPECT_GT(control->GetStateVersion(), version);
        EXPECT_GT(game->GetLocalSession().StartCount(), starts);
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "kept for the next match, as after a reset";
        EXPECT_EQ(LevelNumber(game->GetLevels()[3]), 4);
    }

    TEST_F(MahjongGameSetStateTest, TheComputersRunToThePerson) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition(2).deal, R"({"seats": "PCCC"})")));
        const Json state = State();
        EXPECT_EQ(Member(state, "east").get<int>(), 2);
        EXPECT_EQ(Member(state, "seat").get<int>(), kSeat0);
        EXPECT_TRUE(Member(Member(state, "turn"), "yourTurn").get<bool>());
        EXPECT_GT(Member(state, "discards").size(), 0u) << "seats 2 and 3 have played";
        EXPECT_FALSE(Actions().empty());
    }

    TEST_F(MahjongGameSetStateTest, TheFirstSetStateStartsTheMatchAndClosesTheSetup) {
        EXPECT_EQ(CodeOf(control->GetState()), "no_active_model");
        game->OpenSetup();
        game->OpenRules();
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition().deal, R"({"seats": "PCCC"})")));
        EXPECT_EQ(Str(Member(State(), "phase")), "playing");
        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        ASSERT_FALSE(Actions().empty());
        Perform(Actions()[0]);
    }

    TEST_F(MahjongGameSetStateTest, AnAcceptedSetStateClosesTheReviewOfTheHandBefore) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        TableSession& session = game->GetLocalSession();
        for (int step = 0; step < kActionLimitPerMatch && session.GetPhase() != SessionPhase::HandOver; ++step) {
            session.RunComputers();
            if (session.GetPhase() == SessionPhase::Playing) {
                ASSERT_TRUE(session.PerformPerson(game->GetLocalMatch().Hand().LegalActions(session.Actor()).front()).has_value());
            }
        }
        ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
        game->OpenReview();
        ASSERT_TRUE(game->IsReviewOpen());

        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition().deal, R"({"seats": "PCCC"})")));

        EXPECT_FALSE(game->IsReviewOpen());
    }

    TEST_F(MahjongGameSetStateTest, WhateverIsWrongChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC", "hands": 8, "level": 2})"));
        const Json before = State();
        const uint64_t starts = game->GetLocalSession().StartCount();
        const SeatSetup seats = game->GetSeats();
        const SeatLevels levels = game->GetLevels();
        const int handsPerMatch = game->GetSettings().handsPerMatch;

        Json eastNotASeat = DealRequest(MakeSamplePosition().deal, R"({"seats": "CCCC", "levels": [9, 9, 9, 9], "settings": {"handsPerMatch": 16, "limit": 100}})");
        eastNotASeat["deal"]["east"] = 4;
        Json fifthCopy = DealRequest(MakeSamplePosition().deal, R"({"seats": "CCPC"})");
        fifthCopy["deal"]["live"] = "1p 1p 1p";
        const Vector<Json> requests = {
            Json::array(),
            Json::object(),
            eastNotASeat,
            fifthCopy,
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": -1})"),
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": 8, "settings": {"handsPerMatch": 8}})"),
            DealRequest(MakeSamplePosition().deal, R"({"scores": [1, 2, 3]})"),
            DealRequest(MakeSamplePosition().deal, R"({"level": 3, "levels": [1, 2, 3, 4]})"),
            DealRequest(MakeSamplePosition().deal, R"({"settings": {"handsPerMatch": 10}})"),
            Parse(R"({"deal": {"hands": [[], [], [], []]}})"),
            Parse(R"({"log": "", "deal": {}})"),
        };
        for (const Json& request : requests) {
            const auto set = control->SetState(request);
            ASSERT_FALSE(set.has_value()) << DumpJson(request).c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params") << DumpJson(request).c_str();
            EXPECT_EQ(State(), before) << DumpJson(request).c_str();
        }
        EXPECT_EQ(game->GetLocalSession().StartCount(), starts);
        EXPECT_EQ(game->GetSeats(), seats);
        EXPECT_EQ(game->GetLevels(), levels);
        EXPECT_EQ(game->GetSettings().handsPerMatch, handsPerMatch);
        EXPECT_EQ(game->GetSettings().limit, MahjongSettings().limit);
    }

    TEST_F(MahjongGameSetStateTest, TheSeedIsTheLastResetsUntilTheCallGivesOneAndTheNextHandsFollowIt) {
        const FixedDeal deal = MakeSamplePosition().deal;
        const auto nextHand = [&](MahjongGame& played) {
            played.GetLocalSession().RunComputers();
            EXPECT_EQ(played.GetLocalSession().GetPhase(), SessionPhase::HandOver);
            EXPECT_TRUE(played.GetLocalSession().NextHand().has_value());
        };
        const String given = Format("{{\"seats\": \"CCCC\", \"seed\": {}}}", kSetStateSeed);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, given.c_str())));
        nextHand(*game);
        const Vector<Tile> expected = HandOf(*game, kSeat0);

        // the seed the first call named is the next call's default
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, R"({"seats": "CCCC"})")));
        nextHand(*game);
        EXPECT_EQ(HandOf(*game, kSeat0), expected);

        // a `reset` names it too
        IntrusivePtr<MahjongGame> other = New<MahjongGame>();
        const String reset = Format("{{\"seed\": {}, \"seats\": \"CCCC\"}}", kSetStateSeed);
        ASSERT_TRUE(other->AsControllable()->Reset(Parse(reset.c_str())).has_value());
        ASSERT_TRUE(other->AsControllable()->SetState(DealRequest(deal, "{}")).has_value());
        nextHand(*other);
        EXPECT_EQ(HandOf(*other, kSeat0), expected);

        const String another = Format("{{\"seats\": \"CCCC\", \"seed\": {}}}", kSetStateSeed + 1);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, another.c_str())));
        nextHand(*game);
        EXPECT_NE(HandOf(*game, kSeat0), expected);
    }

    // ----- set_state with a match log -----

    namespace {

        /// A match of four computers (level 1, short) played to its end on a game of its own; what its session logged.
        Vector<MatchLogEvent> PlayedLog() {
            IntrusivePtr<MahjongGame> played = New<MahjongGame>();
            MatchLog log;
            played->GetLocalSession().SetLogSink(&log);
            played->SetSeats(SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
            played->SetLevel(ComputerLevel::Easy);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            played->SetSettings(settings);
            EXPECT_TRUE(played->StartMatch(kLogSeed).has_value());
            TableSession& session = played->GetLocalSession();
            for (int hands = 0; session.GetPhase() != SessionPhase::MatchOver && hands < kHandLimitPerMatch; ++hands) {
                session.RunComputers();
                if (session.GetPhase() == SessionPhase::HandOver) {
                    EXPECT_TRUE(session.NextHand().has_value());
                }
            }
            EXPECT_EQ(session.GetPhase(), SessionPhase::MatchOver);
            played->GetLocalSession().SetLogSink(nullptr);
            return log.Events();
        }

        /// The text of a `.jsonl` file of `events` (the first `count`); a `Start` is written as of `version` (older ones have no
        /// member that this log would lose: it has no nickname and no state).
        String TextOf(const Vector<MatchLogEvent>& events, size_t count, int version = kMatchLogFormatVersion) {
            String text;
            for (size_t index = 0; index < count; ++index) {
                Json line = EventToJson(events[index]);
                if (events[index].kind == MatchLogKind::Start) {
                    line["version"] = version;
                }
                text += DumpJson(line);
                text += '\n';
            }
            return text;
        }

        /// The match that the first `count` events leave.
        Match Replayed(const Vector<MatchLogEvent>& events, size_t count) {
            Match match;
            const Vector<MatchLogEvent> prefix(events.begin(), events.begin() + static_cast<ptrdiff_t>(count));
            const ReplayStatus replayed = ReplayMatchLog(prefix, match);
            EXPECT_TRUE(replayed.has_value());
            return match;
        }

        Json LogRequest(const String& text, const char* options = "{}") {
            Json request = Parse(options);
            request["log"] = MakeJsonString(StringView(text.c_str(), text.size()));
            return request;
        }

    }  // namespace

    class MahjongGameSetStateLogTest : public MahjongGameSetStateTest {
    protected:
        void SetUp() override {
            MahjongGameSetStateTest::SetUp();
            events = PlayedLog();
            ASSERT_FALSE(events.empty());
        }

        /// The index just after the `index`th `Hand` event (counted from 1): the table as it was dealt.
        size_t AfterHand(int index) const {
            int seen = 0;
            for (size_t at = 0; at < events.size(); ++at) {
                if (events[at].kind == MatchLogKind::Hand && ++seen == index) {
                    return at + 1;
                }
            }
            ADD_FAILURE() << "the log has no hand " << index;
            return events.size();
        }

        /// The first cut after `from` that leaves a claim window open.
        size_t InAClaimWindow(size_t from) const {
            for (size_t cut = from; cut < events.size(); ++cut) {
                if (events[cut - 1].kind == MatchLogKind::Action && Replayed(events, cut).Hand().GetPhase() == Phase::Claim) {
                    return cut;
                }
            }
            ADD_FAILURE() << "no claim window after event " << from;
            return from;
        }

        /// The state a client sees is the table the first `cut` events leave: the hand, the discards, the wall, the scores, the turn
        /// and the actions of the seat that has to act (everyone is a person here, so nothing runs on).
        void ExpectTheTableAsItWasAt(size_t cut) {
            const Match original = Replayed(events, cut);
            const Json state = State();
            const Seat seat = Member(state, "seat").get<int>();

            StateJsonContext context{original};
            context.phase = game->GetLocalSession().GetPhase();
            context.viewSeat = seat;
            context.kinds = &game->GetLocalSession().Seats();
            context.levels = &game->GetLocalSession().Levels();
            Json expected = TableStateToJson(context, MakeTableView(original.Hand(), seat));
            expected["theme"] = Member(state, "theme");  // the adapter adds the theme, the table's state has none
            EXPECT_EQ(Stable(state), Stable(expected)) << "at " << cut;

            const HandState now = game->GetLocalMatch().Hand().Capture();
            const HandState then = original.Hand().Capture();
            EXPECT_EQ(now.live, then.live);
            EXPECT_EQ(now.loose, then.loose);
            EXPECT_EQ(game->GetLocalMatch().Scores(), original.Scores());
            if (game->GetLocalSession().GetPhase() == SessionPhase::Playing) {
                Json legal = Json::array();
                for (const HandAction& action : original.Hand().LegalActions(seat)) {
                    legal.push_back(ActionToJson(action));
                }
                EXPECT_EQ(Actions(), legal) << "at " << cut;
            }
        }

        /// The people play the way that wins a hand (`Mode::SeekWin`), so that the match ends, until it is over.
        void PlayOut() {
            MahjongRng rng(kLogSeed);
            for (int step = 0; step < kActionLimitPerMatch && Str(Member(State(), "phase")) != "match_over"; ++step) {
                const Json actions = Actions();
                ASSERT_FALSE(actions.empty());
                Perform(Str(Member(actions[0], "type")) == "next_hand" ? actions[0] : Choose(rng));
            }
            EXPECT_EQ(Str(Member(State(), "phase")), "match_over");
        }

        Vector<MatchLogEvent> events;
    };

    TEST_F(MahjongGameSetStateLogTest, ACutAtTheStartOfAHandLeavesTheTableAsDealt) {
        const size_t cut = AfterHand(kHandsBeforeTheCut);
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeople, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options.c_str())));
        EXPECT_EQ(Str(Member(State(), "phase")), "playing");
        EXPECT_EQ(Member(State(), "handsPlayed").get<int>(), kHandsBeforeTheCut - 1);
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, ACutInTheMiddleOfAHandAndInAClaimWindowLeavesTheTableAsItWas) {
        const size_t middle = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        ASSERT_EQ(events[middle - 1].kind, MatchLogKind::Action);
        const size_t window = InAClaimWindow(middle);
        for (const size_t cut : {middle, window}) {
            const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeople, cut);
            ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options.c_str())));
            EXPECT_EQ(Str(Member(State(), "phase")), "playing");
            ExpectTheTableAsItWasAt(cut);
        }
        EXPECT_EQ(Str(Member(Member(State(), "turn"), "phase")), "claim");
    }

    TEST_F(MahjongGameSetStateLogTest, TheWholeLogPlaysTheMatchToItsEnd) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), R"({"seats": "PCCC"})")));
        const Json state = State();
        EXPECT_EQ(Str(Member(state, "phase")), "match_over");
        EXPECT_EQ(Member(state, "handsPlayed").get<int>(), kShortMatchHands);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(Member(Member(state, "seats")[seat], "score").get<int>(), events.back().scores[seat]);
        }
        EXPECT_TRUE(Actions().empty());
    }

    TEST_F(MahjongGameSetStateLogTest, ALogOfAnOlderFormatWorks) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeople, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size(), kOlderFormatVersion), options.c_str())));
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, TheSeatsAndLevelsOfTheCallAreKeptForTheNextMatch) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, AfterHand(2)), R"({"seats": "PPCC", "levels": [2, 3, 4, 5]})")));
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PPCC"));
        EXPECT_EQ(LevelNumber(game->GetLevels()[2]), 4);
        const Json state = State();
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{2, 3, 4, 5}));
        EXPECT_EQ(Str(Member(Member(state, "seats")[1], "kind")), "person");
        EXPECT_EQ(Str(Member(Member(state, "seats")[2], "kind")), "computer");
    }

    TEST_F(MahjongGameSetStateLogTest, UntilAndTheLogAreChecked) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        const Json before = State();
        const String text = TextOf(events, events.size());
        const String garbled = Format("{}not json\n", text);

        Vector<MatchLogEvent> altered = events;
        size_t actionAt = 0;
        while (altered[actionAt].kind != MatchLogKind::Action) {
            ++actionAt;
        }
        altered[actionAt].seat = (altered[actionAt].seat + 1) % kSeatCount;  // not that seat's turn
        const String alteredText = TextOf(altered, altered.size());

        const Vector<Json> requests = {
            LogRequest(text, R"({"until": 0})"),
            LogRequest(text, Format("{{\"until\": {}}}", events.size() + 1).c_str()),
            LogRequest(text, R"({"until": "3"})"),
            LogRequest(String(), "{}"),
            LogRequest(garbled, "{}"),
            LogRequest(alteredText, R"({"seats": "CCCC"})"),
            LogRequest(text, R"({"seed": 3})"),
            LogRequest(text, R"({"scores": [1, 2, 3, 4]})"),
        };
        for (const Json& request : requests) {
            const auto set = control->SetState(request);
            ASSERT_FALSE(set.has_value()) << DumpJson(request).c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params");
            EXPECT_EQ(State(), before) << DumpJson(request).c_str();
        }
        const auto refused = control->SetState(LogRequest(alteredText, "{}"));
        ASSERT_FALSE(refused.has_value());
        EXPECT_NE(String(refused.error().message.c_str()).find(Format("event {}", actionAt).c_str()), String::npos) << refused.error().message.c_str();
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "a refused log keeps the seats";
    }

    TEST_F(MahjongGameSetStateLogTest, TheLogTheGameWritesIsThePrefixAndWhatIsPlayedNext) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeople, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options.c_str())));
        const Path file = game->GetMatchLog().FilePath();
        ASSERT_FALSE(file.Empty());
        ASSERT_NO_FATAL_FAILURE(PlayOut());

        const String written = BECore::Tests::ReadFile(file);
        const auto read = ParseMatchLog(StringView(written.c_str(), written.size()));
        ASSERT_TRUE(read.has_value()) << read.error().c_str();
        ASSERT_GT(read->size(), cut);
        EXPECT_EQ(SeatsToLetters(read->front().seats), kAllPeople);
        EXPECT_EQ(read->front().seed, events.front().seed);
        for (size_t at = 1; at < cut; ++at) {
            EXPECT_EQ((*read)[at], events[at]) << "event " << at;
        }
        EXPECT_EQ(read->back().kind, MatchLogKind::End);
        Match replayed;
        EXPECT_TRUE(ReplayMatchLog(*read, replayed).has_value());
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
    }

    /// The game with its client on the in-memory hub of `MahjongHubTransport.h`; the game goes before the world and the links it uses.
    class MahjongGameControlRoomTest : public MahjongGameControlTest {
    protected:
        void TearDown() override {
            game.Reset();
        }

        MahjongHubWorld world;
        HubClientLinks links;
        Vector<UniquePtr<HubPlayer>> others;
    };

    TEST_F(MahjongGameControlRoomTest, TheApiRefusesWhileTheGamePlaysInARoomAndPlaysTheLocalGameAgainAfterIt) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PCCC"));
        const Json before = State();
        const uint64_t version = control->GetStateVersion();

        ASSERT_TRUE(game->SetOnlineSettings(world.MakeClientSettings(links)));
        OnlineClient& client = game->GetOnline();
        ASSERT_TRUE(client.Host("ws://hub.test", "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        const auto step = [&] {
            world.Advance(std::chrono::milliseconds(10));
            for (const UniquePtr<HubPlayer>& other : others) {
                other->Update();
            }
            client.Update(world.Now());
            game->SyncOnlineTable();
        };
        const auto pump = [&](const std::function<bool()>& done) {
            for (int count = 0; count < 2000 && !done(); ++count) {
                step();
            }
            return done();
        };
        ASSERT_TRUE(pump([&] { return client.Stage() == OnlineStage::Lobby; }));
        for (const char* name : {"Bo", "Cy", "Di"}) {
            others.push_back(MakeUnique<HubPlayer>(world));
            ASSERT_TRUE(others.back()->Client().Join("ws://hub.test", client.Room(), name));
            ASSERT_TRUE(pump([&] { return others.back()->Client().Stage() == OnlineStage::Lobby; }));
        }
        ASSERT_TRUE(pump([&] { return client.Lobby().canStart; }));
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(pump([&] { return game->IsOnlineTable(); }));

        EXPECT_EQ(CodeOf(control->GetState()), "no_active_model");
        EXPECT_EQ(CodeOf(control->GetActions()), "no_active_model");
        EXPECT_EQ(CodeOf(control->PerformAction(Parse("{\"type\": \"pass\"}"))), "no_active_model");
        EXPECT_EQ(CodeOf(control->Reset(Parse("{\"seed\": 3}"))), "no_active_model");
        EXPECT_EQ(CodeOf(control->SetState(Parse("{\"deal\": {}}"))), "no_active_model");
        EXPECT_EQ(control->GetStateVersion(), version) << "nothing of the local game moved";

        ASSERT_TRUE(client.Leave());
        ASSERT_TRUE(pump([&] { return !game->IsOnlineTable(); }));
        EXPECT_EQ(State(), before) << "the local match is as it was";
    }

}  // namespace BECore::Mahjong::Tests
