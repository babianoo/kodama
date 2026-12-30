#include "core/word_at.h"

#include "core/latin.h"

namespace {
// What a character is written in, as far as where a word ends goes
enum class Script { None, Latin, Kanji, Hiragana, Katakana, Hangul };
}

// The character that starts at text[at]. 0 for a byte that doesn't start one.
static char32_t character(std::string_view text, size_t at){
    const auto byte = [&](size_t i){ return static_cast<unsigned char>(text[at + i]); };
    const unsigned char first = byte(0);
    if (first < 0x80) return first;
    const size_t length = (first >> 5) == 0x6 ? 2 : (first >> 4) == 0xE ? 3 : (first >> 3) == 0x1E ? 4 : 0;
    if (length == 0 || at + length > text.size()) return 0;
    char32_t c = first & (0x7F >> length);
    for (size_t i = 1; i < length; ++i) c = (c << 6) | (byte(i) & 0x3F);
    return c;
}

static Script script_of(char32_t c){
    if (is_latin_letter(c) || (c >= '0' && c <= '9')) return Script::Latin;
    // Full-width ones: ０ to ９, Ａ to Ｚ, ａ to ｚ
    if ((c >= 0xFF10 && c <= 0xFF19) || (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A)) return Script::Latin;
    if (c >= 0x3041 && c <= 0x309F) return Script::Hiragana;
    // Not ・, which goes between words. With ー, and the half-width ones
    if ((c >= 0x30A1 && c <= 0x30FF && c != 0x30FB) || (c >= 0xFF66 && c <= 0xFF9F)) return Script::Katakana;
    // With 々 and 〆
    if ((c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0xF900 && c <= 0xFAFF)
        || (c >= 0x20000 && c <= 0x3FFFF) || c == 0x3005 || c == 0x3006) return Script::Kanji;
    if (c >= 0xAC00 && c <= 0xD7A3) return Script::Hangul;
    return Script::None;
}

static bool continues(std::string_view text, size_t at){
    return (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80;
}

// Grows from the character at offset both ways while wanted says so
template <typename Wanted>
static std::pair<size_t, size_t> grown(std::string_view text, size_t offset, size_t max_chars, const Wanted& wanted){
    if (offset >= text.size()) return {offset, offset};
    while (offset > 0 && continues(text, offset)) --offset;
    if (!wanted(character(text, offset))) return {offset, offset};

    size_t begin = offset, end = offset;
    for (size_t n = 0; n < max_chars && begin > 0; ++n){
        size_t before = begin - 1;
        while (before > 0 && continues(text, before)) --before;
        if (!wanted(character(text, before))) break;
        begin = before;
    }
    for (size_t n = 0; n <= max_chars && end < text.size() && wanted(character(text, end)); ++n){
        ++end;
        while (end < text.size() && continues(text, end)) ++end;
    }
    return {begin, end};
}

std::pair<size_t, size_t> word_at(std::string_view text, size_t offset){
    if (offset >= text.size()) return {offset, offset};
    size_t start = offset;
    while (start > 0 && continues(text, start)) --start;
    const char32_t clicked = character(text, start);
    Script script = script_of(clicked);
    // ー goes on after hiragana too: らーめん
    constexpr char32_t LONG_VOWEL = 0x30FC;
    if (clicked == LONG_VOWEL && start > 0){
        size_t before = start - 1;
        while (before > 0 && continues(text, before)) --before;
        if (script_of(character(text, before)) == Script::Hiragana) script = Script::Hiragana;
    }
    if (script == Script::None) return {start, start};
    auto [begin, end] = grown(text, start, text.size(), [&](char32_t c){
        return script_of(c) == script || (script == Script::Hiragana && c == LONG_VOWEL);
    });
    // One at the start is the end of the katakana before it: コーヒーと
    while (script == Script::Hiragana && begin < end && character(text, begin) == LONG_VOWEL) begin += 3;
    return {begin, end};
}

std::pair<size_t, size_t> japanese_run_at(std::string_view text, size_t offset, size_t max_chars){
    return grown(text, offset, max_chars, [](char32_t c){
        const Script script = script_of(c);
        return script == Script::Kanji || script == Script::Hiragana || script == Script::Katakana;
    });
}
