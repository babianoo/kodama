#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/dictionary.h"
#include "core/word_entry.h"

// Which words of a dictionary mean an English one, so that "hello" finds
// hola. Made while the dictionary file is (import_dictionary()), with each
// phrase's words already in order, so that looking one up later is only
// finding it in a sorted list (Dictionary::find_english()).

// The phrases a definition gives a word's meaning as, e.g. "live" and "be
// alive" for "to live; to be alive (not dead)": what's between commas,
// semicolons, colons and slashes, in small letters, without what's in
// brackets, other punctuation, and a "to", "a", "an" or "the" at the start.
std::vector<std::string> english_phrases(std::string_view definition);

// What a user typed the way english_phrases() has it: "To live" is "live".
// Empty if it isn't one phrase.
std::string english_phrase(std::string_view typed);

// Whether a row's tags say it's not the everyday word for what it means:
// slang, obsolete, literary... or only said in some countries
bool is_uncommon(std::string_view tags);

// Collects a dictionary's phrases, and puts each one's rows in order
class EnglishIndex {
public:
    // Adds a row with definitions, but not one that only says which form of
    // a verb it is. index is what DictionaryWriter::add_row() gave.
    void add(std::uint32_t index, std::string_view term, std::string_view tags, std::string_view rules,
             const std::vector<WordSense>& senses);

    // The phrases, sorted, each with its rows, the likeliest word for it
    // first. english_index.cpp says how that's told.
    EnglishPhrases ranked() const;

private:
    struct Row {
        std::uint32_t index;
        std::string term;
        std::uint32_t glosses;
        // Tagged as slang, obsolete, said in some countries only...
        bool uncommon;
    };
    // That a row has a phrase, and how many come before it there
    struct Use {
        std::uint32_t phrase, row, position;
    };

    std::vector<Row> rows;
    std::vector<Use> uses;
    std::unordered_map<std::string, std::uint32_t> phrases;
    // How many entries of several words each word is in
    std::unordered_map<std::string, std::uint32_t> expressions;
};
