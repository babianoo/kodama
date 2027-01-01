cmake_minimum_required(VERSION 3.21...4.3.1)
# C as well, for whisper.cpp's ggml
project(kodama C CXX)

# Require C++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Write build/compile_commands.json so clangd knows the include paths
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# One .exe to hand out, with MSYS2's (or another MinGW's) libraries linked
# in rather than as DLLs next to it: README.md says how to build it. Only
# onnxruntime.dll and the Vulkan loader GPU drivers install stay DLLs.
option(KODAMA_STATIC "Link MinGW's libraries into the .exe instead of shipping their DLLs" OFF)
if(KODAMA_STATIC)
    if(NOT MINGW)
        message(FATAL_ERROR "KODAMA_STATIC is for MinGW builds on Windows")
    endif()
    # Find libfoo.a before libfoo.dll.a, its DLL's import library. .lib is
    # onnxruntime's, and .dll.a stays for what only comes as a DLL (Vulkan)
    set(CMAKE_FIND_LIBRARY_SUFFIXES .a .lib .dll.a)
    add_link_options(-static)
endif()

# --- Dependencies (must be installed on the system) ---
find_package(PkgConfig REQUIRED)
# Prefer FLTK's own CMake package (1.4+): its targets also link FLTK's
# dependencies (bundled zlib/png/jpeg, gdiplus on Windows). Fall back to
# CMake's FindFLTK module when FLTK was installed without it.
find_package(FLTK CONFIG QUIET)
if(NOT FLTK_FOUND)
    find_package(FLTK REQUIRED)
endif()
if(KODAMA_STATIC)
    # MSYS2's FLTK package names the import libraries of png, jpeg and zlib
    # by path; link their static ones beside them instead
    foreach(target fltk::fltk fltk::images fltk::forms fltk::gl)
        if(TARGET ${target})
            get_target_property(libs ${target} INTERFACE_LINK_LIBRARIES)
            if(libs)
                string(REPLACE ".dll.a" ".a" libs "${libs}")
                set_target_properties(${target} PROPERTIES INTERFACE_LINK_LIBRARIES "${libs}")
            endif()
        endif()
    endforeach()
    # curl's own CMake package only has its DLL, and FindCURL asks
    # pkg-config for the DLL's flags. --static's also list the libraries
    # curl itself needs (OpenSSL, nghttp2, ...) and define CURL_STATICLIB
    # (CURL_PC_STATIC_*). Its library folders are CURL_PC_'s: MSYS2's
    # --static adds a /ucrt64/lib that's only a path inside its own shell
    pkg_check_modules(CURL_PC REQUIRED libcurl)
    add_library(CURL::libcurl INTERFACE IMPORTED)
    set_target_properties(CURL::libcurl PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${CURL_PC_STATIC_INCLUDE_DIRS}"
        INTERFACE_COMPILE_OPTIONS "${CURL_PC_STATIC_CFLAGS_OTHER}"
        INTERFACE_LINK_DIRECTORIES "${CURL_PC_LIBRARY_DIRS}"
        INTERFACE_LINK_LIBRARIES "${CURL_PC_STATIC_LIBRARIES}")
else()
    find_package(CURL REQUIRED)
endif()
find_package(nlohmann_json 3.11 REQUIRED)
# For saving the pictures on Anki cards. libjpeg-turbo is usually there
# already, since FLTK loads JPEGs with it.
find_package(JPEG REQUIRED)
# For the dictionary: its zip is read with zlib, and the app's own
# dictionary file is compressed with it. Usually there already, since curl
# and libpng use it.
find_package(ZLIB REQUIRED)
# System FLTK may be built with cairo support, so its public header needs
# cairo.h even though we don't use cairo directly.
pkg_check_modules(CAIRO QUIET cairo)
# For src/ui/clipboard.cpp, which works around FLTK's Wayland clipboard.
# Without it (an X11-only system) the app uses FLTK's clipboard as is.
pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
if(NOT WIN32)
    # For screenshots from the desktop's screenshot portal, which saves them
    # as PNG. libpng is usually there already, since FLTK loads PNGs with it.
    find_package(PNG REQUIRED)
    # To read subtitles in Shift-JIS or EUC-JP. It's part of glibc; Windows
    # has functions of its own for it.
    find_package(Iconv REQUIRED)
    # sd-bus, to talk to the portal over D-Bus. Without it the app only
    # takes screenshots with grim, so only on wlroots desktops.
    pkg_check_modules(LIBSYSTEMD QUIET IMPORTED_TARGET libsystemd)
    if(NOT LIBSYSTEMD_FOUND)
        message(STATUS "libsystemd not found: screenshots will only work with grim, on wlroots desktops")
    endif()
endif()

# onnxruntime, to read text in screenshots (OCR) with PaddleOCR's models.
# Arch: onnxruntime-cpu. Elsewhere, e.g. Windows, Microsoft's prebuilt
# package from https://github.com/microsoft/onnxruntime/releases: pass its
# folder as -DONNXRUNTIME_ROOT=... Without it the app builds, but can't
# read text from the screen.
# Microsoft's package has a CMake config too, but the Linux one points at a
# lib64 folder the package hasn't got, so with ONNXRUNTIME_ROOT it's found
# by hand instead
if(NOT ONNXRUNTIME_ROOT)
    find_package(onnxruntime CONFIG QUIET)
