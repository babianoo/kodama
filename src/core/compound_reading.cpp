#include "core/compound_reading.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// JSON
#include <nlohmann/json.hpp>

#include "core/deinflect.h"
#include "core/dictionary.h"
#include "core/plain_senses.h"
#include "core/word_lookup.h"

// Fewer voiced compounds than this may be chance
static constexpr size_t MIN_VOICED = 3;
static constexpr size_t MAX_EXAMPLES = 3;
// A hiragana or a kanji in UTF-8
static constexpr size_t KANA_BYTES = 3;

// reading with its first sound voiced, e.g. ぐせ for くせ; empty if it can't
// be. Not from katakana: words from other languages don't change.
static std::string voiced(std::string_view reading){
    static constexpr std::pair<std::string_view, std::string_view> SOUNDS[] = {
        {"か", "が"}, {"き", "ぎ"}, {"く", "ぐ"}, {"け", "げ"}, {"こ", "ご"},
        {"さ", "ざ"}, {"し", "じ"}, {"す", "ず"}, {"せ", "ぜ"}, {"そ", "ぞ"},
        {"た", "だ"}, {"ち", "ぢ"}, {"つ", "づ"}, {"て", "で"}, {"と", "ど"},
        {"は", "ば"}, {"ひ", "び"}, {"ふ", "ぶ"}, {"へ", "べ"}, {"ほ", "ぼ"},
    };
    for (const auto& [plain, voice] : SOUNDS)
        if (reading.starts_with(plain)) return std::string(voice) + std::string(reading.substr(plain.size()));
    return {};
}

// Whether rest, what a word has before its last part, makes it a phrase
// rather than a compound: その癖, 悪い癖, 爪を噛む癖. Those are never voiced, so
// they say nothing of the ones that could be. It ends in a particle or a
// verb's plain form, or is an adjective; a verb's stem can end in い too.
static bool makes_phrase(const Dictionary& dictionary, std::string_view rest){
    static constexpr std::string_view ENDINGS = "のなただるうくすつぬむぐぶがをはもとにへ";
    if (rest.size() < KANA_BYTES) return false;
    const std::string_view last = rest.substr(rest.size() - KANA_BYTES);
    if (const size_t at = ENDINGS.find(last); at != std::string_view::npos && at % KANA_BYTES == 0) return true;
    return last == "い" && std::ranges::any_of(dictionary.find(rest), [](const DictionaryRow& row){
        return (word_kinds(row.rules) & KIND_ADJ_I) != 0;
    });
}

CompoundReading compound_reading(const Dictionary& dictionary, std::string_view word, std::string_view reading){
    const std::string voiced_reading = voiced(reading);
    if (word.empty() || voiced_reading.empty()) return {};

    // One word of the dictionary, whose spellings share a number
    struct Compound {
        bool plain = false, voiced = false;
        // Its best-known spelling that's voiced
        DictionaryRow row{};
    };
    // Lower is better known
    const auto rank = [](const DictionaryRow& row){
        const bool common = row.tags.find("★") != std::string_view::npos;
        return std::tuple(!common, -row.score, row.term.size(), row.index);
    };
    std::map<std::int64_t, Compound> compounds;
    for (const DictionaryRow& row : dictionary.find_ending(word)){
        if (!row.redirect.empty()) continue;
        const bool is_voiced = row.reading.size() > voiced_reading.size() && row.reading.ends_with(voiced_reading);
        const bool is_plain = row.reading.size() > reading.size() && row.reading.ends_with(reading);
        // Read another way altogether, like へき in 潔癖
        if (!is_voiced && !is_plain) continue;
        if (makes_phrase(dictionary, row.term.substr(0, row.term.size() - word.size()))) continue;
        // One without a number is a word of its own
        Compound& compound = compounds[row.sequence > 0 ? row.sequence : -1 - static_cast<std::int64_t>(row.index)];
        compound.plain = compound.plain || is_plain;
        if (is_voiced && (!compound.voiced || rank(row) < rank(compound.row))) compound.row = row;
        compound.voiced = compound.voiced || is_voiced;
    }

    size_t voiced_count = 0, plain_count = 0;
    std::vector<DictionaryRow> examples;
    for (const auto& [sequence, compound] : compounds){
        voiced_count += compound.voiced;
        plain_count += compound.plain;
        // One read both ways, like 手癖, is no example, nor is the word twice,
        // like 月月
        const bool twice = compound.row.term.size() == 2 * word.size() && compound.row.term.starts_with(word);
        if (compound.voiced && !compound.plain && !twice) examples.push_back(compound.row);
    }
    if (voiced_count < MIN_VOICED || voiced_count < plain_count || examples.empty()) return {};

    std::ranges::sort(examples, {}, rank);
    CompoundReading found{.reading = voiced_reading};
    for (const DictionaryRow& row : examples){
        if (found.examples.size() == MAX_EXAMPLES) break;
        found.examples.emplace_back(row.term);
    }
    return found;
}

