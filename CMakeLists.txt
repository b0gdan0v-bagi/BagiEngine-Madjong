# Mahjong
# Concrete IGame implementation (MahjongGame, the rules in Game/ and the scene glue in Components/ to come) and the BagiMahjong executable.

# Standalone build: the game in its own repository, the engine as the git submodule engine/.
# Inside the engine repository the engine is already set up by the root CMakeLists.txt and this block is skipped.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.31)
    project(BagiMahjong)
    include(${CMAKE_CURRENT_SOURCE_DIR}/engine/cmake/BagiEngine.cmake)
endif()

be_add_module(Mahjong LINK
    BECoreModule
    EventsModule
    GamesModule
    RoomClientModule
    SDLModule
)
be_add_game_reflection(MahjongModule)

# The bot arena, the EV analyzer and what they share (ToolsCommon) are plain C++ over the rules and hold the oracles, which look at
# every hand. They leave MahjongModule for a library of their own that only the three programs and MahjongTests link, so the game
# and the room server cannot reach an oracle: the build enforces "no peeking" for the tools folders. The three folders hold no
# BE_CLASS, so the game's reflection stays with MahjongModule. be_add_module has globbed them into MahjongModule; they move out here.
# The sources leave MahjongModule on every target, the web too, so the browser game carries no oracle; the library and the programs
# are not built for the web.
set(MAHJONG_TOOLS_REGEX "/src/Mahjong/(Arena|Analyzer|ToolsCommon)/")
get_target_property(MAHJONG_ALL_SOURCES MahjongModule SOURCES)
set(MAHJONG_TOOLS_SOURCES ${MAHJONG_ALL_SOURCES})
list(FILTER MAHJONG_TOOLS_SOURCES INCLUDE REGEX "${MAHJONG_TOOLS_REGEX}")
set(MAHJONG_GAME_SOURCES ${MAHJONG_ALL_SOURCES})
list(FILTER MAHJONG_GAME_SOURCES EXCLUDE REGEX "${MAHJONG_TOOLS_REGEX}")
set_property(TARGET MahjongModule PROPERTY SOURCES ${MAHJONG_GAME_SOURCES})

if(NOT ENGINE_TARGET_WEB)
    # What be_add_module does for a module (engine/cmake/BagiEngine.cmake); the include roots and the engine come through MahjongModule
    add_library(MahjongToolsModule STATIC ${MAHJONG_TOOLS_SOURCES})
    source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/src" PREFIX "Mahjong" FILES ${MAHJONG_TOOLS_SOURCES})
    set_target_properties(MahjongToolsModule PROPERTIES FOLDER "Modules")
    target_precompile_headers(MahjongToolsModule REUSE_FROM BECoreModule)
    be_force_include_pch(MahjongToolsModule)
    target_compile_definitions(MahjongToolsModule PRIVATE IMGUI_VULKAN_AVAILABLE=1 REFLECTION_GENERATED=1)
    target_link_libraries(MahjongToolsModule PUBLIC MahjongModule)
endif()

# The build id that every match log carries (src/Mahjong/BuildInfo.h): the short git hash, read now, at configure time, and given to
# BuildInfo.cpp alone so that nothing else recompiles. A commit made after this step shows only after the next `cmake --preset`.
set(MAHJONG_BUILD_ID unknown)
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE MAHJONG_GIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE MAHJONG_GIT_RESULT
    )
    if(MAHJONG_GIT_RESULT EQUAL 0 AND MAHJONG_GIT_HASH MATCHES "^[0-9a-f]+$")
        set(MAHJONG_BUILD_ID ${MAHJONG_GIT_HASH})
    endif()
endif()
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/Mahjong/BuildInfo.cpp PROPERTIES COMPILE_DEFINITIONS "MAHJONG_BUILD_ID=\"${MAHJONG_BUILD_ID}\"")

be_add_game_executable(BagiMahjong
    GAME_ROOT ${CMAKE_CURRENT_SOURCE_DIR}
    MODULES MahjongModule
)

# The command-line tools: plain programs with no window, no runtime and no content package. The rules are plain C++ in MahjongModule,
# the arena and the analyzer in MahjongToolsModule above; a program needs the engine core (BECoreModule) and nothing else.
function(mahjong_add_tool target source)
    add_executable(${target} ${source})
    set_target_properties(${target} PROPERTIES FOLDER "Tools")
    target_precompile_headers(${target} REUSE_FROM BECoreModule)
    be_force_include_pch(${target})
    target_compile_definitions(${target} PRIVATE IMGUI_VULKAN_AVAILABLE=1 REFLECTION_GENERATED=1)
    target_include_directories(${target} PRIVATE ${CMAKE_BINARY_DIR})
    be_link_engine(${target})
    target_link_libraries(${target} PRIVATE MahjongToolsModule)
    be_deploy_runtime_libs(${target})
    if(APPLE)
        set_target_properties(${target} PROPERTIES BUILD_RPATH "@executable_path" INSTALL_RPATH "@executable_path")
    endif()
