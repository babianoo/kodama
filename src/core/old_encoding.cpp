#include "core/old_encoding.h"

#include <cstddef>
#include <cstdint>

// In a file of its own: windows.h makes macros of names like near and max
#ifdef _WIN32
#include <windows.h>
#else
#include <iconv.h>
#endif

// Windows-1252: a byte a character. Done here rather than by the system,
// since Windows takes the five bytes that mean nothing in it as they are.
static std::optional<std::string> from_windows_1252(std::string_view bytes){
    // 0x80 to 0x9F; the rest are Unicode's own numbers. 0 for none.
    static constexpr std::uint16_t HIGH[32] = {
        0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
        0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178,
    };
    std::string out;
    out.reserve(bytes.size());
    for (char byte : bytes){
        unsigned c = static_cast<unsigned char>(byte);
        if (c >= 0x80 && c < 0xA0 && (c = HIGH[c - 0x80]) == 0) return std::nullopt;
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800){
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::optional<std::string> from_old_encoding(std::string_view bytes, OldEncoding encoding){
    if (encoding == OldEncoding::Windows1252) return from_windows_1252(bytes);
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
