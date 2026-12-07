#pragma once

#include <string>
#include <string_view>

// Translates text into English with DeepL. The source language is detected
// automatically. Free keys (ending in ":fx") and Pro keys both work.
// Blocks until the request finishes, so don't call it on the UI thread.
// Throws std::runtime_error with a readable message on any failure.
std::string deepl_translate(std::string_view text, const std::string& api_key);

// What to tell the user when there's no key to translate with
inline constexpr const char* DEEPL_NO_KEY =
    "DeepL needs an API key to translate.\n\n"
    "Add yours in Settings > General, or set the DEEPL_API_KEY environment variable. "
    "A free DeepL account has one.";