endfunction()

# The bot arena (docs/bot-arena.md), the EV analyzer of one position (docs/ev-analyzer.md) and the claim charts over many hands
# (docs/charts-claims.md).
# Not built for the web: a plain add_executable would link a second wasm without the content package.
if(NOT ENGINE_TARGET_WEB)
    mahjong_add_tool(BagiMahjongArena tools/arena/main.cpp)
    mahjong_add_tool(BagiMahjongAnalyzer tools/analyzer/main.cpp)
    mahjong_add_tool(BagiMahjongCharts tools/charts/main.cpp)
endif()

# The room server of online play (README.md, "Online play, the server"): the headless program of the engine's server main with MahjongSeatedGame
# registered as `mahjong`; no window, no renderer, no Application. RoomServerModule exists only with ENGINE_WITH_REMOTE_CONTROL (sockets), so
# not for the web.
if(NOT ENGINE_TARGET_WEB AND TARGET RoomServerModule)
    be_add_headless_executable(BagiMahjongServer
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/tools/server/main.cpp
        LINK RoomServerModule RoomsModule RemoteControlModule MahjongModule
    )
    set_target_properties(BagiMahjongServer PROPERTIES FOLDER "Tools")
endif()

# QA (the scenario and replay entries, MahjongQaChecks) runs only when the owner says so: off by default, so ctest does not play it
option(MAHJONG_QA_TESTS "Register the QA ctest entries (BagiMahjongScenario.*, BagiMahjongQaReplay.*, MahjongQaChecks)" OFF)

