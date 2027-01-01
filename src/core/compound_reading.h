#pragma once

#include <string_view>

#include "core/word_entry.h"

class Dictionary;
struct WordLookup;

// Rendaku: the first sound of a word is often voiced when it's the end of a
// compound, e.g. くせ is ぐせ in 寝癖. A dictionary has that for the compounds
// it lists, but people make new ones as they speak: ビビり癖 is in none, so
// looking up 癖 there only says くせ, which isn't what was heard.
//
// No rule says which compounds are voiced, so this only says what's usual,
// and shows words that do it: enough to tell what was heard.

// How word, read as reading, is often read as the end of a compound, e.g.
// 癖 / くせ as ぐせ, going by the compounds dictionary has. Empty if fewer
// than three of them are voiced, or fewer than half; or if reading doesn't
// start with a hiragana that can be voiced.
CompoundReading compound_reading(const Dictionary& dictionary, std::string_view word, std::string_view reading);

// Whether a word right after before, the start of a sentence, can make a
// compound with what before ends in: a noun, or a verb's stem, like ビビり.
// Not a particle, an adjective like 悪い, or a word like 俺 or 今日 that's
// more likely on its own. A guess, like word_in_sentence().
bool can_start_compound(const Dictionary& dictionary, std::string_view before);

// Fills in WordEntry::compound of the entries found, which are for what's
// written right after before in a sentence, if can_start_compound(). Only
// for an entry written as it was looked up, and not if the dictionary has
// the compound and it isn't voiced: 一癖 is ひとくせ. Throws like look_up_in().
void add_compound_readings(const Dictionary& dictionary, std::string_view before, WordLookup& found);
