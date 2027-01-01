#include "core/transcript.h"

#include <algorithm>
#include <limits>
#include <string_view>

#include "core/latin.h"

// Bytes in a UTF-8 character that starts with lead. 1 for a byte that
// can't start one, so a broken byte is a character of its own.
static size_t sequence_length(unsigned char lead){
    if (lead >= 0xC0 && lead < 0xE0) return 2;
    if (lead >= 0xE0 && lead < 0xF0) return 3;
    if (lead >= 0xF0 && lead < 0xF8) return 4;
    return 1;
}

static bool is_continuation(char byte){
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

// Whether s ends with a whole character, not partway through one
static bool ends_whole(std::string_view s){
    // The last character's first byte is at most 3 back
    size_t lead = s.size();
    for (int back = 0; back < 4 && lead > 0; ++back){
        --lead;
        if (!is_continuation(s[lead])) return s.size() - lead >= sequence_length(static_cast<unsigned char>(s[lead]));
    }
    // Empty, or only continuation bytes: broken, and more won't mend it
    return true;
}

// The character starting at s[i], and in length how many bytes it takes.
// A broken one is its first byte, as it is.
static char32_t decode(std::string_view s, size_t i, size_t& length){
    const auto lead = static_cast<unsigned char>(s[i]);
    length = sequence_length(lead);
    if (length == 1 || i + length > s.size()){
        length = 1;
        return lead;
    }
    char32_t c = lead & (0x7F >> length);
    for (size_t k = 1; k < length; ++k){
        if (!is_continuation(s[i + k])){
            length = 1;
            return lead;
        }
        c = (c << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    }
    return c;
}

// ASCII letters and digits
static bool is_latin(char c){
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// Whether the characters on either side of text[at] are both Latin letters or
// digits, accented ones too: canci and ón are one word
static bool latin_runs_on(std::string_view text, size_t at){
    if (at == 0) return false;
    size_t before = at - 1, length = 1;
    while (before > 0 && at - before < 4 && is_continuation(text[before])) --before;
    const auto runs_on = [&](size_t i){
        const char32_t c = decode(text, i, length);
        return is_latin_letter(c) || (c >= '0' && c <= '9');
    };
    return runs_on(before) && runs_on(at);
}

// Spaces, punctuation and symbols, which aren't what's unsure about a word
static bool is_filler(char32_t c){
    if (c < 0x80) return !is_latin(static_cast<char>(c));
    return (c >= 0x00A0 && c <= 0x00BF)      // No-break space, « » ¿...
        || (c >= 0x2000 && c <= 0x206F)      // Spaces, dashes, quotes, … ‥ ※...
        || (c >= 0x2600 && c <= 0x27BF)      // Symbols, e.g. ♪
        || (c >= 0x3000 && c <= 0x3004)      // Ideographic space 、 。 〃 〄
        || (c >= 0x3008 && c <= 0x3020)      // Brackets 「」『』【】..., 〜
        || c == 0x30FB                       // ・
        || (c >= 0xFF01 && c <= 0xFF0F)      // Full-width ！ （ ）...
        || (c >= 0xFF1A && c <= 0xFF20)      // ： ？...
        || (c >= 0xFF3B && c <= 0xFF40)
        || (c >= 0xFF5B && c <= 0xFF65);     // ～, and half-width 。「」、・
}

Transcript make_transcript(std::span<const TranscriptToken> tokens, float unsure_below){
    // Words cover all of text, one after another
    struct Word {
        size_t begin, end;
        float p;
        double until;
    };
    std::string text;
    std::vector<Word> words;
    // Where the tokens not yet in a word start: so far they end partway
    // through a character. And the least likely of them.
    size_t pending = 0;
    float pending_p = 1;
    // When the last of them had been said. Never goes back, and stays as it
    // was for a token whose own time is missing.
    double until = 0;
    bool timed = false;
    for (const TranscriptToken& token : tokens){
        if (token.text.empty()) continue;
        text += token.text;
        pending_p = std::min(pending_p, token.p);
        timed = timed || token.until >= 0;
        until = std::max(until, token.until);
        if (!ends_whole(text)) continue;

        if (!words.empty() && latin_runs_on(text, pending)){
            words.back().end = text.size();
            words.back().p = std::min(words.back().p, pending_p);
            words.back().until = until;
        } else words.push_back({pending, text.size(), pending_p, until});
        pending = text.size();
        pending_p = 1;
    }
    // Cut off partway through a character
    if (pending < text.size()) words.push_back({pending, text.size(), pending_p, until});

    // Trimmed, since segments start with a space
    static constexpr const char* SPACE = " \t\r\n";
    const size_t first = text.find_first_not_of(SPACE);
    if (first == std::string::npos) return {};
    const size_t last = text.find_last_not_of(SPACE) + 1;

    Transcript transcript{.text = text.substr(first, last - first), .unsure = {}};
    for (const Word& word : words){
        // Not one that's only space that was trimmed off
        if (timed && word.end > first && word.begin < last)
            transcript.times.push_back({std::min(word.end, last) - first, word.until});
        if (!(word.p < unsure_below)) continue;
        // Without the spaces and punctuation at its edges. Those take in
        // any space, so it's all inside the trimmed text.
        const std::string_view within = std::string_view(text).substr(0, word.end);
        size_t begin = word.end, end = word.end;
        for (size_t i = word.begin, length = 1; i < word.end; i += length){
            if (is_filler(decode(within, i, length))) continue;
            if (begin == word.end) begin = i;
            end = i + length;
        }
        // Only punctuation, e.g. a 。 it wasn't sure where to put
        if (begin == word.end) continue;
        transcript.unsure.push_back({begin - first, end - first, word.p});
    }
    return transcript;
}

// Brackets and the like, which go with what comes after them
static bool is_opening(char32_t c){
    return std::u32string_view(U"([¿¡«“‘「『（【〈《〔").contains(c);
}

// Punctuation that a sentence or a phrase ends with. Not a space, which is
// after every word in Latin script, and not ・, which is inside names.
static bool ends_phrase(char32_t c){
    return std::u32string_view(U".,!?;:)…‥»”。、！？」』）】").contains(c);
}

// The longest a word can have taken to say, in seconds per byte of it: a kana
// or a kanji is 3, so about half a second. Any more time between it and the
// word before is a pause.
static constexpr double LONGEST_PER_BYTE = 0.15;
// And however many bytes it has
static constexpr double LONGEST_WORD = 1.0;
// How many seconds nearer the end of a phrase counts as being: about as far off
// as whisper's times are. With more, a short word that was left out on purpose
// comes along.
static constexpr double PHRASE_PULL = 0.12;

std::optional<Transcript> transcript_part(const Transcript& transcript, double from, double to){
    if (transcript.times.empty() || transcript.text.empty()) return std::nullopt;
    const std::string_view text = transcript.text;

    // The pieces that say something, each with the punctuation beside it. Its
    // own time isn't used: whisper often has the pause after a word on it.
    struct Word {
        size_t begin, end;
        double from, until;
        bool phrase_end;
    };
    std::vector<Word> words;
    size_t begin = 0;
    double said = 0;
    for (const TimedPiece& piece : transcript.times){
        if (piece.end <= begin || piece.end > text.size()) continue;
        const std::string_view upto = text.substr(0, piece.end);
        size_t bytes = 0;
        bool opens = false, phrase_end = false;
        for (size_t i = begin, length = 1; i < piece.end; i += length){
            const char32_t c = decode(upto, i, length);
            if (!is_filler(c)){
                bytes += length;
                phrase_end = false;
            } else if (ends_phrase(c)) phrase_end = true;
            opens = is_opening(c);
        }
        if (bytes == 0){
            // Goes with the word before it, or the one after if it opens
            // something, or is first
            if (!opens && !words.empty()){
                words.back().end = piece.end;
                words.back().phrase_end = words.back().phrase_end || phrase_end;
                begin = piece.end;
            }
            continue;
        }
        const double longest = std::min(LONGEST_WORD, static_cast<double>(bytes) * LONGEST_PER_BYTE);
        words.push_back({begin, piece.end, std::max(said, piece.until - longest), piece.until, phrase_end});
        said = piece.until;
        begin = piece.end;
    }
    Transcript part;
    if (words.empty() || from >= to) return part;

    // Where to cut for an edge of the part: before words[n], or after the
    // last one. Each place is the whole pause between two words, so an edge
    // anywhere in it is right there, and one partway through a word goes to
    // the nearer side of it.
    constexpr double FOREVER = std::numeric_limits<double>::infinity();
    const auto cut = [&](double edge, double pull, bool last_of_equal){
        size_t nearest = 0;
        double least = FOREVER;
        for (size_t n = 0; n <= words.size(); ++n){
            const double opens_at = n == 0 ? -FOREVER : words[n - 1].until;
            const double closes_at = n == words.size() ? FOREVER : words[n].from;
            double off = std::max({0.0, opens_at - edge, edge - closes_at});
            if (n == 0 || n == words.size() || words[n - 1].phrase_end) off -= pull;
            if (off < least || (last_of_equal && off == least)){
                nearest = n;
                least = off;
            }
        }
        return nearest;
    };
    size_t first = cut(from, PHRASE_PULL, false), last = cut(to, PHRASE_PULL, true);
    // A short word, which both edges were pulled to the same side of
    if (first >= last){
        first = cut(from, 0, false);
        last = cut(to, 0, true);
    }
    // Inside one long word, or over where two meet: the one most of it is in
    if (first >= last){
        double most = 0;
        for (size_t n = 0; n < words.size(); ++n){
            const double in = std::min(to, words[n].until) - std::max(from, words[n].from);
            if (in <= most) continue;
            most = in;
            first = n;
            last = n + 1;
        }
        // Mostly in a pause
        if (most < (to - from) / 2) return part;
    }

    size_t part_begin = words[first].begin, part_end = words[last - 1].end;
    const auto is_space = [](char c){ return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (part_begin < part_end && is_space(text[part_begin])) ++part_begin;
    while (part_end > part_begin && is_space(text[part_end - 1])) --part_end;
    part.text = text.substr(part_begin, part_end - part_begin);
    for (const UnsureWord& word : transcript.unsure)
        if (word.begin >= part_begin && word.end <= part_end)
            part.unsure.push_back({word.begin - part_begin, word.end - part_begin, word.p});
    return part;
}

bool has_invented_repeat(std::string_view text, double seconds){
    std::u32string letters;
    size_t bytes = 0;
    for (size_t i = 0, length = 1; i < text.size(); i += length){
        char32_t c = decode(text, i, length);
        if (is_filler(c)) continue;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        letters += c;
        bytes += length;
    }
    if (static_cast<double>(bytes) <= REPEATED_BYTES_PER_SECOND * seconds) return false;

    // Whether part is something of that many letters, over and over
    const auto made_of = [](std::u32string_view part, size_t length){
        return part.substr(length) == part.substr(0, part.size() - length);
    };
    for (size_t line = REPEATED_LETTERS; line * 2 <= letters.size(); ++line){
        // A line that's there again right after itself is as many letters in
        // a row that are each the same as the one that far on
        size_t same = 0;
        for (size_t i = 0; i + line < letters.size(); ++i){
            same = letters[i] == letters[i + line] ? same + 1 : 0;
            if (same < line) continue;
            // Unless it's a shorter one many times, e.g. はい five times
            const std::u32string_view twice = std::u32string_view(letters).substr(i + 1 - line, line * 2);
            bool shorter = false;
            for (size_t length = 1; length < REPEATED_LETTERS && !shorter; ++length) shorter = made_of(twice, length);
            if (!shorter) return true;
        }
    }
    return false;
}
