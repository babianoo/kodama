# Writes OUT, a header defining KODAMA_VERSION as git describe --tags names
# the commit in SRC (e.g. 0.4.1, or 0.4.1-3-g54ab138 after it), like the
# installers' file names. Run on every build, so it's never a stale one; the
# file is only rewritten when the version changes, so nothing is rebuilt
# otherwise.
#
#   cmake -DSRC=<source dir> -DOUT=<header> -P version.cmake
execute_process(COMMAND git describe --tags
                WORKING_DIRECTORY "${SRC}"
                OUTPUT_VARIABLE version
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
string(REGEX REPLACE "^v" "" version "${version}")
if(NOT version)
    set(version "unknown")
endif()

set(content "#pragma once\n#define KODAMA_VERSION \"${version}\"\n")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL content)
    file(WRITE "${OUT}" "${content}")
endif()
