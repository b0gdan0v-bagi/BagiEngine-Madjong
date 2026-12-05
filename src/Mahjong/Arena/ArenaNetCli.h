#pragma once

#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaNetRows.h>

namespace BECore::Mahjong::Arena {

    /// The player and the opponents when they are left out: the teacher of `docs/bot-net.md`, level 8 without the network.
    inline constexpr StringView kDefaultNetPlayer = "8:classicNet=0";

    struct NetArgs {
        NetRowsConfig config;
        /// The file that is written.
        String out;
        /// With a file of rows here nothing is played: `config.player` is the network and `out` takes its outputs.
        Optional<String> evaluate;
        /// Nothing is played: `config.player` is the network and `out` takes its packed form.
        bool pack = false;
        bool help = false;
    };

    [[nodiscard]] String NetUsage();

    /// Reads the arguments (without the name of the program); the options are `NetUsage()`. A bad one is an error text that names it.
    [[nodiscard]] std::expected<NetArgs, String> ParseNetArgs(Span<const StringView> args);

    /// The whole program: the exit codes are the arena's. What it makes goes to the file of `--out`, one line about it to `output.out`.
    [[nodiscard]] int RunNetCli(Span<const StringView> args, ArenaCliOutput& output);

}  // namespace BECore::Mahjong::Arena
