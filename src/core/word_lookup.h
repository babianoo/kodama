#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/language.h"
#include "core/word_entry.h"

class Dictionary;
class FrequencyList;
class PitchAccents;

// Looking a word up: in the dictionary file on this computer if there is
// one, which also finds a word from an inflected form of it, and on
// jisho.org otherwise, if it's Japanese.

struct WordLookup {
    // Best match first. Empty if nothing was found.
    std::vector<WordEntry> entries;
    // The part of the text the entries are for, as it's written there:
    // all of it, or its start when only that is a word (see look_up_in()).
    // Empty if nothing was found.
    std::string matched;
    // Nothing was found, but the text could still be an English word: the
    // dictionary file is from before those were listed (lacks_english())
    bool english_unknown = false;
};

// Looks text up in dictionary: as it's written, and as every dictionary
// form it could be an inflection of, e.g. 悩んでた as 悩む. Words that are
// spellings of one another come as one entry, the best-known spelling
// first, and a word found as written before one found from an inflection.
//
// With from_start, text is where a word starts rather than a word: if all
// of it isn't one, ever less of its end is tried, so 悩んでたかも finds
// 悩む from 悩んでた. That's for a selection in a sentence, which often
// takes in a particle too. Without it only the whole text counts, as for
// what's typed in a search box.
//
// In a language that puts spaces between words, like Spanish, only whole
// words are tried: with from_start, ever fewer of text's. Capitals don't
// matter, since a word gets one at the start of a sentence: España is found
// from españa, and what's only a name comes after the word, Como after como.
// The forms such a dictionary lists, like vivieron, give the word they're of;
// an entry that says nothing but which form it is ("second-person singular
// imperative of ayudar combined with me") comes after that word, and one for
// a letter's name or an obsolete word after those.
//
// There, without from_start, a text is taken for an English word too, and the
// words that mean it come after those it is (WordEntry::by_meaning), the
// likeliest first: "hello" gives hola, and "red" the Spanish red, then rojo.
// A selection is from something said in the language, so it never is.
// frequencies, the language's list if there is one, puts them in a better
// order than the dictionary file's own.
//
// Throws std::runtime_error if the dictionary file can't be read any more.
WordLookup look_up_in(const Dictionary& dictionary, std::string_view text, bool from_start,
                      Language language = Language::Japanese, const FrequencyList* frequencies = nullptr);

// The word of a Japanese text that the character at offset, a byte offset
// into it, is part of, as byte offsets, begin up to end, with the ending
// it's inflected with: 悩んでた in 彼は悩んでたよ. Japanese has no spaces, so
// the sentence is split into the words of dictionary it most likely is, the
// fewest and plainest that make all of it. That can be wrong, mostly between
// words in kana. Empty (begin == end) on what isn't Japanese. Takes some
// milliseconds, so not on the UI thread. Throws like look_up_in().
std::pair<size_t, size_t> word_in_sentence(const Dictionary& dictionary, std::string_view text, size_t offset);

// The dictionary lookups in language use: the one shipped next to the program, or the
// newer of it and the one the user updated to, in
// data_dir()/dictionary. nullptr if there's neither, or it can't be read.
// Only one is kept open, the last language's: the Spanish one takes 89 MB of
// memory. One still being looked up in stays until that's done.
// Opened the first time it's asked for, which takes a moment, so not on
// the UI thread; safe to call from any thread after that too.
std::shared_ptr<const Dictionary> current_dictionary(Language language);
// Makes current_dictionary() look again, after an update put a new file
// there. Lookups already running keep the one they have.
void reload_dictionary();

// Fills in each entry's frequencies from list, for its first form, as
// Yomitan shows a frequency dictionary's beside a word
void add_frequencies(const FrequencyList& list, std::vector<WordEntry>& entries);

// Fills in each entry's pitch accents from list, for its first form's
// reading. If the list doesn't have the first spelling, the next one read
// the same way it has, e.g. a word Jitendex writes first in kana.
void add_pitch_accents(const PitchAccents& list, std::vector<WordEntry>& entries);

// Looks text up in language's current_dictionary(), like look_up_in(). before
// is what's written right before text in its sentence, if it's from one: a
// Japanese word that makes a compound with it gets how it's often read in
// those (add_compound_readings()). If
// it's Japanese and there's no dictionary, or it has nothing, on jisho.org
// instead, which also takes English and romaji. Either way, with frequencies from
// language's current_frequencies() if there's a list, and Japanese pitch accents
// from current_pitch_accents() if the app has them. Blocks while that runs, so not on the UI
// thread. Throws std::runtime_error if jisho.org was needed and couldn't
// be reached, if there's no dictionary in another language, or what
// look_up_in() throws.
WordLookup look_up_word(std::string_view text, bool from_start, Language language, std::string_view before = {});
