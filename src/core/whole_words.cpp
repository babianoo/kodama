#include "core/whole_words.h"

#include <algorithm>

#include "core/latin.h"

// The character that starts at text[at], and how many bytes it takes. A
// byte that doesn't start valid UTF-8 is one of its own.
static char32_t decode(std::string_view text, size_t at, size_t& length){
    const auto byte = [&](size_t i){ return static_cast<unsigned char>(text[at + i]); };
    const unsigned char first = byte(0);
    length = (first >> 5) == 0x6 ? 2 : (first >> 4) == 0xE ? 3 : (first >> 3) == 0x1E ? 4 : 1;
    if (at + length > text.size()) length = 1;
    char32_t c = length == 1 ? first : first & (0x7F >> length);
    for (size_t i = 1; i < length; ++i) c = (c << 6) | (byte(i) & 0x3F);
    return c;
}

static std::u32string decoded(std::string_view text){
    std::u32string out;
    for (size_t at = 0, length = 1; at < text.size(); at += length) out += decode(text, at, length);
    return out;
}

static std::string encoded(std::u32string_view text){
    std::string out;
    for (char32_t c : text){
        const size_t size = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (size == 1){
            out += static_cast<char>(c);
            continue;
        }
        static constexpr unsigned LEAD[] = {0, 0, 0xC0, 0xE0, 0xF0};
        out += static_cast<char>(LEAD[size] | (c >> (6 * (size - 1))));
        for (size_t i = size - 1; i-- > 0;) out += static_cast<char>(0x80 | ((c >> (6 * i)) & 0x3F));
    }
    return out;
}

static bool is_word_char(char32_t c){
    return is_latin_letter(c) || (c >= '0' && c <= '9');
}

std::vector<size_t> whole_word_ends(std::string_view text, size_t max_words){
    std::vector<size_t> ends;
    bool in_word = false;
    for (size_t at = 0, length = 1; at < text.size() && ends.size() < max_words; at += length){
        const bool was_in_word = in_word;
        in_word = is_word_char(decode(text, at, length));
        if (was_in_word && !in_word) ends.push_back(at);
    }
    // All of it, e.g. "EE. UU." with its last dot
    if (!text.empty() && ends.size() < max_words && (ends.empty() || ends.back() != text.size())) ends.push_back(text.size());
    return ends;
}

std::string as_headword(std::string_view text){
    std::u32string out;
    for (char32_t c : decoded(text)){
        const bool blank = c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == 0x00A0;
        if (!blank) out += latin_lower(c);
        else if (!out.empty() && out.back() != ' ') out += U' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return encoded(out);
}

std::string capitalized(std::string_view text){
    std::u32string chars = decoded(text);
    if (!chars.empty()) chars.front() = latin_upper(chars.front());
    return encoded(chars);
}

static std::u32string without_accents(std::u32string text){
    for (char32_t& c : text){
        switch (c){
        case U'á': c = U'a'; break;
        case U'é': c = U'e'; break;
        case U'í': c = U'i'; break;
        case U'ó': c = U'o'; break;
        case U'ú': c = U'u'; break;
        default: break;    // Not ñ and ü, which are letters of their own
        }
    }
    return text;
}

std::vector<std::string> spanish_without_pronouns(std::string_view word){
    static constexpr std::u32string_view PRONOUNS[] = {U"me", U"te", U"se", U"nos", U"os", U"los", U"las", U"les",
                                                       U"lo", U"la", U"le"};
    std::vector<std::string> stems;
    const auto add = [&](const std::u32string& stem){
        for (const std::u32string& written : {stem, without_accents(stem)}){
            const std::string text = encoded(written);
            if (std::ranges::find(stems, text) == stems.end()) stems.push_back(text);
        }
    };
    // Each pronoun rest can end in, leaving a verb as short as "da" or "ve"
    const auto each_ending = [&](const std::u32string& rest, const auto& found){
        for (std::u32string_view pronoun : PRONOUNS)
            if (rest.size() >= pronoun.size() + 2 && rest.ends_with(pronoun))
                found(rest.substr(0, rest.size() - pronoun.size()), pronoun);
    };
    std::vector<std::u32string> twice;
    each_ending(decoded(word), [&](const std::u32string& rest, std::u32string_view last){
        add(rest);
        const bool third = last.starts_with(U"l");
        each_ending(rest, [&](const std::u32string& verb, std::u32string_view pronoun){
            if (pronoun == U"se" && third) add(verb + U"le");
            twice.push_back(verb);
        });
    });
    for (const std::u32string& verb : twice) add(verb);
    return stems;
}
