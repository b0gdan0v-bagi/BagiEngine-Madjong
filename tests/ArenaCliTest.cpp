#include <Common/Printers.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>
#include <tests/ArenaTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>

/// Takes about 16 s in Debug: three seeds, 4 s of it the one seed of a search focus player at `--jobs` 1 and 3.
namespace BECore::Mahjong::Arena {

    namespace {

        using Tests::LogSourceOf;

        constexpr int kFewSeeds = 3;
        constexpr uint32_t kFirstSeed = 4000;
        constexpr uint32_t kOtherFirstSeed = 17;

        using Args = Vector<StringView>;

        std::expected<ArenaArgs, String> Parse(const Args& args) {
            return ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        }

        String ErrorOf(const Args& args) {
            const std::expected<ArenaArgs, String> parsed = Parse(args);
            EXPECT_FALSE(parsed.has_value());
            return parsed.has_value() ? String() : String(parsed.error().c_str());
        }

        ArenaArgs ArgsOf(const Args& args) {
            const std::expected<ArenaArgs, String> parsed = Parse(args);
            EXPECT_TRUE(parsed.has_value()) << (parsed.has_value() ? "" : parsed.error().c_str());
            return parsed.has_value() ? *parsed : ArenaArgs{};
        }

        int RunProgram(const Args& args, ArenaCliOutput& output) {
            return RunArenaCli(Span<const StringView>(args.data(), args.size()), output);
        }

        bool Contains(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        constexpr uint32_t kLogSeed = 41;

        int RunLogs(const Args& args, const LogSource& source, ArenaCliOutput& output) {
            return RunArenaCli(Span<const StringView>(args.data(), args.size()), source, output);
        }

        /// A good log, a log cut short and a log that is no log, in an order that is not the sorted one.
        Vector<LogFile> SomeLogs() {
            Tests::LogSpec played;
            played.seed = kLogSeed;
            played.seats = Tests::kLogPersonFirst;
            Tests::LogSpec given = played;
            given.stopAfterHands = 1;
            return {{"z/given.jsonl", Tests::LogText(Tests::PlayLog(given))}, {"a/broken.jsonl", "nonsense\n"}, {"m.jsonl", Tests::LogText(Tests::PlayLog(played))}};
        }

        /// The option and the count of seeds that every run of the program in this file uses.
        Args FewSeeds(std::initializer_list<StringView> more = {}) {
            Args args{"--seeds=3"};
            for (const StringView argument : more) {
                args.push_back(argument);
            }
            return args;
        }

    }  // namespace

    TEST(ArenaCliTest, NoArgumentsAreTheDefaults) {
        const ArenaArgs parsed = ArgsOf({});
        EXPECT_FALSE(parsed.help);
        EXPECT_FALSE(parsed.config.timing);
        EXPECT_EQ(parsed.config.first, kDefaultFirstSeed);
        EXPECT_EQ(parsed.config.first, kFirstSeed);
        EXPECT_EQ(parsed.config.count, kDefaultSeedCount);
        ASSERT_EQ(parsed.config.focus.size(), size_t{1});
        EXPECT_EQ(parsed.config.focus[0].name, "normal");
        EXPECT_FALSE(parsed.config.focus[0].random);
        EXPECT_TRUE(parsed.config.others.random);
        EXPECT_EQ(parsed.config.others.name, "random");
    }

    TEST(ArenaCliTest, EveryOptionIsRead) {
        const ArenaArgs parsed = ArgsOf({"--focus=easy", "--others=normal", "--first=17", "--seeds=3", "--time"});
        ASSERT_EQ(parsed.config.focus.size(), size_t{1});
        EXPECT_EQ(parsed.config.focus[0].name, "easy");
        EXPECT_FALSE(parsed.config.others.random);
        EXPECT_EQ(parsed.config.others.name, "normal");
        EXPECT_EQ(parsed.config.first, kOtherFirstSeed);
        EXPECT_EQ(parsed.config.count, kFewSeeds);
        EXPECT_TRUE(parsed.config.timing);
        EXPECT_FALSE(parsed.help);
        EXPECT_EQ(parsed.config.jobs, kDefaultJobs);
        EXPECT_EQ(ArgsOf({"--jobs=4"}).config.jobs, 4);
        EXPECT_EQ(ArgsOf({"--jobs=256"}).config.jobs, kMaxJobs);
    }

    TEST(ArenaCliTest, JobsZeroIsTheHardwareConcurrency) {
        const int jobs = ArgsOf({"--jobs=0"}).config.jobs;
        EXPECT_GE(jobs, 1);
        EXPECT_LE(jobs, kMaxJobs);
        const unsigned cores = Thread::HardwareConcurrency();
        if (cores >= 1 && cores <= static_cast<unsigned>(kMaxJobs)) {
            EXPECT_EQ(jobs, static_cast<int>(cores));
        }
    }

