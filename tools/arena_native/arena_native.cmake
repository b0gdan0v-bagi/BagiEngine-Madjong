# BagiMahjongArenaNative: the bot arena linked with the C++ of the rule formulas, for a run of hours. Neither target is in a default build.
# The generator runs while the target builds, so the rules and players of a run reach it through these two cache lists, set at configure
# time. A list that names other files, and a named file that changed, run it again; every shipped preset is in the file whatever they hold.
set(MAHJONG_ARENA_NATIVE_RULES "" CACHE STRING "Rule preset files whose formulas BagiMahjongArenaNative links as C++ (a list of absolute paths)")
set(MAHJONG_ARENA_NATIVE_PLAYERS "" CACHE STRING "Players of a profile file whose formulas BagiMahjongArenaNative links as C++ (a list of <level>@<absolute path>)")

mahjong_add_tool(BagiMahjongArenaNativeTool tools/arena_native/generator.cpp)
mahjong_add_tool(BagiMahjongArenaNative tools/arena/main.cpp)
set_target_properties(BagiMahjongArenaNativeTool BagiMahjongArenaNative PROPERTIES EXCLUDE_FROM_ALL TRUE)

set(MAHJONG_ARENA_NATIVE_ARGS "")
set(MAHJONG_ARENA_NATIVE_INPUTS "")
foreach(RULES_FILE IN LISTS MAHJONG_ARENA_NATIVE_RULES)
    list(APPEND MAHJONG_ARENA_NATIVE_ARGS "--preset-file=${RULES_FILE}")
    list(APPEND MAHJONG_ARENA_NATIVE_INPUTS "${RULES_FILE}")
endforeach()
foreach(PLAYER IN LISTS MAHJONG_ARENA_NATIVE_PLAYERS)
    list(APPEND MAHJONG_ARENA_NATIVE_ARGS "--player=${PLAYER}")
    string(REGEX REPLACE "^[^@]*@" "" PLAYER_FILE "${PLAYER}")
    list(APPEND MAHJONG_ARENA_NATIVE_INPUTS "${PLAYER_FILE}")
endforeach()
be_add_native_programs(BagiMahjongArenaNative
    GENERATOR BagiMahjongArenaNativeTool
    ARGS ${MAHJONG_ARENA_NATIVE_ARGS}
    DEPENDS ${MAHJONG_ARENA_NATIVE_INPUTS}
)
