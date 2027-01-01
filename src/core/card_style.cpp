#include "core/card_style.h"

#include <algorithm>
#include <span>
#include <string_view>

#include "core/anki_fields.h"

// The parts of a card not every note type has a field for
struct Has {
    bool reading = false, word_audio = false, pitch_accent = false, compounds = false;
};

// ---- Classic ----

// The sentence, or the word when there's none, since Anki doesn't make a
// card whose front is empty. The highlight's span comes with the sentence.
static constexpr const char* CLASSIC_FRONT =
    "{{#Sentence}}{{Sentence}}{{/Sentence}}{{^Sentence}}{{Word}}{{/Sentence}}\n";

// Laid out like the user's Yomitan cards: 悩む【なやむ】 and the word's
// audio, the pitch accent drawn under them, smaller, the glossary (which
// format_card follows with Yomitan's empty {url} link), then the
// sentence's audio with the picture next to it. Without a field that came
// later, for a note type added before it until the field is added: Anki
// won't take a template with a field it hasn't got.
static std::string classic_back(const Has& has){
    std::string text = "{{FrontSide}}\n"
                       "\n"
                       "<hr id=answer>\n"
                       "\n"
                       "{{Word}}";
    if (has.reading) text += "{{#Reading}}【{{Reading}}】{{/Reading}}";
    if (has.word_audio) text += "{{Word audio}}";
    text += "<br>\n";
    if (has.pitch_accent)
        text += "{{#Pitch accent}}<div style=\"font-size: 0.7em;\">{{Pitch accent}}</div>{{/Pitch accent}}\n";
    if (has.compounds)
        text += "{{#Compounds}}<div style=\"font-size: 0.5em;\">{{Compounds}}</div>{{/Compounds}}\n";
    return text + "{{Meaning}}\n"
                  "{{#Audio}}<br>{{Audio}}{{/Audio}}\n"
                  "{{Picture}}\n";
}

// Anki's own Basic style, in a Japanese font and as big as the user's
// Yomitan cards. The glossary is smaller and left-aligned (format_card
// aligns it), and styled to look like Jitendex's in Yomitan: a mark in
// front of each group of senses, their parts of speech as grey badges,
// and each gloss on a line of its own. A picture never runs off the side.
static constexpr const char* CLASSIC_CSS =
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
static std::string classic_latin_css(){
    std::string css = CLASSIC_CSS;
    const auto replace = [&](std::string_view from, std::string_view to){ css.replace(css.find(from), from.size(), to); };
    replace("\"Noto Sans CJK JP\", \"Noto Sans JP\", \"Yu Gothic\", \"Meiryo\", \"Hiragino Sans\"",
            "\"Noto Sans\", \"Segoe UI\", \"Helvetica Neue\", Arial");
    replace("font-size: 44px;", "font-size: 32px;");
    replace("font-size: 24px;", "font-size: 20px;");
    return css;
}

