// Tests for format_card(). No framework, like sample_ring_test.cpp.

#include <cstdio>
#include <string>

#include "core/card_format.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static std::string field(const std::vector<std::pair<std::string, std::string>>& fields, const std::string& name){
    for (const auto& [n, html] : fields) if (n == name) return html;
    return "(missing)";
}

static const CardContent CARD{
    .word = "悩む", .reading = "なやむ", .pitch_accents = {}, .meaning = "[Godan verb with 'mu' ending] [Intransitive verb]\n1. to be worried; to be troubled\n2. to suffer (from)",
    .glossary_html = {},
    .sentence = "私だってもうちょっと悩んでたかも", .highlight = "悩んでた",
    .audio_file = "kodama_1.wav", .picture_file = "kodama_1.jpg", .word_audio_file = {},
};

// Like the Immersion Deck: the sentence on the front, everything about
// the word on the back, then the audio, and the picture on its own
static void test_immersion_layout(){
    AnkiSettings s;
    s.sentence_field = "Front";
    s.word_field = s.reading_field = s.meaning_field = s.audio_field = "Back";
    s.picture_field = "Picture";
    const auto fields = format_card(CARD, s);
    CHECK(fields.size() == 3);
    CHECK(field(fields, "Front") ==
          "私だってもうちょっと<span style=\"font-size:1.3em; color: #00828a;\">悩んでた</span>かも");
    CHECK(field(fields, "Back") ==
          "悩む【なやむ】 <br><div style=\"text-align: left;\" class=\"yomitan-glossary\"><ol>"
          "<li data-dictionary=\"Jisho.org\"><span><ul data-sc-content=\"sense-groups\">"
          "<li data-sc-content=\"sense-group\">"
          "<span data-sc-class=\"tag\" data-sc-content=\"part-of-speech-info\">Godan verb with 'mu' ending</span>"
          "<span data-sc-class=\"tag\" data-sc-content=\"part-of-speech-info\">Intransitive verb</span>"
          "<ol>"
          "<li data-sc-content=\"sense\" style=\"list-style-type: &quot;①&quot;;\">"
          "<ul data-sc-content=\"glossary\"><li>to be worried</li><li>to be troubled</li></ul></li>"
          "<li data-sc-content=\"sense\" style=\"list-style-type: &quot;②&quot;;\">"
          "<ul data-sc-content=\"glossary\"><li>to suffer (from)</li></ul></li>"
          "</ol></li>"
          "</ul></span></li></ol></div><br><br><a href=\"\"></a><br>[sound:kodama_1.wav]");
    CHECK(field(fields, "Picture") == "<img alt=\"snapshot\" src=\"kodama_1.jpg\">");
}

// A field each, like note types made for mining
static void test_a_field_each(){
    AnkiSettings s;
    s.word_field = "Expression";
    s.reading_field = "Reading";
    s.meaning_field = "Meaning";
    s.sentence_field = "Sentence";
    s.audio_field = "SentenceAudio";
    s.picture_field = "";
    const auto fields = format_card(CARD, s);
    CHECK(fields.size() == 5);
    CHECK(field(fields, "Expression") == "悩む");
    CHECK(field(fields, "Reading") == "なやむ");
    CHECK(field(fields, "Meaning").starts_with("<div style=\"text-align: left;\" class=\"yomitan-glossary\">"));
    CHECK(field(fields, "Meaning").ends_with("</div><br><br><a href=\"\"></a>"));
    CHECK(field(fields, "SentenceAudio") == "[sound:kodama_1.wav]");
}