    TEST(ArenaCliTest, TheFocusListHoldsSeveralPlayersAndKnobs) {
        const ArenaArgs plain = ArgsOf({"--focus=normal,easy,normal,random"});
        ASSERT_EQ(plain.config.focus.size(), size_t{4});
        EXPECT_EQ(plain.config.focus[0].name, "normal");
        EXPECT_EQ(plain.config.focus[3].name, "random");
        EXPECT_TRUE(plain.config.focus[3].random);
        // A part that sets a knob (no colon) goes on the spec before it; a part with a colon, or a level, starts a new player.
        const ArenaArgs knobs = ArgsOf({"--focus=normal,easy:skipClaimPercent=20,skipDeclarationPercent=10,easy,normal:skipAcceptancePercent=5"});
        ASSERT_EQ(knobs.config.focus.size(), size_t{4});
        EXPECT_EQ(knobs.config.focus[1].name, "easy:skipClaimPercent=20,skipDeclarationPercent=10");
        EXPECT_EQ(knobs.config.focus[1].profile.skipClaimPercent, 20);
        EXPECT_EQ(knobs.config.focus[1].profile.skipDeclarationPercent, 10);
        EXPECT_EQ(knobs.config.focus[2].name, "easy");
        EXPECT_EQ(knobs.config.focus[3].profile.skipAcceptancePercent, 5);

        // The two knobs of a leave probe are two parts with an `=`: both go on the player before them, the next level starts a player.
        const ArenaArgs leave = ArgsOf({"--focus=7,7:planLeaveFrom=6,planLeaveAbove=2,7:planLeaveFrom=8,planLeaveAbove=1"});
        ASSERT_EQ(leave.config.focus.size(), size_t{3});
        EXPECT_EQ(leave.config.focus[0].profile.planLeaveFrom, 0);
        EXPECT_EQ(leave.config.focus[1].profile.planLeaveFrom, 6);
        EXPECT_EQ(leave.config.focus[1].profile.planLeaveAbove, 2);
        EXPECT_EQ(leave.config.focus[2].profile.planLeaveFrom, 8);
        EXPECT_EQ(leave.config.focus[2].profile.planLeaveAbove, 1);
    }

    TEST(ArenaCliTest, HelpWinsWhereverItStands) {
        EXPECT_TRUE(ArgsOf({"--help"}).help);
        EXPECT_TRUE(ArgsOf({"--seeds=5", "--help"}).help);
        // Neither a bad value nor a misspelt option stands in the way of the usage.
        EXPECT_TRUE(ArgsOf({"--help", "--sedes=5"}).help);
        EXPECT_TRUE(ArgsOf({"--seeds=many", "--help", "--jobs"}).help);
        EXPECT_FALSE(ArgsOf({"--help=false"}).help);
    }

    TEST(ArenaCliTest, TheOraclePlayersAreReadInTheFocusListAndAsOthers) {
        const ArenaArgs single = ArgsOf({"--focus=5,oracle-defence"});
        ASSERT_EQ(single.config.focus.size(), size_t{2});
        EXPECT_EQ(single.config.focus[1].name, "oracle-defence");
        EXPECT_EQ(single.config.focus[1].oracle, OracleKind::Defence);
        // A knob continuation goes on the oracle before it: one player, not two.
        const ArenaArgs knobs = ArgsOf({"--focus=5,oracle-hands:searchWorlds=8,searchMargin=10,oracle-whole"});
        ASSERT_EQ(knobs.config.focus.size(), size_t{3});
        EXPECT_EQ(knobs.config.focus[1].name, "oracle-hands:searchWorlds=8,searchMargin=10");
        EXPECT_EQ(knobs.config.focus[1].oracle, OracleKind::Hands);
        EXPECT_EQ(knobs.config.focus[1].profile.searchWorlds, 8);
        EXPECT_EQ(knobs.config.focus[1].profile.searchMargin, 10);
        EXPECT_EQ(knobs.config.focus[2].oracle, OracleKind::WholeHand);
        EXPECT_EQ(ArgsOf({"--others=oracle-acceptance"}).config.others.oracle, OracleKind::Acceptance);
    }

    TEST(ArenaCliTest, ABadOracleNameIsRefusedAndNamesTheOracles) {
        const String error = ErrorOf({"--focus=5,oracle-nothing"});
        EXPECT_NE(error.find("--focus:"), String::npos) << error;
        EXPECT_NE(error.find("oracle-nothing"), String::npos) << error;
        EXPECT_NE(error.find("oracle-defence"), String::npos) << error;
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--others=oracle-nothing"}, output), kExitBadArguments);
        EXPECT_TRUE(output.out.empty());
        EXPECT_TRUE(Contains(output.err, "oracle-nothing")) << output.err.c_str();
    }

