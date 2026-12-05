#include "ArenaNetCli.h"

#include <BECore/File/File.h>
#include <Generated/ArenaNetFlags.gen.hpp>
#include <Mahjong/Arena/ArenaNetFlags.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/ToolsCommon/CliFlags.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr StringView kOutOption = "--out";
        constexpr StringView kEvaluateOption = "--evaluate";
        constexpr StringView kPackOption = "--pack";
        constexpr StringView kPlayerOption = "--player";
        constexpr StringView kOthersOption = "--others";
        constexpr StringView kTeacherOption = "--teacher";

        std::expected<ArenaPlayer, String> PlayerOf(StringView option, StringView spec) {
            std::expected<ArenaPlayer, String> player = ParseArenaPlayer(spec);
            if (!player.has_value()) {
                return std::unexpected(Format("{}: {}", option, player.error()));
            }
            return player;
        }

        /// Writes the output of the network for every row of a file, `int32_t` after `int32_t`: what `tools/net` compares its own with.
        std::expected<int64_t, String> EvaluateRows(const ComputerNet& net, StringView rowsPath, File& out) {
            const std::expected<Vector<uint8_t>, String> rows = ReadFileBytes(rowsPath);
            if (!rows.has_value()) {
                return std::unexpected(rows.error());
            }
            if (rows->size() < kNetRowsHeaderSize || (rows->size() - kNetRowsHeaderSize) % kNetRowSize != 0 || std::memcmp(rows->data(), kNetRowsMagic.data(), kNetRowsMagic.size()) != 0) {
                return std::unexpected(Format("\"{}\" is no file of rows of this program", rowsPath));
            }
            int64_t count = 0;
            for (size_t row = kNetRowsHeaderSize; row < rows->size(); row += kNetRowSize, ++count) {
                NetInput input;
                std::memcpy(input.planes.data(), rows->data() + row, input.planes.size());
                std::memcpy(input.scalars.data(), rows->data() + row + input.planes.size(), input.scalars.size());
                const NetOutput output = net.Evaluate(input);
                if (const std::expected<void, String> written = out.Write(output.data(), sizeof(output)); !written.has_value()) {
                    return std::unexpected(written.error());
                }
            }
            return count;
        }

        int Failed(ArenaCliOutput& output, const String& error) {
            output.err = Format("error: {}\n", error);
            return kExitRefusedAction;
        }

        /// Writes nothing when the network cannot be packed.
        int WritePacked(const ComputerNet& net, StringView path, ArenaCliOutput& output) {
            const std::expected<Vector<uint8_t>, String> bytes = net.Pack();
            if (!bytes.has_value()) {
                return Failed(output, bytes.error());
            }
            if (const std::expected<void, String> written = WriteFileAtomically(path, Span<const uint8_t>(bytes->data(), bytes->size())); !written.has_value()) {
                return Failed(output, written.error());
            }
            output.out = Format("bytes {}\n", bytes->size());
            return kExitOk;
        }

    }  // namespace

    String NetUsage() {
        return Format("usage: BagiMahjongNet --out=FILE [options]\n"
                      "\n"
                      "Plays hands and writes the decisions of a player as rows of bytes, what a network learns from; --evaluate and --pack\n"
                      "play nothing (docs/bot-net.md).\n"
                      "\n"
                      "options:\n"
                      "  --out=FILE      the file written: the rows, the outputs of --evaluate or the network of --pack; needed\n"
                      "  --player=SPEC   whose decisions are written: a player of BagiMahjongArena, no random and no oracle; default {player}\n"
                      "  --others=SPEC   the three other seats; default {player}\n"
                      "  --teacher=SPEC  a player that answers every written decision too, without playing\n"
                      "  --all-seats     the player sits on every seat and a seed is one hand; else a seed is a hand per seat against the others\n"
                      "  --sample        the player, a network, draws its action by its chances instead of taking the best one\n"
                      "  --first=N       the first seed; default {first}\n"
                      "  --seeds=COUNT   the number of seeds (at most {maxSeeds}); default {seeds}\n"
                      "  --jobs=N        N threads (1 to {maxJobs}; 0 is one per core); the same bytes whatever N is; default {jobs}\n"
                      "  --evaluate=FILE plays nothing: writes the outputs of the network of --player for the rows of FILE\n"
                      "  --pack          plays nothing: writes the network of --player in the packed 8-bit form (docs/bot-net.md, \"Eight bits\")\n"
                      "  --help          this text\n"
                      "\n"
                      "exit code: {ok} done, {refused} a hand was refused by the rules or a file could not be read or written, {bad} bad arguments.\n",
                      FormatArg("player", kDefaultNetPlayer), FormatArg("first", kDefaultFirstSeed), FormatArg("maxSeeds", kMaxSeeds), FormatArg("seeds", kDefaultSeedCount),
                      FormatArg("maxJobs", kMaxJobs), FormatArg("jobs", kDefaultJobs), FormatArg("ok", kExitOk), FormatArg("refused", kExitRefusedAction), FormatArg("bad", kExitBadArguments));
    }

    std::expected<NetArgs, String> ParseNetArgs(Span<const StringView> args) {
        ArenaNetFlags flags;
        const Optional<String> error = Tools::ReadFlags(args, flags);
        NetArgs parsed;
        if (flags._help) {
            parsed.help = true;
            return parsed;
        }
        if (error.has_value()) {
            return std::unexpected(*error);
        }
        if (!flags._out.has_value() || flags._out->empty()) {
            return std::unexpected(Format("{} is needed: the file to write", kOutOption));
        }
        parsed.out = *flags._out;
        std::expected<ArenaPlayer, String> player = PlayerOf(kPlayerOption, flags._player);
        if (!player.has_value()) {
            return std::unexpected(player.error());
        }
        std::expected<ArenaPlayer, String> others = PlayerOf(kOthersOption, flags._others);
        if (!others.has_value()) {
            return std::unexpected(others.error());
        }
        parsed.config.player = eastl::move(*player);
        parsed.config.others = eastl::move(*others);
        if (flags._teacher.has_value()) {
            std::expected<ArenaPlayer, String> teacher = PlayerOf(kTeacherOption, *flags._teacher);
            if (!teacher.has_value()) {
                return std::unexpected(teacher.error());
            }
            parsed.config.teacher = eastl::move(*teacher);
        }
        parsed.config.allSeats = flags._allSeats;
        parsed.config.sample = flags._sample;
        parsed.config.first = flags._first;
        parsed.config.count = flags._seeds;
        parsed.config.jobs = Tools::ResolveJobs(flags._jobs);
        parsed.evaluate = flags._evaluate;
        parsed.pack = flags._pack;
        if (parsed.evaluate.has_value() && parsed.pack) {
            return std::unexpected(Format("{} and {} are two runs: give one of them", kEvaluateOption, kPackOption));
        }
        if ((parsed.evaluate.has_value() || parsed.pack) && !parsed.config.player.net) {
            return std::unexpected(Format("{} asks a network: give it in {}=net:FILE", parsed.pack ? kPackOption : kEvaluateOption, kPlayerOption));
        }
        if (String problem = ValidateNetRowsConfig(parsed.config); !problem.empty()) {
            return std::unexpected(eastl::move(problem));
        }
        return parsed;
    }

    int RunNetCli(Span<const StringView> args, ArenaCliOutput& output) {
        const std::expected<NetArgs, String> parsed = ParseNetArgs(args);
        if (!parsed.has_value()) {
            output.err = Format("error: {}\n\n{}", parsed.error(), NetUsage());
            return kExitBadArguments;
        }
        if (parsed->help) {
            output.out = NetUsage();
            return kExitOk;
        }
        if (parsed->pack) {
            return WritePacked(*parsed->config.player.net, parsed->out, output);
        }
        std::expected<File, String> file = File::Open(parsed->out, FileMode::Write);
        if (!file.has_value()) {
            return Failed(output, file.error());
        }
        if (parsed->evaluate.has_value()) {
            const std::expected<int64_t, String> rows = EvaluateRows(*parsed->config.player.net, *parsed->evaluate, *file);
            if (!rows.has_value()) {
                return Failed(output, rows.error());
            }
            output.out = Format("rows {}\n", *rows);
        } else {
            const std::expected<NetRowsResult, String> result = WriteNetRows(parsed->config, [&](Span<const uint8_t> bytes) {
                const std::expected<void, String> written = file->Write(bytes.data(), bytes.size());
                return written.has_value() ? String() : written.error();
            });
            if (!result.has_value()) {
                return Failed(output, result.error());
            }
            output.out = Format("hands {} rows {} points {}\n", result->hands, result->rows, result->points);
        }
        if (const std::expected<void, String> closed = file->Close(); !closed.has_value()) {
            return Failed(output, closed.error());
        }
        return kExitOk;
    }

}  // namespace BECore::Mahjong::Arena
