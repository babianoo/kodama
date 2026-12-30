#pragma once

#include <cstddef>
#include <iterator>
#include <optional>
#include <string_view>

// The languages Kodama can teach. Japanese is what it was made for; the
// others are experimental (docs/other-languages.md).
//
// Which one is being learnt is a setting (GeneralSettings::language), but
// what looks words up, transcribes, translates or reads the screen is told
// the language as an argument, never by asking for the setting: a thread
// still running when the user switches then finishes in the language it
// started in.
//
// A new language is a row in LANGUAGES and a case in each switch over
// Language, which the compiler points out.
enum class Language { Japanese, Spanish };

struct LanguageInfo {
    // As it's saved in files. Never rename one: files saved before would
    // no longer load.
    const char* id;
    // As it's shown to the user
    const char* name;
    // What whisper, DeepL and MyMemory call it
    const char* whisper;
    const char* deepl;
    const char* mymemory;
    // Its dictionary's file, in Kodama's own format, and the small file on
    // the dictionary's site that says which is the latest. About how big
    // that is to download, in MB.
    const char* dictionary_file;
    const char* dictionary_index_url;
    int dictionary_mb;
    // What the "+" menu and the history call looking a word up
    const char* lookup_name;
    // The app's own note type for its cards
    const char* note_type;
    // Whether it's written with spaces between words. A line wrapped on
    // the screen is then joined with one, and only whole words are looked
    // up.
    bool spaces;
};

// Indexed by Language
inline constexpr LanguageInfo LANGUAGES[] = {
    {.id = "ja", .name = "Japanese", .whisper = "ja", .deepl = "JA", .mymemory = "ja",
     .dictionary_file = "jitendex.kdict", .dictionary_index_url = "https://jitendex.org/static/yomitan.json",
     .dictionary_mb = 40, .lookup_name = "Jisho", .note_type = "Kodama", .spaces = false},
    {.id = "es", .name = "Spanish", .whisper = "es", .deepl = "ES", .mymemory = "es",
     .dictionary_file = "wty-es-en.kdict",
     .dictionary_index_url = "https://huggingface.co/datasets/daxida/wty-release/resolve/main/latest/index/"
                             "wty-es-en-index.json?download=true",
     .dictionary_mb = 22, .lookup_name = "Wiktionary", .note_type = "Kodama Spanish", .spaces = true},
};

constexpr const LanguageInfo& language_info(Language language){
    return LANGUAGES[static_cast<size_t>(language)];
}

// The language saved as id, or nothing for one this version doesn't know,
// e.g. from a newer one
constexpr std::optional<Language> find_language(std::string_view id){
    for (size_t i = 0; i < std::size(LANGUAGES); ++i)
        if (id == LANGUAGES[i].id) return static_cast<Language>(i);
    return std::nullopt;
}