    TEST(ArenaCliTest, TheNumberOfSeedsHasAnUpperBoundAndTheProgramRunsNothingPastIt) {
        for (const char* seeds : {"2000000000", "1000001"}) {
            ArenaCliOutput output;
            const String option = Format("--seeds={}", seeds);
            EXPECT_EQ(RunProgram({option}, output), kExitBadArguments) << seeds;
            EXPECT_TRUE(output.out.empty()) << seeds;
            EXPECT_TRUE(Contains(output.err, Format("the number of seeds is {}, it must be from 1 to {}", seeds, kMaxSeeds))) << output.err.c_str();
        }
        // The bound itself is accepted (not run here), and so is the largest product of seeds and focus players.
        EXPECT_EQ(ArgsOf({"--seeds=1000000"}).config.count, kMaxSeeds);
        EXPECT_EQ(ArgsOf({"--seeds=500000", "--focus=normal,easy"}).config.focus.size(), size_t{2});
        // Every focus player keeps a result per seed, so a long list reaches the same allocation as a large count.
        const String product = ErrorOf({"--seeds=500001", "--focus=normal,easy"});
        EXPECT_NE(product.find("500001 seeds for 2 focus players are 1000002 results to keep, at most 1000000"), String::npos) << product.c_str();
        EXPECT_NE(ErrorOf({"--table-stats", "--seeds=1000001"}).find("it must be from 1 to 1000000"), String::npos);
    }

    TEST(ArenaCliTest, TheReportCountsTheHandsOfAHugeRunWithoutOverflow) {
        // Made by hand: the bound is not applied to a result, and 600 million seeds are 2.4 billion hands, more than an int holds.
        ArenaResult result;
        result.first = 4000;
        result.count = 600'000'000;
        result.others = ParseArenaPlayer("random").value_or(ArenaPlayer{});
        const String text = FormatArenaReport(result);
        EXPECT_TRUE(Contains(text, "Bot arena: seeds 4000 .. 600003999 (600000000 seeds, 2400000000 hands per focus player)\n")) << text.c_str();
    }

    TEST(ArenaCliTest, BadArgumentsAreRefusedWithAMessageThatNamesThem) {
        for (const StringView option : {"--focus", "--others", "--first", "--seeds", "--jobs", "--logs", "--differences"}) {
            EXPECT_EQ(ErrorOf({option}), Format("{}: needs a value", option));
        }
        EXPECT_EQ(ErrorOf({"--jobs=many"}), "--jobs: Invalid integer value 'many'");
        EXPECT_EQ(ErrorOf({"--jobs=2x"}), "--jobs: Invalid integer value '2x'");
        EXPECT_EQ(ErrorOf({"--jobs=-1"}), Format("--jobs: Value -1 is outside the range [0, {}]", kMaxJobs));
        const String pastJobs = Format("--jobs={}", kMaxJobs + 1);
        EXPECT_EQ(ErrorOf({pastJobs}), Format("--jobs: Value {} is outside the range [0, {}]", kMaxJobs + 1, kMaxJobs));
        EXPECT_NE(ErrorOf({"--seeds=0"}).find("at least 1"), String::npos);
        EXPECT_NE(ErrorOf({"--seeds=-5"}).find("at least 1"), String::npos);
        EXPECT_NE(ErrorOf({"--seeds=2000000000"}).find("the number of seeds is 2000000000, it must be from 1 to 1000000"), String::npos);
        EXPECT_NE(ErrorOf({"--seeds=1000001"}).find("the number of seeds is 1000001, it must be from 1 to 1000000"), String::npos);
        EXPECT_EQ(ErrorOf({"--seeds=many"}), "--seeds: Invalid integer value 'many'");
        EXPECT_EQ(ErrorOf({"--seeds=3x"}), "--seeds: Invalid integer value '3x'");
        EXPECT_NE(ErrorOf({"--first=-1"}).find("--first: Invalid integer value '-1'"), String::npos);
        EXPECT_EQ(ErrorOf({"--first=4294967296"}), "--first: Invalid integer value '4294967296' (out of range)");
        EXPECT_NE(ErrorOf({"--focus=Normal"}).find("--focus: unknown player \"Normal\""), String::npos);
        EXPECT_NE(ErrorOf({"--focus=normal,"}).find("empty player spec"), String::npos);
        EXPECT_NE(ErrorOf({"--focus=easy:skipClaimPercent=200"}).find("outside 0..100"), String::npos);
        EXPECT_NE(ErrorOf({"--focus=skipClaimPercent=20"}).find("unknown player"), String::npos);
        EXPECT_NE(ErrorOf({"--others=medium"}).find("--others: unknown player \"medium\""), String::npos);
        EXPECT_NE(ErrorOf({"--others="}).find("--others: "), String::npos);
        EXPECT_EQ(ErrorOf({"--time=no"}), "--time: Invalid boolean value 'no'");
    }