endif()
if(NOT onnxruntime_FOUND)
    set(ONNXRUNTIME_ROOT "" CACHE PATH "Folder of Microsoft's prebuilt onnxruntime package")
    find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
        HINTS ${ONNXRUNTIME_ROOT}/include PATH_SUFFIXES onnxruntime)
    find_library(ONNXRUNTIME_LIBRARY onnxruntime HINTS ${ONNXRUNTIME_ROOT}/lib)
    # Microsoft's Windows package has the DLL beside its .lib
    find_file(ONNXRUNTIME_DLL onnxruntime.dll HINTS ${ONNXRUNTIME_ROOT}/lib NO_DEFAULT_PATH)
    if(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY AND WIN32 AND ONNXRUNTIME_DLL)
        # A DLL target, so the app's build copies it next to the .exe
        add_library(onnxruntime::onnxruntime SHARED IMPORTED)
        set_target_properties(onnxruntime::onnxruntime PROPERTIES
            IMPORTED_LOCATION ${ONNXRUNTIME_DLL}
            IMPORTED_IMPLIB ${ONNXRUNTIME_LIBRARY}
            INTERFACE_INCLUDE_DIRECTORIES ${ONNXRUNTIME_INCLUDE_DIR})
        set(onnxruntime_FOUND TRUE)
    elseif(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY)
        add_library(onnxruntime::onnxruntime UNKNOWN IMPORTED)
        set_target_properties(onnxruntime::onnxruntime PROPERTIES
            IMPORTED_LOCATION ${ONNXRUNTIME_LIBRARY}
            INTERFACE_INCLUDE_DIRECTORIES ${ONNXRUNTIME_INCLUDE_DIR})
        set(onnxruntime_FOUND TRUE)
    else()
        message(STATUS "onnxruntime not found: the app won't read text from the screen")
    endif()
endif()

# --- Dependencies built with the app (git submodules in external/) ---
# Fetch them with: git submodule update --init
# whisper.cpp, for speech to text. Linked statically, so there are no
# whisper or ggml DLLs to ship next to the executable. Its tests and
# examples are already off when it's built as part of another project.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build whisper.cpp and ggml as static libraries")
# ggml uses its own thread pool instead. With MinGW, CMake finds OpenMP's
# import library rather than libgomp.a, so even a -static build would
# need libgomp-1.dll next to it.
set(GGML_OPENMP OFF CACHE BOOL "Use OpenMP in ggml")
# Vulkan, to run whisper on the GPU: NVIDIA, AMD and Intel alike. Building
# it takes the Vulkan headers and loader, glslc (to compile ggml's
# shaders) and SPIRV-Headers; Arch: vulkan-headers, vulkan-icd-loader,
# shaderc, spirv-headers. KODAMA_GPU is AUTO (with Vulkan when those
# are found), ON (fail without them) or OFF (CPU only). It sets ggml's own
# GGML_VULKAN, which is overwritten.
# With it, the app needs the Vulkan loader (libvulkan.so.1, vulkan-1.dll)
# to start, which GPU drivers come with. Without a GPU that can take the
# model, it transcribes on the CPU.
set(KODAMA_GPU AUTO CACHE STRING "Run whisper on the GPU through Vulkan: AUTO, ON or OFF")
set_property(CACHE KODAMA_GPU PROPERTY STRINGS AUTO ON OFF)
set(VULKAN_BUILDABLE OFF)
if(NOT KODAMA_GPU STREQUAL "OFF")
    find_package(Vulkan QUIET COMPONENTS glslc)
    find_package(SPIRV-Headers CONFIG QUIET)
    if(Vulkan_FOUND AND Vulkan_glslc_FOUND AND SPIRV-Headers_FOUND)
        set(VULKAN_BUILDABLE ON)
    endif()
endif()
if(KODAMA_GPU STREQUAL "AUTO")
    set(USE_VULKAN ${VULKAN_BUILDABLE})
elseif(KODAMA_GPU)
    if(NOT VULKAN_BUILDABLE)
        message(FATAL_ERROR "KODAMA_GPU is ON, but the Vulkan headers and loader, glslc or SPIRV-Headers weren't found")
    endif()
    set(USE_VULKAN ON)
else()
    set(USE_VULKAN OFF)
endif()
if(NOT USE_VULKAN)
    message(STATUS "Building without Vulkan: whisper will only run on the CPU")
endif()
set(GGML_VULKAN ${USE_VULKAN} CACHE BOOL "Set from KODAMA_GPU" FORCE)
add_subdirectory(external/whisper.cpp EXCLUDE_FROM_ALL)

