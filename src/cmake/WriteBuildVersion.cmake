cmake_minimum_required(VERSION 3.16)

set(speedcrunch_source_revision "${SPEEDCRUNCH_SOURCE_REVISION}")
set(speedcrunch_source_state "unknown")
if(speedcrunch_source_revision STREQUAL "" AND GIT_EXECUTABLE)
    get_filename_component(source_root "${CMAKE_CURRENT_LIST_DIR}/../.." REALPATH)
    set(ENV{GIT_OPTIONAL_LOCKS} 0)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --show-toplevel
        WORKING_DIRECTORY "${source_root}"
        OUTPUT_VARIABLE git_root OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(git_root STREQUAL source_root)
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --verify HEAD
            WORKING_DIRECTORY "${source_root}"
            OUTPUT_VARIABLE speedcrunch_source_revision
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT speedcrunch_source_revision STREQUAL "")
            execute_process(COMMAND "${GIT_EXECUTABLE}" diff --quiet HEAD --
                WORKING_DIRECTORY "${source_root}"
                RESULT_VARIABLE git_changes ERROR_QUIET)
            if(git_changes STREQUAL "0")
                set(speedcrunch_source_state "clean")
            elseif(git_changes STREQUAL "1")
                set(speedcrunch_source_state "dirty")
            endif()
        endif()
    endif()
endif()

if(speedcrunch_source_revision STREQUAL "")
    set(speedcrunch_source_revision "unknown")
    set(speedcrunch_source_revision_short "unknown")
else()
    string(TOLOWER "${speedcrunch_source_revision}" speedcrunch_source_revision)
    string(SUBSTRING "${speedcrunch_source_revision}" 0 8 speedcrunch_source_revision_short)
endif()

file(READ "${CMAKE_CURRENT_LIST_DIR}/../core/buildversion.h.in" version_template)
string(CONFIGURE "${version_template}" version_header @ONLY)
if(EXISTS "${BUILDVERSION_HEADER}")
    file(READ "${BUILDVERSION_HEADER}" previous_header)
endif()
if(NOT version_header STREQUAL "${previous_header}")
    file(WRITE "${BUILDVERSION_HEADER}.tmp" "${version_header}")
    file(RENAME "${BUILDVERSION_HEADER}.tmp" "${BUILDVERSION_HEADER}")
endif()
