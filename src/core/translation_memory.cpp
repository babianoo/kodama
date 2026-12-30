#include "core/translation_memory.h"

#include <algorithm>
#include <iterator>
#include <utility>

const SavedTranslation* find_translation(const std::vector<SavedTranslation>& translations, std::string_view text,
                                         Api service){
    const SavedTranslation* found = nullptr;
    for (const SavedTranslation& t : translations){
        if (t.text != text) continue;
        if (t.service == Api::DeepL) return &t;
        if (t.service == service) found = &t;
    }
    return found;
}

bool add_translation(std::vector<SavedTranslation>& translations, SavedTranslation translation){
    if (std::ranges::find(translations, translation) != translations.end()) return false;
    std::erase_if(translations, [&](const SavedTranslation& t){
        return t.text == translation.text && t.service == translation.service;
    });
    translations.push_back(std::move(translation));
    return true;
}

const SavedTranslation* TranslationMemory::find(std::string_view text, Language language, Api service) const {
    return find_translation(translations[static_cast<size_t>(language)], text, service);
}

void TranslationMemory::add(SavedTranslation translation, Language language){
    std::vector<SavedTranslation>& known = translations[static_cast<size_t>(language)];
    add_translation(known, std::move(translation));
    if (known.size() > LIMIT) known.erase(known.begin());
}

std::vector<SavedTranslation> TranslationMemory::all_of(std::string_view text, Language language) const {
    std::vector<SavedTranslation> found;
    std::ranges::copy_if(translations[static_cast<size_t>(language)], std::back_inserter(found),
                         [&](const SavedTranslation& t){ return t.text == text; });
    return found;
}
