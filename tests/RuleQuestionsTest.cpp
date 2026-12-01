#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreHand.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/OwnDrawsTestSupport.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The conditions of a win and of claims are formulas of the score table: what the shipped presets answer, and what the model, the
/// own-draws value and the sampled worlds make of a preset that answers otherwise.
namespace BECore::Mahjong::Tests {

    namespace {

        // 14 tiles of East: with the green dragon gone it waits on the red dragon and on 5p.
        constexpr const char* kTwoPairWait = "1s 2s 3s 4s 5s 6s 7m 8m 9m Rd Rd 5p 5p Gd";

        constexpr const char* kSelfDrawOnly = R"x(<win may="call.source == SelfDraw" />)x";
        constexpr const char* kDiscardOnly = R"x(<win may="call.source == Discard" />)x";
        constexpr const char* kChowFromAnySeat = R"(<claim chow="true" />)";
        constexpr const char* kRobNothing = R"(<claim robKong="false" />)";
        constexpr const char* kRobFromPrevious = R"(<claim robKong="claim.fromPrevious" />)";

        /// Anyone may win, and a win has to come to `doubles` doubles.
        RuleSet MinimumDoubles(int doubles) {
            return ClassicWithTable(Format(R"(<win may="true" minimumAsked="true" minimumMet="scored.doubles &gt;= {}" />)", doubles));
        }

        HandModel BeginUnder(const FixedWallSpec& spec, const RuleSet& rules) {
            MahjongSettings settings;
            settings.rules = rules;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// The state of `model` restored under `rules`, or why it is refused.
        std::expected<HandModel, String> RestoredUnder(const HandModel& model, const RuleSet& rules) {
            HandState state = model.Capture();
            state.settings.rules = rules;
            return HandModel::Restore(eastl::move(state));
        }

        /// `model` as it stands, played on under `rules`.
        HandModel Under(const HandModel& model, const RuleSet& rules) {
            std::expected<HandModel, String> restored = RestoredUnder(model, rules);
            if (!restored) {
                ADD_FAILURE() << restored.error().c_str();
                return {};
            }
            return *eastl::move(restored);
        }

        void ExpectRestoresTheSame(const HandModel& model) {
            const std::expected<HandModel, String> restored = HandModel::Restore(model.Capture());
            ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
            EXPECT_EQ(Snapshot(*restored), Snapshot(model));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(restored->LegalActions(seat), model.LegalActions(seat)) << "seat " << seat;
            }
        }

        // East waits on the red dragon and draws it first: a pung of its own and the round's wind, two doubles.
        FixedWallSpec FirstDrawWinSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
            spec.live = "Rd";
            return spec;
        }

