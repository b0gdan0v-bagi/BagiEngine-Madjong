#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <Mahjong/Arena/ArenaCli.h>

namespace BECore::Mahjong::Arena {

    /**
     * @brief The options of `BagiMahjongArena` as typed, read by `Tools::ReadFlags`: a field is the flag of its name.
     *
     * The order of the fields is that of `ArenaUsage` and picks the error that is shown. An empty `Optional` is an option that was not
     * given, which the refused combinations go by. `_seeds` has no range: `ValidateArenaConfig` has the sentences for it.
     */
    struct ArenaFlags {
        BE_CLASS(ArenaFlags)

        BE_REFLECT_FIELD Optional<String> _focus;
        BE_REFLECT_FIELD Optional<String> _others;
        /// Given with an empty value too: it is refused, not the classic.
        BE_REFLECT_FIELD Optional<String> _rules;
        /// Like `_rules`: an empty value is refused.
        BE_REFLECT_FIELD Optional<String> _compareRules;
        /// Like `_rules`: an empty value is refused.
        BE_REFLECT_FIELD Optional<String> _matrix;
        BE_REFLECT_FIELD Optional<uint32_t> _first;
        BE_REFLECT_FIELD Optional<int> _seeds;
        /// The literals are 0 and `kMaxJobs` (an attribute takes numbers only).
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 256)) int _jobs = kDefaultJobs;
        BE_REFLECT_FIELD bool _time = false;
        /// Given with an empty path too: it is the log mode that `--logs=` asks for.
        BE_REFLECT_FIELD Optional<String> _logs;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 2147483647)) Optional<int> _differences;
        BE_REFLECT_FIELD bool _check = false;
        BE_REFLECT_FIELD bool _tableStats = false;
        BE_REFLECT_FIELD bool _planStudy = false;
        BE_REFLECT_FIELD bool _planFailures = false;
        /// The literals are 0 and `kPlanFromDiscardMax`.
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 24)) Optional<int> _classesAt;
        BE_REFLECT_FIELD bool _json = false;
        BE_REFLECT_FIELD Optional<String> _trace;
        BE_REFLECT_FIELD bool _help = false;
    };

}  // namespace BECore::Mahjong::Arena
