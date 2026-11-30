#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <Mahjong/Analyzer/AnalyzerCli.h>

namespace BECore::Mahjong::Analyzer {

    /**
     * @brief The options of `BagiMahjongAnalyzer` as typed, read by `Tools::ReadFlags`: a field is the flag of its name.
     *
     * The order of the fields is that of `AnalyzerUsage` and picks the error that is shown. An empty `Optional` is an option that was
     * not given, which the refused combinations go by; an empty path is a source that was not given.
     */
    struct AnalyzerFlags {
        BE_CLASS(AnalyzerFlags)

        BE_REFLECT_FIELD String _log;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(1, 2147483647)) Optional<int> _hand;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 2147483647)) Optional<int> _action;
        /// The literals are the first and the last seat, `kSeatCount - 1` (an attribute takes numbers only, here and below).
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 3)) Optional<Seat> _seat;
        BE_REFLECT_FIELD String _position;
        /// Given with an empty value too: it is refused, not the classic.
        BE_REFLECT_FIELD Optional<String> _rules;
        /// The literals are `kMinWorlds` and `kMaxWorlds`.
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(1, 1000000)) int _worlds = kDefaultWorlds;
        BE_REFLECT_FIELD uint32_t _seed = kDefaultSeed;
        /// The literals are 0 and `kMaxJobs`.
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 256)) int _jobs = kDefaultJobs;
        BE_REFLECT_FIELD bool _json = false;
        BE_REFLECT_FIELD bool _help = false;
    };

}  // namespace BECore::Mahjong::Analyzer
