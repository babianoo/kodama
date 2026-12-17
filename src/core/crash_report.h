#pragma once

#include <filesystem>
#include <optional>

// When the app dies, writes a report of why into a folder, so a user can
// send it rather than only say it closed. Nothing is sent anywhere.
//
// Three ways to die are caught:
// - A C++ exception nothing caught. The report has its message and where
//   it was thrown from.
// - abort(), e.g. ggml giving up on the GPU. The report has the reason
//   given to note_abort_reason() if there's one, and the stack.
// - On Windows, a crash: a bad memory access, or a driver failing inside
//   the app. The report has the exception code, the module it happened in
//   and the stack, as module+offset; next to it a minidump for WinDbg.
//
// A report is crash-<date>-<time>.txt. An offset in kodama.exe is turned
// into a function with the release's kodama.exe, which keeps its symbols:
//   nm -C --numeric-sort kodama.exe
// lists them by address; the image base is 0x140000000.

// Called once, early in main(). dir is made if it isn't there.
void install_crash_handler(const std::filesystem::path& dir);

// Called just before something calls abort(), with why, e.g. from ggml's
// abort callback. Goes into the report abort() then writes.
void note_abort_reason(const char* reason);

// The report the last crash left in dir, if there's one the user hasn't
// been told about yet. Only returned once.
std::optional<std::filesystem::path> take_new_crash_report(const std::filesystem::path& dir);