// What versions of the app before this one gave it, so one still like that
// can be told from one the user changed. classic_back() for each of the
// fields it may have is too.
static constexpr const char* OLD_CLASSIC_BACKS[] = {
    "{{FrontSide}}\n"
    "\n"
    "<hr id=answer>\n"
    "\n"
    "{{Word}}{{#Reading}}【{{Reading}}】{{/Reading}}<br>\n"
    "{{Meaning}}\n"
    "{{#Audio}}<br>{{Audio}}{{/Audio}}\n"
    "{{#Picture}}<div>{{Picture}}</div>{{/Picture}}\n",
};
static constexpr const char* OLD_CLASSIC_CSS[] = {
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

// ---- Sections ----

static constexpr const char* SECTIONS_FRONT =
    "<div class=\"k-front\"><div>{{#Sentence}}{{Sentence}}{{/Sentence}}{{^Sentence}}{{Word}}{{/Sentence}}</div></div>\n";

// The word, with its reading after it. The pitch accent's drawing is of the
// reading, so it takes its place: 悩む【なやむ】 with the lines on なやむ. A
// word in kana has no reading, and is drawn itself.
static std::string sections_word(const Has& has){
    if (!has.reading) return "{{Word}}\n";
    if (!has.pitch_accent) return "{{Word}}{{#Reading}}<span class=\"k-reading\">【{{Reading}}】</span>{{/Reading}}\n";
    return "{{#Reading}}{{Word}}<span class=\"k-reading\">【{{#Pitch accent}}{{Pitch accent}}{{/Pitch accent}}"
           "{{^Pitch accent}}{{Reading}}{{/Pitch accent}}】</span>{{/Reading}}\n"
           "{{^Reading}}{{#Pitch accent}}{{Pitch accent}}{{/Pitch accent}}"
           "{{^Pitch accent}}{{Word}}{{/Pitch accent}}{{/Reading}}\n";
}

// The sentence's audio is beside it, or beside the word if there's no
// sentence. The pitch accent is there a second time for a word with
// several: the CSS shows the first on the reading, and the rest here.
static std::string sections_entry(const Has& has){
    std::string text = "<div class=\"k-entry\">\n"
                       "<div class=\"k-word\">\n";
    text += sections_word(has);
    if (has.word_audio) text += "{{Word audio}}";
    text += "{{^Sentence}}{{Audio}}{{/Sentence}}\n";
    if (has.pitch_accent) text += "{{#Pitch accent}}<div class=\"k-also\">{{Pitch accent}}</div>{{/Pitch accent}}\n";
    // Its size is here and not in the CSS, which may be the user's own by now:
    // then it would be as big as the word
    if (has.compounds)
        text += "{{#Compounds}}<div class=\"k-compounds\" style=\"font-size: 16px;\">{{Compounds}}</div>{{/Compounds}}\n";
    return text + "</div>\n"
                  "{{#Meaning}}<div class=\"k-meaning\">{{Meaning}}</div>{{/Meaning}}\n"
                  "{{#Picture}}<div class=\"k-picture\">{{Picture}}</div>{{/Picture}}\n"
                  "</div>\n";
}

// Anki plays a card's audio in the order the template has it, so the word's
// section comes first, for the word to be heard before the sentence. The
// sentence is still shown above it: "order" moves it there.
static std::string sections_back(const Has& has){
    return "<div class=\"k-back\">\n" + sections_entry(has)
         + "{{#Sentence}}<div class=\"k-sentence\" style=\"order: -1;\">{{Sentence}}{{Audio}}</div>{{/Sentence}}\n"
           "</div>\n";
}

// What it was at first, when the sentence was heard before the word
static std::string old_sections_back(const Has& has){
    return "<div class=\"k-back\">\n"
           "{{#Sentence}}<div class=\"k-sentence\">{{Sentence}}{{Audio}}</div>{{/Sentence}}\n"
         + sections_entry(has) + "</div>\n";
}

static constexpr const char* SECTIONS_CSS = R"css(/* The app's font, which it puts in Anki's media folder */
@font-face {
    font-family: "Kodama Plex";
    font-weight: 400;
    src: url("_kodama_plex_regular.ttf");
}
@font-face {
    font-family: "Kodama Plex";
    font-weight: 700;
    src: url("_kodama_plex_bold.ttf");
}

/* The app's light theme (src/ui/theme.cpp). The page itself has no colour
   here, so it keeps Anki's own; only the sections are coloured. */
.card {
    --section: #f7f4ee;
    --frame: #ffffff;
    --ink: #1e2633;
    --dim: #5b6472;
    --line: #c9c1b2;
    --denim: #2e4a6b;
    --denim-tint: #dce4ee;
    --highlight: #9a5a2e;
    --highlight-tint: #efdfd1;
    --pitch: #a63a2c;
    /* What Jitendex's own stylesheet takes its text colour from */
    --text-color: var(--ink);

    margin: 0;
    font-family: "Kodama Plex", "IBM Plex Sans JP", "Noto Sans CJK JP", "Noto Sans JP", "Yu Gothic", "Meiryo", "Hiragino Sans", sans-serif;
    font-size: 20px;
    line-height: 1.5;
    text-align: center;
    color: var(--ink);
}
/* And its dark one, when Anki is in dark mode */
.card.nightMode, .card.night_mode {
    --section: #1f232a;
    --frame: #2a2f38;
    --ink: #e8e4dc;
    --dim: #969da8;
    --line: #4a505b;
    --denim: #a9c3e2;
    --denim-tint: #304056;
    --highlight: #d9a441;
    --highlight-tint: #453a28;
    --pitch: #d66050;
}

/* The front: only the sentence, in the middle */
.k-front {
    box-sizing: border-box;
    min-height: 100vh;
    padding: 24px;
    display: grid;
    align-content: center;
    font-size: clamp(28px, 6vw, 44px);
}
/* The word in the sentence. Its colour is written in the card itself, so
   it's overruled here; that way old cards change too. */
.k-front span[style*="font-size"], .k-sentence span[style*="font-size"] {
    color: var(--highlight) !important;
}

/* The back: as tall as the window, so the picture is always in view */
.k-back {
    box-sizing: border-box;
    height: 100vh;
    min-height: 540px;
    max-width: 800px;
    margin: 0 auto;
    padding: 16px;
    display: flex;
    flex-direction: column;
    gap: 12px;
}
.k-sentence, .k-entry {
    background-color: var(--section);
    border: 1px solid var(--line);
    border-radius: 8px;
}
.k-sentence {
    flex: none;
    padding: 10px 16px;
    font-size: 26px;
}
.k-entry {
    flex: 1 1 0;
    min-height: 0;
    display: flex;
    flex-direction: column;
    overflow: hidden;
}
.k-word {
    flex: none;
    padding: 12px 16px;
    --word-size: 36px;
    font-size: var(--word-size);
    line-height: 1.3;
}

/* The pitch accent is drawn on the reading, so the reading is there once.
   Other accents the word can have are drawn under it, smaller. */
.kodama-pitch span {
    border-color: var(--pitch) !important;
}
.kodama-pitch > span > span:last-child {
    color: var(--dim);
    font-size: 0.55em !important;
}
/* No size of its own, so the space between two accents takes no room */
.kodama-pitch {
    font-size: 0;
}
.kodama-pitch > span {
    font-size: var(--word-size);
}
.kodama-pitch > span + span, .k-also .kodama-pitch > span:first-child {
    display: none;
}
.k-also {
    --word-size: 20px;
    color: var(--dim);
}
.k-also .kodama-pitch > span + span {
    display: inline-block;
    margin: 6px 8px 0;
}
.k-also .kodama-pitch > span:nth-child(2)::before {
    content: "also";
    margin-right: 8px;
    font-size: 15px;
}
.k-also .kodama-pitch > span > span:last-child {
    font-size: 0.75em !important;
}

/* The meanings get the room between the word and the picture, and scroll in
   it. A shadow at an edge says there's more past it. */
.k-meaning {
    flex: 1 1 0;
    min-height: 0;
    overflow-y: auto;
    padding: 12px 20px;
    border-top: 1px solid var(--line);
    font-size: 20px;
    text-align: left;
    scrollbar-width: thin;
    scrollbar-color: var(--line) transparent;
    background:
        linear-gradient(var(--section) 40%, transparent) top / 100% 36px no-repeat local,
        linear-gradient(transparent, var(--section) 60%) bottom / 100% 36px no-repeat local,
        linear-gradient(rgba(0, 0, 0, 0.16), transparent) top / 100% 10px no-repeat scroll,
        linear-gradient(transparent, rgba(0, 0, 0, 0.16)) bottom / 100% 10px no-repeat scroll;
}
/* What Yomitan's format puts after the entry, and its "1." before it */
.k-meaning > br, .k-meaning > a[href=""] {
    display: none;
}
.k-meaning .yomitan-glossary > ol {
    list-style: none;
    margin: 0;
    padding: 0;
}
.k-meaning .yomitan-glossary ul, .k-meaning .yomitan-glossary ol ol {
    margin: 0;
    padding-left: 1.2em;
}
.k-meaning .yomitan-glossary li span[data-sc-class="tag"] {
    margin-right: 0.5em;
    padding: 0.2em 0.3em;
    border-radius: 0.3em;
    font-size: 0.75em;
    font-weight: bold;
    vertical-align: text-bottom;
    color: var(--denim);
    background-color: var(--denim-tint);
}
.k-meaning .yomitan-glossary li span[data-sc-content="misc-info"] {
    color: var(--highlight);
    background-color: var(--highlight-tint);
}
.k-meaning .yomitan-glossary li span[data-sc-content="example-keyword"] {
    color: var(--highlight);
}
.k-meaning a, .k-meaning .yomitan-glossary li div span[data-sc-content="reference-label"] {
    color: var(--denim) !important;
}

/* A meaning typed in the card window has no stylesheet of its own, as a
   dictionary's entry does, so it's made to look like Jitendex's here */
.yomitan-glossary ul[data-sc-content="sense-groups"] {
    list-style-type: "＊";
}
.yomitan-glossary li[data-sc-content="sense-group"], .yomitan-glossary li[data-sc-content="sense"] {
    padding-left: 0.25em;
}
.yomitan-glossary li[data-sc-content="sense-group"] + li[data-sc-content="sense-group"] {
    margin-top: 0.5em;
}
.k-meaning .yomitan-glossary li[data-sc-content="sense"] ul[data-sc-content="glossary"] {
    list-style-type: none;
    padding-left: 0.25em;
}
.k-meaning img {
    max-width: 100%;
    height: auto;
}

/* The picture is the same size, in the same place, on every card: a 16:9
   frame at the bottom, sized by the window and never by what's above it. A
   picture of another shape is shown whole, with bars where it doesn't
   reach the frame's edges. */
.k-picture {
    flex: none;
    margin-top: auto;
    padding: 12px;
    border-top: 1px solid var(--line);
}
.k-picture img {
    display: block;
    box-sizing: border-box;
    width: min(100%, 40vh * 16 / 9);
    height: auto;
    aspect-ratio: 16 / 9;
    max-width: none;
    max-height: none;
    margin: 0 auto;
    object-fit: contain;
    background-color: var(--frame);
    border-radius: 4px;
}

/* Anki's play buttons */
.replay-button, .soundLink {
    margin: 0 0 0 8px;
    vertical-align: middle;
}
.replay-button svg, .soundLink svg {
    width: 32px;
    height: 32px;
}
.replay-button svg circle, .soundLink svg circle {
    fill: var(--denim-tint);
    stroke: none;
}
.replay-button svg path, .soundLink svg path {
    fill: var(--denim);
}

@media (max-width: 600px) {
    .k-back { padding: 8px; gap: 8px; }
    .k-sentence { font-size: 20px; padding: 8px 12px; }
    .k-word { --word-size: 28px; padding: 10px 12px; }
    .k-meaning { font-size: 17px; padding: 10px 14px; }
    .k-picture { padding: 8px; }
}
)css";

