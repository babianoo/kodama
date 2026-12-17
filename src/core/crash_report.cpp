#include "core/crash_report.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <typeinfo>

// GCC and Clang: for the exception's type as written, not mangled
#include <cxxabi.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// After windows.h, which it needs
#include <dbghelp.h>
#else
#include <execinfo.h>
#endif

// Made at build time from git describe (cmake/version.cmake)
#include "kodama_version.h"

// Holds the newest report's name until the next start has told the user
static constexpr const char* NEW_MARKER = "new";
// Frames kept from the stack
static constexpr int MAX_FRAMES = 48;

// Set by install_crash_handler(). What runs when the app dies only reads
// them, so nothing there has to be made then.
static std::filesystem::path report_dir;
// From note_abort_reason(), for the report abort() writes
static char abort_reason[2048];
// Set once a report is written, so abort() after on_terminate() doesn't
// write a second one
static std::atomic<bool> reported{false};
#ifdef _WIN32
static std::wstring report_dir_w;
#endif

// "crash-20261217-153012", from the local time now
static std::string report_name(){
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char name[32];
    std::strftime(name, sizeof name, "crash-%Y%m%d-%H%M%S", &local);
    return name;
}

static void mark_new(const std::string& name){
    std::ofstream(report_dir / NEW_MARKER) << name;
}

#ifdef _WIN32
// "AudioSes.dll+0x1a2b3", or the bare address if no module has it
static std::string describe(const void* address){
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module)){
        char text[32];
        std::snprintf(text, sizeof text, "0x%llx", reinterpret_cast<unsigned long long>(address));
        return text;
    }
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    const wchar_t* file = path;
    for (DWORD i = 0; i < length; ++i)
        if (path[i] == L'\\' || path[i] == L'/') file = path + i + 1;
    char name[MAX_PATH * 3] = "?";
    WideCharToMultiByte(CP_UTF8, 0, file, -1, name, sizeof name, nullptr, nullptr);
    char text[MAX_PATH * 3 + 32];
    std::snprintf(text, sizeof text, "%s+0x%llx", name,
                  static_cast<unsigned long long>(static_cast<const char*>(address) - reinterpret_cast<const char*>(module)));
    return text;
}

// The stack of the thread calling it, a frame a line. On a crash that
// starts with the handler and Windows' exception dispatch, then where it
// happened.
static std::string stack_lines(){
    void* frames[MAX_FRAMES];
    const USHORT count = RtlCaptureStackBackTrace(0, MAX_FRAMES, frames, nullptr);
    std::string lines;
    for (USHORT i = 0; i < count; ++i) lines += "  " + describe(frames[i]) + '\n';
    return lines;
}
#else
static std::string stack_lines(){
    void* frames[MAX_FRAMES];
    const int count = backtrace(frames, MAX_FRAMES);
    std::unique_ptr<char*, decltype(&std::free)> symbols(backtrace_symbols(frames, count), &std::free);
    std::string lines;
    for (int i = 0; symbols && i < count; ++i) lines += std::string("  ") + symbols.get()[i] + '\n';
    return lines;
}
#endif

static std::string header(){
    return std::string("Kodama ") + KODAMA_VERSION + " closed unexpectedly.\n\n";
}

// A report of what, with the stack of the thread calling it. Only the
// first is written.
static void write_report(const std::string& what){
    if (reported.exchange(true)) return;
    try {
        const std::string name = report_name();
        std::ofstream(report_dir / (name + ".txt")) << header() << what << "\n\nStack:\n" << stack_lines();
        mark_new(name);
    } catch (...){
        // Nothing more can be done: the app is closing either way
    }
}