# miniaudio, for recording from the microphone. It's one header, compiled
# once by its miniaudio.c. Its own CMakeLists.txt also builds decoders,
# effect nodes and install rules, so it's built here instead, with only
# device I/O and its built-in decoders (MP3, WAV, FLAC), which play a
# word's audio. The definitions are PUBLIC: code that includes miniaudio.h
# has to see it as it was compiled.
add_library(miniaudio STATIC external/miniaudio/miniaudio.c)
target_include_directories(miniaudio PUBLIC external/miniaudio)
target_compile_definitions(miniaudio PUBLIC
    MA_NO_ENCODING
    MA_NO_GENERATION
    MA_NO_RESOURCE_MANAGER
    MA_NO_NODE_GRAPH
    MA_NO_ENGINE
)
# It loads the audio backends (WASAPI, PulseAudio, ALSA...) when it runs,
# so nothing else is needed to build it. On Linux that takes libdl, and
# its device threads take pthreads.
if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# Add new source files here, by path from the project root.
add_executable(kodama
    src/main.cpp
    src/core/anki_connect.cpp
    src/core/anki_fields.cpp
    src/core/app_font.cpp
    src/core/atomic_write.cpp
    src/core/audio_buffer.cpp
    src/core/audio_decode.cpp
    src/core/bad_file.cpp
    src/core/card_format.cpp
    src/core/card_style.cpp
    src/core/clip_player.cpp
    src/core/crop_shape.cpp
    src/core/kodama_note_type.cpp
    src/core/heap.cpp
    src/core/history.cpp
    src/core/http.cpp
    src/core/image.cpp
    src/core/deepl.cpp
    src/core/compound_reading.cpp
    src/core/deinflect.cpp
    src/core/dictionary.cpp
    src/core/dictionary_files.cpp
    src/core/dictionary_import.cpp
    src/core/english_index.cpp
    src/core/frame_recorder.cpp
    src/core/frequency_list.cpp
    src/core/jisho.cpp
    src/core/kodama_release.cpp
    src/core/local_time.cpp
    src/core/lookup_text.cpp
    src/core/loudness.cpp
    src/core/media_encoding.cpp
    src/core/mymemory.cpp
    src/core/ocr_models.cpp
    src/core/ocr_text.cpp
    src/core/old_encoding.cpp
    src/core/pitch_accent.cpp
    src/core/plain_senses.cpp
    src/core/text_reader.cpp
    src/core/verified_download.cpp
    src/core/config_dir.cpp
    src/core/controller_combo.cpp
    src/core/crash_report.cpp
    src/core/recorder.cpp
    src/core/resample.cpp
    src/core/sample_ring.cpp
    src/core/screen_frames.cpp
    src/core/screenshot.cpp
    src/core/settings.cpp
    src/core/sha1.cpp
    src/core/shortcut.cpp
    src/core/stash.cpp
    src/core/structured_content.cpp
    src/core/subtitles.cpp
    src/core/time_ranges.cpp
    src/core/transcriber.cpp
    src/core/transcribed_sections.cpp
    src/core/transcript.cpp
    src/core/translation_memory.cpp
    src/core/translator.cpp
    src/core/whisper_models.cpp
    src/core/whole_words.cpp
    src/core/word_at.cpp
    src/core/word_audio.cpp
    src/core/word_lookup.cpp
    src/core/zip_archive.cpp
    src/ui/audio_pane.cpp
    src/ui/bring_to_front.cpp
    src/ui/capture_window.cpp
    src/ui/card_window.cpp
    src/ui/capturer.cpp
    src/ui/category_button.cpp
    src/ui/clipboard.cpp
    src/ui/clip_wave.cpp
    src/ui/clipboard_input.cpp
    src/ui/controller_input.cpp
    src/ui/controller_listener.cpp
    src/ui/crop_view.cpp
    src/ui/dictionary_updater.cpp
    src/ui/filter_bar.cpp
    src/ui/fit_line.cpp
    src/ui/frame_strip.cpp
    src/ui/framed_window.cpp
    src/ui/frequency_downloader.cpp
    src/ui/global_hotkey.cpp
    src/ui/history_store.cpp
    src/ui/history_table.cpp
    src/ui/history_window.cpp
    src/ui/jisho_format.cpp
    src/ui/key_hint.cpp
    src/ui/label_text.cpp
    src/ui/lookup_panels.cpp
    src/ui/main_window.cpp
    src/ui/mode_switch.cpp
    src/ui/model_downloader.cpp
    src/ui/radio_button.cpp
    src/ui/screen_pane.cpp
    src/ui/search_bar.cpp
    src/ui/settings_store.cpp
    src/ui/info_window.cpp
    src/ui/settings_window.cpp
    src/ui/shared_transcriber.cpp
    src/ui/shortcut_input.cpp
    src/ui/smooth_scroll.cpp
    src/ui/stash_store.cpp
    src/ui/stash_transcriber.cpp
    src/ui/stash_window.cpp
    src/ui/subtitle_track.cpp
    src/ui/theme.cpp
    src/ui/update_notice.cpp
    src/ui/waveform.cpp
    src/ui/window_place.cpp
    src/ui/wrapped_text.cpp
)
# A GUI program on Windows, so starting it (or the capture shortcut running
# it with --capture) doesn't open a console window. main() stays the entry
# point with MinGW.
set_target_properties(kodama PROPERTIES WIN32_EXECUTABLE ON)
# The version Settings > Sources and a crash report name
# (src/core/crash_report.cpp), and on Windows the .exe's properties
# (resources/kodama.rc), from git describe on every build
set(VERSION_HEADER ${CMAKE_BINARY_DIR}/generated/kodama_version.h)
add_custom_target(kodama_version
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${VERSION_HEADER} -P ${CMAKE_SOURCE_DIR}/cmake/version.cmake
    BYPRODUCTS ${VERSION_HEADER}
    VERBATIM)