// What's added to it for a note type with a field for the word's reading in
// compounds. On its own, so one without the field keeps the CSS it has had
// since before there was one, and is known as the app's by it.
static constexpr const char* COMPOUNDS_CSS = R"css(
/* How the word is often read in compounds, small under it */
.k-compounds {
    margin-top: 6px;
    color: var(--dim);
}
.k-compounds b {
    font-weight: 400;
    color: var(--ink);
}
)css";

// text with every from in it as to
static void replace(std::string& text, std::string_view from, std::string_view to){
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) text.replace(at, from.size(), to);
}

static std::string sections_css(Language language, const Has& has){
    std::string css = SECTIONS_CSS;
    if (has.compounds) css += COMPOUNDS_CSS;
    // The same on every system: this file has \r\n line ends in a checkout
    // on Windows
    std::erase(css, '\r');
    switch (language){
    case Language::Japanese: break;
    case Language::Spanish:
        // Smaller, since Latin letters are plainer than kanji and sentences
        // longer
        replace(css, "clamp(28px, 6vw, 44px)", "clamp(24px, 5vw, 34px)");
        replace(css, "font-size: 26px;", "font-size: 23px;");
        replace(css, "--word-size: 36px;", "--word-size: 32px;");
        break;
    }
    return css;
}

// ---- Either ----

