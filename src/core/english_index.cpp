#include "core/english_index.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "core/plain_senses.h"
#include "core/whole_words.h"

// Longer ones are explanations rather than words someone would type
static constexpr size_t MAX_PHRASE_WORDS = 4;

// ---- Phrases ----

// piece without its punctuation and the word it starts with if that's only
// grammar. Its letters are small already.
static std::string tidied_phrase(std::string_view piece){
    std::string phrase;
    for (size_t at = 0; at < piece.size(); ++at){
        char c = piece[at];
        bool part = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'' || c == '-';
        if (piece.substr(at, 2) == "\xE2\x80" && at + 2 < piece.size()){
            // Quotes, dashes and the like (U+2000 to U+203F): only ’ is part
            // of a word
            part = piece[at + 2] == '\x99';
            c = '\'';
            at += 2;
        } else if (static_cast<unsigned char>(c) >= 0x80){
            // A letter with an accent, e.g. in café
            part = true;
        }
        if (part) phrase += c;
        else if (!phrase.empty() && phrase.back() != ' ') phrase += ' ';
    }
    while (!phrase.empty() && phrase.back() == ' ') phrase.pop_back();
    for (std::string_view start : {"to ", "a ", "an ", "the "}){
        if (!phrase.starts_with(start)) continue;
        phrase.erase(0, start.size());
        break;
    }
    return phrase;
}

std::vector<std::string> english_phrases(std::string_view definition){
    std::vector<std::string> phrases;
    std::string piece;
    const auto end_piece = [&]{
        if (std::string phrase = tidied_phrase(piece); !phrase.empty()) phrases.push_back(std::move(phrase));
        piece.clear();
    };
    int depth = 0;
    for (char c : as_headword(definition)){
        if (c == '(' || c == '['){
            ++depth;
        } else if (c == ')' || c == ']'){
            if (depth > 0) --depth;
            piece += ' ';
        } else if (depth > 0){
            continue;
        } else if (c == ',' || c == ';' || c == ':' || c == '/'){
            end_piece();
        } else {
            piece += c;
        }
    }
    end_piece();
    return phrases;
}

std::string english_phrase(std::string_view typed){
    std::vector<std::string> phrases = english_phrases(typed);
    return phrases.size() == 1 ? std::move(phrases.front()) : std::string();
}

// ---- The order ----

// Whether a row's tags say it's not the everyday word for what it means:
// slang, obsolete, literary... or only said in some countries, which wty tags
// with their flags. "reltnl" is an adjective that only means "of" something:
// lácteo is "milk" too.
static bool is_uncommon(std::string_view tags){
    static constexpr std::string_view UNCOMMON[] = {
        "arch", "child", "col", "dated", "derog", "dial", "dialect", "euph", "fam", "hist", "humor", "inf", "jar", "lit",
        "neol", "net", "non-std", "obs", "offens", "pej", "poet", "rare", "regio", "reltnl", "sl", "uncmmn", "vulg"};
    // The first three bytes of the letters flags are made of, U+1F1E6 to
    // U+1F1FF
    if (tags.find("\xF0\x9F\x87") != std::string_view::npos) return true;
    while (!tags.empty()){
        const size_t space = tags.find(' ');
        if (std::ranges::binary_search(UNCOMMON, tags.substr(0, space))) return true;
        if (space == std::string_view::npos) break;
        tags.remove_prefix(space + 1);
    }
    return false;
}

void EnglishIndex::add(std::uint32_t index, std::string_view term, std::string_view tags, std::string_view rules,
                       const std::vector<WordSense>& senses){
    if (senses.empty() || only_a_form_of(rules, senses)) return;

    const auto row = static_cast<std::uint32_t>(rows.size());
    std::uint32_t glosses = 0;
    for (const WordSense& sense : senses)
        for (const std::string& gloss : sense.definitions){
            // The first phrase of the first gloss is what the word means
            // above all
            std::uint32_t position = glosses++;
            for (const std::string& phrase : english_phrases(gloss)){
                if (std::ranges::count(phrase, ' ') < static_cast<std::ptrdiff_t>(MAX_PHRASE_WORDS))
                    uses.push_back({phrases.try_emplace(phrase, static_cast<std::uint32_t>(phrases.size())).first->second,
                                    row, position});
                ++position;
            }
        }
    rows.push_back({index, std::string(term), glosses, is_uncommon(tags)});

    // An expression counts once for each word in it
    if (term.find(' ') == std::string_view::npos) return;
    const std::string expression = as_headword(term);
    std::vector<std::string_view> words;
    for (std::string_view rest = expression; !rest.empty();){
        const size_t space = rest.find(' ');
        words.push_back(rest.substr(0, space));
        rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
    }
    std::ranges::sort(words);
    words.erase(std::unique(words.begin(), words.end()), words.end());
    for (std::string_view word : words) ++expressions[std::string(word)];
}

// wty doesn't say how common a word is, so what it does say has to do:
//   - how early in the entry the meaning comes. dar means "to give" first,
//     and "to hit" far down.
//   - how many meanings the entry has, and how many expressions the word is
//     in: everyday words have more of both. The expressions only count for a
//     word's biggest entry. Those with ave are about birds, not about the
//     greeting it also was.
//   - tags like slang or obsolete
//   - how far down the dictionary it is. wty keeps the order Wiktionary's
//     pages were made in, and the everyday words were made first.
// The weights were picked on 134 everyday English words. Of 86 others,
// written down after that, 63 give a word one would expect first, and 81
// among the first three. docs/other-languages.md has more on that.
EnglishPhrases EnglishIndex::ranked() const {
    // Each word's biggest entry, the first of those as big
    std::unordered_map<std::string_view, std::uint32_t> biggest;
    for (std::uint32_t r = 0; r < rows.size(); ++r){
        const auto [found, added] = biggest.try_emplace(rows[r].term, r);
        if (!added && rows[r].glosses > rows[found->second].glosses) found->second = r;
    }

    // What each row brings to all its phrases. Lower is better.
    std::vector<double> standing(rows.size());
    for (std::uint32_t r = 0; r < rows.size(); ++r){
        const Row& row = rows[r];
        double score = -0.5 * std::log2(1.0 + row.glosses) + 0.2 * std::log2(1.0 + row.index / 1000.0);
        if (row.uncommon) score += 1.5;
        if (biggest.at(row.term) == r)
            if (const auto found = expressions.find(as_headword(row.term)); found != expressions.end())
                score -= 0.35 * std::log2(1.0 + found->second);
        standing[r] = score;
    }

    // A row that gives a phrase twice has it where it's first
    std::vector<Use> sorted = uses;
    std::ranges::sort(sorted, {}, [](const Use& use){ return std::tuple(use.phrase, use.row, use.position); });
    const auto [again, end] = std::ranges::unique(sorted, {}, [](const Use& use){ return std::pair(use.phrase, use.row); });
    sorted.erase(again, end);
    std::ranges::sort(sorted, {}, [&](const Use& use){
        return std::tuple(use.phrase, use.position + standing[use.row], rows[use.row].index);
    });

    EnglishPhrases list(phrases.size());
    for (const auto& [phrase, number] : phrases) list[number].first = phrase;
    for (const Use& use : sorted) {
        const Row& row = rows[use.row];
        list[use.phrase].second.push_back({row.index, use.position, biggest.at(row.term) == use.row});
    }
    std::ranges::sort(list, {}, &EnglishPhrases::value_type::first);
    return list;
}