// An exception nothing caught. GCC calls this before unwinding the stack,
// so the stack is still where it was thrown.
[[noreturn]] static void on_terminate(){
    std::string what = "std::terminate() was called with no exception";
    if (const std::exception_ptr current = std::current_exception()){
        try {
            std::rethrow_exception(current);
        } catch (const std::exception& e){
            int status = 0;
            std::unique_ptr<char, decltype(&std::free)> type(
                abi::__cxa_demangle(typeid(e).name(), nullptr, nullptr, &status), &std::free);
            what = std::string("Uncaught ") + (type ? type.get() : typeid(e).name()) + ": " + e.what();
        } catch (...){
            what = "Uncaught exception that isn't a std::exception";
        }
    }
    write_report(what);
    std::abort();
}

// abort(): on Windows it raises SIGABRT, then ends the app without the
// unhandled exception filter ever seeing it
static void on_abort(int){
    write_report(abort_reason[0] ? std::string("abort() called: ") + abort_reason
                                 : std::string("abort() called, with no reason given"));
}

#ifdef _WIN32
static void write_file(const std::wstring& path, const std::string& text){
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
}

// A crash. Runs on the thread that crashed, with the app in an unknown
// state, so it does as little as it can. Returns so Windows goes on as it
// would have, e.g. logging it in the Event Viewer.
static LONG WINAPI on_crash(EXCEPTION_POINTERS* info){
    const EXCEPTION_RECORD& record = *info->ExceptionRecord;
    // A C++ exception with no catch for it: GCC throws them as these. As
    // MinGW's own handler does (this one replaces it), carry on, so the
    // throw returns and the C++ runtime calls std::terminate(), whose
    // report has the exception's message.
    constexpr DWORD GCC_THROW = 0x20474343, GCC_UNWIND = 0x21474343, GCC_FORCED = 0x22474343;
    if ((record.ExceptionCode == GCC_THROW || record.ExceptionCode == GCC_UNWIND ||
         record.ExceptionCode == GCC_FORCED) && !(record.ExceptionFlags & EXCEPTION_NONCONTINUABLE))
        return EXCEPTION_CONTINUE_EXECUTION;

    // Crashing in here again lands here again
    if (reported.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;

    char line[128];
    std::snprintf(line, sizeof line, "Exception 0x%08lx", static_cast<unsigned long>(record.ExceptionCode));
    std::string text = header() + line + " at " + describe(record.ExceptionAddress) + '\n';
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2){
        const ULONG_PTR kind = record.ExceptionInformation[0];
        std::snprintf(line, sizeof line, "%s address 0x%llx\n",
                      kind == 0 ? "Reading" : kind == 1 ? "Writing" : "Executing",
                      static_cast<unsigned long long>(record.ExceptionInformation[1]));
        text += line;
    }
    text += "\nStack:\n" + stack_lines();

    const std::string name = report_name();
    const std::wstring base = report_dir_w + std::wstring(name.begin(), name.end());
    write_file(base + L".txt", text);
    // Before the dump, which is the likelier of the two to fail
    mark_new(name);

    HANDLE dump = CreateFileW((base + L".dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dump != INVALID_HANDLE_VALUE){
        MINIDUMP_EXCEPTION_INFORMATION exception{GetCurrentThreadId(), info, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, MiniDumpNormal, &exception, nullptr,
                          nullptr);
        CloseHandle(dump);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void install_crash_handler(const std::filesystem::path& dir){
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    report_dir = dir;
#ifdef _WIN32
    report_dir_w = dir.wstring() + L'\\';
    SetUnhandledExceptionFilter(on_crash);
#endif
    // Replaces ggml's, which only prints a backtrace a GUI app has nowhere
    // to show
    std::set_terminate(on_terminate);
    std::signal(SIGABRT, on_abort);
}

void note_abort_reason(const char* reason){
    std::snprintf(abort_reason, sizeof abort_reason, "%s", reason ? reason : "");
}

std::optional<std::filesystem::path> take_new_crash_report(const std::filesystem::path& dir){
    std::string name;
    if (!(std::ifstream(dir / NEW_MARKER) >> name)) return std::nullopt;
    std::error_code error;
    std::filesystem::remove(dir / NEW_MARKER, error);
    const std::filesystem::path report = dir / (name + ".txt");
    if (!std::filesystem::exists(report, error)) return std::nullopt;
    return report;
}
