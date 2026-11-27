// BagiMahjongAnalyzer: the expected points of every legal action of one position (docs/ev-analyzer.md). All the work is in
// src/Mahjong/Analyzer/AnalyzerCli; this file only hands over the arguments, reads the files and writes the streams.
#include <BECore/File/File.h>
#include <Mahjong/Analyzer/AnalyzerCli.h>
#include <cstdio>

namespace {

    /// One `fread` of the standard input.
    constexpr size_t kStdinChunkBytes = 4096;

    std::expected<BECore::String, BECore::String> ReadFile(BECore::StringView path) {
        if (path == BECore::Mahjong::Analyzer::kStandardInputName) {
            BECore::String text;
            char chunk[kStdinChunkBytes];
            for (size_t count = std::fread(chunk, 1, sizeof(chunk), stdin); count > 0; count = std::fread(chunk, 1, sizeof(chunk), stdin)) {
                text.append(chunk, count);
            }
            return text;
        }
        std::expected<BECore::String, BECore::String> text = BECore::ReadTextFile(path);
        if (!text) {
            return std::unexpected(BECore::String("cannot read the file \"") + BECore::String(path.data(), path.size()) + "\"");
        }
        return text;
    }

}  // namespace

int main(int argc, char** argv) {
    BECore::Vector<BECore::StringView> args;
    for (int index = 1; index < argc; ++index) {
        args.push_back(argv[index]);
    }
    BECore::Mahjong::Analyzer::AnalyzerCliOutput output;
    const int code = BECore::Mahjong::Analyzer::RunAnalyzerCli(args, ReadFile, output);
    std::fwrite(output.out.data(), 1, output.out.size(), stdout);
    std::fwrite(output.err.data(), 1, output.err.size(), stderr);
    return code;
}
