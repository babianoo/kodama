// Tests for core/card_style.h. No framework, like sample_ring_test.cpp.
// Anki isn't needed: this is only which texts its note type is given.

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "core/card_style.h"
#include "core/kodama_note_type.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

using Fields = std::vector<std::string>;
static constexpr Language JA = Language::Japanese, ES = Language::Spanish;

static bool has(const std::string& text, const char* part){
    return text.find(part) != std::string::npos;
}

static Fields without(Fields fields, const char* gone){
    std::erase(fields, gone);
    return fields;
}

// Every {{Field}} in text is one of fields, as Anki insists, and every
// {{#Field}} or {{^Field}} is closed, innermost first
static bool anki_takes(const std::string& text, const Fields& fields){
    std::vector<std::string> open;
    for (size_t at = 0; (at = text.find("{{", at)) != std::string::npos;){
        const size_t end = text.find("}}", at);
        if (end == std::string::npos) return false;
        std::string name = text.substr(at + 2, end - at - 2);
        at = end + 2;
        const char kind = name.empty() ? ' ' : name.front();
        if (kind == '#' || kind == '^' || kind == '/') name.erase(0, 1);
        if (name != "FrontSide" && std::ranges::find(fields, name) == fields.end()) return false;
        if (kind == '#' || kind == '^') open.push_back(name);
        if (kind == '/'){
            if (open.empty() || open.back() != name) return false;
            open.pop_back();
        }
    }
    return open.empty();
}

static void test_looks(){
    for (Language language : {JA, ES}){
        const Fields all = kodama_fields(language);
        for (CardStyle style : ALL_CARD_STYLES){
            for (const Fields& fields : {all, without(all, "Word audio"), without(all, "Pitch accent"),
                                         without(all, "Compounds"), without(without(all, "Word audio"), "Pitch accent")}){
                const CardLook look = card_look(style, language, fields);
                CHECK(anki_takes(look.front, fields));
                CHECK(anki_takes(look.back, fields));
                // Everything the note type has a field for is on the card
                for (const std::string& field : fields)
                    CHECK(has(look.front + look.back, ("{{" + field + "}}").c_str()));
                // The same on every system
                CHECK(!has(look.front + look.back + look.css, "\r"));
                // Anki plays them in this order: the word, then the sentence
                CHECK(look.back.find("{{Word audio}}") == std::string::npos
                      || look.back.find("{{Word audio}}") < look.back.find("{{Audio}}"));
                CHECK(std::ranges::count(look.css, '{') == std::ranges::count(look.css, '}'));
            }
        }
    }

    const CardLook look = card_look(CardStyle::Sections, JA, kodama_fields());
    CHECK(has(look.css, CARD_FONT_REGULAR) && has(look.css, CARD_FONT_BOLD));
    // Spanish type is smaller
    CHECK(card_look(CardStyle::Sections, ES, kodama_fields(ES)).css != look.css);
    CHECK(card_look(CardStyle::Classic, ES, kodama_fields(ES)).css != card_look(CardStyle::Classic, JA, kodama_fields()).css);
}

