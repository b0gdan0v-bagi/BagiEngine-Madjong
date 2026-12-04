// BagiMahjongArena: plays the computer players with no window and prints a table with intervals (docs/bot-arena.md), or reads a folder of
// match logs (--logs); --trace=<file> records the run for the profiler. All the work is in src/Mahjong/Arena/ArenaCli; this file only
// hands over the arguments, reads the log files, names the main thread and writes the streams.
// It is the main of BagiMahjongArenaNative too, which links the C++ of the rule formulas (tools/arena_native): there --interpreted turns
// those functions off, and stderr says which way the run went.
#include <BECore/Application/CommandLine.h>
#include <BECore/File/File.h>
#include <BECore/Values/Programs/Native/NativePrograms.h>
#include <BECore/Values/Programs/Native/NativeProgramsFlags.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <cstdio>

namespace {

    constexpr BECore::StringView kLogExtension = ".jsonl";

    BECore::String Quoted(BECore::StringView path) {
        return BECore::Format("\"{}\"", path);
    }

    std::expected<BECore::Mahjong::Arena::LogFile, BECore::String> ReadLogFile(const BECore::Path& file, BECore::StringView name) {
        std::expected<BECore::String, BECore::String> text = BECore::ReadTextFile(file);
        if (!text) {
            return std::unexpected(BECore::Format("cannot read the file {}", Quoted(file)));
        }
        return BECore::Mahjong::Arena::LogFile{BECore::String(name), eastl::move(*text)};
    }

    /// The `*.jsonl` files under `path` (names relative to it, `/` separated; the caller sorts), or the one file `path` names.
    std::expected<BECore::Vector<BECore::Mahjong::Arena::LogFile>, BECore::String> ReadLogFiles(BECore::StringView path) {
        const BECore::Path root(path);
        BECore::Vector<BECore::Mahjong::Arena::LogFile> files;
        const BECore::Optional<BECore::FileInfo> info = BECore::GetFileInfo(root);
        if (info && info->kind == BECore::FileKind::File) {
            std::expected<BECore::Mahjong::Arena::LogFile, BECore::String> file = ReadLogFile(root, root.Filename());
            if (!file.has_value()) {
                return std::unexpected(file.error());
            }
            files.push_back(std::move(*file));
            return files;
        }
        if (!info || info->kind != BECore::FileKind::Directory) {
            return std::unexpected(BECore::Format("cannot read {}: it is no file or folder", Quoted(root)));
        }
        // The walk lists in the OS's order: sorted, so that the first unreadable file is the same one on every system
        BECore::Vector<BECore::String> names;
        const auto walked = BECore::WalkDirectory(root, BECore::WalkMode::Tree, [&names](BECore::StringView relative, BECore::FileKind kind) {
            if (kind == BECore::FileKind::File && BECore::Path(relative).Extension().View() == kLogExtension) {
                names.push_back(BECore::String(relative));
            }
            return true;
        });
        if (!walked) {
            return std::unexpected(BECore::Format("cannot read {}: {}", Quoted(root), walked.error()));
        }
        std::sort(names.begin(), names.end());
        for (const BECore::String& name : names) {
            std::expected<BECore::Mahjong::Arena::LogFile, BECore::String> file = ReadLogFile(root / name, name);
            if (!file.has_value()) {
                return std::unexpected(file.error());
            }
            files.push_back(std::move(*file));
        }
        return files;
    }

    void ApplyFormulaFlags(BECore::Span<const BECore::StringView> args) {
        BECore::Vector<BECore::String> arguments;
        for (const BECore::StringView argument : args) {
            arguments.emplace_back(argument.data(), argument.size());
        }
        BECore::CommandLine line;
        line.Set(arguments);
        BECore::ApplyNativeProgramsFlags(line);
    }

    /// Only a program that links generated formulas says it, and on stderr, so that the report stays byte for byte the interpreter's.
    /// tools/arena_native/prepare.py reads the line: change both together.
    void WriteFormulasLine() {
        if (!BECore::NativePrograms::HasGeneratedCode()) {
            return;
        }
        if (!BECore::NativePrograms::IsEnabled()) {
            std::fputs("formulas: interpreted (--interpreted)\n", stderr);
            return;
        }
        const BECore::NativeProgramCounts counts = BECore::NativePrograms::Counts();
        const BECore::String line = BECore::Format("formulas: compiled, {} bound, {} missed\n", counts.bound, counts.missed);
        std::fwrite(line.data(), 1, line.size(), stderr);
    }

}  // namespace

int main(int argc, char** argv) {
    BE_PROFILE_THREAD_ORDER("Main", 0);
    BECore::Vector<BECore::StringView> args;
    for (int index = 1; index < argc; ++index) {
        args.push_back(argv[index]);
    }
    // Before the arena loads a formula, so that one with no function is known as a miss
    ApplyFormulaFlags(args);
    BECore::Mahjong::Arena::ArenaCliOutput output;
    const int code = BECore::Mahjong::Arena::RunArenaCli(args, ReadLogFiles, output);
    std::fwrite(output.out.data(), 1, output.out.size(), stdout);
    std::fwrite(output.err.data(), 1, output.err.size(), stderr);
    WriteFormulasLine();
    return code;
}