static CardLook make_look(CardStyle style, Language language, const Has& has){
    switch (style){
    case CardStyle::Classic: break;
    case CardStyle::Sections: return {SECTIONS_FRONT, sections_back(has), sections_css(language, has)};
    }
    const bool japanese = language == Language::Japanese;
    return {CLASSIC_FRONT, classic_back(has), japanese ? CLASSIC_CSS : classic_latin_css()};
}

static Has has_fields(const std::vector<std::string>& fields){
    const auto has = [&](CardPart part){
        return std::ranges::find(fields, CARD_PART_NAMES[static_cast<size_t>(part)]) != fields.end();
    };
    return {.reading = has(CardPart::Reading), .word_audio = has(CardPart::WordAudio),
            .pitch_accent = has(CardPart::PitchAccent), .compounds = has(CardPart::Compounds)};
}

CardLook card_look(CardStyle style, Language language, const std::vector<std::string>& fields){
    return make_look(style, language, has_fields(fields));
}

// Whether they're the same, give or take the blank space around them and
// how their lines end, which Anki may not keep
static bool same_text(std::string_view a, std::string_view b){
    const auto plain = [](std::string_view s){
        std::string text(s);
        std::erase(text, '\r');
        const char* blank = " \t\n";
        const size_t first = text.find_first_not_of(blank);
        return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(blank) - first + 1);
    };
    return plain(a) == plain(b);
}

