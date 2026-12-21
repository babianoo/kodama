#include "core/old_encoding.h"

#include <cstddef>

// In a file of its own: windows.h makes macros of names like near and max
#ifdef _WIN32
#include <windows.h>
#else
#include <iconv.h>
#endif

std::optional<std::string> from_old_encoding(std::string_view bytes, OldEncoding encoding){
#ifdef _WIN32
    const UINT page = encoding == OldEncoding::ShiftJis ? 932 : 20932;
    const int size = static_cast<int>(bytes.size());
    const int wide_size = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (wide_size <= 0) return std::nullopt;
    std::wstring wide(static_cast<size_t>(wide_size), L'\0');
    MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, bytes.data(), size, wide.data(), wide_size);
    const int out_size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size, nullptr, 0, nullptr, nullptr);
    if (out_size <= 0) return std::nullopt;
    std::string out(static_cast<size_t>(out_size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size, out.data(), out_size, nullptr, nullptr);
    return out;
#else
    // CP932 is Shift-JIS as Windows writes it, with e.g. ① and ～
    const iconv_t converter = iconv_open("UTF-8", encoding == OldEncoding::ShiftJis ? "CP932" : "EUC-JP");
    if (converter == reinterpret_cast<iconv_t>(-1)) return std::nullopt;
    std::string in(bytes);
    // At most 3 bytes for each one there was
    std::string out(bytes.size() * 3 + 1, '\0');
    char* from = in.data();
    char* to = out.data();
    size_t left = in.size(), room = out.size();
    const size_t result = iconv(converter, &from, &left, &to, &room);
    iconv_close(converter);
    if (result == static_cast<size_t>(-1) || left > 0) return std::nullopt;
    out.resize(out.size() - room);
    return out;
#endif
}