    TEST(ArenaCliTest, AValueAfterASpaceIsNoValue) {
        EXPECT_EQ(ErrorOf({"--seeds", "3"}), "--seeds: needs a value");
        EXPECT_EQ(ErrorOf({"--focus", "easy"}), "--focus: needs a value");
    }

    TEST(ArenaCliTest, TheFirstOfARepeatedOptionWins) {
        const ArenaArgs parsed = ArgsOf({"--seeds=3", "--focus=easy", "--seeds=5", "--focus=normal"});
        EXPECT_EQ(parsed.config.count, kFewSeeds);
        ASSERT_EQ(parsed.config.focus.size(), size_t{1});
        EXPECT_EQ(parsed.config.focus[0].name, "easy");
    }

    TEST(ArenaCliTest, AnArgumentThatIsNoOptionIsIgnoredAndAMisspeltOneIsRefused) {
        const ArenaArgs parsed = ArgsOf({"--verbose", "easy", "-seeds=3"});
        EXPECT_EQ(parsed.config.count, kDefaultSeedCount);
        ASSERT_EQ(parsed.config.focus.size(), size_t{1});
        EXPECT_EQ(parsed.config.focus[0].name, "normal");
        EXPECT_EQ(ErrorOf({"--seed=3"}), "--seed: Unknown flag '--seed', did you mean '--seeds'?");
    }

    TEST(ArenaCliTest, ASwitchSetToFalseIsOff) {
        const ArenaArgs parsed = ArgsOf({"--time=false", "--json=false", "--table-stats=false", "--check=false", "--focus=easy"});
        EXPECT_FALSE(parsed.config.timing);
        EXPECT_FALSE(parsed.json);
        EXPECT_FALSE(parsed.tableStats);
        EXPECT_FALSE(parsed.check);
        EXPECT_TRUE(ArgsOf({"--time=true"}).config.timing);
    }

    TEST(ArenaCliTest, ARangeThatRunsPastTheLargestSeedIsRefused) {
        EXPECT_TRUE(Parse({"--first=4294967295", "--seeds=1"}).has_value());
        EXPECT_NE(ErrorOf({"--first=4294967295", "--seeds=2"}).find("run past the largest seed"), String::npos);
    }

    TEST(ArenaCliTest, TheUsageSaysTheDefaultsAndTheIntervalRule) {
        const String usage = ArenaUsage();
        for (const StringView option : {"--focus=LIST", "--others=SPEC", "--first=N", "--seeds=COUNT", "--jobs=N", "--time", "--help"}) {
            EXPECT_TRUE(Contains(usage, option)) << ToStd(option);
        }
        EXPECT_TRUE(Contains(usage, "default 4000"));
        EXPECT_TRUE(Contains(usage, "default 250"));
        EXPECT_TRUE(Contains(usage, "default normal"));
        EXPECT_TRUE(Contains(usage, "default random"));
        for (const StringView oracle : {"oracle-acceptance", "oracle-hands", "oracle-whole", "oracle-defence"}) {
            EXPECT_TRUE(Contains(usage, oracle)) << ToStd(oracle);
        }
        EXPECT_TRUE(Contains(usage, "1.96 standard errors"));
        EXPECT_TRUE(Contains(usage, "the seed is the sample"));
    }

    TEST(ArenaCliTest, HelpPrintsTheUsageAndExitsOk) {
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--help"}, output), kExitOk);
        EXPECT_EQ(output.out, ArenaUsage());
        EXPECT_TRUE(output.err.empty());
    }

    TEST(ArenaCliTest, ABadArgumentExitsWithTwoAndPlaysNothing) {
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--seeds=0"}, output), kExitBadArguments);
        EXPECT_EQ(kExitBadArguments, 2);
        EXPECT_TRUE(output.out.empty());
        EXPECT_TRUE(Contains(output.err, "error: the number of seeds is 0, it must be at least 1")) << output.err.c_str();
        EXPECT_TRUE(Contains(output.err, "usage: BagiMahjongArena")) << output.err.c_str();
        EXPECT_FALSE(Contains(output.err, "Bot arena"));
        ArenaCliOutput jobs;
        EXPECT_EQ(RunProgram({"--jobs=300"}, jobs), kExitBadArguments);
        EXPECT_TRUE(jobs.out.empty());
        EXPECT_TRUE(Contains(jobs.err, "error: --jobs: Value 300 is outside the range [0, 256]")) << jobs.err.c_str();
        EXPECT_TRUE(Contains(jobs.err, "usage: BagiMahjongArena"));
    }