static void test_details(){
    // Not the defaults, which fill a field each
    AnkiSettings s;
    s.meaning_field = s.audio_field = s.picture_field = "";
    s.sentence_field = "Front";
    s.word_field = s.reading_field = "Back";

    // A highlight that isn't in the sentence highlights nothing
    CardContent card = CARD;
    card.highlight = "食べる";
    CHECK(field(format_card(card, s), "Front") == "私だってもうちょっと悩んでたかも");

    // Escaped, and line breaks kept
    card.sentence = "a < b & c\nd";
    card.highlight = "b";
    CHECK(field(format_card(card, s), "Front") ==
          "a &lt; <span style=\"font-size:1.3em; color: #00828a;\">b</span> &amp; c<br>d");

    // A kana-only word, as Yomitan writes it
    card.word = card.reading = "イチジク";
    CHECK(field(format_card(card, s), "Back") == "イチジク【イチジク】");

    // Nothing to put in a field leaves it out
    card.word = card.reading = "";
    CHECK(format_card(card, s).size() == 1);

    // Blank lines aren't senses
    s.meaning_field = "Back";
    card.meaning = "\n  3.  only one \n\n";
    const std::string back = field(format_card(card, s), "Back");
    CHECK(back.find("&quot;①&quot;;\"><ul data-sc-content=\"glossary\"><li>only one</li></ul>") != std::string::npos);
    CHECK(back.find("②") == std::string::npos);
    // With no parts of speech, a group without badges
    CHECK(back.find("data-sc-class=\"tag\"") == std::string::npos);
}

// Senses grouped under their parts of speech, numbered through
static void test_sense_groups(){
    AnkiSettings s;
    s.meaning_field = "Meaning";
    CardContent card = CARD;
    card.meaning = "[Noun]\n1. paper\n2. sheet;; leaf ;\n[Unused]\n[Wikipedia definition]\n3. Paper <a>";
    const std::string meaning = field(format_card(card, s), "Meaning");

    const std::string noun =
        "<li data-sc-content=\"sense-group\">"
        "<span data-sc-class=\"tag\" data-sc-content=\"part-of-speech-info\">Noun</span><ol>"
        "<li data-sc-content=\"sense\" style=\"list-style-type: &quot;①&quot;;\">"
        "<ul data-sc-content=\"glossary\"><li>paper</li></ul></li>"
        // Empty glosses are left out
        "<li data-sc-content=\"sense\" style=\"list-style-type: &quot;②&quot;;\">"
        "<ul data-sc-content=\"glossary\"><li>sheet</li><li>leaf</li></ul></li>"
        "</ol></li>";
    const std::string wikipedia =
        "<li data-sc-content=\"sense-group\">"
        "<span data-sc-class=\"tag\" data-sc-content=\"part-of-speech-info\">Wikipedia definition</span><ol>"
        "<li data-sc-content=\"sense\" style=\"list-style-type: &quot;③&quot;;\">"
        "<ul data-sc-content=\"glossary\"><li>Paper &lt;a&gt;</li></ul></li>"
        "</ol></li>";
    CHECK(meaning.find(noun + wikipedia) != std::string::npos);
    // Parts of speech with no senses under them aren't a group
    CHECK(meaning.find("Unused") == std::string::npos);

    // Only parts of speech is no glossary at all
    card.meaning = "[Noun]";
    CHECK(field(format_card(card, s), "Meaning") == "(missing)");
}

// A dictionary's own entry goes on the card in place of the typed meaning
static void test_dictionary_entry(){
    AnkiSettings s;
    s.word_field = s.reading_field = s.meaning_field = "Back";
    s.sentence_field = s.audio_field = s.picture_field = "";
    CardContent card = CARD;
    card.glossary_html = card_glossary("Dict [1] \"x\"", "<ul><li>worry</li></ul>", "li { color: red; }");
    CHECK(card.glossary_html ==
          "<div style=\"text-align: left;\" class=\"yomitan-glossary\"><ol><li data-dictionary=\"Dict [1] &quot;x&quot;\">"
          "<span><ul><li>worry</li></ul></span></li></ol><style>li { color: red; }</style></div>");
    CHECK(field(format_card(card, s), "Back") == "悩む【なやむ】 <br>" + card.glossary_html + "<br><br><a href=\"\"></a>");

    // Nothing to style, or something that isn't styles: no <style>
    CHECK(card_glossary("D", "x", "") == "<div style=\"text-align: left;\" class=\"yomitan-glossary\"><ol>"
                                         "<li data-dictionary=\"D\"><span>x</span></li></ol></div>");
    CHECK(card_glossary("D", "x", "</style><script>").find("script") == std::string::npos);
    // No entry is no glossary
    CHECK(card_glossary("D", "", "li {}").empty());
}

