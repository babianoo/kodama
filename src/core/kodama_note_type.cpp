#include "core/kodama_note_type.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>

#include "core/anki_connect.h"
#include "core/app_font.h"
#include "core/card_style.h"

static constexpr const char* CARD_NAME = "Card 1";

// Gives language's note type, which Anki has, the look the app has now,
// where it's still as the app made it (updated_look())
static void update_note_type(Language language, const std::vector<std::string>& fields){
    const char* const name = language_info(language).note_type;
    const std::vector<AnkiCardTemplate> cards = anki_model_templates(name);
    // Another kind of card the user added shares the CSS, so the look isn't
    // the app's to change any more
    if (cards.size() != 1 || cards.front().name != CARD_NAME) return;
    const CardLook now{.front = cards.front().front, .back = cards.front().back, .css = anki_model_css(name)};
    const std::optional<CardLook> wanted = updated_look(now, CARD_STYLE, language, fields);
    if (!wanted) return;
    if (wanted->front != now.front || wanted->back != now.back)
        anki_update_model_templates(name, {{.name = CARD_NAME, .front = wanted->front, .back = wanted->back}});
    if (wanted->css != now.css) anki_update_model_css(name, wanted->css);
}

// Puts the app's font in Anki's media folder, unless it's there. A card
// does without: its CSS names other fonts to use then, so nothing that goes
// wrong here stops one.
static void store_card_font(){
    try {
        const std::vector<std::string> there = anki_media_names("_kodama_plex_*");
        const auto store = [&](const char* filename, AppFont font){
            if (std::ranges::find(there, filename) != there.end()) return;
            const std::vector<std::uint8_t> bytes = app_font(font);
            if (!bytes.empty()) anki_store_media(filename, bytes);
        };
        store(CARD_FONT_REGULAR, AppFont::Regular);
        store(CARD_FONT_BOLD, AppFont::Bold);
    } catch (const std::exception&){
    }
}

void ensure_kodama_note_type(Language language){
    const char* const name = language_info(language).note_type;
    const std::vector<std::string> names = anki_model_names();
    if (std::ranges::find(names, name) == names.end()){
        const std::vector<std::string> fields = kodama_fields(language);
        const CardLook look = card_look(CARD_STYLE, language, fields);
        anki_create_model(name, fields, look.css, {{.name = CARD_NAME, .front = look.front, .back = look.back}});
    } else {
        update_note_type(language, anki_model_field_names(name));
    }
    store_card_font();
}
std::vector<CardPart> missing_kodama_fields(std::span<const CardPart> parts){
    const std::vector<std::string> fields = anki_model_field_names(KODAMA_NOTE_TYPE);
    std::vector<CardPart> missing;
    for (CardPart part : parts)
        if (std::ranges::find(fields, kodama_field(part)) == fields.end()) missing.push_back(part);
    return missing;
}

void add_kodama_fields(std::span<const CardPart> parts){
    std::vector<std::string> fields = anki_model_field_names(KODAMA_NOTE_TYPE);
    const std::vector<std::string> order = kodama_fields(Language::Japanese);
    for (CardPart part : parts){
        const std::string name = kodama_field(part);
        if (std::ranges::find(fields, name) != fields.end()) continue;
        // Right after the last field before it in kodama_fields() that the
        // note type has, or first if it has none of them
        size_t at = 0;
        for (size_t k = 0; k < static_cast<size_t>(part); ++k){
            const auto found = std::ranges::find(fields, order[k]);
            if (found != fields.end()) at = std::max(at, static_cast<size_t>(found - fields.begin()) + 1);
        }
        anki_add_model_field(KODAMA_NOTE_TYPE, name, static_cast<int>(at));
        fields.insert(fields.begin() + static_cast<std::ptrdiff_t>(at), name);
    }
    update_note_type(Language::Japanese, fields);
}
