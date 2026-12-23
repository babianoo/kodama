# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Kodama: a C++23 / FLTK desktop app (Windows and Linux) for learning Japanese from what you watch. It keeps a rolling buffer of system audio and periodic screenshots; a global shortcut opens a capture window where the user selects a line on a waveform, transcribes it locally with whisper.cpp, looks words up in a bundled dictionary (Jitendex), and sends an Anki card (sentence, audio clip, cropped screenshot, pitch accent) through AnkiConnect. A second shortcut OCRs the screen (PaddleOCR models via onnxruntime); a third "stashes" a line for later. The main window is also a Jisho/DeepL/MyMemory lookup tool. README.md is the user-facing manual and the build reference.

## Build and test

```bash
git submodule update --init        # whisper.cpp and miniaudio in external/
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build             # all tests
ctest --test-dir build -R deinflect --output-on-failure   # one test (name = add_test NAME)
cmake --build build --target deinflect_test && ./build/deinflect_test     # or build/run one directly
```

Useful CMake switches (details in README.md "Building"):
- `-DKODAMA_GPU=AUTO|ON|OFF`: Vulkan backend for whisper.
- `-DONNXRUNTIME_ROOT=<dir>`: enables OCR (`HAVE_ONNXRUNTIME`). Without it the app builds but the screen capture can't read.
- `-DKODAMA_DICTIONARY=OFF` / `-DKODAMA_PITCH_ACCENTS=OFF`: skip generating the bundled data files. By default the configure step downloads the Jitendex zip (re-fetched when a week old) and Kanjium's `accents.txt` and builds the `dictionary` / `pitch_accents` targets with `tools/make_dictionary.cpp` and `tools/make_pitch_accents.cpp`. Turn these off for quick or offline builds; `-DKODAMA_DICTIONARY_ZIP=` / `-DKODAMA_PITCH_ACCENTS_TXT=` use local files instead.
- `-DKODAMA_STATIC=ON`: MinGW single-.exe build.

Packaging: `installer/make_appimage.sh` (Linux AppImage, also run by `.github/workflows/appimage.yml` on release), `installer/make_installer.ps1` + `kodama.iss` (Windows, Inno Setup). `cmake/version.cmake` generates `build/generated/kodama_version.h` from `git describe --tags` on every build (`-dirty` if tracked files are modified).

## Architecture

- `src/core/`: platform logic with **no FLTK dependency**: audio ring buffer and recording (miniaudio), resampling/loudness, whisper transcription, screenshots and frame recording, OCR text assembly, dictionary format/import/lookup, deinflection, pitch accent, Anki field/card formatting and AnkiConnect, HTTP (libcurl), settings/history/stash persistence (`atomic_write`, `config_dir`). This is what the tests cover.
- `src/ui/`: FLTK windows and widgets, plus the stores that wire core state into the UI (`settings_store`, `history_store`, `stash_store`), global hotkeys, downloaders (whisper models, dictionary updates, frequency list), and the controller/clipboard listeners. Main windows: `main_window`, `capture_window` (with `audio_pane` / `screen_pane` sides), `card_window`, `stash_window`, `history_window`, `settings_window`.
- `src/main.cpp`: when launched with a hotkey argument it forwards the press to the running instance and exits (that's how desktop-environment-bound shortcuts work on Linux; see `docs/linux-global-shortcut.md`). Otherwise it sets up crash reporting, stores, the shared transcriber, and the main window.
- Languages: `core/language.h` has a table with a row per language that can be learnt (Japanese; Spanish, experimental) and what differs between them. The one picked is `general.language` in the settings, but lookup, transcription, translation and OCR take it as an argument, so a worker still running when the user switches finishes in the language it started in. What can't be a table entry is a `switch` over `Language`. `docs/other-languages.md` has the plan and the measurements.
- Threading: slow work (transcription, lookups, downloads, fetches) runs on worker threads that hand results back with `Fl::awake(callback, result)`; the callback runs on the UI thread. Workers never touch widget state directly. Follow this pattern for new background work.
- Platform code is switched with `#ifdef _WIN32` inside the same files (e.g. GDI vs. xdg-desktop-portal/sd-bus/grim screenshots, Wayland clipboard). Optional features are compile definitions: `HAVE_ONNXRUNTIME`, `HAVE_SD_BUS`, `HAVE_WAYLAND_CLIENT`.
- Includes are written relative to `src/` (`#include "core/dictionary.h"`).

## Adding code

- `CMakeLists.txt` lists every source file explicitly: add new `.cpp` files to the `kodama` target's list.
- Tests are plain executables with no framework: a local `CHECK` macro, exit code = number of failures (copy the pattern from any file in `tests/`). Each test target in `CMakeLists.txt` names exactly the `src/core/*.cpp` files it needs plus its link libraries, then `add_test`. Tests must not need an audio device, a window, or the network (fake the network responses; see `word_audio_test`).
- `-Wall -Wextra` applies to the project's own targets; keep them warning-free.

## Conventions

- Comments explain behaviour and why, in plain full sentences, from the user's point of view; match that tone.
- Commit messages: `type(scope): <what the user now sees/gets>`, e.g. `feat(pitch): cards get the pitch accent drawn, in a field of their own`, `fix(update): ...`, `docs: ...`, `build: ...`, `ci: ...`.
- Values saved to disk (e.g. `API_IDS` in `core/api.h`, settings keys) must never be renamed; old files would stop loading.
- User-visible features and limitations are documented in README.md (and in-app in `info_window`); update them alongside behaviour changes.