// The word's audio: right after the word and reading when it shares their
// field, as Yomitan's {audio} is, and on its own in a field of its own
static void test_word_audio(){
    CardContent card = CARD;
    card.glossary_html = "<div>g</div>";
    card.word_audio_file = "kodama_word_ab.mp3";
    AnkiSettings s;
    s.word_field = s.reading_field = s.word_audio_field = s.meaning_field = "Back";
    s.sentence_field = s.audio_field = s.picture_field = "";
    CHECK(field(format_card(card, s), "Back")
          == "悩む【なやむ】[sound:kodama_word_ab.mp3] <br><div>g</div><br><br><a href=\"\"></a>");

    // The defaults: the Kodama note type, a field each
    const AnkiSettings defaults;
    CHECK(field(format_card(card, defaults), "Word audio") == "[sound:kodama_word_ab.mp3]");
    CHECK(field(format_card(card, defaults), "Word") == "悩む");

    // None, and no field for it
    card.word_audio_file.clear();
    CHECK(field(format_card(card, defaults), "Word audio") == "(missing)");
    card.word_audio_file = "kodama_word_ab.mp3";
    s.word_audio_field = "";
    CHECK(field(format_card(card, s), "Back").find("[sound:") == std::string::npos);
}

// The reading drawn with its pitch: a span a mora, a line over the high
// ones and under the low ones, a stroke where it changes
static void test_pitch_accent(){
    const std::string mora = "display: inline-block; line-height: 1.15;";
    const std::string line = "0.08em solid #a63a2c";
    const std::string over = mora + " border-top: " + line + ";", under = mora + " border-bottom: " + line + ";";
    const std::string turn = " border-left: " + line + ";";
    CHECK(pitch_accent_html("なやむ", {{2, {}}}) ==
          "<span class=\"kodama-pitch\"><span style=\"white-space: nowrap;\">"
          "<span style=\"" + under + "\">な</span>"
          "<span style=\"" + over + turn + "\">や</span>"
          "<span style=\"" + under + turn + "\">む</span>"
          "<span style=\"font-size: 0.7em;\">&nbsp;[2]</span></span></span>");

    // Odaka: a low stub after it, with no kana; heiban: none
    const std::string odaka = pitch_accent_html("はし", {{2, {}}});
    CHECK(odaka.find("<span style=\"" + under + turn + "\">&#8194;</span>") != std::string::npos);
    const std::string heiban = pitch_accent_html("はし", {{0, {}}});
    CHECK(heiban.find("&#8194;") == std::string::npos);
    CHECK(heiban.find("<span style=\"" + over + turn + "\">し</span>") != std::string::npos);
    // Atamadaka: high, then low
    CHECK(pitch_accent_html("はし", {{1, {}}}).find("<span style=\"" + over + "\">は</span>"
                                                   "<span style=\"" + under + turn + "\">し</span>") != std::string::npos);
    // A mora is the kana with its small one
    CHECK(pitch_accent_html("きょうだい", {{1, {}}}).find(">きょ</span>") != std::string::npos);

    // Several, each with what it's for
    const std::string two = pitch_accent_html("かさかさ", {{1, {"副"}}, {0, {"名", "形動"}}});
    CHECK(two.find("&nbsp;[1]&nbsp;副</span></span>&ensp;<span style=\"white-space: nowrap;\">") != std::string::npos);
    CHECK(two.find("&nbsp;[0]&nbsp;名・形動") != std::string::npos);
    // Past the last mora, as after the reading was edited: left out
    CHECK(pitch_accent_html("は", {{2, {}}}).empty());
    CHECK(pitch_accent_html("はし", {{3, {}}, {0, {}}}) == heiban);
    CHECK(pitch_accent_html("はし", {}).empty());
    CHECK(pitch_accent_html("", {{0, {}}}).empty());
    // Escaped
    CHECK(pitch_accent_html("a<", {{0, {}}}).find(">&lt;</span>") != std::string::npos);

    // On the card: after the word, its reading and audio when they share a
    // field, like Yomitan's " {pitch-accents}"
    CardContent card = CARD;
    card.pitch_accents = {{2, {}}};
    card.word_audio_file = "w.mp3";
    card.glossary_html = "<div>g</div>";
    AnkiSettings s;
    s.word_field = s.reading_field = s.pitch_accent_field = s.word_audio_field = s.meaning_field = "Back";
    s.sentence_field = s.audio_field = s.picture_field = "";
    CHECK(field(format_card(card, s), "Back") == "悩む【なやむ】[sound:w.mp3] " + pitch_accent_html("なやむ", {{2, {}}})
                                                 + " <br><div>g</div><br><br><a href=\"\"></a>");
    // In a field of its own, by default
    const AnkiSettings defaults;
    CHECK(field(format_card(card, defaults), "Pitch accent") == pitch_accent_html("なやむ", {{2, {}}}));
    // A word in kana is its own reading
    card.word = "はし";
    card.reading.clear();
    CHECK(field(format_card(card, defaults), "Pitch accent") == odaka);
    // None, and no field for it
    card.pitch_accents.clear();
    CHECK(field(format_card(card, defaults), "Pitch accent") == "(missing)");
    card.pitch_accents = {{2, {}}};
    s.pitch_accent_field = "";
    CHECK(field(format_card(card, s), "Back").find("kodama-pitch") == std::string::npos);
}

