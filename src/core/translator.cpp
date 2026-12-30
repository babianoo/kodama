#include "core/translator.h"

#include "core/deepl.h"
#include "core/mymemory.h"
#include "core/settings.h"

Translator line_translator(const Settings& settings){
    return {.service = settings.api.line_translator, .deepl_key = effective_deepl_key(settings),
            .mymemory_email = settings.api.mymemory_email};
}

bool translates_by_itself(const Settings& settings){
    if (settings.api.line_translator != Api::DeepL) return settings.api.auto_translate_mymemory;
    return settings.api.auto_translate && !effective_deepl_key(settings).empty();
}

std::string translate_with(const Translator& translator, std::string_view text, Language language){
    if (translator.service == Api::DeepL) return deepl_translate(text, language, translator.deepl_key);
    return mymemory_translate(text, language, translator.mymemory_email);
}
