#include <Common/Printers.h>
#include <Common/Require.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>
#include <Mahjong/Arena/ArenaPlanStudyReport.h>
#include <Mahjong/Arena/ArenaStats.h>
#include <cmath>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>

/// A few seeds of Normal and its plans, so the whole file is quick in Debug.
namespace BECore::Mahjong::Arena {

    namespace {

        using BECore::Tests::At;
        using Tests::PlayerOfSpec;

        constexpr uint32_t kFirstSeed = Tests::kStrengthFirstSeed;
        constexpr int kSeeds = 8;
        constexpr double kTolerance = 1e-9;
        constexpr const char* kPlanFromThird = "normal:handPlan=1,planFromDiscard=3";
        /// A discard that some hands of the seeds above reach and some do not.
        constexpr int kLateDiscard = 12;
        constexpr const char* kPlanFromLate = "normal:handPlan=2,planFromDiscard=12";

        PlanStudyConfig ConfigOf(std::initializer_list<const char*> focus, int classesAt = 0, int count = kSeeds) {
            PlanStudyConfig config;
            config.arena.first = kFirstSeed;
            config.arena.count = count;
            for (const char* spec : focus) {
                config.arena.focus.push_back(PlayerOfSpec(spec));
            }
            config.arena.others = Tests::NormalArenaPlayer();
            config.classesAt = classesAt;
            return config;
        }