    TEST(ArenaCliTest, ARunPrintsTheReport) {
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram(FewSeeds(), output), kExitOk);
        EXPECT_TRUE(output.err.empty());
        const String& text = output.out;
        EXPECT_TRUE(Contains(text, "Bot arena: seeds 4000 .. 4002 (3 seeds, 12 hands per focus player)")) << text.c_str();
        EXPECT_TRUE(Contains(text, "focus: normal; others: random"));
        EXPECT_TRUE(Contains(text, "avg win score"));
        EXPECT_TRUE(Contains(text, "others (per seat)"));
        EXPECT_FALSE(Contains(text, "paired difference"));
        EXPECT_FALSE(Contains(text, "per decision"));
        EXPECT_FALSE(Contains(text, "wall clock"));
    }

    TEST(ArenaCliTest, TheSameArgumentsGiveTheSameBytes) {
        ArenaCliOutput first;
        ArenaCliOutput second;
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy"}), first), kExitOk);
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy"}), second), kExitOk);
        EXPECT_FALSE(first.out.empty());
        EXPECT_EQ(first.out, second.out);
    }

    TEST(ArenaCliTest, SeveralFocusPlayersGetThePairedTable) {
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy:skipClaimPercent=20", "--others=normal", "--first=17"}), output), kExitOk);
        EXPECT_TRUE(Contains(output.out, "seeds 17 .. 19")) << output.out.c_str();
        EXPECT_TRUE(Contains(output.out, "focus: normal, easy:skipClaimPercent=20; others: normal"));
        EXPECT_TRUE(Contains(output.out, "paired difference against normal (the same seeds)"));
    }

    TEST(ArenaCliTest, TheThreadsDoNotChangeTheBytes) {
        ArenaCliOutput single;
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy", "--jobs=1"}), single), kExitOk);
        EXPECT_FALSE(single.out.empty());
        for (const StringView jobs : {"--jobs=2", "--jobs=5", "--jobs=0"}) {
            ArenaCliOutput threaded;
            EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy", jobs}), threaded), kExitOk) << ToStd(jobs);
            EXPECT_EQ(threaded.out, single.out) << ToStd(jobs);
            EXPECT_TRUE(threaded.err.empty());
        }
    }

    TEST(ArenaCliTest, TheWorldsOfOneSeedDoNotChangeTheBytes) {
        constexpr StringView kSearchFocus = "--focus=normal:searchWorlds=2,searchCandidates=2,searchMargin=0";
        ArenaCliOutput single;
        EXPECT_EQ(RunProgram({"--seeds=1", kSearchFocus, "--jobs=1"}, single), kExitOk);
        EXPECT_FALSE(single.out.empty());
        ArenaCliOutput threaded;
        EXPECT_EQ(RunProgram({"--seeds=1", kSearchFocus, "--jobs=3"}, threaded), kExitOk);
        EXPECT_EQ(threaded.out, single.out);
        EXPECT_TRUE(threaded.err.empty());
    }

    TEST(ArenaCliTest, TimeAddsTheTimingTable) {
        ArenaCliOutput timed;
        EXPECT_EQ(RunProgram(FewSeeds({"--time"}), timed), kExitOk);
        EXPECT_TRUE(Contains(timed.out, "wall clock, not deterministic")) << timed.out.c_str();
        EXPECT_TRUE(Contains(timed.out, "us per decision"));
        ArenaCliOutput quiet;
        EXPECT_EQ(RunProgram(FewSeeds(), quiet), kExitOk);
        EXPECT_FALSE(Contains(quiet.out, "us per decision"));
    }

    TEST(ArenaCliTest, TheJsonOptionIsReadAndRefusedWithTheOptionsThatPrintOtherThings) {
        EXPECT_FALSE(ArgsOf({}).json);
        EXPECT_TRUE(ArgsOf({"--json"}).json);
        EXPECT_TRUE(ArgsOf({"--focus=normal,easy", "--json", "--seeds=2"}).json);
        for (const StringView other : {"--check", "--table-stats", "--time"}) {
            const String error = ErrorOf({"--json", other});
            EXPECT_NE(error.find(String("--json cannot be used with ") + String(other)), String::npos) << error;
            EXPECT_FALSE(Parse({other, "--json"}).has_value()) << ToStd(other);
        }
        EXPECT_NE(ErrorOf({"--json", "--logs=x"}).find("--json cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--json"}).find("--json cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--json", "--differences=2"}).find("--json cannot be used with --differences"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--check", "--json"}).find("--json cannot be used with"), String::npos);
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--json", "--time"}, output), kExitBadArguments);
        EXPECT_TRUE(output.out.empty());
        EXPECT_TRUE(Contains(output.err, "--json cannot be used with --time")) << output.err.c_str();
        EXPECT_TRUE(Contains(ArenaUsage(), "--json"));
    }