if(ENGINE_BUILD_TESTS)
    file(GLOB MAHJONG_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    # WHOLE_ARCHIVE: MahjongGameTest starts the game through GameManager, which finds MahjongGame by its BE_CLASS registration only
    be_add_game_tests(MahjongTests
        SOURCES ${MAHJONG_TEST_SOURCES}
        LINK RoomsModule MahjongToolsModule
        WHOLE_ARCHIVE MahjongModule
    )
    # The repository root is the include root of the test helpers: they are included as <tests/Name.h>
    target_include_directories(MahjongTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    # Starts BagiMahjong with the control API and plays a hand and a match over WebSocket (ctest entry BagiMahjongControlSmoke);
    # without the control server (ENGINE_WITH_REMOTE_CONTROL=OFF) the smoke could never connect
    if(ENGINE_WITH_REMOTE_CONTROL)
        be_add_game_control_tests(BagiMahjong SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/tests/control_smoke.py)
        # The engine's 120 s is too short since the skin: the SDL software renderer of the headless game fills every feathered edge
        # and shadow ring of a rounded box on a slow path, a frame of a modal screen takes about 1 s in Debug (the table about 0.25 s) and
        # every request of the script takes a frame. The smoke takes about 320 s on a quiet Mac (Debug) and about 450 s while other builds
        # load all cores (the workers of the todo loop), hence the margin; raise it again if a slower machine needs more
        set_tests_properties(BagiMahjongControlSmoke PROPERTIES TIMEOUT 600)
        if(MAHJONG_QA_TESTS AND Python3_FOUND)
            # tests/scenarios/*.jsonl: each file is a ctest entry BagiMahjongScenario.<file> (bagi_play.py) and BagiMahjongQaReplay.<file>
            # (the same calls with the generic checks and tests/qa/invariants.py); a new file needs no edit here
            be_add_game_scenario_tests(BagiMahjong DIR ${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios INVARIANTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/qa/invariants.py)
            # The game started by bagi_play.py / bagi_qa.py runs in the folder of the executable and would save the match and the choices of
            # Setup under its saves/ (the owner's Continue); an empty BAGI_MAHJONG_SAVE_DIR switches saving off (src/Mahjong/Save/CLAUDE.md).
            # The same glob as the engine's, so a new file is covered at the next configure
            file(GLOB MAHJONG_SCENARIO_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/*.jsonl")
            foreach(SCENARIO_FILE IN LISTS MAHJONG_SCENARIO_FILES)
                get_filename_component(SCENARIO_NAME ${SCENARIO_FILE} NAME_WE)
                set_property(TEST BagiMahjongScenario.${SCENARIO_NAME} BagiMahjongQaReplay.${SCENARIO_NAME}
                    APPEND PROPERTY ENVIRONMENT "BAGI_MAHJONG_SAVE_DIR=")
            endforeach()
        endif()
    endif()

    # Starts BagiMahjongServer on a free port and plays hands from Python over real sockets (ctest entry BagiMahjongRoomSmoke), the model is
    # BagiRoomServerSmoke of the engine. Does not build the executable (a missing one is a skip, exit code 77). The TIMEOUT is that of
    # BagiMahjongControlSmoke (the todo workers load all cores, three scenarios play whole hands in Debug); the script ends itself
    # under it (SCRIPT_DEADLINE_SECONDS of rooms_smoke.py), so keep that constant below this number
    if(TARGET BagiMahjongServer AND Python3_FOUND)
        add_test(NAME BagiMahjongRoomSmoke COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/rooms_smoke.py --exe $<TARGET_FILE:BagiMahjongServer>)
        set_tests_properties(BagiMahjongRoomSmoke PROPERTIES
            SKIP_RETURN_CODE 77
            TIMEOUT 600
            LABELS smoke
            RESOURCE_LOCK bagi_room_server_smoke
            ENVIRONMENT "BAGI_ENGINE_DIR=${BAGI_ENGINE_DIR}"
        )
    endif()

    # The type rules of BECore/Types/CLAUDE.md as a check over the game's sources (raw std:: / eastl:: types, allocating calls:
    # engine/CI/scripts/check_types.py). CI/types_baseline.txt lists what other entries still own (std::function: callables-move-only;
    # file streams and directory iterators: engine-file-layer, engine-path-type); it only shrinks, a new hit or a line that is gone fails
    if(Python3_FOUND)
        add_test(NAME MahjongTypesCheck
            COMMAND ${Python3_EXECUTABLE} ${BAGI_ENGINE_DIR}/CI/scripts/check_types.py --root ${CMAKE_CURRENT_SOURCE_DIR}
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/CI/types_baseline.txt)

        # engine/CI/scripts/check_includes.py: the quoted include only for a .cpp and its own header, the rest <...> from an include root
        add_test(NAME MahjongIncludesCheck
            COMMAND ${Python3_EXECUTABLE} ${BAGI_ENGINE_DIR}/CI/scripts/check_includes.py --root ${CMAKE_CURRENT_SOURCE_DIR})

        # engine/CI/scripts/check_pool_strings.py: a text known in code is a named `_intern` constant, one text in one place
        add_test(NAME MahjongPoolStringsCheck
            COMMAND ${Python3_EXECUTABLE} ${BAGI_ENGINE_DIR}/CI/scripts/check_pool_strings.py --root ${CMAKE_CURRENT_SOURCE_DIR}
                --allowlist ${CMAKE_CURRENT_SOURCE_DIR}/CI/pool_strings_allowlist.txt)

        # no LOG_X(Format(...)) / LOG_X("..."_format(...)) in the game's sources: the Logger checks LOG_X("x {}", v) at compile time
        add_test(NAME MahjongLogCalls
            COMMAND ${CMAKE_COMMAND} -DPYTHON=${Python3_EXECUTABLE} -DCODEMOD=${BAGI_ENGINE_DIR}/tools/codemod/codemod.py
                -P ${CMAKE_CURRENT_SOURCE_DIR}/CI/check_log_calls.cmake)

        # The hygiene checks belong to the full test run; everyday work runs their scripts (.claude/rules/build-project.md, "Includes")
        set_tests_properties(MahjongTypesCheck MahjongIncludesCheck MahjongPoolStringsCheck MahjongLogCalls PROPERTIES LABELS extended)
    endif()

    # tools/collect_logs.py with a fake verifier and temp folders (no build needed); Python 3 standard library only
    if(Python3_FOUND)
        add_test(NAME MahjongCollectLogs COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/collect_logs_test.py)
        set_tests_properties(MahjongCollectLogs PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS unit)
    else()
        message(WARNING "Python3 not found, the test MahjongCollectLogs is not registered")
    endif()

    # tools/mahjong_tune.py: the CEM functions, the guards and `train` against a fake arena script (no build needed); standard library only
    if(Python3_FOUND)
        add_test(NAME MahjongTune COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mahjong_tune_test.py)
        set_tests_properties(MahjongTune PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS unit)
    else()
        message(WARNING "Python3 not found, the test MahjongTune is not registered")
    endif()

    # tests/qa: the invariants and the UI checks of the QA tools against real answers and hand-made trees (no game, no build); the runner turns a
    # skip (the engine checkout has no tools/qa) into 77, which a plain unittest run counts as success
    if(MAHJONG_QA_TESTS AND Python3_FOUND)
        add_test(NAME MahjongQaChecks COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/qa/run_tests.py
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(MahjongQaChecks PROPERTIES
            SKIP_RETURN_CODE 77
            TIMEOUT 60
            LABELS unit
            ENVIRONMENT "BAGI_ENGINE_DIR=${BAGI_ENGINE_DIR}"
        )
    elseif(MAHJONG_QA_TESTS)
        message(WARNING "Python3 not found, the test MahjongQaChecks is not registered")
    endif()
endif()