        /// Every answer of `rules` is the one its values give.
        void ExpectTheAnswersOfTheValues(const RuleSet& rules) {
            for (const bool declared : {false, true}) {
                for (const WinSource source : EnumUtils<WinSource>::Values()) {
                    EXPECT_EQ(MaySeatWin(rules, declared, source), declared || !rules.play.callingRequired);
                }
            }
            EXPECT_EQ(AsksMinimum(rules), rules.play.minimumScore > 0);
            for (const int score : {0, 50, 60, 70, 500}) {
                ScoreBreakdown win;
                win.score = score;
                EXPECT_EQ(ReachesMinimum(rules, win), score >= rules.play.minimumScore) << score;
            }
            for (const bool fromPrevious : {false, true}) {
                EXPECT_EQ(MayChow(rules, fromPrevious), fromPrevious && rules.play.chowAllowed);
                EXPECT_EQ(MayRobKong(rules, fromPrevious), rules.play.robbingKongAllowed);
            }
            EXPECT_EQ(HasChows(rules), rules.play.chowAllowed);
            EXPECT_EQ(HasKongRobbing(rules), rules.play.robbingKongAllowed);
        }

    }  // namespace

    TEST(RuleQuestionsTest, EveryShippedPresetAnswersWhatItsValuesSay) {
        for (const RulePreset& preset : ShippedRulePresets()) {
            SCOPED_TRACE(String(preset.name.ToStringView()).c_str());
            ExpectTheAnswersOfTheValues(preset.rules);
        }
    }

    TEST(RuleQuestionsTest, TheClassicFormulasFollowEveryValueTheyRead) {
        for (int combination = 0; combination < 16; ++combination) {
            SCOPED_TRACE(combination);
            RuleSet rules;
            rules.play.callingRequired = (combination & 1) == 0;
            rules.play.chowAllowed = (combination & 2) == 0;
            rules.play.robbingKongAllowed = (combination & 4) == 0;
            rules.play.minimumScore = (combination & 8) == 0 ? 0 : 60;
            ExpectTheAnswersOfTheValues(rules);
        }
    }

    TEST(RuleQuestionsTest, WhereOnlyASelfDrawWinsNoSeatWinsOnAnothersTile) {
        const RuleSet rules = ClassicWithTable(kSelfDrawOnly);
        HandModel drawn = BeginUnder(FirstDrawWinSpec(), rules);
        EXPECT_TRUE(Has(drawn.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        ASSERT_TRUE(drawn.DeclareWin(kSeat0).has_value());

        // Seat 2 may pung the discard it would win on under the classic without a declaration.
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat2] = "1s 2s 3s 4m 5m 6m 7s 8s 9s 5p 5p Ew Ew";
        spec.live = "5p 9m";
        HandModel discarded = BeginUnder(spec, rules);
        ASSERT_TRUE(discarded.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(discarded.AwaitsClaim(kSeat2));
        EXPECT_FALSE(Has(discarded.LegalActions(kSeat2), HandAction::MakeClaim(ClaimKind::Mahjong)));
        EXPECT_EQ(Error(discarded.Claim(kSeat2, ClaimKind::Mahjong)), HandError::NotCalling);

        HandModel upgrading = Under(UpgradeModel({kSeat2}), rules);
        ASSERT_TRUE(upgrading.UpgradeKong(kSeat1, T("5p")).has_value());
        EXPECT_EQ(upgrading.GetPhase(), Phase::Discard) << "nobody can rob what it cannot win with";
    }

    TEST(RuleQuestionsTest, AMinimumMayBeCountedInDoubles) {
        HandModel classic = BeginUnder(FirstDrawWinSpec(), MinimumDoubles(0));
        const int doubles = ScoreSeat(MakeWinInput(classic, HandResult{.kind = ResultKind::Win, .winner = kSeat0, .winningTile = T("Rd"), .from = kSeat0})).doubles;
        ASSERT_GT(doubles, 0);

        HandModel enough = BeginUnder(FirstDrawWinSpec(), MinimumDoubles(doubles));
        EXPECT_TRUE(Has(enough.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        EXPECT_TRUE(enough.DeclareWin(kSeat0).has_value());

        HandModel oneShort = BeginUnder(FirstDrawWinSpec(), MinimumDoubles(doubles + 1));
        EXPECT_FALSE(Has(oneShort.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        EXPECT_EQ(Error(oneShort.DeclareWin(kSeat0)), HandError::CannotWin);
    }

    TEST(RuleQuestionsTest, ALimitHandHasNoPointsAndNoDoublesForAMinimum) {
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat0] = "1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd";
        spec.live = "Gd";

        HandModel classic = BeginUnder(spec, ClassicWithTable(R"(<win may="true" />)"));
        EXPECT_TRUE(Has(classic.LegalActions(kSeat0), HandAction::MakeDeclareWin()));

        HandModel counted = BeginUnder(spec, MinimumDoubles(1));
        EXPECT_FALSE(Has(counted.LegalActions(kSeat0), HandAction::MakeDeclareWin()));
        EXPECT_EQ(Error(counted.DeclareWin(kSeat0)), HandError::CannotWin);
    }

    TEST(RuleQuestionsTest, AChowMayBeTakenFromAnySeatAndTheClaimPrioritySettlesTwo) {
        const RuleSet rules = ClassicWithTable(kChowFromAnySeat);
        HandModel window = BeginUnder(ChowSpec(), rules);
        ASSERT_TRUE(window.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(window.AwaitsClaim(kSeat1) && window.AwaitsClaim(kSeat2));
        ExpectAcceptedExactlyWhenListed(window);

        // The farther seat from the discarder wins a tie.
        HandModel both = window;
        ASSERT_TRUE(both.Claim(kSeat1, ClaimKind::Chow, T("4p")).has_value());
        ASSERT_TRUE(both.AwaitsClaim(kSeat2));
        ExpectRestoresTheSame(both);
        ASSERT_TRUE(both.Claim(kSeat2, ClaimKind::Chow, T("4p")).has_value());
        ASSERT_EQ(both.CurrentSeat(), kSeat2);
        ASSERT_EQ(both.GetHand(kSeat2).melds.size(), 1u);
        EXPECT_EQ(both.GetHand(kSeat2).melds[0].from, kSeat0);
        EXPECT_TRUE(both.GetHand(kSeat1).melds.empty());
        ExpectRestoresTheSame(both);

        HandModel passed = window;
        ASSERT_TRUE(passed.Claim(kSeat1, ClaimKind::Chow, T("4p")).has_value());
        ASSERT_TRUE(passed.Pass(kSeat2).has_value());
        EXPECT_EQ(passed.CurrentSeat(), kSeat1);
        EXPECT_EQ(passed.GetHand(kSeat1).melds.size(), 1u);

        HandModel others = BeginUnder(ChowSpec(), ClassicWithTable(R"(<claim chow="!claim.fromPrevious" />)"));
        ASSERT_TRUE(others.Discard(kSeat0, T("5p")).has_value());
        EXPECT_FALSE(others.AwaitsClaim(kSeat1));
        EXPECT_TRUE(others.AwaitsClaim(kSeat2));
    }

    TEST(RuleQuestionsTest, WhoMayRobAKongIsAskedOfEachClaimant) {
        const HandModel declared = UpgradeModel({kSeat2, kSeat3});
        for (const auto& [elements, second, third] : {eastl::make_tuple(kRobFromPrevious, true, false), eastl::make_tuple(R"(<claim robKong="!claim.fromPrevious" />)", false, true)}) {
            SCOPED_TRACE(elements);
            HandModel model = Under(declared, ClassicWithTable(elements));
            ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
            ASSERT_EQ(model.GetPhase(), Phase::RobKong);
            EXPECT_EQ(model.AwaitsClaim(kSeat2), second);
            EXPECT_EQ(model.AwaitsClaim(kSeat3), third);
            ExpectRestoresTheSame(model);
        }

        HandModel none = Under(declared, ClassicWithTable(kRobNothing));
        ASSERT_TRUE(none.UpgradeKong(kSeat1, T("5p")).has_value());
        EXPECT_EQ(none.GetPhase(), Phase::Discard);
        ASSERT_EQ(none.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(none.GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
    }

    TEST(RuleQuestionsTest, RestoreRefusesAChowOrARobbingWindowOnlyWhenNoSeatMayHaveIt) {
        HandModel chowed = BeginUnder(ChowSpec(), RuleSet{});
        ASSERT_TRUE(chowed.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(chowed.Claim(kSeat1, ClaimKind::Chow, T("4p")).has_value());
        const auto noChow = RestoredUnder(chowed, ClassicWithTable(R"(<claim chow="false" />)"));
        ASSERT_FALSE(noChow.has_value());
        EXPECT_NE(noChow.error().find("has a chow, which the rules do not allow"), String::npos) << noChow.error().c_str();
        EXPECT_TRUE(RestoredUnder(chowed, ClassicWithTable(R"(<claim chow="!claim.fromPrevious" />)")).has_value());

        HandModel robbing = UpgradeModel({kSeat2});
        ASSERT_TRUE(robbing.UpgradeKong(kSeat1, T("5p")).has_value());
        const auto noRobbing = RestoredUnder(robbing, ClassicWithTable(kRobNothing));
        ASSERT_FALSE(noRobbing.has_value());
        EXPECT_NE(noRobbing.error().find("open to robbing, which the rules do not allow"), String::npos) << noRobbing.error().c_str();
        EXPECT_TRUE(RestoredUnder(robbing, ClassicWithTable(kRobFromPrevious)).has_value());
    }

    TEST(RuleQuestionsTest, TheOwnDrawsValueCountsOnlyTheWinsTheRulesAllow) {
        TableView view = MakeView(kTwoPairWait);
        const auto winChance = [&view](const RuleSet& rules, bool discardWins) {
            view.rules = rules;
            const Vector<DiscardValue> values = ValueWaits(view, OwnDrawsModel{.discardWins = discardWins});
            const DiscardValue* value = Find(values, "Gd");
            EXPECT_NE(value, nullptr);
            return value != nullptr ? value->winChance : -1;
        };
        const RuleSet selfDraw = ClassicWithTable(kSelfDrawOnly);
        const RuleSet discard = ClassicWithTable(kDiscardOnly);

        EXPECT_EQ(winChance(selfDraw, false), winChance(RuleSet{}, false));
        EXPECT_EQ(winChance(selfDraw, true), winChance(selfDraw, false));
        EXPECT_EQ(winChance(discard, false), 0);
        EXPECT_GT(winChance(discard, true), 0);
        EXPECT_EQ(winChance(MinimumDoubles(0), false), winChance(RuleSet{}, false));
        EXPECT_EQ(winChance(MinimumDoubles(kMaxRuleDoubles), true), 0);
    }

    TEST(RuleQuestionsTest, ASampledWorldListsWhatTheModelListsUnderAPresetsConditions) {
        constexpr uint32_t kSeeds = 8;
        const RuleSet presets[] = {
            ClassicWithTable(kSelfDrawOnly),
            MinimumDoubles(2),
            ClassicWithTable(kChowFromAnySeat),
            ClassicWithTable(kRobFromPrevious),
            ClassicWithTable(R"x(<win may="call.source != Discard" /><claim chow="!claim.fromPrevious" robKong="false" />)x"),
        };
        for (size_t preset = 0; preset < std::size(presets); ++preset) {
            for (uint32_t seed = 0; seed < kSeeds; ++seed) {
                SCOPED_TRACE(::testing::Message() << "preset " << preset << " seed " << seed);
                MahjongRng rng(seed);
                MahjongRng worldRng(seed + 1);
                MahjongSettings settings;
                settings.rules = presets[preset];
                HandModel model;
                ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
                for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit);
                    const Seat actor = NextActor(model, rng);
                    ASSERT_NE(actor, kNoSeat);
                    const TableView view = MakeTableView(model, actor);
                    const Optional<HandModel> world = SampleWorld(view, worldRng);
                    ASSERT_TRUE(world.has_value()) << "step " << step;
                    ASSERT_EQ(world->LegalActions(actor), view.legal) << "step " << step;
                    ASSERT_TRUE(model.Apply(actor, Choose(view.legal, Mode::SeekWin, rng)).has_value());
                }
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
