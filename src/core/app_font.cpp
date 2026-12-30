#include "core/app_font.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fstream>
#include <iterator>
#include <system_error>

#include "core/config_dir.h"
#endif

#ifdef _WIN32

std::vector<std::uint8_t> app_font(AppFont font){
    HMODULE exe = GetModuleHandleW(nullptr);
    // RT_RCDATA, as a wide string: windows.h makes it a narrow one here
    HRSRC resource = FindResourceW(exe, font == AppFont::Bold ? L"FONT_BOLD" : L"FONT_REGULAR", MAKEINTRESOURCEW(10));
    if (!resource) return {};
    HGLOBAL loaded = LoadResource(exe, resource);
    const auto* bytes = loaded ? static_cast<const std::uint8_t*>(LockResource(loaded)) : nullptr;
    if (!bytes) return {};
    return {bytes, bytes + SizeofResource(exe, resource)};
}

#else

std::filesystem::path app_font_path(AppFont font){
    namespace fs = std::filesystem;
    const fs::path program = program_dir();
    std::error_code error;
    fs::path folder = program / "fonts";
    if (!fs::exists(folder, error)) folder = program.parent_path() / "share" / "kodama" / "fonts";
    return folder / (font == AppFont::Bold ? "IBMPlexSansJP-Bold.ttf" : "IBMPlexSansJP-Regular.ttf");
}

std::vector<std::uint8_t> app_font(AppFont font){
    std::ifstream in(app_font_path(font), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

#endif