    TEST(ArenaCliTest, JsonPrintsTheDocumentOfTheSameRunAndTheTextStaysWithoutIt) {
        const Args players{"--focus=normal,easy", "--others=normal"};
        Args jsonArgs = FewSeeds();
        jsonArgs.insert(jsonArgs.end(), players.begin(), players.end());
        const ArenaArgs parsed = ArgsOf(jsonArgs);
        const std::expected<ArenaResult, String> result = RunArena(parsed.config);
        ASSERT_TRUE(result.has_value());

        jsonArgs.push_back("--json");
        ArenaCliOutput json;
        EXPECT_EQ(RunProgram(jsonArgs, json), kExitOk);
        EXPECT_TRUE(json.err.empty());
        EXPECT_EQ(json.out, FormatArenaReportJson(*result) + "\n");
        EXPECT_EQ(std::count(json.out.begin(), json.out.end(), '\n'), 1);
        const StringView document(json.out.data(), json.out.size() - 1);
        EXPECT_TRUE(Tests::ParsedDoc(document).IsParsed());
        Tests::ExpectCanonical(document);

        Args textArgs = FewSeeds();
        textArgs.insert(textArgs.end(), players.begin(), players.end());
        ArenaCliOutput text;
        EXPECT_EQ(RunProgram(textArgs, text), kExitOk);
        EXPECT_EQ(text.out, FormatArenaReport(*result));
    }

    TEST(ArenaCliTest, TheThreadsDoNotChangeTheJsonBytes) {
        ArenaCliOutput single;
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy", "--json", "--jobs=1"}), single), kExitOk);
        EXPECT_FALSE(single.out.empty());
        ArenaCliOutput threaded;
        EXPECT_EQ(RunProgram(FewSeeds({"--focus=normal,easy", "--json", "--jobs=3"}), threaded), kExitOk);
        EXPECT_EQ(threaded.out, single.out);
        EXPECT_TRUE(threaded.err.empty());
    }

    TEST(ArenaCliTest, TheLogOptionsAreRead) {
        const ArenaArgs plain = ArgsOf({});
        EXPECT_FALSE(plain.logMode);
        EXPECT_FALSE(plain.check);
        const ArenaArgs logs = ArgsOf({"--logs=logs/matches"});
        EXPECT_TRUE(logs.logMode);
        EXPECT_FALSE(logs.check);
        EXPECT_EQ(logs.logsPath, "logs/matches");
        const ArenaArgs checked = ArgsOf({"--check", "--logs=one.jsonl"});
        EXPECT_TRUE(checked.logMode);
        EXPECT_TRUE(checked.check);
        EXPECT_EQ(checked.logsPath, "one.jsonl");
        // The bots of the analysis are named by --focus, as for the games.
        const ArenaArgs focused = ArgsOf({"--logs=x", "--focus=easy,normal"});
        EXPECT_EQ(focused.config.focus.size(), size_t{2});
        EXPECT_TRUE(ArgsOf({"--logs=x", "--jobs=3"}).logMode);
        // An empty path is still the log mode, so no seed is played in its place.
        const ArenaArgs empty = ArgsOf({"--logs="});
        EXPECT_TRUE(empty.logMode);
        EXPECT_TRUE(empty.logsPath.empty());
    }