add_dependencies(kodama kodama_version)
target_include_directories(kodama PRIVATE ${CMAKE_BINARY_DIR}/generated)
# The app's fonts: IBM Plex Sans JP (SIL Open Font License), whose licence
# goes next to the program, as the licence asks. On Windows they're built
# into the .exe with the app icon; elsewhere they go in fonts/ next to the
# program, where src/ui/theme.cpp adds them to fontconfig. The app also puts
# them in Anki, for its cards (src/core/app_font.cpp reads them).
set(FONT_FILES
    ${CMAKE_SOURCE_DIR}/resources/fonts/IBMPlexSansJP-Regular.ttf
    ${CMAKE_SOURCE_DIR}/resources/fonts/IBMPlexSansJP-Bold.ttf
)
if(WIN32)
    target_sources(kodama PRIVATE resources/kodama.rc)
    # The shadow of a window with the app's own title bar
    # (src/ui/framed_window.cpp)
    target_link_libraries(kodama PRIVATE dwmapi)
    # The minidump a crash report writes next to it
    target_link_libraries(kodama PRIVATE dbghelp)
    # Built again when a font or the version changes
    set_source_files_properties(resources/kodama.rc PROPERTIES
        OBJECT_DEPENDS "${FONT_FILES};${CMAKE_SOURCE_DIR}/resources/logo/kit/icons/kodama.ico;${VERSION_HEADER}")
else()
    pkg_check_modules(FONTCONFIG QUIET IMPORTED_TARGET fontconfig)
    if(FONTCONFIG_FOUND)
        target_link_libraries(kodama PRIVATE PkgConfig::FONTCONFIG)
        target_compile_definitions(kodama PRIVATE HAVE_FONTCONFIG)
        add_custom_command(TARGET kodama POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:kodama>/fonts
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FONT_FILES} $<TARGET_FILE_DIR:kodama>/fonts
            VERBATIM)
    else()
        message(STATUS "fontconfig not found: the app will use FLTK's fonts")
    endif()
endif()
add_custom_command(TARGET kodama POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/resources/fonts/OFL.txt
            $<TARGET_FILE_DIR:kodama>/IBMPlexSansJP-OFL.txt
    VERBATIM)
# Kodama's own licence (GPL 3.0 or later) and what it's built with that
# isn't its own, next to the program, so a build handed out has them
add_custom_command(TARGET kodama POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/LICENSE
            $<TARGET_FILE_DIR:kodama>/LICENSE.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/THIRD-PARTY-NOTICES.txt
            $<TARGET_FILE_DIR:kodama>/THIRD-PARTY-NOTICES.txt
    VERBATIM)
# Only on our own code: whisper.cpp sets its own warnings, and miniaudio's
# aren't ours to fix
target_compile_options(kodama PRIVATE -Wall -Wextra)

# Includes are written from src/, e.g. #include "core/anki_connect.h"
target_include_directories(kodama PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${FLTK_INCLUDE_DIR}
    ${CAIRO_INCLUDE_DIRS}
)
target_link_libraries(kodama PRIVATE
    ${FLTK_LIBRARIES}
    CURL::libcurl
    JPEG::JPEG
    ZLIB::ZLIB
    nlohmann_json::nlohmann_json
    # Brings its include directory and ggml's libraries with it
    whisper
    miniaudio
)
if(WAYLAND_CLIENT_FOUND)
    target_link_libraries(kodama PRIVATE PkgConfig::WAYLAND_CLIENT)
    target_compile_definitions(kodama PRIVATE HAVE_WAYLAND_CLIENT)
endif()
if(NOT WIN32)
    target_link_libraries(kodama PRIVATE PNG::PNG Iconv::Iconv)
endif()
if(LIBSYSTEMD_FOUND)
    target_link_libraries(kodama PRIVATE PkgConfig::LIBSYSTEMD)
    target_compile_definitions(kodama PRIVATE HAVE_SD_BUS)
endif()
if(onnxruntime_FOUND)
    target_link_libraries(kodama PRIVATE onnxruntime::onnxruntime)
    target_compile_definitions(kodama PRIVATE HAVE_ONNXRUNTIME)

    # Windows ships an old onnxruntime.dll of its own in System32 (for
    # Windows ML), which is searched before PATH, so the app would load it
    # and fail to start (0xc000007b). Windows looks next to the .exe first,
    # so put the one it was built against there
    get_target_property(ONNXRUNTIME_TYPE onnxruntime::onnxruntime TYPE)
    if(WIN32 AND ONNXRUNTIME_TYPE STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET kodama POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:onnxruntime::onnxruntime> $<TARGET_FILE_DIR:kodama>)
    endif()
endif()
# The same for MinGW's own DLLs: other programs on PATH (QEMU, Git, ...)
# ship older copies of libstdc++-6.dll, libcurl-4.dll and the rest, and the
# app fails to start if it loads one. cmake/copy_mingw_dlls.cmake says more.
# Runs after onnxruntime.dll is copied, so that's found next to the .exe
if(MINGW)
    get_filename_component(MINGW_BIN ${CMAKE_CXX_COMPILER} DIRECTORY)
    add_custom_command(TARGET kodama POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:kodama> -DMINGW_BIN=${MINGW_BIN}
                -DOBJDUMP=${CMAKE_OBJDUMP} -P ${CMAKE_SOURCE_DIR}/cmake/copy_mingw_dlls.cmake
        VERBATIM)
