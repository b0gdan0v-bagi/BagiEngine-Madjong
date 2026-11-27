# The engine's log codemod as a check of the game's sources. The tool takes one --root per run and has no exclude option, and the game root
# holds the engine submodule, so this script makes one check of the game's folders: cmake -P CI/check_log_calls.cmake
cmake_minimum_required(VERSION 3.31)

get_filename_component(game_root "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
find_program(PYTHON NAMES python3 python REQUIRED)
if(NOT DEFINED CODEMOD)
    set(CODEMOD "${game_root}/engine/tools/codemod/codemod.py")
endif()

set(failed_folders)
set(rewrite_commands)
foreach(folder IN ITEMS src tests tools)
    message(STATUS "Log calls check: ${folder}")
    execute_process(COMMAND "${PYTHON}" "${CODEMOD}" --root ${folder} --family log --fail-on-change
        WORKING_DIRECTORY "${game_root}"
        RESULT_VARIABLE result)
    if(NOT result STREQUAL "0")
        list(APPEND failed_folders ${folder})
        string(APPEND rewrite_commands "\n  ${PYTHON} ${CODEMOD} --root ${folder} --family log")
    endif()
endforeach()

if(failed_folders)
    list(JOIN failed_folders ", " failed_names)
    message(FATAL_ERROR "Log calls check failed in: ${failed_names}. Rewrite from ${game_root}, then build:${rewrite_commands}")
endif()
