#pragma once

#include "core/language.h"

// The services a search can go to. Same APIs as japanese-helper. Order
// matches the API menu.
enum class Api { Jisho, DeepL, MyMemory };

// Indexed by Api, as they're shown to the user
inline constexpr const char* API_NAMES[] = {"Jisho", "DeepL", "MyMemory"};
// api as it's shown for text in language: looking a word up is on Jisho in
// Japanese, and in Wiktionary's dictionary in Spanish
inline const char* api_name(Api api, Language language){
    return api == Api::Jisho ? language_info(language).lookup_name : API_NAMES[static_cast<int>(api)];
}
// Indexed by Api, as they're saved in files. Never rename one: files
// saved before would no longer load.
inline constexpr const char* API_IDS[] = {"jisho", "deepl", "mymemory"};
