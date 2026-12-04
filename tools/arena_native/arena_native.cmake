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

# prepare.py against fake arena scripts (no build needed); Python 3 standard library only
if(ENGINE_BUILD_TESTS AND Python3_FOUND)
    add_test(NAME MahjongArenaNative COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/arena_native_test.py)
    set_tests_properties(MahjongArenaNative PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS unit)
    set_property(TEST MahjongArenaNative APPEND PROPERTY LABELS tools)
elseif(ENGINE_BUILD_TESTS)
    message(WARNING "Python3 not found, the test MahjongArenaNative is not registered")
endif()
