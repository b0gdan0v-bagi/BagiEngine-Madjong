#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <Mahjong/Arena/ArenaNetCli.h>

namespace BECore::Mahjong::Arena {

    /// The options of `BagiMahjongNet` as typed, read by `Tools::ReadFlags`: a field is the flag of its name.
    struct ArenaNetFlags {
        BE_CLASS(ArenaNetFlags)

        BE_REFLECT_FIELD Optional<String> _out;
        BE_REFLECT_FIELD Optional<String> _evaluate;
        BE_REFLECT_FIELD bool _pack = false;
        BE_REFLECT_FIELD String _player{kDefaultNetPlayer};
        BE_REFLECT_FIELD String _others{kDefaultNetPlayer};
        BE_REFLECT_FIELD Optional<String> _teacher;
        BE_REFLECT_FIELD bool _allSeats = false;
        BE_REFLECT_FIELD bool _sample = false;
        BE_REFLECT_FIELD uint32_t _first = kDefaultFirstSeed;
        BE_REFLECT_FIELD int _seeds = kDefaultSeedCount;
        /// The literals are 0 and `kMaxJobs` (an attribute takes numbers only).
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 256)) int _jobs = kDefaultJobs;
        BE_REFLECT_FIELD bool _help = false;
    };

}  // namespace BECore::Mahjong::Arena
