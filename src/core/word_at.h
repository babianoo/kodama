#pragma once

#include <cstddef>
#include <string_view>
#include <utility>

// Which word of a text a double-click is on, to select it.

// The word that the character at offset, a byte offset into text, is part
// of, as byte offsets, begin up to end. In a language written with spaces,
// the letters and digits around it. In Japanese, which has none, the run of
// characters of its kind: 天気 in 天気がいい, but が and いい as one. It's a
// guess: word_in_sentence() in word_lookup.h knows better, with a
// dictionary. Empty (begin == end) on a space, punctuation, or the end.
std::pair<size_t, size_t> word_at(std::string_view text, size_t offset);

// The Japanese text around offset that has no punctuation, space or Latin
// letter in it, as word_at() gives it. At most max_chars characters on
// either side of the one at offset.
std::pair<size_t, size_t> japanese_run_at(std::string_view text, size_t offset, size_t max_chars);
