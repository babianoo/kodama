#include "core/kodama_note_type.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <string_view>

#include "core/anki_connect.h"

static constexpr const char* CARD_NAME = "Card 1";

// The sentence, or the word when there's none, since Anki doesn't make a
// card whose front is empty. The highlight's span comes with the sentence.
static constexpr const char* FRONT =
    "{{#Sentence}}{{Sentence}}{{/Sentence}}{{^Sentence}}{{Word}}{{/Sentence}}\n";

// Laid out like the user's Yomitan cards: 悩む【なやむ】 and the word's
// audio, the pitch accent drawn under them, smaller, the glossary (which
// format_card follows with Yomitan's empty {url} link), then the
// sentence's audio with the picture next to it. Without a field that came
// later, for a note type added before it until the field is added: Anki
// won't take a template with a field it hasn't got.
static std::string back(bool word_audio, bool pitch_accent, bool reading = true){
    std::string text = "{{FrontSide}}\n"
                       "\n"
                       "<hr id=answer>\n"
                       "\n"
                       "{{Word}}";
    if (reading) text += "{{#Reading}}【{{Reading}}】{{/Reading}}";
    if (word_audio) text += "{{Word audio}}";
    text += "<br>\n";
    if (pitch_accent)
        text += "{{#Pitch accent}}<div style=\"font-size: 0.7em;\">{{Pitch accent}}</div>{{/Pitch accent}}\n";
    return text + "{{Meaning}}\n"
                  "{{#Audio}}<br>{{Audio}}{{/Audio}}\n"
                  "{{Picture}}\n";
}

// Anki's own Basic style, in a Japanese font and as big as the user's
// Yomitan cards. The glossary is smaller and left-aligned (format_card
// aligns it), and styled to look like Jitendex's in Yomitan: a mark in
// front of each group of senses, their parts of speech as grey badges,
// and each gloss on a line of its own. A picture never runs off the side.
static constexpr const char* CSS =
    ".card {\n"
    "    font-family: \"Noto Sans CJK JP\", \"Noto Sans JP\", \"Yu Gothic\", \"Meiryo\", \"Hiragino Sans\", sans-serif;\n"
    "    font-size: 44px;\n"
    "    line-height: 1.5;\n"
    "    text-align: center;\n"
    "    color: black;\n"
    "    background-color: white;\n"
    "}\n"
    ".yomitan-glossary {\n"
    "    font-size: 24px;\n"
    "}\n"
    ".yomitan-glossary ul[data-sc-content=\"sense-groups\"] {\n"
    "    list-style-type: \"＊\";\n"
    "}\n"
    ".yomitan-glossary li[data-sc-content=\"sense-group\"] {\n"
    "    padding-left: 0.25em;\n"
    "}\n"
    ".yomitan-glossary li[data-sc-content=\"sense-group\"] + li[data-sc-content=\"sense-group\"] {\n"
    "    margin-top: 0.5em;\n"
    "}\n"
    ".yomitan-glossary span[data-sc-class=\"tag\"] {\n"
    "    border-radius: 0.3em;\n"
    "    padding: 0.2em 0.3em;\n"
    "    margin-right: 0.5em;\n"
    "    font-size: 0.8em;\n"
    "    font-weight: bold;\n"
    "    vertical-align: text-bottom;\n"
    "    color: white;\n"
    "    background-color: #565656;\n"
    "}\n"
    ".yomitan-glossary li[data-sc-content=\"sense\"] {\n"
    "    padding-left: 0.25em;\n"
    "}\n"
    ".yomitan-glossary ul[data-sc-content=\"glossary\"] {\n"
    "    list-style-type: none;\n"
    "    padding-left: 0.25em;\n"
    "}\n"
    "img {\n"
    "    max-width: 100%;\n"
    "    height: auto;\n"
    "}\n";

// The same for a language in Latin script: a font that has it, and smaller,
// since its letters are plainer than kanji and its sentences longer. Its
// dictionary's stylesheet comes with each card's glossary.
static std::string latin_css(){
    std::string css = CSS;
    const auto replace = [&](std::string_view from, std::string_view to){ css.replace(css.find(from), from.size(), to); };
    replace("\"Noto Sans CJK JP\", \"Noto Sans JP\", \"Yu Gothic\", \"Meiryo\", \"Hiragino Sans\"",
            "\"Noto Sans\", \"Segoe UI\", \"Helvetica Neue\", Arial");
    replace("font-size: 44px;", "font-size: 32px;");
    replace("font-size: 24px;", "font-size: 20px;");
    return css;
}

