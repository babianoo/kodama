#pragma once

#include <string>
#include <string_view>

#include "core/language.h"

// What to look up for text selected in a transcript: the selection with
// the spaces and punctuation around it taken off, e.g. "「天気」、" gives
// "天気". Empty if there's nothing else in it, e.g. only "。" or a "♪"
// whisper wrote for music, which isn't worth a search.
std::string lookup_text(std::string_view selection);

// typed without the spaces and line breaks around it, the wide Japanese
// space too
std::string trimmed_text(std::string_view typed);

// The word to look up for what was typed in the search bar: like
// trimmed_text(), and also without the Japanese punctuation around it, so
// "食べる。" is 食べる. ASCII punctuation stays, since jisho.org's own
// searches use it, e.g. #common, "eat" and 食べ*. So does what's nothing
// but punctuation.
std::string search_text(std::string_view typed, Language language = Language::Japanese);
