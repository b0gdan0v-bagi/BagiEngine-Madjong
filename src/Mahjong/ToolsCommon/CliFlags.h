#pragma once

#include <BECore/Application/CommandLineDeserializer.h>

namespace BECore::Mahjong::Tools {

    /// What every tool's usage text says about the flags `ReadFlags` reads; a clause that fits "options (...):" and "Options: ...".
    inline constexpr StringView kFlagFormNote = "a value is written --name=value; the first of a repeated option wins; an argument that is no option is ignored, and a misspelt one is an error";

    /**
     * @brief Fills the reflected struct `flags` from the `--name` and `--name=value` arguments of a tool (`CommandLineDeserializer`).
     *
     * A field whose flag is not among `args` is left as it is, and of a repeated flag the first form wins. Returns the first error as
     * `<flag>: <message>` (the fields' errors in the order of the struct, then the misspelt flags), nullopt when there is none; the
     * fields that could be read are filled either way. An unknown `--` argument is an error only when it is near a field's flag: one far
     * from every flag, a positional word and a single-dash argument are ignored without a report.
     */
    template <typename Flags>
    [[nodiscard]] Optional<String> ReadFlags(Span<const StringView> args, Flags& flags) {
        Vector<String> arguments;
        arguments.reserve(args.size());
        for (const StringView argument : args) {
            arguments.emplace_back(argument.data(), argument.size());
        }
        CommandLine commandLine;
        commandLine.Set(Span<const String>(arguments.data(), arguments.size()));

        CommandLineDeserializer reader(commandLine);
        // Error, not Warn: a misspelt flag must stop a run, and the `range` attributes are checked only with the diagnostics on
        reader.SetDiagnostics(DiagnosticsMode::Error);
        flags.Deserialize(reader);
        reader.FinishLoad();
        if (!reader.HasErrors()) {
            return std::nullopt;
        }
        const DeserializeError& error = reader.GetErrors().front();
        return Format("{}: {}", error.path, error.errorMessage);
    }

}  // namespace BECore::Mahjong::Tools
