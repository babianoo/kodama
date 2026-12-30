#pragma once

#include <string>
#include <string_view>

#include "core/api.h"
#include "core/language.h"

struct Settings;

// Who translates the lines in the capture window, heard or read, stashed
// or not, with what each service needs. A copy of what the settings say,
// for a thread to keep while they change.
struct Translator {
    // MyMemory, which works without a key, or DeepL. Never Jisho.
    Api service = Api::MyMemory;
    // DeepL's, empty if there's none
    std::string deepl_key;
    // Sent to MyMemory for its larger daily amount, empty for none
    std::string mymemory_email;

    // Whether it has what it needs to translate
    bool ready() const { return service != Api::DeepL || !deepl_key.empty(); }
};

// The one the settings choose for lines
Translator line_translator(const Settings& settings);

// Whether a new line is translated without pressing Translate. Each
// service has its own answer: MyMemory's is no until the user ticks it,
// since it's the one chosen at first, and what's heard shouldn't go to
// anyone the user never chose to send it to. Never without a key for DeepL:
// asking for one on every capture would be in the way.
bool translates_by_itself(const Settings& settings);

// Translates text, which is in language, into English. Blocks until it's
// done, so don't call it on the UI thread. Throws std::runtime_error with a
// readable message on any failure.
std::string translate_with(const Translator& translator, std::string_view text, Language language);