static bool is_one_of(std::string_view text, std::span<const char* const> olds){
    return std::ranges::any_of(olds, [&](const char* old){ return same_text(text, old); });
}

std::optional<CardLook> updated_look(const CardLook& now, CardStyle style, Language language,
                                     const std::vector<std::string>& fields){
    bool front_ours = false, css_ours = is_one_of(now.css, OLD_CLASSIC_CSS);
    std::optional<CardStyle> back_style;
    if (is_one_of(now.back, OLD_CLASSIC_BACKS)) back_style = CardStyle::Classic;
    for (CardStyle made : ALL_CARD_STYLES)
        for (bool word_audio : {false, true})
            for (bool pitch_accent : {false, true})
                for (bool compounds : {false, true}){
                    const Has has{.reading = has_card_part(language, CardPart::Reading), .word_audio = word_audio,
                                  .pitch_accent = pitch_accent, .compounds = compounds};
                    const CardLook look = make_look(made, language, has);
                    front_ours = front_ours || same_text(now.front, look.front);
                    css_ours = css_ours || same_text(now.css, look.css);
                    if (same_text(now.back, look.back)) back_style = made;
                    if (same_text(now.back, old_sections_back(has))) back_style = CardStyle::Sections;
                }

    CardLook wanted = now;
    if (front_ours && css_ours && back_style) wanted = card_look(style, language, fields);
    else if (back_style) wanted.back = card_look(*back_style, language, fields).back;
    if (same_text(now.front, wanted.front) && same_text(now.back, wanted.back) && same_text(now.css, wanted.css)) return std::nullopt;
    return wanted;
}
