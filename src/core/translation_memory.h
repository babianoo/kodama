#pragma once

#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "core/api.h"
#include "core/language.h"

// A line and what it was translated to, so it isn't sent again
struct SavedTranslation {
    // Exactly what was translated
    std::string text;
    // Who translated it: DeepL or MyMemory
    Api service = Api::MyMemory;
    std::string translation;

    bool operator==(const SavedTranslation&) const = default;
};

// The one of text among translations to show while service is chosen, or
// null if it has to be translated. DeepL's is always good enough: it's the
// better one, and it's been paid for. MyMemory's only does while MyMemory
// is chosen: whoever changes to DeepL wants better.
const SavedTranslation* find_translation(const std::vector<SavedTranslation>& translations, std::string_view text,
                                         Api service);

// Adds translation, in place of the one of the same text by the same
// service. False if it's there already, so nothing changed.
bool add_translation(std::vector<SavedTranslation>& translations, SavedTranslation translation);

// The lines translated since the app started, or opened from the stash with
// a translation, in memory only. The newest LIMIT of each language.
//
// UI thread only, like the widgets that use it.
class TranslationMemory {
public:
    static constexpr size_t LIMIT = 200;

    // As find_translation(). Only until the next add().
    const SavedTranslation* find(std::string_view text, Language language, Api service) const;
    void add(SavedTranslation translation, Language language);
    // Every one there is of text, e.g. to save with a line that's stashed
    std::vector<SavedTranslation> all_of(std::string_view text, Language language) const;

private:
    // Indexed by Language, each oldest first
    std::vector<SavedTranslation> translations[std::size(LANGUAGES)];
};