    TEST(ArenaCliTest, TheLogModeRefusesTheOptionsThatPlaySeeds) {
        EXPECT_NE(ErrorOf({"--logs=x", "--first=5"}).find("--first cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--seeds=5", "--logs=x"}).find("--seeds cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--others=normal"}).find("--others cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--time"}).find("--time cannot be used with --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--focus=normal,random"}).find("--focus: random is no bot to compare with"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--focus=normal,8"}).find("--focus: 8 is no bot to compare with"), String::npos);
        EXPECT_NE(ErrorOf({"--check"}).find("--check needs --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs"}).find("--logs: needs a value"), String::npos);
    }

    TEST(ArenaCliTest, TheLogModeRefusesAnOracleWithoutAReport) {
        for (const char* oracle : {"oracle-acceptance", "oracle-hands", "oracle-whole", "oracle-defence"}) {
            for (const String focus : {String(oracle), String("normal,") + oracle}) {
                ArenaCliOutput output;
                const String option = Format("--focus={}", focus);
                EXPECT_EQ(RunLogs({"--logs=folder", option}, LogSourceOf(SomeLogs()), output), kExitBadArguments) << focus.c_str();
                EXPECT_TRUE(output.out.empty()) << focus.c_str();
                EXPECT_TRUE(Contains(output.err, Format("--focus: {} is no bot to compare with: an oracle needs the real hand, a log position is a view", oracle))) << output.err.c_str();
            }
        }
    }

    TEST(ArenaCliTest, TheUsageSaysTheLogMode) {
        const String usage = ArenaUsage();
        EXPECT_TRUE(Contains(usage, "--logs=PATH"));
        EXPECT_TRUE(Contains(usage, "--check"));
        EXPECT_TRUE(Contains(usage, "ok<TAB>name or bad<TAB>name<TAB>reason"));
    }

    TEST(ArenaCliTest, CheckPrintsOneLinePerFileInNameOrderAndExitsOkWhenFilesAreBad) {
        ArenaCliOutput output;
        EXPECT_EQ(RunLogs({"--logs=folder", "--check"}, LogSourceOf(SomeLogs()), output), kExitOk);
        EXPECT_TRUE(output.err.empty());
        const String text(output.out.c_str());
        EXPECT_EQ(text.rfind("bad\ta/broken.jsonl\tunreadable: line 1: not JSON", 0), size_t{0}) << text;
        EXPECT_EQ(std::count(text.begin(), text.end(), '\n'), 3);
        EXPECT_NE(text.find("\nok\tm.jsonl\nok\tz/given.jsonl\n"), String::npos) << text;
    }

    TEST(ArenaCliTest, TheSummaryIsPrintedWithoutCheckAndDoesNotDependOnTheOrderOfTheSource) {
        Vector<LogFile> files = SomeLogs();
        ArenaCliOutput one;
        EXPECT_EQ(RunLogs({"--logs=folder"}, LogSourceOf(files), one), kExitOk);
        EXPECT_TRUE(Contains(one.out, "files read        3\n"));
        EXPECT_TRUE(Contains(one.out, "replayed          2\n"));
        EXPECT_TRUE(Contains(one.out, "matches           complete 1, abandoned 1\n"));
        EXPECT_TRUE(Contains(one.out, "  a/broken.jsonl: unreadable: line 1:"));
        eastl::reverse(files.begin(), files.end());
        ArenaCliOutput other;
        EXPECT_EQ(RunLogs({"--logs=folder"}, LogSourceOf(files), other), kExitOk);
        EXPECT_EQ(other.out, one.out);
    }

    TEST(ArenaCliTest, TheDifferencesOptionIsReadAndNeedsTheLogMode) {
        EXPECT_EQ(ArgsOf({"--logs=x"}).differences, kDefaultDifferences);
        EXPECT_EQ(ArgsOf({"--logs=x", "--differences=0"}).differences, 0);
        EXPECT_EQ(ArgsOf({"--differences=7", "--logs=x"}).differences, 7);
        EXPECT_NE(ErrorOf({"--differences=3"}).find("--differences needs --logs"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--differences=-1"}).find("--differences: Value -1 is outside the range [0, 2147483647]"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--differences=many"}).find("--differences: Invalid integer value 'many'"), String::npos);
        EXPECT_NE(ErrorOf({"--logs=x", "--differences"}).find("--differences: needs a value"), String::npos);
    }

    TEST(ArenaCliTest, TheUsageSaysWhatTheLogReportHolds) {
        const String usage = ArenaUsage();
        EXPECT_TRUE(Contains(usage, "--differences=N"));
        EXPECT_TRUE(Contains(usage, "the agreement of the people with the bots"));
        EXPECT_TRUE(Contains(usage, "the logged results by the level of the computers met"));
        EXPECT_TRUE(Contains(usage, "plays whole matches in threads"));
    }

    TEST(ArenaCliTest, TheLogReportFollowsTheSummaryAndTheThreadsDoNotChangeTheBytes) {
        ArenaCliOutput single;
        EXPECT_EQ(RunLogs({"--logs=folder", "--jobs=1"}, LogSourceOf(SomeLogs()), single), kExitOk);
        EXPECT_TRUE(single.err.empty());
        const String text(single.out.c_str());
        const size_t summary = text.find("Match logs\n");
        const size_t agreement = text.find("Agreement of the people with the bots");
        const size_t real = text.find("Real games by the level of the computers met");
        const size_t differences = text.find("Differences from normal:");
        EXPECT_EQ(summary, size_t{0});
        EXPECT_LT(summary, agreement);
        EXPECT_LT(agreement, real);
        EXPECT_LT(real, differences);
        for (const StringView jobs : {"--jobs=2", "--jobs=5", "--jobs=0"}) {
            ArenaCliOutput threaded;
            EXPECT_EQ(RunLogs({"--logs=folder", jobs}, LogSourceOf(SomeLogs()), threaded), kExitOk) << ToStd(jobs);
            EXPECT_EQ(threaded.out, single.out) << ToStd(jobs);
        }
    }

    TEST(ArenaCliTest, TheDifferencesOptionCapsTheListAndCheckPrintsNoReport) {
        ArenaCliOutput none;
        EXPECT_EQ(RunLogs({"--logs=folder", "--focus=easy", "--differences=0"}, LogSourceOf(SomeLogs()), none), kExitOk);
        EXPECT_TRUE(Contains(none.out, " listed (log order)\n"));
        EXPECT_TRUE(Contains(none.out, ", 0 listed"));
        EXPECT_FALSE(Contains(none.out, "--hand"));
        ArenaCliOutput one;
        EXPECT_EQ(RunLogs({"--logs=folder", "--focus=easy", "--differences=1"}, LogSourceOf(SomeLogs()), one), kExitOk);
        EXPECT_TRUE(Contains(one.out, ", 1 listed"));
        EXPECT_EQ(std::count(one.out.begin(), one.out.end(), '\n') - std::count(none.out.begin(), none.out.end(), '\n'), 2);
        ArenaCliOutput checked;
        EXPECT_EQ(RunLogs({"--logs=folder", "--check", "--differences=1"}, LogSourceOf(SomeLogs()), checked), kExitOk);
        EXPECT_FALSE(Contains(checked.out, "Agreement"));
    }

    TEST(ArenaCliTest, APathThatCannotBeReadIsExitOne) {
        const LogSource missing = [](StringView path) -> std::expected<Vector<LogFile>, String> { return std::unexpected(Format("cannot read \"{}\"", String(path.data(), path.size()))); };
        for (const bool check : {true, false}) {
            ArenaCliOutput output;
            Args args{"--logs=nowhere"};
            if (check) {
                args.push_back("--check");
            }
            EXPECT_EQ(RunLogs(args, missing, output), kExitCannotRead);
            EXPECT_TRUE(output.out.empty());
            EXPECT_EQ(output.err, "error: cannot read \"nowhere\"\n");
        }
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--logs=x"}, output), kExitCannotRead);
        EXPECT_TRUE(output.out.empty());
    }

    TEST(ArenaCliTest, BadLogArgumentsPrintTheErrorAndReadNothing) {
        bool read = false;
        const LogSource watching = [&read](StringView) -> std::expected<Vector<LogFile>, String> {
            read = true;
            return Vector<LogFile>{};
        };
        ArenaCliOutput output;
        EXPECT_EQ(RunLogs({"--logs=x", "--seeds=3"}, watching, output), kExitBadArguments);
        EXPECT_FALSE(read);
        EXPECT_TRUE(output.out.empty());
        EXPECT_TRUE(Contains(output.err, "--seeds cannot be used with --logs"));
    }

    TEST(ArenaCliTest, TableStatsParsesAndExcludesThePlayers) {
        const ArenaArgs parsed = ArgsOf({"--table-stats", "--first=10", "--seeds=5", "--jobs=2"});
        EXPECT_TRUE(parsed.tableStats);
        EXPECT_EQ(parsed.config.first, 10U);
        EXPECT_EQ(parsed.config.count, 5);
        EXPECT_EQ(parsed.config.jobs, 2);
        EXPECT_FALSE(ArgsOf({}).tableStats);
        for (const StringView other : {"--focus=normal", "--others=normal"}) {
            const String error = ErrorOf({"--table-stats", other});
            const StringView name = other.substr(0, other.find('='));
            EXPECT_NE(error.find("--table-stats"), String::npos) << error;
            EXPECT_NE(error.find(String(name)), String::npos) << error;
            EXPECT_FALSE(Parse({other, "--table-stats"}).has_value());
        }
        EXPECT_FALSE(Parse({"--table-stats", "--time"}).has_value());
        EXPECT_NE(ErrorOf({"--table-stats", "--logs=x"}).find("--table-stats cannot be used with --logs"), String::npos);
    }

    TEST(ArenaCliTest, TableStatsPrintsTheStatisticsAtAnyJobs) {
        ArenaCliOutput single;
        EXPECT_EQ(RunProgram(FewSeeds({"--table-stats"}), single), kExitOk);
        EXPECT_TRUE(Contains(single.out, "Table statistics: four normal seats, seeds 4000 .. 4002")) << single.out.c_str();
        EXPECT_FALSE(Contains(single.out, "Bot arena"));
        EXPECT_TRUE(single.err.empty());
        ArenaCliOutput threaded;
        EXPECT_EQ(RunProgram(FewSeeds({"--table-stats", "--jobs=3"}), threaded), kExitOk);
        EXPECT_EQ(threaded.out, single.out);
        EXPECT_TRUE(Contains(ArenaUsage(), "--table-stats"));
    }

}  // namespace BECore::Mahjong::Arena
