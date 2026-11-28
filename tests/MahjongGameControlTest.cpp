#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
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
            if (::testing::Test::HasFatalFailure()) {
                return ::testing::AssertionFailure() << "the position could not be built";
            }
            const ControlReply listed = ActionsOf(control);
            for (const HandAction& candidate : EveryCanonicalAction()) {
                if (candidate.kind == ActionKind::Claim && candidate.claim == ClaimKind::Chow && !candidate.chowFirst.IsValid()) {
                    continue;  // a chow without its first tile has no JSON form: it is invalid_params, not an action
                }
                Rebuild(control, trace);
                if (::testing::Test::HasFatalFailure()) {
                    return ::testing::AssertionFailure() << "the position could not be built again";
                }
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
            if (HasFatalFailure()) {
                return Vector<String>();
            }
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
        ASSERT_FALSE(HasFatalFailure()) << "a run did not start";

        ASSERT_GT(english.size(), 6u) << "a few moves were played";
        EXPECT_EQ(russian, english) << "ids, tile notation and the keys of the JSON are not translated";
        EXPECT_EQ(CoreManager::GetUIStrings().GetLanguage(), "ru"_intern);
        strings.Clear();
    }

    TEST_F(MahjongGameControlTest, TheStateAndTheActionsAreTheSameInEveryHintsMode) {
        const auto play = [&](HintsMode mode) {
            game->SetHintsMode(mode);
            ResetWithEastAtSeat0();
            if (HasFatalFailure()) {
                return Vector<String>();
            }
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
        const Vector<String> hints = play(HintsMode::Hints);
        const Vector<String> coach = play(HintsMode::Coach);
        ASSERT_FALSE(HasFatalFailure()) << "a run did not start";
        ASSERT_GT(off.size(), 6u) << "a few moves were played";
        EXPECT_EQ(hints, off);
        EXPECT_EQ(coach, off) << "the coach judges the moves and tells the API nothing";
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
        const String state = String(State().Text());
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
            const auto reset = ResetText(*control, text);
            ASSERT_FALSE(reset.has_value()) << text;
            EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params") << text;
            EXPECT_EQ(control->GetStateVersion(), version) << text;
            EXPECT_EQ(String(State().Text()), state) << text;
            EXPECT_EQ(game->GetSeats(), seats) << text;
            EXPECT_EQ(game->GetSettings().handsPerMatch, kFullMatchHands) << text;
            EXPECT_EQ(game->GetLevels(), UniformLevels(ComputerLevel::Normal)) << text;
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel::Normal)) << text;
        }
        // The limits of a seed are accepted.
        EXPECT_TRUE(ResetText(*control, "{\"seed\": 0}").has_value());
        EXPECT_TRUE(ResetText(*control, Format("{{\"seed\": {}}}", kMaxSeed)).has_value());
    }

    TEST_F(MahjongGameControlTest, ResetKeepsWhatItLeavesOutAndStoresWhatItSets) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 4, \"seats\": \"CCCC\", \"hands\": 8, \"flowers\": true}"));
        EXPECT_EQ(game->GetSeats(), (SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}));
        EXPECT_EQ(game->GetSettings().handsPerMatch, kShortMatchHands);
        EXPECT_TRUE(game->GetSettings().flowers);
        const String first = Stable(State());

        ASSERT_NO_FATAL_FAILURE(Reset("{}"));  // the seed of the last reset, the seats and the settings as they were
        EXPECT_EQ(Stable(State()), first);
        EXPECT_EQ(IntMember(State().View(), "handsTotal"), kShortMatchHands);
    }

    TEST_F(MahjongGameControlTest, ResetSetsTheLevelAndTheStateSaysIt) {
        for (const ComputerLevel level : kAllLevels) {
            const int number = LevelNumber(level);
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": 8, \"seats\": \"PCCC\", \"level\": {}}}", number)));
            EXPECT_EQ(game->GetLevels()[0], level) << number;
            EXPECT_EQ(game->GetLevels(), UniformLevels(level)) << number;
            EXPECT_EQ(game->GetSession().Levels(), UniformLevels(level)) << number;
            EXPECT_EQ(IntMember(State().View(), "level"), number);
            EXPECT_EQ(LevelsOf(State().View()), (Array<int, kSeatCount>{number, number, number, number}));

            // What is left out keeps the level of the game, also when the next reset changes other things
            ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 9}"));
            EXPECT_EQ(game->GetLevels()[0], level) << number;
            EXPECT_EQ(IntMember(State().View(), "level"), number);
        }
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        EXPECT_EQ(IntMember(State().View(), "level"), kMaxLevel) << "the last level set";
    }

    TEST_F(MahjongGameControlTest, ResetSetsALevelPerSeatAndTheStateSaysThemAndTheLowestComputerSeatsOne) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"CCCC\", \"levels\": [2, 6, 10, 1]}"));
        const SeatLevels want{ComputerLevel{2}, ComputerLevel{6}, ComputerLevel{10}, ComputerLevel{1}};
        EXPECT_EQ(game->GetLevels(), want);
        EXPECT_EQ(game->GetSession().Levels(), want);
        EXPECT_EQ(LevelsOf(State().View()), (Array<int, kSeatCount>{2, 6, 10, 1}));
        EXPECT_EQ(IntMember(State().View(), "level"), 2) << "the lowest computer seat is seat 0";

        // A person's seat keeps its level (it plays again when the seat becomes a computer); `level` is the first computer seat's
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PCPC\"}"));
        EXPECT_EQ(game->GetSession().Levels(), want) << "a reset without levels keeps those of the game";
        EXPECT_EQ(LevelsOf(State().View()), (Array<int, kSeatCount>{2, 6, 10, 1}));
        EXPECT_EQ(IntMember(State().View(), "level"), 6);
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PPPP\"}"));
        EXPECT_EQ(IntMember(State().View(), "level"), LevelNumber(kDefaultLevel)) << "no computer seat";

        // `level` sets all four, over what `levels` set before
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 8, \"seats\": \"PCCC\", \"level\": 3}"));
        EXPECT_EQ(LevelsOf(State().View()), (Array<int, kSeatCount>{3, 3, 3, 3}));
        EXPECT_EQ(IntMember(State().View(), "level"), 3);
        EXPECT_EQ(game->GetSession().Levels(), UniformLevels(ComputerLevel{3}));
    }

    TEST_F(MahjongGameControlTest, ABadLevelsNamesTheKey) {
        for (const char* text : {"{\"levels\": [1, 2, 3]}", "{\"levels\": [1, 2, 3, 11]}", "{\"levels\": \"1234\"}"}) {
            const auto reset = ResetText(*control, text);
            ASSERT_FALSE(reset.has_value()) << text;
            EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params") << text;
            const String message = reset.error().message.c_str();
            EXPECT_NE(message.find("'levels'"), String::npos) << message;
            EXPECT_NE(message.find("1..10"), String::npos) << message;
        }
        const auto both = ResetText(*control, "{\"level\": 3, \"levels\": [1, 2, 3, 4]}");
        ASSERT_FALSE(both.has_value());
        const String message = both.error().message.c_str();
        EXPECT_NE(message.find("'level'"), String::npos) << message;
        EXPECT_NE(message.find("'levels'"), String::npos) << message;
    }

    TEST_F(MahjongGameControlTest, AWholeMatchOfSeatsAtDifferentLevelsEndsLegallyWithAllThePoints) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 5, \"seats\": \"CCCC\", \"hands\": 8, \"levels\": [1, 4, 5, 10]}"));
        int hands = 0;
        for (; hands < kHandLimitPerMatch && Phase() != "match_over"; ++hands) {
            ASSERT_EQ(Phase(), "hand_over");
            EXPECT_EQ(LevelsOf(State().View()), (Array<int, kSeatCount>{1, 4, 5, 10}));
            Perform(NextHandText());
            EXPECT_EQ(PointsOnTheTable(State().View()), kSeatCount * kExpectedStartingScore);
        }
        ASSERT_LT(hands, kHandLimitPerMatch);
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kShortMatchHands);
    }

    TEST_F(MahjongGameControlTest, ABadLevelNamesTheRange) {
        const auto reset = ResetText(*control, "{\"level\": \"easy\"}");
        ASSERT_FALSE(reset.has_value());
        EXPECT_EQ(ErrorCodeOf(reset.error()), "invalid_params");
        const String message = reset.error().message.c_str();
        EXPECT_NE(message.find("'level'"), String::npos) << message;
        EXPECT_NE(message.find("1..10"), String::npos) << message;
    }

    TEST_F(MahjongGameControlTest, AWholeMatchAtEveryLevelEndsLegallyWithAllThePoints) {
        for (const ComputerLevel level : kAllLevels) {
            const String name(LevelText(level));
            ASSERT_NO_FATAL_FAILURE(Reset(Format("{{\"seed\": 5, \"seats\": \"CCCC\", \"hands\": 8, \"level\": {}}}", name)));
            int hands = 0;
            for (; hands < kHandLimitPerMatch && Phase() != "match_over"; ++hands) {
                ASSERT_EQ(Phase(), "hand_over") << name;
                EXPECT_EQ(IntMember(State().View(), "level"), LevelNumber(level));
                Perform(NextHandText());
                EXPECT_EQ(PointsOnTheTable(State().View()), kSeatCount * kExpectedStartingScore) << name;
            }
            ASSERT_LT(hands, kHandLimitPerMatch) << name;
            const ControlReply endReply = State();
            const JsonView end = endReply.View();
            EXPECT_EQ(IntMember(end, "handsPlayed"), kShortMatchHands) << name;
            EXPECT_EQ(PointsOnTheTable(end), kSeatCount * kExpectedStartingScore) << name;
            EXPECT_EQ(IntMember(end, "level"), LevelNumber(level));
        }
    }

    // ----- the end of a hand and of a match -----

    TEST_F(MahjongGameControlTest, WithNoPersonAResetPlaysTheHandAndNextHandGoesOnToTheEndOfTheMatch) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));

        uint64_t version = control->GetStateVersion();
        int hands = 0;
        for (; hands < kHandLimitPerMatch; ++hands) {
            const ControlReply stateReply = State();
            const JsonView state = stateReply.View();
            const String phase = Str(Required(state, "phase"));
            if (phase == "match_over") {
                break;
            }
            ASSERT_EQ(phase, "hand_over");
            // The hand is over: all four hands and breakdowns, next_hand is the only action, and a play action is illegal.
            const JsonView result = Required(state, "result");
            ASSERT_EQ(Required(result, "seats").Size(), 4u);
            for (const JsonView entry : Required(result, "seats").Items()) {
                EXPECT_TRUE(Required(entry, "concealed").IsArray());
                EXPECT_TRUE(Required(entry, "melds").IsArray());
                EXPECT_TRUE(Required(entry, "bonus").IsArray());
                EXPECT_TRUE(Required(Required(entry, "breakdown"), "lines").IsArray());
                EXPECT_TRUE(Required(entry, "breakdown").IsObject());
            }
            EXPECT_EQ(Required(result, "scores").Size(), 4u);
            EXPECT_EQ(Required(result, "deltas").Size(), 4u);
            EXPECT_EQ(Str(Required(Required(state, "turn"), "phase")), "finished");
            EXPECT_FALSE(BoolMember(Required(state, "turn"), "yourTurn"));
            const ControlReply actions = Actions();
            ASSERT_EQ(actions.View().Size(), 1u);
            EXPECT_EQ(String(ItemAt(actions.View(), 0).Raw()), NextHandText());
            EXPECT_EQ(CodeOf(PerformActionText(*control, ActionText(HandAction::MakePass()))), "illegal_action");

            const ControlReply outcomeReply = Perform(NextHandText());
            const JsonView outcome = outcomeReply.View();
            const JsonView settlement = Required(outcome, "settlement");
            EXPECT_EQ(RawOf(settlement, "kind"), RawOf(result, "kind"));
            EXPECT_EQ(RawOf(settlement, "winner"), RawOf(result, "winner"));
            EXPECT_EQ(RawOf(settlement, "scores"), RawOf(result, "scores"));
            EXPECT_EQ(RawOf(settlement, "deltas"), RawOf(result, "deltas"));
            EXPECT_GT(UIntMember(outcome, "version"), version) << "the version grows with every hand";
            version = UIntMember(outcome, "version");
            EXPECT_EQ(PointsOnTheTable(State().View()), kSeatCount * kExpectedStartingScore);
        }
        ASSERT_LT(hands, kHandLimitPerMatch);

        const ControlReply endReply = State();
        const JsonView end = endReply.View();
        EXPECT_EQ(Str(Required(end, "phase")), "match_over");
        EXPECT_EQ(IntMember(end, "handsPlayed"), kShortMatchHands);
        EXPECT_EQ(IntMember(end, "handsTotal"), kShortMatchHands);
        EXPECT_TRUE(Required(end, "result").IsObject());
        EXPECT_TRUE(IsEmptyList(Actions().View()));
        EXPECT_EQ(CodeOf(PerformActionText(*control, NextHandText())), "illegal_action");
        EXPECT_EQ(control->GetStateVersion(), version);
    }

    TEST_F(MahjongGameControlTest, APersonWhoSeeksTheWinPlaysAWholeMatch) {
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 21, \"seats\": \"PCCC\", \"hands\": 8}"));
        MahjongRng rng(4);
        uint64_t version = control->GetStateVersion();
        int steps = 0;
        for (; steps < kActionLimitPerMatch; ++steps) {
            const ControlReply stateReply = State();
            const JsonView state = stateReply.View();
            const String phase = Str(Required(state, "phase"));
            if (phase == "match_over") {
                break;
            }
            ControlReply outcome;
            if (phase == "hand_over") {
                outcome = Perform(NextHandText());
                EXPECT_EQ(PointsOnTheTable(State().View()), kSeatCount * kExpectedStartingScore);
            } else {
                ASSERT_TRUE(BoolMember(Required(state, "turn"), "yourTurn")) << "the computers stop only where the person decides";
                ASSERT_FALSE(IsEmptyList(Actions().View()));
                outcome = Perform(Choose(rng));
            }
            const uint64_t now = UIntMember(outcome.View(), "version");
            EXPECT_GT(now, version) << "the version grows with every change";
            EXPECT_EQ(now, control->GetStateVersion());
            version = now;
        }
        ASSERT_LT(steps, kActionLimitPerMatch);
        const ControlReply endReply = State();
        const JsonView end = endReply.View();
        EXPECT_EQ(Str(Required(end, "phase")), "match_over");
        EXPECT_EQ(PointsOnTheTable(end), kSeatCount * kExpectedStartingScore);
        EXPECT_EQ(IntMember(end, "handsPlayed"), kShortMatchHands);
    }

    // ----- fixed walls: the kongs, the win and the robbery -----

    TEST_F(MahjongGameControlTest, AConcealedKongIsListedAndLaysAMeld) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        FixedWallSpec spec = SpecOf("1p 1p 1p 1p 4s 5s 6s 7m 8m 9m Ew Ew Ew", "9p");
        spec.loose = "1m";
        ASSERT_NO_FATAL_FAILURE(Lay(MakeModel(spec, kSeat0)));

        const String kong = ActionText(HandAction::MakeConcealedKong(T("1p")));
        EXPECT_TRUE(IsListed(Actions().View(), kong));
        const size_t handSize = Required(State().View(), "hand").Size();

        const ControlReply outcome = Perform(kong);

        EXPECT_EQ(Str(Required(Required(outcome.View(), "applied"), "type")), "concealed_kong");
        const ControlReply afterReply = State();
        const JsonView after = afterReply.View();
        const JsonView mine = ItemAt(Required(after, "seats"), 0);
        EXPECT_EQ(IntMember(mine, "concealedKongs"), 1);
        ASSERT_EQ(Required(mine, "melds").Size(), 1u);
        const JsonView meld = ItemAt(Required(mine, "melds"), 0);
        EXPECT_EQ(Str(Required(meld, "kind")), "kong");
        EXPECT_TRUE(BoolMember(meld, "concealed"));
        EXPECT_EQ(Strings(Required(meld, "tiles")), (Vector<String>{"1p", "1p", "1p", "1p"}));
        EXPECT_EQ(Required(after, "hand").Size(), handSize - 4 + 1) << "four tiles laid, one loose tile drawn";
        EXPECT_EQ(Str(Required(Required(after, "turn"), "phase")), "discard");
        EXPECT_TRUE(BoolMember(Required(after, "turn"), "yourTurn"));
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
        const String declaring = ActionText(HandAction::MakeDiscard(T("9p"), true));
        ASSERT_TRUE(IsListed(Actions().View(), declaring));
        Perform(declaring);
        for (const char* tile : {"4m", "6m", "8p"}) {
            ASSERT_NO_FATAL_FAILURE(PassTheWindow());
            Perform(ActionText(HandAction::MakeDiscard(T(tile))));
        }
        ASSERT_NO_FATAL_FAILURE(PassTheWindow());

        const String win = ActionText(HandAction::MakeDeclareWin());
        ASSERT_TRUE(IsListed(Actions().View(), win));
        EXPECT_EQ(Str(Required(Perform(win).View(), "phase")), "hand_over");

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "hand_over");
        const JsonView result = Required(state, "result");
        EXPECT_EQ(Str(Required(result, "kind")), "win");
        EXPECT_EQ(IntMember(result, "winner"), east);
        EXPECT_EQ(Str(Required(result, "winningTile")), "Rd");
        EXPECT_EQ(Str(Required(result, "source")), "self_draw");
        EXPECT_EQ(IntMember(result, "from"), east);
        const JsonView winner = ItemAt(Required(result, "seats"), static_cast<size_t>(east));
        const JsonView breakdown = Required(winner, "breakdown");
        EXPECT_TRUE(BoolMember(breakdown, "won"));
        EXPECT_GT(IntMember(breakdown, "score"), 0);
        ASSERT_GT(Required(breakdown, "lines").Size(), 0u);
        EXPECT_EQ(Str(Required(ItemAt(Required(breakdown, "lines"), 0), "kind")), "Win");
        int sum = 0;
        for (const JsonView delta : Required(result, "deltas").Items()) {
            const Optional<int64_t> amount = delta.AsInt64();
            EXPECT_TRUE(amount.has_value());
            sum += static_cast<int>(amount.value_or(0));
        }
        EXPECT_EQ(sum, 0) << "the payments are zero-sum";
        EXPECT_GT(ItemAt(Required(result, "deltas"), static_cast<size_t>(east)).AsInt64().value_or(0), 0) << "the winner is paid";

        const ControlReply settled = Perform(NextHandText());
        EXPECT_EQ(IntMember(Required(settled.View(), "settlement"), "winner"), east);
        EXPECT_EQ(Str(Required(settled.View(), "phase")), "playing");
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), 1);
    }

    TEST_F(MahjongGameControlTest, AnUpgradedKongIsRobbedThroughTheApi) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        ASSERT_NO_FATAL_FAILURE(Lay(UpgradeModel({kSeat2})));
        ASSERT_EQ(game->GetSession().Actor(), kSeat1);

        const String upgrade = ActionText(HandAction::MakeUpgradeKong(T("5p")));
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(IntMember(state, "seat"), kSeat1);
        EXPECT_TRUE(IsListed(Actions().View(), upgrade));
        const JsonView seat1 = ItemAt(Required(state, "seats"), 1);
        ASSERT_EQ(Required(seat1, "melds").Size(), 1u);
        const JsonView pung = ItemAt(Required(seat1, "melds"), 0);
        EXPECT_EQ(Str(Required(pung, "kind")), "pung");
        EXPECT_FALSE(BoolMember(pung, "concealed"));
        EXPECT_TRUE(BoolMember(pung, "fromDiscard"));
        EXPECT_EQ(IntMember(pung, "from"), kSeat0);
        EXPECT_EQ(Str(Required(pung, "claimed")), "5p");

        Perform(upgrade);

        // Seat 2 has declared a hand that the 5p completes: the window is its, mahjong or pass only.
        const ControlReply windowReply = State();
        const JsonView window = windowReply.View();
        EXPECT_EQ(IntMember(window, "seat"), kSeat2);
        EXPECT_EQ(Str(Required(Required(window, "turn"), "phase")), "rob_kong");
        EXPECT_EQ(Str(Required(Required(window, "turn"), "pendingTile")), "5p");
        EXPECT_EQ(IntMember(Required(window, "turn"), "current"), kSeat1);
        EXPECT_TRUE(BoolMember(Required(window, "turn"), "yourTurn"));
        const ControlReply actions = Actions();
        ASSERT_EQ(actions.View().Size(), 2u);
        const String mahjong = ActionText(HandAction::MakeClaim(ClaimKind::Mahjong));
        EXPECT_TRUE(IsListed(actions.View(), mahjong));
        EXPECT_TRUE(IsListed(actions.View(), ActionText(HandAction::MakePass())));

        Perform(mahjong);

        const ControlReply overReply = State();
        const JsonView result = Required(overReply.View(), "result");
        EXPECT_EQ(Str(Required(result, "source")), "robbed_kong");
        EXPECT_EQ(IntMember(result, "winner"), kSeat2);
        EXPECT_EQ(IntMember(result, "from"), kSeat1);
        EXPECT_EQ(Str(Required(result, "winningTile")), "5p");
    }

    TEST_F(MahjongGameControlTest, AnUpgradedKongIsCompletedWhenNobodyRobsIt) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PPPP"));
        ASSERT_NO_FATAL_FAILURE(Lay(UpgradeModel({kSeat2})));

        Perform(ActionText(HandAction::MakeUpgradeKong(T("5p"))));
        Perform(ActionText(HandAction::MakePass()));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(IntMember(state, "seat"), kSeat1);
        EXPECT_EQ(Str(Required(Required(state, "turn"), "phase")), "discard");
        const JsonView meld = ItemAt(Required(ItemAt(Required(state, "seats"), 1), "melds"), 0);
        EXPECT_EQ(Str(Required(meld, "kind")), "kong");
        EXPECT_EQ(Strings(Required(meld, "tiles")), (Vector<String>{"5p", "5p", "5p", "5p"}));
    }

    // ----- set_state with a fixed deal -----

    namespace {

        constexpr uint32_t kSetStateSeed = 12;
        constexpr int kLastHandIndex = kFullMatchHands - 1;
        constexpr int kDealtHandsOfAFullMatch = kFullMatchHands;
        constexpr const char* kAllPeopleLetters = "PPPP";
        constexpr uint32_t kLogSeed = 41;
        constexpr int kHandsBeforeTheCut = 3;
        constexpr int kActionsIntoTheHand = 7;
        constexpr int kOlderFormatVersion = 5;

        /// A discard as `list_actions` writes it.
        String Discarding(const char* tile, bool declares) {
            return ActionText(HandAction::MakeDiscard(T(tile), declares));
        }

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

        /// The request of `options` (an object) with the `deal`.
        String DealRequest(const FixedDeal& deal, StringView options = "{}") {
            return JsonWith(options, "/deal", FixedDealText(deal));
        }

        class MahjongGameSetStateTest : public MahjongGameControlTest {
        protected:
            /// `set_state` that has to be accepted.
            void Set(StringView request) {
                const auto set = SetStateText(*control, request);
                ASSERT_TRUE(set.has_value()) << ErrorCodeOf(set.error()).c_str() << ": " << set.error().message.c_str() << " for " << String(request).c_str();
            }

            void PerformAll(std::initializer_list<String> actions) {
                for (const String& action : actions) {
                    const ControlReply listed = Actions();
                    ASSERT_TRUE(IsListed(listed.View(), action)) << action.c_str() << " is not listed in " << String(listed.Text()).c_str();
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
        EXPECT_EQ(Phase(), "playing");
        EXPECT_EQ(IntMember(State().View(), "seat"), kSeat0);

        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("5p", false)}));
        EXPECT_EQ(TurnPhase(), "claim");
        ASSERT_NO_FATAL_FAILURE(PerformAll({ActionText(HandAction::MakeClaim(ClaimKind::Pung)), Discarding("Gd", false), Discarding("9s", false), Discarding("Nw", true), Discarding("Gd", false)}));
        EXPECT_EQ(IntMember(State().View(), "seat"), kSeat1);
        ASSERT_NO_FATAL_FAILURE(PerformAll({ActionText(HandAction::MakeUpgradeKong(T("5p")))}));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(Required(state, "turn"), "phase")), "rob_kong");
        EXPECT_EQ(IntMember(state, "seat"), kSeat3);
        const String mahjong = ActionText(HandAction::MakeClaim(ClaimKind::Mahjong));
        EXPECT_TRUE(IsListed(Actions().View(), mahjong));

        Perform(mahjong);
        const ControlReply overReply = State();
        const JsonView over = overReply.View();
        EXPECT_EQ(Str(Required(over, "phase")), "hand_over");
        const JsonView result = Required(over, "result");
        EXPECT_EQ(Str(Required(result, "kind")), "win");
        EXPECT_EQ(IntMember(result, "winner"), kSeat3);
        EXPECT_EQ(Str(Required(result, "source")), "robbed_kong");
    }

    TEST_F(MahjongGameSetStateTest, ALimitHandIsScoredAtTheLimitOfTheCall) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), R"({"seats": "PPPP", "settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "hand_over");
        const JsonView breakdown = Required(ItemAt(Required(Required(state, "result"), "seats"), 0), "breakdown");
        EXPECT_EQ(Str(Required(breakdown, "limitHand")), "HonoursOnly");
        EXPECT_EQ(IntMember(breakdown, "score"), 300);
    }

    TEST_F(MahjongGameSetStateTest, TheLastHandOfAMatchEndsTheMatch) {
        const String handsPlayed = Format("{{\"seats\": \"{}\", \"handsPlayed\": {}}}", kAllPeopleLetters, kLastHandIndex);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), handsPlayed)));
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kLastHandIndex);
        EXPECT_EQ(Str(Required(State().View(), "roundWind")), "North");
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));
        EXPECT_EQ(Phase(), "hand_over");

        const ControlReply settled = Perform(NextHandText());
        EXPECT_EQ(Str(Required(settled.View(), "phase")), "match_over");
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kDealtHandsOfAFullMatch);
        EXPECT_TRUE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateTest, ThePositionIsWhatTheStateSays) {
        const FixedStart position = MakeSamplePosition(2, 5);
        const String request =
            JsonWith(DealRequest(position.deal, R"({"seats": "PCCC", "levels": [1, 2, 3, 4], "scores": [250, 120, -40, 900], "handsPlayed": 5})"), "/settings", R"({"flowers": false})");
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const uint64_t version = control->GetStateVersion();
        const uint64_t starts = game->GetLocalSession().StartCount();

        ASSERT_NO_FATAL_FAILURE(Set(request));

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "playing");
        EXPECT_EQ(IntMember(state, "handsPlayed"), 5);
        EXPECT_EQ(Str(Required(state, "roundWind")), "South");
        EXPECT_EQ(IntMember(state, "east"), 2);
        EXPECT_EQ(IntMember(state, "seat"), kSeat0);
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{1, 2, 3, 4}));
        const Vector<int> scores = {250, 120, -40, 900};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(IntMember(ItemAt(Required(state, "seats"), static_cast<size_t>(seat)), "score"), scores[seat]);
        }
        EXPECT_GT(control->GetStateVersion(), version);
        EXPECT_GT(game->GetLocalSession().StartCount(), starts);
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "kept for the next match, as after a reset";
        EXPECT_EQ(LevelNumber(game->GetLevels()[3]), 4);
    }

    TEST_F(MahjongGameSetStateTest, TheComputersRunToThePerson) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition(2).deal, R"({"seats": "PCCC"})")));
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(IntMember(state, "east"), 2);
        EXPECT_EQ(IntMember(state, "seat"), kSeat0);
        EXPECT_TRUE(BoolMember(Required(state, "turn"), "yourTurn"));
        EXPECT_GT(Required(state, "discards").Size(), 0u) << "seats 2 and 3 have played";
        EXPECT_FALSE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateTest, TheFirstSetStateStartsTheMatchAndClosesTheSetup) {
        EXPECT_EQ(CodeOf(StateText(*control)), "no_active_model");
        game->OpenSetup();
        game->OpenRules();
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(MakeSamplePosition().deal, R"({"seats": "PCCC"})")));
        EXPECT_EQ(Phase(), "playing");
        EXPECT_FALSE(game->IsSetupOpen());
        EXPECT_FALSE(game->IsRulesOpen());
        const ControlReply actions = Actions();
        ASSERT_FALSE(IsEmptyList(actions.View()));
        Perform(ItemAt(actions.View(), 0).Raw());
    }

    TEST_F(MahjongGameSetStateTest, AnAcceptedSetStateClosesTheReviewOfTheHandBefore) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        TableSession& session = game->GetLocalSession();
        for (int step = 0; step < kActionLimitPerMatch && session.GetPhase() != SessionPhase::HandOver; ++step) {
            session.RunComputers();
            if (session.GetPhase() == SessionPhase::Playing) {
                const Vector<HandAction> legal = game->GetLocalMatch().Hand().LegalActions(session.Actor());
                ASSERT_FALSE(legal.empty());
                ASSERT_TRUE(session.PerformPerson(legal.front()).has_value());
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
        const String before = String(State().Text());
        const uint64_t starts = game->GetLocalSession().StartCount();
        const SeatSetup seats = game->GetSeats();
        const SeatLevels levels = game->GetLevels();
        const int handsPerMatch = game->GetSettings().handsPerMatch;

        const String eastNotASeat =
            JsonWith(DealRequest(MakeSamplePosition().deal, R"({"seats": "CCCC", "levels": [9, 9, 9, 9], "settings": {"handsPerMatch": 16, "limit": 100}})"), "/deal/east", "4");
        const String fifthCopy = JsonWith(DealRequest(MakeSamplePosition().deal, R"({"seats": "CCPC"})"), "/deal/live", "\"1p 1p 1p\"");
        const Vector<String> requests = {
            "[]",
            "{}",
            eastNotASeat,
            fifthCopy,
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": -1})"),
            DealRequest(MakeSamplePosition().deal, R"({"handsPlayed": 8, "settings": {"handsPerMatch": 8}})"),
            DealRequest(MakeSamplePosition().deal, R"({"scores": [1, 2, 3]})"),
            DealRequest(MakeSamplePosition().deal, R"({"level": 3, "levels": [1, 2, 3, 4]})"),
            DealRequest(MakeSamplePosition().deal, R"({"settings": {"handsPerMatch": 10}})"),
            R"({"deal": {"hands": [[], [], [], []]}})",
            R"({"log": "", "deal": {}})",
        };
        for (const String& request : requests) {
            const auto set = SetStateText(*control, request);
            ASSERT_FALSE(set.has_value()) << request.c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params") << request.c_str();
            EXPECT_EQ(String(State().Text()), before) << request.c_str();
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
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, given)));
        nextHand(*game);
        const Vector<Tile> expected = HandOf(*game, kSeat0);

        // the seed the first call named is the next call's default
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, R"({"seats": "CCCC"})")));
        nextHand(*game);
        EXPECT_EQ(HandOf(*game, kSeat0), expected);

        // a `reset` names it too
        IntrusivePtr<MahjongGame> other = New<MahjongGame>();
        const String reset = Format("{{\"seed\": {}, \"seats\": \"CCCC\"}}", kSetStateSeed);
        ASSERT_TRUE(ResetText(*other->AsControllable(), reset).has_value());
        ASSERT_TRUE(SetStateText(*other->AsControllable(), DealRequest(deal)).has_value());
        nextHand(*other);
        EXPECT_EQ(HandOf(*other, kSeat0), expected);

        const String another = Format("{{\"seats\": \"CCCC\", \"seed\": {}}}", kSetStateSeed + 1);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, another)));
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
                const String line = EventText(events[index]);
                text += events[index].kind == MatchLogKind::Start ? JsonWith(line, "/version", Format("{}", version)) : line;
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

        /// The request of `options` (an object) with the `log`.
        String LogRequest(const String& text, StringView options = "{}") {
            return JsonWith(options, "/log", WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); }));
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
            const ControlReply stateReply = State();
            const JsonView state = stateReply.View();
            const Seat seat = static_cast<Seat>(IntMember(state, "seat"));
            const String theme = Str(Required(state, "theme"));

            StateJsonContext context{original};
            context.phase = game->GetLocalSession().GetPhase();
            context.viewSeat = seat;
            context.kinds = &game->GetLocalSession().Seats();
            context.levels = &game->GetLocalSession().Levels();
            context.theme = StringView(theme.c_str(), theme.size());  // the control state names the theme, the table's state has none of its own
            const String expected = WriteToText([&](JsonWriter& writer) { WriteTableState(writer, context, MakeTableView(original.Hand(), seat)); });
            EXPECT_EQ(Stable(stateReply), WithoutVersion(expected)) << "at " << cut;

            const HandState now = game->GetLocalMatch().Hand().Capture();
            const HandState then = original.Hand().Capture();
            EXPECT_EQ(now.live, then.live);
            EXPECT_EQ(now.loose, then.loose);
            EXPECT_EQ(game->GetLocalMatch().Scores(), original.Scores());
            if (game->GetLocalSession().GetPhase() == SessionPhase::Playing) {
                const String legal = WriteToText([&](JsonWriter& writer) {
                    writer.BeginArray();
                    for (const HandAction& action : original.Hand().LegalActions(seat)) {
                        WriteAction(writer, action);
                    }
                    writer.EndArray();
                });
                EXPECT_EQ(String(Actions().Text()), legal) << "at " << cut;
            }
        }

        /// The people play the way that wins a hand (`Mode::SeekWin`), so that the match ends, until it is over.
        void PlayOut() {
            MahjongRng rng(kLogSeed);
            for (int step = 0; step < kActionLimitPerMatch && Phase() != "match_over"; ++step) {
                const ControlReply actions = Actions();
                ASSERT_FALSE(IsEmptyList(actions.View()));
                const JsonView first = ItemAt(actions.View(), 0);
                Perform(Str(Required(first, "type")) == "next_hand" ? String(first.Raw()) : Choose(rng));
            }
            EXPECT_EQ(Phase(), "match_over");
        }

        Vector<MatchLogEvent> events;
    };

    TEST_F(MahjongGameSetStateLogTest, ACutAtTheStartOfAHandLeavesTheTableAsDealt) {
        const size_t cut = AfterHand(kHandsBeforeTheCut);
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
        EXPECT_EQ(Phase(), "playing");
        EXPECT_EQ(IntMember(State().View(), "handsPlayed"), kHandsBeforeTheCut - 1);
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, ACutInTheMiddleOfAHandAndInAClaimWindowLeavesTheTableAsItWas) {
        const size_t middle = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        ASSERT_LE(middle, events.size());
        ASSERT_EQ(events[middle - 1].kind, MatchLogKind::Action);
        const size_t window = InAClaimWindow(middle);
        for (const size_t cut : {middle, window}) {
            const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
            ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
            EXPECT_EQ(Phase(), "playing");
            ExpectTheTableAsItWasAt(cut);
        }
        EXPECT_EQ(TurnPhase(), "claim");
    }

    TEST_F(MahjongGameSetStateLogTest, TheWholeLogPlaysTheMatchToItsEnd) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), R"({"seats": "PCCC"})")));
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(state, "phase")), "match_over");
        EXPECT_EQ(IntMember(state, "handsPlayed"), kShortMatchHands);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(IntMember(ItemAt(Required(state, "seats"), static_cast<size_t>(seat)), "score"), events.back().scores[seat]);
        }
        EXPECT_TRUE(IsEmptyList(Actions().View()));
    }

    TEST_F(MahjongGameSetStateLogTest, ALogOfAnOlderFormatWorks) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size(), kOlderFormatVersion), options)));
        ExpectTheTableAsItWasAt(cut);
    }

    TEST_F(MahjongGameSetStateLogTest, TheSeatsAndLevelsOfTheCallAreKeptForTheNextMatch) {
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, AfterHand(2)), R"({"seats": "PPCC", "levels": [2, 3, 4, 5]})")));
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PPCC"));
        EXPECT_EQ(LevelNumber(game->GetLevels()[2]), 4);
        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(LevelsOf(state), (Array<int, kSeatCount>{2, 3, 4, 5}));
        EXPECT_EQ(Str(Required(ItemAt(Required(state, "seats"), 1), "kind")), "person");
        EXPECT_EQ(Str(Required(ItemAt(Required(state, "seats"), 2), "kind")), "computer");
    }

    TEST_F(MahjongGameSetStateLogTest, UntilAndTheLogAreChecked) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 3, "seats": "PCCC"})"));
        const String before = String(State().Text());
        const String text = TextOf(events, events.size());
        const String garbled = Format("{}not json\n", text);

        Vector<MatchLogEvent> altered = events;
        size_t actionAt = 0;
        while (actionAt < altered.size() && altered[actionAt].kind != MatchLogKind::Action) {
            ++actionAt;
        }
        ASSERT_LT(actionAt, altered.size());
        altered[actionAt].seat = (altered[actionAt].seat + 1) % kSeatCount;  // not that seat's turn
        const String alteredText = TextOf(altered, altered.size());

        const Vector<String> requests = {
            LogRequest(text, R"({"until": 0})"),
            LogRequest(text, Format("{{\"until\": {}}}", events.size() + 1)),
            LogRequest(text, R"({"until": "3"})"),
            LogRequest(String(), "{}"),
            LogRequest(garbled, "{}"),
            LogRequest(alteredText, R"({"seats": "CCCC"})"),
            LogRequest(text, R"({"seed": 3})"),
            LogRequest(text, R"({"scores": [1, 2, 3, 4]})"),
        };
        for (const String& request : requests) {
            const auto set = SetStateText(*control, request);
            ASSERT_FALSE(set.has_value()) << request.c_str();
            EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params");
            EXPECT_EQ(String(State().Text()), before) << request.c_str();
        }
        const auto refused = SetStateText(*control, LogRequest(alteredText, "{}"));
        ASSERT_FALSE(refused.has_value());
        EXPECT_NE(String(refused.error().message.c_str()).find(Format("event {}", actionAt).c_str()), String::npos) << refused.error().message.c_str();
        EXPECT_EQ(game->GetSeats(), *ReadSeats("PCCC")) << "a refused log keeps the seats";
    }

    TEST_F(MahjongGameSetStateLogTest, TheLogTheGameWritesIsThePrefixAndWhatIsPlayedNext) {
        const size_t cut = AfterHand(kHandsBeforeTheCut) + kActionsIntoTheHand;
        const String options = Format("{{\"seats\": \"{}\", \"until\": {}}}", kAllPeopleLetters, cut);
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest(TextOf(events, events.size()), options)));
        const Path file = game->GetMatchLog().FilePath();
        ASSERT_FALSE(file.Empty());
        ASSERT_NO_FATAL_FAILURE(PlayOut());

        const String written = BECore::Tests::ReadFile(file);
        const auto read = ParseMatchLog(StringView(written.c_str(), written.size()));
        ASSERT_TRUE(read.has_value()) << read.error().c_str();
        ASSERT_GT(read->size(), cut);
        EXPECT_EQ(SeatsToLetters(read->front().seats), kAllPeopleLetters);
        EXPECT_EQ(read->front().seed, events.front().seed);
        for (size_t at = 1; at < cut; ++at) {
            EXPECT_EQ((*read)[at], events[at]) << "event " << at;
        }
        EXPECT_EQ(read->back().kind, MatchLogKind::End);
        Match replayed;
        EXPECT_TRUE(ReplayMatchLog(*read, replayed).has_value());
        EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
    }

    // ----- the bytes of the answers -----

    TEST_F(MahjongGameControlTest, EveryAnswerOfAWholeMatchIsCanonicalAndASpectatorKeepsItsNulls) {
        const auto expectCanonical = [](const ControlReply& reply) { ExpectCanonical(reply.Text()); };

        // A person and three computers, played to the end of the match.
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 21, \"seats\": \"PCCC\", \"hands\": 8}"));
        MahjongRng rng(4);
        int steps = 0;
        for (; steps < kActionLimitPerMatch; ++steps) {
            const ControlReply state = State();
            expectCanonical(state);
            const ControlReply actions = Actions();
            expectCanonical(actions);
            const String phase = Str(Required(state.View(), "phase"));
            if (phase == "match_over") {
                break;
            }
            expectCanonical(Perform(phase == "hand_over" ? NextHandText() : Choose(rng)));
        }
        ASSERT_LT(steps, kActionLimitPerMatch);

        // No person: the state is a spectator's, with its members written as `null` and an empty list, not left out.
        ASSERT_NO_FATAL_FAILURE(Reset("{\"seed\": 3, \"seats\": \"CCCC\", \"hands\": 8}"));
        int hands = 0;
        for (; hands < kHandLimitPerMatch; ++hands) {
            const ControlReply state = State();
            expectCanonical(state);
            EXPECT_EQ(RawOf(state.View(), "seat"), "null");
            EXPECT_EQ(RawOf(state.View(), "seatWind"), "null");
            EXPECT_EQ(RawOf(state.View(), "hand"), "[]");
            EXPECT_NE(state.Text().find("\"seat\":null,\"seatWind\":null,"), StringView::npos);
            const ControlReply actions = Actions();
            expectCanonical(actions);
            if (Str(Required(state.View(), "phase")) == "match_over") {
                break;
            }
            expectCanonical(Perform(NextHandText()));
        }
        ASSERT_LT(hands, kHandLimitPerMatch);
    }

    TEST_F(MahjongGameControlTest, AnErrorAnswersBeforeAnythingIsWritten) {
        const ParsedDoc pass(ActionText(HandAction::MakePass()));
        String written;
        JsonWriter writer(written);
        EXPECT_EQ(CodeOf(control->WriteState(writer)), "no_active_model");
        EXPECT_EQ(CodeOf(control->WriteActions(writer)), "no_active_model");
        EXPECT_EQ(CodeOf(control->PerformAction(pass, writer)), "no_active_model");
        EXPECT_TRUE(written.empty()) << written.c_str();
        EXPECT_EQ(control->GetStateVersion(), 0u);

        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0());
        const String state = String(State().Text());
        const uint64_t version = control->GetStateVersion();
        EXPECT_EQ(CodeOf(control->PerformAction(pass, writer)), "illegal_action");
        EXPECT_TRUE(written.empty()) << written.c_str();
        EXPECT_EQ(control->GetStateVersion(), version);
        EXPECT_EQ(String(State().Text()), state);
    }

    namespace {

        /// @p text, a document written with `"version":0`, with the version the game reports.
        String WithVersion(StringView text, uint64_t version) {
            return JsonWith(text, "/version", Format("{}", version));
        }

        // The texts below are the documented format of the position `RobbingDeal()` with 40 tiles left of the wall after the deal (the
        // dealer's first draw is 1s), made by Python from the object the format gives, never by this writer:
        //   python3 -c 'import json,sys; print(json.dumps(json.loads(sys.stdin.read()), sort_keys=True, separators=(",", ":"), ensure_ascii=False))'
        // A member that is `null` stays `null`. The first state is the dealer's, the other the view of seat 1, who may claim the discard.
        constexpr const char* kDealerState =
            R"json({"discards":[],"east":0,"hand":["5p","7p","8p","9p","1s","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"],"handsPlayed":0,"handsTotal":16,"level":5,"levels":[5,5,5,5],"phase":"playing","roundWind":"East","seat":0,"seatWind":"East","seats":[{"bonus":[],"calling":false,"concealedCount":14,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"East"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"South"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"West"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"North"}],"theme":"classic","turn":{"current":0,"pendingTile":null,"phase":"discard","yourTurn":true},"version":0,"wall":39})json";
        constexpr const char* kDealerActions =
            R"json([{"declareCalling":false,"tile":"5p","type":"discard"},{"declareCalling":false,"tile":"7p","type":"discard"},{"declareCalling":false,"tile":"8p","type":"discard"},{"declareCalling":false,"tile":"9p","type":"discard"},{"declareCalling":false,"tile":"1s","type":"discard"},{"declareCalling":false,"tile":"4s","type":"discard"},{"declareCalling":false,"tile":"5s","type":"discard"},{"declareCalling":false,"tile":"6s","type":"discard"},{"declareCalling":false,"tile":"7s","type":"discard"},{"declareCalling":false,"tile":"8s","type":"discard"},{"declareCalling":false,"tile":"9s","type":"discard"},{"declareCalling":false,"tile":"Ww","type":"discard"},{"declareCalling":false,"tile":"Nw","type":"discard"}])json";
        constexpr const char* kDiscardOutcome = R"json({"applied":{"declareCalling":false,"tile":"5p","type":"discard"},"phase":"playing","version":0})json";
        constexpr const char* kClaimantState =
            R"json({"discards":[{"seat":0,"tile":"5p"}],"east":0,"hand":["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"],"handsPlayed":0,"handsTotal":16,"level":5,"levels":[5,5,5,5],"phase":"playing","roundWind":"East","seat":1,"seatWind":"South","seats":[{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":1,"kind":"person","melds":[],"score":2000,"wind":"East"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"South"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"West"},{"bonus":[],"calling":false,"concealedCount":13,"concealedKongs":0,"discardCount":0,"kind":"person","melds":[],"score":2000,"wind":"North"}],"theme":"classic","turn":{"current":0,"pendingTile":"5p","phase":"claim","yourTurn":true},"version":0,"wall":39})json";
        constexpr const char* kClaimantActions = R"json([{"claim":"pung","type":"claim"},{"type":"pass"}])json";

    }  // namespace

    TEST_F(MahjongGameSetStateTest, TheTextsOfAFixedPositionAreTheBytesOfTheDocumentedFormat) {
        FixedDeal deal = RobbingDeal();
        deal.liveAfterDeal = 40;
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(deal, R"({"seats": "PPPP", "seed": 3})")));

        EXPECT_EQ(String(State().Text()), WithVersion(kDealerState, control->GetStateVersion()));
        EXPECT_EQ(String(Actions().Text()), kDealerActions);

        const ControlReply outcome = Perform(Discarding("5p", false));
        EXPECT_EQ(String(outcome.Text()), WithVersion(kDiscardOutcome, control->GetStateVersion()));
        EXPECT_EQ(String(State().Text()), WithVersion(kClaimantState, control->GetStateVersion()));
        EXPECT_EQ(String(Actions().Text()), kClaimantActions);
    }

    TEST_F(MahjongGameSetStateTest, TheOutcomeOfNextHandCarriesTheSettlementOfTheHand) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(LimitHandDeal(), R"({"seats": "PPPP", "settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(PerformAll({Discarding("Gd", true), Discarding("Wd", false), Discarding("1p", false), Discarding("9s", false), ActionText(HandAction::MakeDeclareWin())}));
        const ControlReply over = State();
        const JsonView result = Required(over.View(), "result");

        const ControlReply outcome = Perform(NextHandText());

        // The points are the rules' (the other tests hold them); what is held here is the shape of the answer: the keys, their order and the dealer's win.
        const String expected = Format("{{\"applied\":{{\"type\":\"next_hand\"}},\"phase\":\"playing\",\"settlement\":{{\"deltas\":{},\"kind\":\"win\",\"scores\":{},\"winner\":0}},\"version\":{}}}",
                                       RawOf(result, "deltas"), RawOf(result, "scores"), control->GetStateVersion());
        EXPECT_EQ(String(outcome.Text()), expected);
    }

}  // namespace BECore::Mahjong::Tests
