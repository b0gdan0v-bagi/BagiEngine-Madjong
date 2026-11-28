#include <BECore/Profiler/Profiler.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>

namespace BECore::Mahjong::Arena {

    namespace {

        using Args = Vector<StringView>;

        constexpr StringView kOneSeed = "--seeds=1";

        std::expected<ArenaArgs, String> Parse(const Args& args) {
            return ParseArenaArgs(Span<const StringView>(args.data(), args.size()));
        }

        int RunProgram(const Args& args, ArenaCliOutput& output) {
            return RunArenaCli(Span<const StringView>(args.data(), args.size()), output);
        }

        bool Contains(StringView text, StringView part) {
            return text.find(part) != StringView::npos;
        }

        bool Exists(const String& path) {
            return GetFileInfo(Path(path)).has_value();
        }

        String TraceArgument(const String& path) {
            return Format("--trace={}", path.c_str());
        }

    }  // namespace

    TEST(ArenaCliTraceTest, TheFlagIsReadAndAbsentByDefault) {
        const std::expected<ArenaArgs, String> plain = Parse({});
        ASSERT_TRUE(plain.has_value());
        EXPECT_FALSE(plain->trace.has_value());
        const std::expected<ArenaArgs, String> traced = Parse({"--trace=out/run.json"});
        ASSERT_TRUE(traced.has_value()) << traced.error().c_str();
        ASSERT_TRUE(traced->trace.has_value());
        EXPECT_EQ(*traced->trace, "out/run.json");
        EXPECT_TRUE(Contains(ArenaUsage(), "--trace=FILE"));
    }

    TEST(ArenaCliTraceTest, AnEmptyPathIsRefused) {
        ArenaCliOutput output;
        EXPECT_EQ(RunProgram({"--trace="}, output), kExitBadArguments);
        EXPECT_TRUE(Contains(output.err, "--trace")) << output.err.c_str();
        EXPECT_TRUE(output.out.empty());
    }

    TEST(ArenaCliTraceTest, ATracedRunPrintsTheSameReportAndWritesTheTrace) {
        const BECore::Tests::TestTempFolder folder("ArenaCliTrace");
        const String path = folder.PathOf("run.json");
        const String argument = TraceArgument(path);
        IProfilerBackend* const before = Profiler::GetPrimaryBackend();

        ArenaCliOutput plain;
        ASSERT_EQ(RunProgram({kOneSeed}, plain), kExitOk) << plain.err.c_str();
        ArenaCliOutput traced;
        ASSERT_EQ(RunProgram({kOneSeed, argument}, traced), kExitOk) << traced.err.c_str();

        EXPECT_EQ(Profiler::GetPrimaryBackend(), before);
        EXPECT_EQ(traced.out, plain.out);
        const String text = BECore::Tests::ReadFile(Path(path));
        const Tests::ParsedDoc trace(text);
        const JsonView events = Tests::Member(trace.Root(), "traceEvents");
        ASSERT_TRUE(events.IsArray());
#if BE_PROFILER
        for (const StringView zone : {"Arena::Seed", "Arena::Hand", "Arena::DiscardTurn", "Arena::ClaimWindow", "Computer::TableView", "Computer::DecideClaim"}) {
            EXPECT_TRUE(Contains(text, Format("\"name\":\"{}\"", zone))) << String(zone).c_str();
        }
        EXPECT_TRUE(traced.err.empty()) << traced.err.c_str();
#else
        EXPECT_TRUE(Contains(traced.err, "macos-profile")) << traced.err.c_str();
#endif
    }

    TEST(ArenaCliTraceTest, HelpAndABadArgumentWriteNoTrace) {
        const BECore::Tests::TestTempFolder folder("ArenaCliTrace");
        const String path = folder.PathOf("run.json");
        const String argument = TraceArgument(path);
        ArenaCliOutput help;
        EXPECT_EQ(RunProgram({"--help", argument}, help), kExitOk);
        EXPECT_TRUE(help.err.empty()) << help.err.c_str();
        ArenaCliOutput bad;
        EXPECT_EQ(RunProgram({"--seeds=0", argument}, bad), kExitBadArguments);
        EXPECT_FALSE(Exists(path));
    }

    TEST(ArenaCliTraceTest, ATraceThatCannotBeWrittenKeepsTheReport) {
        const BECore::Tests::TestTempFolder folder("ArenaCliTrace");
        const String path = folder.PathOf("missing/run.json");
        const String argument = TraceArgument(path);
        ArenaCliOutput plain;
        ASSERT_EQ(RunProgram({kOneSeed}, plain), kExitOk) << plain.err.c_str();
        ArenaCliOutput traced;
        EXPECT_EQ(RunProgram({kOneSeed, argument}, traced), kExitCannotWrite);
        EXPECT_EQ(traced.out, plain.out);
        EXPECT_TRUE(Contains(traced.err, path)) << traced.err.c_str();
    }

}  // namespace BECore::Mahjong::Arena
