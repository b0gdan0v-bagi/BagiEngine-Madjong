// BagiMahjongArenaNativeTool: the build-time generator of BagiMahjongArenaNative (arena_native.cmake). It loads what holds formulas in a
// run of the arena (the classic score table, every shipped preset, the preset files of --preset-file and the profile files of the players
// of --player) and writes the C++ of every program of the pool to the file of --emit-native-programs. A formula it did not load runs in
// the interpreter, with the same answers.
#include <BECore/Application/CommandLine.h>
#include <BECore/Values/Programs/Native/NativeProgramsFlags.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <cstdio>

namespace {

    constexpr BECore::StringView kPresetFilePrefix = "--preset-file=";
    constexpr BECore::StringView kPlayerPrefix = "--player=";
    constexpr BECore::StringView kContentSet = "mahjong-arena";

    int Fail(BECore::StringView message) {
        const BECore::String line = BECore::Format("BagiMahjongArenaNativeTool: {}\n", message);
        std::fwrite(line.data(), 1, line.size(), stderr);
        return 1;
    }

    /// The flag the engine reads, with its file or without one (the engine says what is missing)
    bool IsEmitArgument(BECore::StringView argument) {
        return argument.substr(0, argument.find('=')) == BECore::kEmitNativeProgramsFlag;
    }

    /// Loads the formulas of what the argument names; what is wrong with it, if anything
    BECore::Optional<BECore::String> Load(BECore::StringView argument) {
        if (argument.starts_with(kPresetFilePrefix)) {
            const auto preset = BECore::Mahjong::Tools::ResolveRulesOption(argument.substr(kPresetFilePrefix.size()));
            if (!preset.has_value()) {
                return BECore::Format("{}{}", kPresetFilePrefix, preset.error());
            }
            return std::nullopt;
        }
        if (argument.starts_with(kPlayerPrefix)) {
            const auto player = BECore::Mahjong::Arena::ParseArenaPlayer(argument.substr(kPlayerPrefix.size()));
            if (!player.has_value()) {
                return BECore::Format("{}{}", kPlayerPrefix, player.error());
            }
            return std::nullopt;
        }
        return BECore::Format("unknown argument \"{}\" (the arguments are {}<file>, {}<level>@<path> and {}=<file>)", argument, kPresetFilePrefix, kPlayerPrefix, BECore::kEmitNativeProgramsFlag);
    }

}  // namespace

int main(int argc, char** argv) {
    if (BECore::Mahjong::ClassicScoreTable() == nullptr || BECore::Mahjong::ShippedRulePresets().empty()) {
        return Fail("the shipped rules do not read");
    }
    BECore::Vector<BECore::String> arguments;
    for (int index = 1; index < argc; ++index) {
        arguments.emplace_back(argv[index]);
        if (IsEmitArgument(arguments.back())) {
            continue;
        }
        if (const BECore::Optional<BECore::String> problem = Load(arguments.back())) {
            return Fail(*problem);
        }
    }
    BECore::CommandLine line;
    line.Set(arguments);
    const auto emitted = BECore::EmitNativeProgramsIfAsked(line, BECore::NativeCodegenOptions{kContentSet});
    if (!emitted.has_value()) {
        return Fail(BECore::Format("needs {}=<file>", BECore::kEmitNativeProgramsFlag));
    }
    if (emitted->exitCode != 0) {
        return Fail(emitted->message);
    }
    std::printf("BagiMahjongArenaNativeTool: %s\n", emitted->message.c_str());
    return 0;
}