// How the word is often read in compounds
static void test_compound(){
    const CompoundReading kuse{.reading = "ぐせ", .examples = {"口癖", "寝癖"}};
    CHECK(compound_html(kuse) == "In compounds, often <b>ぐせ</b>: 口癖, 寝癖");
    CHECK(compound_html({.reading = "<", .examples = {}}) == "In compounds, often <b>&lt;</b>");
    CHECK(compound_html({}).empty());

    // In a field of its own, by default, and only if there's something
    CardContent card = CARD;
    AnkiSettings s;
    CHECK(field(format_card(card, s), "Compounds") == "(missing)");
    card.compound = kuse;
    CHECK(field(format_card(card, s), "Compounds") == compound_html(kuse));
    CHECK(field(format_card(card, s), "Word") == "悩む");
    // On a line of its own in one it shares, and nowhere without one
    s.word_field = s.compounds_field = s.meaning_field = "Back";
    card.glossary_html = "<div>g</div>";
    CHECK(field(format_card(card, s), "Back").starts_with("悩む<br>" + compound_html(kuse) + " <br><div>g</div>"));
    s.compounds_field = "";
    CHECK(field(format_card(card, s), "Back").find("In compounds") == std::string::npos);
}

static void test_html_to_text(){
    // A sentence as the card has it
    CHECK(html_to_text("私の<span style=\"font-size:1.3em; color: #00828a;\">予備</span>の鎧です") == "私の予備の鎧です");
    CHECK(html_to_text("a &lt;b&gt; &amp; &quot;c&quot; &#39;d&#39;&nbsp;e") == "a <b> & \"c\" 'd' e");
    // Lines, and only the ones with something on them
    CHECK(html_to_text("one<br>two<BR/>three<div> four </div><div><br></div>") == "one\ntwo\nthree\nfour");
    // What escape() made of it comes back as it was
    CardContent card;
    card.sentence = "x < y & z";
    AnkiSettings settings;
    for (const auto& [field, html] : format_card(card, settings))
        if (field == settings.sentence_field) CHECK(html_to_text(html) == "x < y & z");
    CHECK(html_to_text("").empty());
    // Left as it is: an entity it doesn't know. A tag that never closes is cut.
    CHECK(html_to_text("&unknown; <unclosed") == "&unknown;");
}

int main(){
    test_html_to_text();
    test_immersion_layout();
    test_dictionary_entry();
    test_a_field_each();
    test_details();
    test_sense_groups();
    test_word_audio();
    test_pitch_accent();
    test_compound();
    if (failures == 0) std::puts("All card format tests passed");
    return failures;
}
