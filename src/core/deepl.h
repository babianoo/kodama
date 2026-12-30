#pragma once

#include <string>
#include <string_view>

#include "core/language.h"

// Translates text, which is in language, into English with DeepL. Free keys (ending in ":fx") and Pro keys both work.
// Blocks until the request finishes, so don't call it on the UI thread.
// Throws std::runtime_error with a readable message on any failure.
std::string deepl_translate(std::string_view text, Language language, const std::string& api_key);

// What it's sent, as JSON: the text and which language it's in. DeepL would
// guess the language otherwise, and a short line of only 漢字 could be
// Chinese. For the tests.
std::string deepl_request(std::string_view text, Language language);

// What to tell the user when there's no key to translate with
inline constexpr const char* DEEPL_NO_KEY =
    "DeepL needs an API key to translate.\n\n"
    "Add yours in Settings > General, or set the DEEPL_API_KEY environment variable. "
    "A free DeepL account has one. MyMemory translates without a key.";
