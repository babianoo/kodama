#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// What looking a word up takes in a language written with spaces between
// words (LanguageInfo::spaces): where its words end, their capitals, and
// what's particular to one language.

// Where each of the first words of text ends, as byte offsets: "sin embargo,
// no" gives the ends of "sin", "sin embargo" and "sin embargo, no". A
// hyphen and an apostrophe end one too. At most max_words of them.
std::vector<size_t> whole_word_ends(std::string_view text, size_t max_words);

// text as a dictionary has it: in lower case, with each run of spaces and
// line breaks as one space
std::string as_headword(std::string_view text);

// text with its first letter as a capital, e.g. España
std::string capitalized(std::string_view text);

// What's left of a Spanish verb with one or two pronouns written on its
// end, for the ones a dictionary hasn't got, e.g. tráemelo: first as
// written, then without the accent the pronouns bring. tráeme, traeme,
// tráe, trae. The likeliest first; not all of them are words. A "se" before
// another pronoun is really a "le": díselo gives dile too. word is in
// lower case. Empty if it doesn't end in one.
std::vector<std::string> spanish_without_pronouns(std::string_view word);