static bool is_kana(std::string_view word){
    for (size_t at = 0; at < word.size(); at += KANA_BYTES){
        const std::string_view character = word.substr(at, KANA_BYTES);
        if (character < "ぁ" || character > "ヿ") return false;
    }
    return true;
}

bool can_start_compound(const Dictionary& dictionary, std::string_view before){
    if (before.empty()) return false;
    // The word its last character is in
    size_t last = before.size() - 1;
    while (last > 0 && (static_cast<unsigned char>(before[last]) & 0xC0) == 0x80) --last;
    const auto [begin, end] = word_in_sentence(dictionary, before, last);
    const std::string word(before.substr(begin, end - begin));
    if (word.empty()) return false;

    // What it is as it's written: the best-known word if there are several
    const DictionaryRow* best = nullptr;
    const std::vector<DictionaryRow> rows = dictionary.find(word);
    for (const DictionaryRow& row : rows){
        // One in kana may be listed under its kanji, e.g. あまり
        if (!row.redirect.empty() || (row.term != word && !is_kana(word))) continue;
        if (!best || row.score > best->score) best = &row;
    }
    bool noun = false;
    if (best){
        for (const WordSense& sense : plain_senses(dictionary.definitions(*best))){
            for (const std::string& part : sense.parts_of_speech){
                noun = noun || part == "noun";
                // More likely on its own than in a compound
                for (const char* alone : {"adverb", "pronoun", "particle", "conjunction", "numeric", "adjectival"})
                    if (part == alone) return false;
            }
        }
    }
    // A single kana is hardly ever either
    if (word.size() <= KANA_BYTES && is_kana(word)) return false;
    if (noun) return true;

    // A verb's stem is what ます goes after. Only that: 食べて would be
    // taken for one through 食べてます.
    return std::ranges::any_of(deinflect(word + "ます"), [&](const Deinflection& candidate){
        return candidate.steps.size() == 1 && std::ranges::any_of(dictionary.find(candidate.word), [&](const DictionaryRow& row){
            return (word_kinds(row.rules) & candidate.kinds) != 0;
        });
    });
}

void add_compound_readings(const Dictionary& dictionary, std::string_view before, WordLookup& found){
    if (before.empty() || found.entries.empty() || !can_start_compound(dictionary, before)) return;
    for (WordEntry& entry : found.entries){
        if (entry.same_reading || entry.forms.empty()) continue;
        const WordForm& main = entry.forms.front();
        if (main.word.empty() || main.word != found.matched) continue;
        CompoundReading compound = compound_reading(dictionary, main.word, main.reading);
        if (compound.empty()) continue;

        // The compound itself, if the dictionary has it, knows better. Its
        // start is anywhere in before: 口 is in 彼の口.
        bool listed = false, listed_voiced = false;
        for (size_t at = 0; at < before.size(); ++at){
            if ((static_cast<unsigned char>(before[at]) & 0xC0) == 0x80) continue;
            const std::string whole = std::string(before.substr(at)) + main.word;
            for (const DictionaryRow& row : dictionary.find(whole)){
                if (row.term != whole || !row.redirect.empty()) continue;
                listed = true;
                listed_voiced = listed_voiced || row.reading.ends_with(compound.reading);
            }
        }
        if (!listed || listed_voiced) entry.compound = std::move(compound);
    }
}