// What the app gave the note type before, so one still like that can be
// told from one the user changed. back() for each of the fields it may
// have is too.
static constexpr const char* OLD_BACKS[] = {
    "{{FrontSide}}\n"
    "\n"
    "<hr id=answer>\n"
    "\n"
    "{{Word}}{{#Reading}}【{{Reading}}】{{/Reading}}<br>\n"
    "{{Meaning}}\n"
    "{{#Audio}}<br>{{Audio}}{{/Audio}}\n"
    "{{#Picture}}<div>{{Picture}}</div>{{/Picture}}\n",
};
static constexpr const char* OLD_CSS[] = {
    ".card {\n"
    "    font-family: \"Noto Sans CJK JP\", \"Noto Sans JP\", \"Yu Gothic\", \"Meiryo\", \"Hiragino Sans\", sans-serif;\n"
    "    font-size: 34px;\n"
    "    line-height: 1.5;\n"
    "    text-align: center;\n"
    "    color: black;\n"
    "    background-color: white;\n"
    "}\n"
    ".yomitan-glossary {\n"
    "    font-size: 22px;\n"
    "}\n"
    "img {\n"
    "    max-width: 100%;\n"
    "    height: auto;\n"
    "}\n",
};

// Whether text is one of olds, give or take the blank space around it,
// which Anki may not keep
static bool is_one_of(std::string_view text, std::span<const char* const> olds){
    const auto trimmed = [](std::string_view s){
        const char* blank = " \t\r\n";
        const size_t first = s.find_first_not_of(blank);
        return first == std::string_view::npos ? std::string_view() : s.substr(first, s.find_last_not_of(blank) - first + 1);
    };
    return std::ranges::any_of(olds, [&](const char* old){ return trimmed(text) == trimmed(old); });
}

// Gives the card the back the app makes for a note type with these
// fields, if its back is still one the app made
static void update_back(const std::vector<std::string>& fields){
    const auto has = [&](CardPart part){ return std::ranges::find(fields, kodama_field(part)) != fields.end(); };
    const std::string wanted = back(has(CardPart::WordAudio), has(CardPart::PitchAccent));
    std::vector<std::string> made(std::begin(OLD_BACKS), std::end(OLD_BACKS));
    for (bool word_audio : {false, true})
        for (bool pitch_accent : {false, true}) made.push_back(back(word_audio, pitch_accent));
    std::vector<const char*> made_texts;
    for (const std::string& text : made) made_texts.push_back(text.c_str());
    const char* wanted_text = wanted.c_str();

    for (const AnkiCardTemplate& card : anki_model_templates(KODAMA_NOTE_TYPE)){
        // The front hasn't changed between versions, so it's kept
        if (card.name == CARD_NAME && !is_one_of(card.back, std::span(&wanted_text, 1)) && is_one_of(card.back, made_texts))
            anki_update_model_templates(KODAMA_NOTE_TYPE, {{.name = CARD_NAME, .front = card.front, .back = wanted}});
    }
}

void ensure_kodama_note_type(Language language){
    const std::vector<std::string> names = anki_model_names();
    switch (language){
    case Language::Japanese: break;
    case Language::Spanish: {
        const char* const name = language_info(language).note_type;
        // There's no older version of it to bring up to date yet
        if (std::ranges::find(names, name) == names.end())
            anki_create_model(name, kodama_fields(language), latin_css(),
                              {{.name = CARD_NAME, .front = FRONT, .back = back(false, false, false)}});
        return;
    }
    }
    if (std::ranges::find(names, KODAMA_NOTE_TYPE) == names.end()){
        anki_create_model(KODAMA_NOTE_TYPE, kodama_fields(language), CSS,
                          {{.name = CARD_NAME, .front = FRONT, .back = back(true, true)}});
        return;
    }

    // One from an older version of the app is brought up to date, each
    // half only if it's still as the app made it
    if (is_one_of(anki_model_css(KODAMA_NOTE_TYPE), OLD_CSS)) anki_update_model_css(KODAMA_NOTE_TYPE, CSS);
    update_back(anki_model_field_names(KODAMA_NOTE_TYPE));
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
    update_back(fields);
}