endif()
if(onnxruntime_FOUND AND NOT WIN32)
    # Reads screenshots (PNG) with the models and prints their text, to
    # check the OCR on saved screenshots: tools/read_text.cpp says how.
    # Not on Windows, where there's no PNG decoder (libpng is Linux-only)
    add_executable(read_text tools/read_text.cpp src/core/text_reader.cpp src/core/ocr_text.cpp
                   src/core/image.cpp src/core/screenshot.cpp)
    target_compile_options(read_text PRIVATE -Wall -Wextra)
    target_include_directories(read_text PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_definitions(read_text PRIVATE HAVE_ONNXRUNTIME)
    target_link_libraries(read_text PRIVATE onnxruntime::onnxruntime JPEG::JPEG nlohmann_json::nlohmann_json PNG::PNG)
endif()

# --- The dictionary the app ships with ---
# Jitendex (jitendex.org, CC BY-SA 4.0), converted to the app's own
# dictionary file and put next to the program, where the app looks for it.
# The zip is fetched when CMake configures, and again once the copy here
# is a week old, since a build to hand out should have a current one: the
# licence of the data Jitendex is built on asks for that. Without a
# connection the build goes on without a dictionary, and the app then looks
# words up on jisho.org until it has downloaded one itself.
#   -DKODAMA_DICTIONARY=OFF        builds no dictionary file
#   -DKODAMA_DICTIONARY_ZIP=<zip>  converts that zip instead of fetching one
option(KODAMA_DICTIONARY "Build the dictionary file the app ships with" ON)
set(KODAMA_DICTIONARY_ZIP "" CACHE FILEPATH "A Yomitan-format dictionary zip to convert instead of fetching Jitendex")
set(DICTIONARY_URL "https://github.com/stephenmk/stephenmk.github.io/releases/latest/download/jitendex-yomitan.zip")

# What the dictionary takes without the app around it: the converter here,
# and the tests further down
set(DICTIONARY_SOURCES
    src/core/dictionary.cpp
    src/core/dictionary_import.cpp
    src/core/english_index.cpp
    src/core/http.cpp
    src/core/plain_senses.cpp
    src/core/sha1.cpp
    src/core/verified_download.cpp
    src/core/whole_words.cpp
    src/core/zip_archive.cpp
)
# Converts a dictionary's zip: tools/make_dictionary.cpp says how
add_executable(make_dictionary tools/make_dictionary.cpp ${DICTIONARY_SOURCES})
target_compile_options(make_dictionary PRIVATE -Wall -Wextra)
target_include_directories(make_dictionary PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(make_dictionary PRIVATE ZLIB::ZLIB CURL::libcurl nlohmann_json::nlohmann_json)

if(KODAMA_DICTIONARY)
    set(DICTIONARY_ZIP "${KODAMA_DICTIONARY_ZIP}")
    if(NOT DICTIONARY_ZIP)
        set(DICTIONARY_ZIP "${CMAKE_BINARY_DIR}/jitendex-yomitan.zip")
        set(DICTIONARY_FETCH TRUE)
        if(EXISTS "${DICTIONARY_ZIP}")
            file(TIMESTAMP "${DICTIONARY_ZIP}" DICTIONARY_FETCHED "%s" UTC)
            string(TIMESTAMP DICTIONARY_NOW "%s" UTC)
            math(EXPR DICTIONARY_ZIP_AGE "${DICTIONARY_NOW} - ${DICTIONARY_FETCHED}")
            if(DICTIONARY_ZIP_AGE LESS 604800)
                set(DICTIONARY_FETCH FALSE)
            endif()
        endif()
        if(DICTIONARY_FETCH)
            message(STATUS "Fetching the dictionary (about 40 MB): ${DICTIONARY_URL}")
            # To the side first, so a download that fails leaves the copy
            # there was
            file(DOWNLOAD "${DICTIONARY_URL}" "${DICTIONARY_ZIP}.part" STATUS DICTIONARY_STATUS TLS_VERIFY ON)
            list(GET DICTIONARY_STATUS 0 DICTIONARY_ERROR)
            if(DICTIONARY_ERROR EQUAL 0)
                file(RENAME "${DICTIONARY_ZIP}.part" "${DICTIONARY_ZIP}")
            else()
                file(REMOVE "${DICTIONARY_ZIP}.part")
                list(GET DICTIONARY_STATUS 1 DICTIONARY_ERROR_TEXT)
                message(WARNING "Couldn't fetch the dictionary (${DICTIONARY_ERROR_TEXT})")
            endif()
        endif()
    endif()

    if(EXISTS "${DICTIONARY_ZIP}")
        # Next to the program. Also made again when the converter changes,
        # as the file's layout may have.
        set(DICTIONARY_FILE "${CMAKE_BINARY_DIR}/jitendex.kdict")
        add_custom_command(
            OUTPUT "${DICTIONARY_FILE}"
            COMMAND make_dictionary "${DICTIONARY_ZIP}" "${DICTIONARY_FILE}"
            DEPENDS make_dictionary "${DICTIONARY_ZIP}"
            COMMENT "Converting the dictionary"
            VERBATIM)
        add_custom_target(dictionary ALL DEPENDS "${DICTIONARY_FILE}")
    else()
        message(WARNING "No dictionary zip: the app is built without a dictionary file")
    endif()
endif()

# --- The pitch accents the app ships with ---
# Kanjium's accents.txt (CC BY-SA 4.0), converted to the app's own file and
# put next to the program, like the dictionary. It's taken from a fixed
# commit, checked against its SHA-1, and fetched once: Kanjium hardly
# changes. Without it the app shows words without their accents. Built
# with the dictionary target too, so building that builds everything a
# release ships.
#   -DKODAMA_PITCH_ACCENTS=OFF     builds no pitch accent file
#   -DKODAMA_PITCH_ACCENTS_TXT=<file>  converts that accents.txt instead
option(KODAMA_PITCH_ACCENTS "Build the pitch accent file the app ships with" ON)
set(KODAMA_PITCH_ACCENTS_TXT "" CACHE FILEPATH "Kanjium's accents.txt to convert instead of fetching it")
set(PITCH_COMMIT "9ebca4589565c696e7c39e089e2e928ad65f678c")
set(PITCH_URL "https://raw.githubusercontent.com/mifunetoshiro/kanjium/${PITCH_COMMIT}/data/source_files/raw/accents.txt")
set(PITCH_SHA1 "f7e3ac32739e97372d98698e191bff8b6738b609")

# Converts accents.txt: tools/make_pitch_accents.cpp says how
add_executable(make_pitch_accents tools/make_pitch_accents.cpp src/core/pitch_accent.cpp src/core/atomic_write.cpp
               src/core/config_dir.cpp)
target_compile_options(make_pitch_accents PRIVATE -Wall -Wextra)
target_include_directories(make_pitch_accents PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(make_pitch_accents PRIVATE ZLIB::ZLIB nlohmann_json::nlohmann_json)

if(KODAMA_PITCH_ACCENTS)
    set(PITCH_TXT "${KODAMA_PITCH_ACCENTS_TXT}")
    if(NOT PITCH_TXT)
        set(PITCH_TXT "${CMAKE_BINARY_DIR}/kanjium-accents-${PITCH_COMMIT}.txt")
        if(NOT EXISTS "${PITCH_TXT}")
            message(STATUS "Fetching the pitch accents (about 3 MB): ${PITCH_URL}")
            file(DOWNLOAD "${PITCH_URL}" "${PITCH_TXT}.part" STATUS PITCH_STATUS TLS_VERIFY ON
                 EXPECTED_HASH SHA1=${PITCH_SHA1})
            list(GET PITCH_STATUS 0 PITCH_ERROR)
            if(PITCH_ERROR EQUAL 0)
                file(RENAME "${PITCH_TXT}.part" "${PITCH_TXT}")
            else()
                file(REMOVE "${PITCH_TXT}.part")
                list(GET PITCH_STATUS 1 PITCH_ERROR_TEXT)
                message(WARNING "Couldn't fetch the pitch accents (${PITCH_ERROR_TEXT})")
            endif()
        endif()
    endif()

    if(EXISTS "${PITCH_TXT}")
        set(PITCH_FILE "${CMAKE_BINARY_DIR}/pitch_accents.kpitch")
        add_custom_command(
            OUTPUT "${PITCH_FILE}"
            COMMAND make_pitch_accents "${PITCH_TXT}" "${PITCH_FILE}" "${PITCH_COMMIT}"
            DEPENDS make_pitch_accents "${PITCH_TXT}"
            COMMENT "Converting the pitch accents"
            VERBATIM)
        add_custom_target(pitch_accents ALL DEPENDS "${PITCH_FILE}")
        if(TARGET dictionary)
            add_dependencies(dictionary pitch_accents)
        endif()
    else()
        message(WARNING "No accents.txt: the app is built without pitch accents")
    endif()
endif()

# --- Installing, the Unix way: cmake --install build --prefix <folder> ---
# The program in bin, and in share/kodama beside that what it looks for
# there (src/core/dictionary_files.cpp, src/ui/theme.cpp): the dictionary
# and the fonts. Then what desktops find it by: its .desktop file and icon.
# The AppImage is made from this (installer/make_appimage.sh). On Windows
# the installer does it instead (installer/make_installer.ps1).
if(NOT WIN32)
    include(GNUInstallDirs)
    install(TARGETS kodama RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    if(DICTIONARY_FILE)
        install(FILES "${DICTIONARY_FILE}" DESTINATION ${CMAKE_INSTALL_DATADIR}/kodama)
    endif()
    if(PITCH_FILE)
        install(FILES "${PITCH_FILE}" DESTINATION ${CMAKE_INSTALL_DATADIR}/kodama)
    endif()
    if(FONTCONFIG_FOUND)
        install(FILES ${FONT_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/kodama/fonts)
    endif()
    install(FILES resources/fonts/OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/kodama
            RENAME IBMPlexSansJP-OFL.txt)
    install(FILES LICENSE THIRD-PARTY-NOTICES.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/kodama)
    install(FILES resources/linux/kodama.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    # The logo as an SVG, and as a 256 px PNG for what takes no SVG, like
    # the AppImage's .DirIcon
    install(FILES resources/logo/kit/svg/kodama-logo.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
            RENAME kodama.svg)
    install(FILES resources/logo/kit/icons/kodama-256.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
            RENAME kodama.png)
endif()

# --- Tests: ctest --test-dir build ---
# Plain executables for the code that doesn't need a device or a window
enable_testing()
add_executable(sample_ring_test tests/sample_ring_test.cpp src/core/sample_ring.cpp)
target_compile_options(sample_ring_test PRIVATE -Wall -Wextra)
target_include_directories(sample_ring_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME sample_ring COMMAND sample_ring_test)

add_executable(resample_test tests/resample_test.cpp src/core/resample.cpp)
target_compile_options(resample_test PRIVATE -Wall -Wextra)
target_include_directories(resample_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(resample_test PRIVATE miniaudio)
add_test(NAME resample COMMAND resample_test)

add_executable(lookup_text_test tests/lookup_text_test.cpp src/core/lookup_text.cpp)
target_compile_options(lookup_text_test PRIVATE -Wall -Wextra)
target_include_directories(lookup_text_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME lookup_text COMMAND lookup_text_test)

add_executable(image_test tests/image_test.cpp src/core/crop_shape.cpp src/core/image.cpp src/core/screenshot.cpp)
target_compile_options(image_test PRIVATE -Wall -Wextra)
target_include_directories(image_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(image_test PRIVATE JPEG::JPEG nlohmann_json::nlohmann_json)
# For screenshot.cpp's GDI capture, which the test doesn't run, and its
# PNG decoding on Linux, which it does. It's built without HAVE_SD_BUS, so
# it doesn't need libsystemd.
if(WIN32)
    target_link_libraries(image_test PRIVATE gdi32 user32)
else()
    target_link_libraries(image_test PRIVATE PNG::PNG)
endif()
add_test(NAME image COMMAND image_test)

add_executable(media_encoding_test tests/media_encoding_test.cpp src/core/media_encoding.cpp)
target_compile_options(media_encoding_test PRIVATE -Wall -Wextra)
target_include_directories(media_encoding_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME media_encoding COMMAND media_encoding_test)

add_executable(loudness_test tests/loudness_test.cpp src/core/loudness.cpp)
target_compile_options(loudness_test PRIVATE -Wall -Wextra)
target_include_directories(loudness_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME loudness COMMAND loudness_test)

add_executable(anki_fields_test tests/anki_fields_test.cpp src/core/anki_fields.cpp)
target_compile_options(anki_fields_test PRIVATE -Wall -Wextra)
target_include_directories(anki_fields_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME anki_fields COMMAND anki_fields_test)

add_executable(card_style_test tests/card_style_test.cpp src/core/card_style.cpp src/core/anki_fields.cpp)
target_compile_options(card_style_test PRIVATE -Wall -Wextra)
target_include_directories(card_style_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME card_style COMMAND card_style_test)

# With what the pitch accent's drawing splits a reading into morae with
add_executable(card_format_test tests/card_format_test.cpp src/core/card_format.cpp src/core/anki_fields.cpp
               src/core/pitch_accent.cpp src/core/atomic_write.cpp src/core/config_dir.cpp)
target_compile_options(card_format_test PRIVATE -Wall -Wextra)
target_include_directories(card_format_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(card_format_test PRIVATE ZLIB::ZLIB nlohmann_json::nlohmann_json)
add_test(NAME card_format COMMAND card_format_test)

# Without a connection: what it gets from the sources is made up here
add_executable(word_audio_test tests/word_audio_test.cpp src/core/word_audio.cpp src/core/audio_decode.cpp
               src/core/http.cpp src/core/sha1.cpp src/core/media_encoding.cpp)
target_compile_options(word_audio_test PRIVATE -Wall -Wextra)
target_include_directories(word_audio_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(word_audio_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json miniaudio)
add_test(NAME word_audio COMMAND word_audio_test)

add_executable(ocr_text_test tests/ocr_text_test.cpp src/core/ocr_text.cpp)
target_compile_options(ocr_text_test PRIVATE -Wall -Wextra)
target_include_directories(ocr_text_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME ocr_text COMMAND ocr_text_test)

add_executable(shortcut_test tests/shortcut_test.cpp src/core/shortcut.cpp)
target_compile_options(shortcut_test PRIVATE -Wall -Wextra)
target_include_directories(shortcut_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME shortcut COMMAND shortcut_test)

add_executable(controller_combo_test tests/controller_combo_test.cpp src/core/controller_combo.cpp)
target_compile_options(controller_combo_test PRIVATE -Wall -Wextra)
target_include_directories(controller_combo_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME controller_combo COMMAND controller_combo_test)

add_executable(stash_test tests/stash_test.cpp src/core/stash.cpp src/core/image.cpp src/core/media_encoding.cpp
               src/core/atomic_write.cpp src/core/local_time.cpp src/core/screen_frames.cpp
               src/core/transcribed_sections.cpp src/core/transcript.cpp)
target_compile_options(stash_test PRIVATE -Wall -Wextra)
target_include_directories(stash_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(stash_test PRIVATE JPEG::JPEG nlohmann_json::nlohmann_json)
add_test(NAME stash COMMAND stash_test)

add_executable(structured_content_test tests/structured_content_test.cpp src/core/structured_content.cpp)
target_compile_options(structured_content_test PRIVATE -Wall -Wextra)
target_include_directories(structured_content_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(structured_content_test PRIVATE nlohmann_json::nlohmann_json)
add_test(NAME structured_content COMMAND structured_content_test)

# Nothing is sent: MyMemory's answers are made up
add_executable(translator_test tests/translator_test.cpp src/core/translator.cpp src/core/atomic_write.cpp
               src/core/bad_file.cpp src/core/config_dir.cpp src/core/controller_combo.cpp src/core/deepl.cpp
               src/core/http.cpp src/core/mymemory.cpp src/core/settings.cpp src/core/sha1.cpp src/core/shortcut.cpp
               src/core/verified_download.cpp src/core/whisper_models.cpp)
target_compile_options(translator_test PRIVATE -Wall -Wextra)
target_include_directories(translator_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(translator_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME translator COMMAND translator_test)

add_executable(word_at_test tests/word_at_test.cpp src/core/word_at.cpp)
target_compile_options(word_at_test PRIVATE -Wall -Wextra)
target_include_directories(word_at_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME word_at COMMAND word_at_test)

add_executable(transcribed_sections_test tests/transcribed_sections_test.cpp src/core/transcribed_sections.cpp
               src/core/transcript.cpp)
target_compile_options(transcribed_sections_test PRIVATE -Wall -Wextra)
target_include_directories(transcribed_sections_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME transcribed_sections COMMAND transcribed_sections_test)

add_executable(translation_memory_test tests/translation_memory_test.cpp src/core/translation_memory.cpp)
target_compile_options(translation_memory_test PRIVATE -Wall -Wextra)
target_include_directories(translation_memory_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME translation_memory COMMAND translation_memory_test)

add_executable(mymemory_test tests/mymemory_test.cpp src/core/mymemory.cpp src/core/http.cpp)
target_compile_options(mymemory_test PRIVATE -Wall -Wextra)
target_include_directories(mymemory_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(mymemory_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME mymemory COMMAND mymemory_test)

add_executable(subtitles_test tests/subtitles_test.cpp src/core/subtitles.cpp src/core/old_encoding.cpp)
target_compile_options(subtitles_test PRIVATE -Wall -Wextra)
target_include_directories(subtitles_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(NOT WIN32)
    target_link_libraries(subtitles_test PRIVATE Iconv::Iconv)
endif()
add_test(NAME subtitles COMMAND subtitles_test)

add_executable(transcript_test tests/transcript_test.cpp src/core/transcript.cpp)
target_compile_options(transcript_test PRIVATE -Wall -Wextra)
target_include_directories(transcript_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME transcript COMMAND transcript_test)

# Which model is recommended. The rest is only for the downloads the test
# doesn't make.
add_executable(whisper_models_test tests/whisper_models_test.cpp src/core/whisper_models.cpp src/core/config_dir.cpp
               src/core/http.cpp src/core/sha1.cpp src/core/verified_download.cpp)
target_compile_options(whisper_models_test PRIVATE -Wall -Wextra)
target_include_directories(whisper_models_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(whisper_models_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME whisper_models COMMAND whisper_models_test)

add_executable(deinflect_test tests/deinflect_test.cpp src/core/deinflect.cpp)
target_compile_options(deinflect_test PRIVATE -Wall -Wextra)
target_include_directories(deinflect_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME deinflect COMMAND deinflect_test)

add_executable(pitch_accent_test tests/pitch_accent_test.cpp src/core/pitch_accent.cpp src/core/atomic_write.cpp
               src/core/config_dir.cpp)
target_compile_options(pitch_accent_test PRIVATE -Wall -Wextra)
target_include_directories(pitch_accent_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(pitch_accent_test PRIVATE ZLIB::ZLIB nlohmann_json::nlohmann_json)
add_test(NAME pitch_accent COMMAND pitch_accent_test)

# What Spanish needs of the rest. Nothing is sent: it only looks at what the
# translators would be.
add_executable(spanish_test tests/spanish_test.cpp src/core/anki_connect.cpp src/core/anki_fields.cpp
               src/core/atomic_write.cpp src/core/bad_file.cpp src/core/card_format.cpp src/core/config_dir.cpp
               src/core/controller_combo.cpp src/core/deepl.cpp src/core/http.cpp src/core/lookup_text.cpp
               src/core/media_encoding.cpp src/core/mymemory.cpp src/core/ocr_text.cpp src/core/old_encoding.cpp
               src/core/pitch_accent.cpp
               src/core/settings.cpp src/core/sha1.cpp src/core/shortcut.cpp src/core/subtitles.cpp
               src/core/transcript.cpp src/core/verified_download.cpp src/core/whisper_models.cpp
               src/core/whole_words.cpp)
target_compile_options(spanish_test PRIVATE -Wall -Wextra)
target_include_directories(spanish_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(spanish_test PRIVATE ZLIB::ZLIB CURL::libcurl nlohmann_json::nlohmann_json)
if(NOT WIN32)
    target_link_libraries(spanish_test PRIVATE Iconv::Iconv)
endif()
add_test(NAME spanish COMMAND spanish_test)

add_executable(saved_files_test tests/saved_files_test.cpp src/core/atomic_write.cpp src/core/bad_file.cpp
               src/core/config_dir.cpp src/core/controller_combo.cpp src/core/history.cpp src/core/http.cpp
               src/core/settings.cpp src/core/sha1.cpp src/core/shortcut.cpp src/core/verified_download.cpp
               src/core/whisper_models.cpp)
target_compile_options(saved_files_test PRIVATE -Wall -Wextra)
target_include_directories(saved_files_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(saved_files_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME saved_files COMMAND saved_files_test)

# With what looks words up in it too
add_executable(dictionary_test tests/dictionary_test.cpp ${DICTIONARY_SOURCES}
               src/core/anki_fields.cpp src/core/atomic_write.cpp src/core/card_format.cpp src/core/compound_reading.cpp
               src/core/config_dir.cpp src/core/deinflect.cpp src/core/dictionary_files.cpp src/core/frequency_list.cpp src/core/jisho.cpp
               src/core/pitch_accent.cpp src/core/structured_content.cpp src/core/word_at.cpp src/core/word_lookup.cpp)
target_compile_options(dictionary_test PRIVATE -Wall -Wextra)
target_include_directories(dictionary_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(dictionary_test PRIVATE ZLIB::ZLIB CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME dictionary COMMAND dictionary_test)

# Reading GitHub's latest release and comparing versions. http.cpp only for
# the fetch the test doesn't make.
add_executable(kodama_release_test tests/kodama_release_test.cpp src/core/kodama_release.cpp src/core/http.cpp)
target_compile_options(kodama_release_test PRIVATE -Wall -Wextra)
target_include_directories(kodama_release_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kodama_release_test PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
add_test(NAME kodama_release COMMAND kodama_release_test)