        PlanStudyResult Study(const PlanStudyConfig& config) {
            std::expected<PlanStudyResult, String> result = RunPlanStudy(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? eastl::move(*result) : PlanStudyResult{};
        }

        String ErrorOf(const PlanStudyConfig& config) {
            const std::expected<PlanStudyResult, String> result = RunPlanStudy(config);
            EXPECT_FALSE(result.has_value());
            return result.has_value() ? String() : String(result.error().c_str());
        }

        bool Contains(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        void ExpectSameInterval(const MeanInterval& left, const MeanInterval& right) {
            EXPECT_EQ(left.n, right.n);
            EXPECT_EQ(left.mean, right.mean);
            EXPECT_EQ(left.half, right.half);
        }

        void ExpectSameRow(const PlanStudyRow& left, const PlanStudyRow& right) {
            EXPECT_EQ(left.hands, right.hands);
            EXPECT_EQ(left.seeds, right.seeds);
            EXPECT_EQ(left.baselineWins, right.baselineWins);
            EXPECT_EQ(left.baselinePoints, right.baselinePoints);
            ASSERT_EQ(left.differences.size(), right.differences.size());
            for (size_t index = 0; index < left.differences.size(); ++index) {
                ExpectSameInterval(left.differences[index].points, right.differences[index].points);
                ExpectSameInterval(left.differences[index].wins, right.differences[index].wins);
            }
        }

        using Args = Vector<StringView>;

        std::expected<ArenaArgs, String> Parse(const Args& args) {
            return ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        }

        int RunProgram(const Args& args, ArenaCliOutput& output) {
            return RunArenaCli(Span<const StringView>(args.data(), args.size()), output);
        }

        /// The program's study of a few seeds, then `more`.
        Args StudyArgs(std::initializer_list<StringView> more = {}) {
            Args args{"--plan-study", "--focus=normal,normal:handPlan=1", "--others=normal", "--seeds=3"};
            for (const StringView argument : more) {
                args.push_back(argument);
            }
            return args;
        }

        /// The first line of `text` that starts with `start`; empty when there is none.
        String LineOf(const String& text, StringView start) {
            size_t begin = 0;
            while (begin < text.size()) {
                size_t end = text.find('\n', begin);
                end = end == String::npos ? text.size() : end;
                const String line = text.substr(begin, end - begin);
                if (StringView(line).substr(0, start.size()) == start) {
                    return line;
                }
                begin = end + 1;
            }
            return {};
        }

    }  // namespace

    TEST(ArenaPlanStudyTest, TheClusteredIntervalOfAHandMadeInput) {
        // Three seeds with 4, 2 and 1 hands in the class (and one with none): the mean per hand is (8 - 2 + 3) / 7 = 9/7, the mean
        // number of hands 7/3, so the three values are 123/49, -33/49 and 99/49. Their standard deviation is 12/7.
        const MeanInterval interval = ClusteredMean({{4, 8.0}, {2, -2.0}, {0, 0.0}, {1, 3.0}});
        EXPECT_EQ(interval.n, size_t{3});
        EXPECT_TRUE(interval.hasInterval);
        EXPECT_NEAR(interval.mean, 9.0 / 7.0, kTolerance);
        EXPECT_NEAR(interval.sd, 12.0 / 7.0, kTolerance);
        EXPECT_NEAR(interval.half, Tools::kIntervalZ * (12.0 / 7.0) / std::sqrt(3.0), kTolerance);
        EXPECT_EQ(ClusteredMean({{0, 0.0}}).n, size_t{0});
        const MeanInterval single = ClusteredMean({{2, 3.0}});
        EXPECT_FALSE(single.hasInterval);
        EXPECT_NEAR(single.mean, 1.5, kTolerance);
    }

    TEST(ArenaPlanStudyTest, TheBaselineListedTwiceDiffersByNothing) {
        const PlanStudyResult result = Study(ConfigOf({"normal", "normal"}));
        EXPECT_EQ(result.all.hands, int64_t{kSeeds} * kSeatCount);
        EXPECT_EQ(result.unreached, 0);
        for (const Vector<PlanStudyRow>& table : result.tables) {
            for (const PlanStudyRow& row : table) {
                const PlanDifference& difference = At(row.differences, 0);
                EXPECT_EQ(difference.points.mean, 0.0);
                EXPECT_EQ(difference.points.half, 0.0);
                EXPECT_EQ(difference.wins.mean, 0.0);
                EXPECT_EQ(difference.wins.half, 0.0);
            }
        }
    }

    TEST(ArenaPlanStudyTest, TheRowsOfEachTableAddUpToAll) {
        const PlanStudyResult result = Study(ConfigOf({"normal", "normal:handPlan=2"}));
        ASSERT_EQ(result.tables.size(), PlanClassTables().size());
        const PlanDifference& whole = At(result.all.differences, 0);
        for (size_t table = 0; table < result.tables.size(); ++table) {
            SCOPED_TRACE(ToStd(PlanClassTables()[table].name));
            ASSERT_EQ(result.tables[table].size(), PlanClassTables()[table].classes.size());
            PlanStudyRow sum;
            double points = 0.0;
            double wins = 0.0;
            for (const PlanStudyRow& row : result.tables[table]) {
                sum.hands += row.hands;
                sum.baselineWins += row.baselineWins;
                sum.baselinePoints += row.baselinePoints;
                points += At(row.differences, 0).points.mean * static_cast<double>(row.hands);
                wins += At(row.differences, 0).wins.mean * static_cast<double>(row.hands);
            }
            EXPECT_EQ(sum.hands, result.all.hands);
            EXPECT_EQ(sum.baselineWins, result.all.baselineWins);
            EXPECT_EQ(sum.baselinePoints, result.all.baselinePoints);
            EXPECT_NEAR(points, whole.points.mean * static_cast<double>(result.all.hands), kTolerance);
            EXPECT_NEAR(wins, whole.wins.mean * static_cast<double>(result.all.hands), kTolerance);
        }
    }

    TEST(ArenaPlanStudyTest, ForTheDealtHandsTheRowOfAllIsThePairedRowOfTheArena) {
        const PlanStudyConfig config = ConfigOf({"normal", "normal:handPlan=3"});
        const PlanStudyResult study = Study(config);
        const std::expected<ArenaResult, String> arena = RunArena(config.arena);
        ASSERT_TRUE(arena.has_value()) << arena.error().c_str();
        const FocusResult& baseline = At(arena->focus, 0);
        const FocusResult& plan = At(arena->focus, 1);
        EXPECT_EQ(study.all.seeds, kSeeds);
        EXPECT_EQ(study.all.baselineWins, baseline.focus.wins);
        EXPECT_EQ(study.all.baselinePoints, baseline.focus.points);
        const MeanInterval points = PairedDifference(plan, baseline, SeedMetric::PointsPerHand);
        const MeanInterval wins = PairedDifference(plan, baseline, SeedMetric::WinPercent);
        // The plan has to play differently, or the equality says nothing.
        EXPECT_NE(points.mean, 0.0);
        const PlanDifference& difference = At(study.all.differences, 0);
        EXPECT_NEAR(difference.points.mean, points.mean, kTolerance);
        EXPECT_NEAR(difference.points.half, points.half, kTolerance);
        EXPECT_NEAR(difference.wins.mean, wins.mean, kTolerance);
        EXPECT_NEAR(difference.wins.half, wins.half, kTolerance);
    }

    TEST(ArenaPlanStudyTest, TheThreadsDoNotChangeTheResult) {
        PlanStudyConfig config = ConfigOf({"normal", kPlanFromThird}, 3);
        const PlanStudyResult one = Study(config);
        config.arena.jobs = 3;
        const PlanStudyResult three = Study(config);
        EXPECT_EQ(one.unreached, three.unreached);
        ExpectSameRow(one.all, three.all);
        ASSERT_EQ(one.tables.size(), three.tables.size());
        for (size_t table = 0; table < one.tables.size(); ++table) {
            ASSERT_EQ(one.tables[table].size(), three.tables[table].size());
            for (size_t row = 0; row < one.tables[table].size(); ++row) {
                ExpectSameRow(one.tables[table][row], three.tables[table][row]);
            }
        }
    }

    TEST(ArenaPlanStudyTest, AfterTheThirdDiscardEveryPlayerHasOneHand) {
        const PlanStudyResult result = Study(ConfigOf({"normal", kPlanFromThird, "normal:handPlan=2,planFromDiscard=3", "normal:handPlan=3,planFromDiscard=5"}, 3));
        EXPECT_EQ(result.all.hands + result.unreached, int64_t{kSeeds} * kSeatCount);
        EXPECT_EQ(result.all.differences.size(), size_t{3});
        EXPECT_GT(result.all.hands, 0);
    }

    TEST(ArenaPlanStudyTest, TheHandsThatEndBeforeTheClassificationPointAreCountedApart) {
        // The baseline's hands of the same seeds, counted from how they ended.
        int64_t ended = 0;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed) {
            for (Seat focusSeat = 0; focusSeat < kSeatCount; ++focusSeat) {
                const HandObserver observer = [&ended, focusSeat](const HandModel& hand, Seat actor) { ended += actor == kNoSeat && hand.GetHand(focusSeat).discardCount < kLateDiscard ? 1 : 0; };
                ASSERT_TRUE(PlayArenaHand(seed, MahjongSettings{}, Tests::FourNormalPlayers(), false, nullptr, &observer).has_value());
            }
        }
        // Every seat of a hand is the same game with four Normal players, so each (seed, seat) is one of the study's hands.
        const PlanStudyResult result = Study(ConfigOf({"normal", kPlanFromLate}, kLateDiscard));
        EXPECT_GT(ended, 0);
        EXPECT_GT(result.all.hands, 0);
        EXPECT_EQ(result.unreached, ended);
        EXPECT_EQ(result.all.hands + result.unreached, int64_t{kSeeds} * kSeatCount);
    }

