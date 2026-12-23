# Writes OUT, a header defining KODAMA_VERSION as git describe --tags names
# the commit in SRC (e.g. 0.4.1, or 0.4.1-3-g54ab138 after it), like the
# installers' file names, with -dirty after it when the files git tracks
# have changes not committed yet: a build of those isn't the commit it
# names. Changes inside a submodule's own files and files git doesn't track
# don't count. Run on every build, so it's never a stale one; the file is
# only rewritten when the version changes, so nothing is rebuilt otherwise.
#
# Also KODAMA_VERSION_NUMBERS, the version as the four numbers Windows
# shows in a program's properties: the tag's three and how many commits
# came after it, e.g. 0,4,1,3. A beta's (0.6.0-beta.1) are the same as its
# finished version's, 0,6,0,0: only the text says it's a beta. 0,0,0,0 when
# there's no tag to read.
# resources/kodama.rc includes it too, so it has no C++ in it.
#
#   cmake -DSRC=<source dir> -DOUT=<header> -P version.cmake
execute_process(COMMAND git describe --tags
                WORKING_DIRECTORY "${SRC}"
                OUTPUT_VARIABLE version
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
string(REGEX REPLACE "^v" "" version "${version}")

set(numbers "0,0,0,0")
if(version MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)(-beta\\.[0-9]+)?(-([0-9]+)-g[0-9a-f]+)?$")
    set(after "${CMAKE_MATCH_6}")
    if(NOT after)
        set(after 0)
    endif()
    set(numbers "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3},${after}")
endif()

if(version)
    execute_process(COMMAND git status --porcelain --untracked-files=no --ignore-submodules=dirty
                    WORKING_DIRECTORY "${SRC}"
                    OUTPUT_VARIABLE changes
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    if(changes)
        string(APPEND version "-dirty")
    endif()
else()
    set(version "unknown")
endif()

set(content "#pragma once\n#define KODAMA_VERSION \"${version}\"\n#define KODAMA_VERSION_NUMBERS ${numbers}\n")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL content)
    file(WRITE "${OUT}" "${content}")
endif()