// The note type of the last version before there were several looks, as it
// is in Anki, gets the new one
static void test_update(){
    // As it was before there were readings in compounds
    const Fields fields = without(kodama_fields(), "Compounds");
    const CardLook sections = card_look(CardStyle::Sections, JA, fields);
    CardLook classic{
        .front = "{{#Sentence}}{{Sentence}}{{/Sentence}}{{^Sentence}}{{Word}}{{/Sentence}}\n",
        .back = "{{FrontSide}}\n\n<hr id=answer>\n\n"
                "{{Word}}{{#Reading}}【{{Reading}}】{{/Reading}}{{Word audio}}<br>\n"
                "{{#Pitch accent}}<div style=\"font-size: 0.7em;\">{{Pitch accent}}</div>{{/Pitch accent}}\n"
                "{{Meaning}}\n{{#Audio}}<br>{{Audio}}{{/Audio}}\n{{Picture}}\n",
        .css = card_look(CardStyle::Classic, JA, fields).css,
    };
    CHECK(updated_look(classic, CardStyle::Sections, JA, fields) == sections);
    // Blank space and line ends Anki changed don't count
    CardLook loose = classic;
    loose.front = "{{#Sentence}}{{Sentence}}{{/Sentence}}{{^Sentence}}{{Word}}{{/Sentence}}";
    for (size_t at = 0; (at = loose.css.find('\n', at)) != std::string::npos; at += 2) loose.css.replace(at, 1, "\r\n");
    CHECK(updated_look(loose, CardStyle::Sections, JA, fields) == sections);

    // Once it has the look, there's nothing to do
    CHECK(!updated_look(sections, CardStyle::Sections, JA, fields));
    // Nor halfway: Anki closed after the templates, before the CSS
    CardLook half = sections;
    half.css = classic.css;
    CHECK(updated_look(half, CardStyle::Sections, JA, fields) == sections);
    // And back again
    CHECK(updated_look(sections, CardStyle::Classic, JA, fields) == classic);

    // The first back of this look, which played the sentence before the
    // word, is brought up to date, also with the user's own CSS
    CardLook sentence_first = sections;
    sentence_first.back =
        "<div class=\"k-back\">\n"
        "{{#Sentence}}<div class=\"k-sentence\">{{Sentence}}{{Audio}}</div>{{/Sentence}}\n"
        "<div class=\"k-entry\">\n<div class=\"k-word\">\n"
        "{{#Reading}}{{Word}}<span class=\"k-reading\">【{{#Pitch accent}}{{Pitch accent}}{{/Pitch accent}}"
        "{{^Pitch accent}}{{Reading}}{{/Pitch accent}}】</span>{{/Reading}}\n"
        "{{^Reading}}{{#Pitch accent}}{{Pitch accent}}{{/Pitch accent}}{{^Pitch accent}}{{Word}}{{/Pitch accent}}{{/Reading}}\n"
        "{{Word audio}}{{^Sentence}}{{Audio}}{{/Sentence}}\n"
        "{{#Pitch accent}}<div class=\"k-also\">{{Pitch accent}}</div>{{/Pitch accent}}\n</div>\n"
        "{{#Meaning}}<div class=\"k-meaning\">{{Meaning}}</div>{{/Meaning}}\n"
        "{{#Picture}}<div class=\"k-picture\">{{Picture}}</div>{{/Picture}}\n</div>\n</div>\n";
    CHECK(updated_look(sentence_first, CardStyle::Sections, JA, fields) == sections);
    sentence_first.css += ".card { color: red; }";
    const std::optional<CardLook> own_css = updated_look(sentence_first, CardStyle::Sections, JA, fields);
    CHECK(own_css && own_css->back == sections.back && own_css->css == sentence_first.css);

    // One without the later fields gets the look without them, and shows
    // them once it has them
    const Fields old_fields = without(without(fields, "Word audio"), "Pitch accent");
    const CardLook old = card_look(CardStyle::Classic, JA, old_fields);
    const CardLook old_sections = card_look(CardStyle::Sections, JA, old_fields);
    CHECK(updated_look(old, CardStyle::Sections, JA, old_fields) == old_sections);
    CHECK(updated_look(old_sections, CardStyle::Sections, JA, fields) == sections);

    const CardLook spanish = card_look(CardStyle::Classic, ES, kodama_fields(ES));
    CHECK(updated_look(spanish, CardStyle::Sections, ES, kodama_fields(ES)) == card_look(CardStyle::Sections, ES, kodama_fields(ES)));
}

// A note type from before there were readings in compounds keeps its look,
// and shows them once it has the field
static void test_compounds(){
    const Fields all = kodama_fields(), fields = without(all, "Compounds");
    for (CardStyle style : ALL_CARD_STYLES){
        const CardLook before = card_look(style, JA, fields), after = card_look(style, JA, all);
        CHECK(!has(before.back + before.css, "ompounds") && has(after.back, "{{Compounds}}"));
        CHECK(!updated_look(before, style, JA, fields));
        CHECK(updated_look(before, style, JA, all) == after);
        // With the user's own CSS, only the back
        CardLook mine = before;
        mine.css += ".card { color: red; }";
        const std::optional<CardLook> updated = updated_look(mine, style, JA, all);
        CHECK(updated && updated->back == after.back && updated->css == mine.css);
    }
    // Spanish has none
    CHECK(!has(card_look(CardStyle::Sections, ES, kodama_fields(ES)).css, "k-compounds"));
}

static void test_users_own(){
    const Fields fields = kodama_fields();
    const CardLook classic = card_look(CardStyle::Classic, JA, fields);
    // Whatever part the user changed, none of it gets the new look
    for (std::string CardLook::* part : {&CardLook::front, &CardLook::back, &CardLook::css}){
        CardLook mine = classic;
        mine.*part += "<!-- mine -->";
        CHECK(!updated_look(mine, CardStyle::Sections, JA, fields));
    }

    // A field added since is still put on the back, in the look it has, if
    // only something else was changed
    CardLook mine = card_look(CardStyle::Classic, JA, without(fields, "Pitch accent"));
    mine.css += ".card { color: red; }";
    const std::optional<CardLook> updated = updated_look(mine, CardStyle::Sections, JA, fields);
    CHECK(updated && updated->back == classic.back && updated->front == mine.front && updated->css == mine.css);
}

int main(){
    test_looks();
    test_update();
    test_compounds();
    test_users_own();
    if (failures == 0) std::puts("All card style tests passed");
    return failures;
}