    TEST(ArenaPlanStudyTest, AConfigThatCannotBeStudiedIsRefused) {
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal"})), "at least 2"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "random"})), "random"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "oracle-hands"})), "oracle-hands"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "8:classicNet=1"})), "classicNet=0"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "normal:handPlan=1"}, -1)), "-1"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "normal:handPlan=1"}, kPlanFromDiscardMax + 1)), "25"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "easy"}, 3)), "easy"));
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=2"}, 3)), "planFromDiscard=2"));
        // The bounds of the arena hold too.
        EXPECT_FALSE(ErrorOf(ConfigOf({"normal", "normal"}, 0, 0)).empty());
        EXPECT_FALSE(ErrorOf(ConfigOf({"normal", "normal"}, 0, kMaxSeeds)).empty());
        // The dealt hands are the same whoever plays them.
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "easy", "normal:handPlan=1"})).empty());
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", kPlanFromThird}, 3)).empty());
        // The memory, the leave and the decide knobs are part of the plan: a twin with them differs from the first player by its plan alone.
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,planByHand=1,planMemory=1"}, 3)).empty());
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,planLeaveFrom=6,planLeaveAbove=2"}, 3)).empty());
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,planDecideGap=2,planDecideFrom=3"}, 3)).empty());
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,planDecideUnlessLifted=1"}, 3)).empty());
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,planWorthMin=1500"}, 3)).empty());
        EXPECT_FALSE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:handPlan=1,planFromDiscard=3,wShanten=1"}, 3)).empty());
        // A plan search chooses from the first decision on: only the dealt hand is read the same under it, even between equal players.
        EXPECT_TRUE(ValidatePlanStudyConfig(ConfigOf({"normal", "normal:planSearchWorlds=2"})).empty());
        EXPECT_TRUE(Contains(ErrorOf(ConfigOf({"normal:planSearchWorlds=2", "normal:planSearchWorlds=2"}, 3)), "planSearchWorlds"));
    }

    TEST(ArenaPlanStudyTest, TheCommandLineIsRead) {
        const std::expected<ArenaArgs, String> dealt = Parse(StudyArgs());
        ASSERT_TRUE(dealt.has_value()) << dealt.error().c_str();
        EXPECT_TRUE(dealt->planStudy);
        EXPECT_EQ(dealt->classesAt, 0);
        const std::expected<ArenaArgs, String> third =
            Parse({"--plan-study", "--classes-at=3", "--focus=normal,normal:handPlan=1,planFromDiscard=3", "--others=normal", "--first=17", "--seeds=2", "--jobs=2", "--rules=classic"});
        ASSERT_TRUE(third.has_value()) << third.error().c_str();
        EXPECT_EQ(third->classesAt, 3);
        EXPECT_EQ(third->config.first, 17u);
        ASSERT_EQ(third->config.focus.size(), size_t{2});
        EXPECT_EQ(third->config.focus[1].profile.handPlan, kHandPlanOneSuit);
        EXPECT_EQ(third->config.focus[1].profile.planFromDiscard, 3);
        const std::expected<ArenaArgs, String> plain = Parse({"--seeds=3"});
        ASSERT_TRUE(plain.has_value());
        EXPECT_FALSE(plain->planStudy);
    }

    TEST(ArenaPlanStudyTest, TheProgramRefusesWhatTheStudyCannotDo) {
        const auto refused = [](const Args& args, StringView word) {
            ArenaCliOutput output;
            EXPECT_EQ(RunProgram(args, output), kExitBadArguments) << ToStd(word);
            EXPECT_TRUE(output.out.empty()) << ToStd(word);
            EXPECT_TRUE(Contains(output.err.substr(0, output.err.find('\n')), word)) << output.err.c_str();
        };
        for (const StringView other : {"--time", "--json", "--logs=some", "--check", "--differences=1", "--table-stats", "--compare-rules=classic", "--matrix=classic"}) {
            refused(StudyArgs({other}), other.substr(0, other.find('=')));
        }
        refused({"--classes-at=3", "--seeds=3"}, "--plan-study");
        refused(StudyArgs({"--classes-at=25"}), "classes-at");
        refused(StudyArgs({"--classes-at=-1"}), "classes-at");
        refused({"--plan-study", "--seeds=3"}, "at least 2");
        refused({"--plan-study", "--focus=normal,random", "--seeds=3"}, "random");
        refused({"--plan-study", "--focus=normal,normal:handPlan=1", "--classes-at=3", "--seeds=3"}, "handPlan=1");
    }

    TEST(ArenaPlanStudyTest, TheProgramPrintsTheSameReportAtAnyJobs) {
        ArenaCliOutput one;
        ASSERT_EQ(RunProgram(StudyArgs({"--jobs=1"}), one), kExitOk) << one.err.c_str();
        ArenaCliOutput three;
        ASSERT_EQ(RunProgram(StudyArgs({"--jobs=3"}), three), kExitOk) << three.err.c_str();
        EXPECT_EQ(one.out, three.out);
        EXPECT_TRUE(Contains(one.out, "[2] normal:handPlan=1 against [1]")) << one.out.c_str();
    }

    TEST(ArenaPlanStudyTest, TheReportMarksFewHandsAndLeavesAnEmptyClassBlank) {
        PlanStudyResult result = Study(ConfigOf({"normal", "normal:handPlan=3"}, 0, 3));
        // A class made empty by hand: which classes the seeds leave empty is chance.
        ASSERT_FALSE(result.tables.empty());
        ASSERT_FALSE(result.tables.front().empty());
        result.tables.front().back() = PlanStudyRow{};
        const String report = FormatPlanStudyReport(result);
        EXPECT_FALSE(Contains(report, "nan")) << report.c_str();
        // The last class of the first table: its two names and nothing after them.
        EXPECT_EQ(LineOf(report, "suit                    8+"), "suit                    8+") << report.c_str();
        // Three seeds are too few for any row, whatever its interval.
        const String all = LineOf(report, "all ");
        EXPECT_TRUE(Contains(all, "few")) << report.c_str();
        EXPECT_FALSE(Contains(all, "significant")) << report.c_str();
    }

    TEST(ArenaPlanStudyTest, TheUsageNamesTheStudy) {
        const String usage = ArenaUsage();
        EXPECT_TRUE(Contains(usage, "--plan-study"));
        EXPECT_TRUE(Contains(usage, "--classes-at=K"));
    }

}  // namespace BECore::Mahjong::Arena
