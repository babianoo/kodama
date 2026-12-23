#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// Letters of the Latin alphabet with their accents, as Spanish and the
// languages near it write them. The C library's isalpha() and tolower()
// only know ASCII ones here.

// a to z and the accented ones: á, ñ, ü, ç... Not digits, × or ÷.
constexpr bool is_latin_letter(char32_t c){
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c >= 0x00C0 && c <= 0x024F && c != 0x00D7 && c != 0x00F7)
        || (c >= 0x0300 && c <= 0x036F);    // An accent written on its own, after its letter
}

// c in lower case: A to Z, and À to Þ, which has all of Spanish's. The rest
// as it is.
constexpr char32_t latin_lower(char32_t c){
    const bool capital = (c >= 'A' && c <= 'Z') || (c >= 0x00C0 && c <= 0x00DE && c != 0x00D7);
    return capital ? c + 0x20 : c;
}

// The other way
constexpr char32_t latin_upper(char32_t c){
    const bool small = (c >= 'a' && c <= 'z') || (c >= 0x00E0 && c <= 0x00FE && c != 0x00F7);
    return small ? c - 0x20 : c;
}

// ¡ ¿ and the quotes « », which only go around words
constexpr bool is_latin_punctuation(char32_t c){
    return c == 0x00A1 || c == 0x00BF || c == 0x00AB || c == 0x00BB;
}
