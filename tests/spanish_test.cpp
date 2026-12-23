// Tests for what Spanish needs of the parts that don't need a dictionary:
// what's looked up for a selection, lines read on the screen and joined,
// transcripts, subtitles, what the translators are told, and cards. The
// dictionary's own are in dictionary_test.cpp. No framework, like
// sample_ring_test.cpp.

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

// JSON
#include <nlohmann/json.hpp>

#include "core/anki_fields.h"
#include "core/api.h"
#include "core/card_format.h"
#include "core/deepl.h"
#include "core/kodama_note_type.h"
#include "core/language.h"
#include "core/lookup_text.h"
#include "core/mymemory.h"
#include "core/ocr_text.h"
#include "core/subtitles.h"
#include "core/transcript.h"
#include "core/whole_words.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static constexpr Language ES = Language::Spanish;

static void test_languages(){
    CHECK(find_language("ja") == Language::Japanese && find_language("es") == Language::Spanish);
    CHECK(!find_language("") && !find_language("xx"));
    CHECK(std::string(language_info(ES).whisper) == "es" && language_info(ES).spaces);
    CHECK(std::string(language_info(Language::Japanese).whisper) == "ja" && !language_info(Language::Japanese).spaces);
    // Spanish words aren't looked up on Jisho, so they're not said to be
    CHECK(std::string(api_name(Api::Jisho, Language::Japanese)) == "Jisho");
    CHECK(std::string(api_name(Api::Jisho, ES)) == "Wiktionary");
    CHECK(std::string(api_name(Api::DeepL, ES)) == "DeepL");
}

static void test_lookup_text(){
    // ¿ and ¡ go with the other punctuation
    CHECK(lookup_text("¿Qué?") == "Qué");
    CHECK(lookup_text("¡Hola!") == "Hola");
    CHECK(lookup_text("«sin embargo»,") == "sin embargo");
    CHECK(lookup_text("¡¿!?").empty());
    CHECK(lookup_text("ñu") == "ñu" && lookup_text("está.") == "está");
    // Typed in the search bar too, with the ASCII punctuation jisho.org
    // would have had a use for
    CHECK(search_text("¿qué?", ES) == "qué");
    CHECK(search_text("\"hola\"", ES) == "hola" && search_text("\"hola\"") == "\"hola\"");
    CHECK(search_text(" ? ", ES) == "?");
}

static void test_whole_words(){
    CHECK((whole_word_ends("sin embargo, no", 6) == std::vector<size_t>{3, 11, 15}));
    // In bytes, and accented letters are inside words
    CHECK((whole_word_ends("canción", 6) == std::vector<size_t>{8}));
    CHECK((whole_word_ends("a b c d", 2) == std::vector<size_t>{1, 3}));
    // With what ends it, e.g. an abbreviation's dot
    CHECK((whole_word_ends("EE. UU.", 6) == std::vector<size_t>{2, 6, 7}));
    CHECK(whole_word_ends("", 6).empty());

    CHECK(as_headword("Ángel") == "ángel" && as_headword("ESPAÑA") == "españa");
    CHECK(as_headword("Sin\n embargo ") == "sin embargo");
    CHECK(capitalized("españa") == "España" && capitalized("ávila") == "Ávila" && capitalized("").empty());

    const auto stems = [](const char* word){ return spanish_without_pronouns(word); };
    const auto has = [&](const char* word, const char* stem){ return std::ranges::contains(stems(word), stem); };
    CHECK(has("tráemelo", "tráeme") && has("tráemelo", "trae"));
    CHECK(has("diciéndoselo", "diciendo") && has("enséñamela", "enseña"));
    // The se of se lo is a le
    CHECK(has("pónselo", "ponle"));
    // Without one pronoun is likelier than without two
    const std::vector<std::string> bring = stems("tráemelo");
    CHECK(std::ranges::find(bring, "tráeme") < std::ranges::find(bring, "trae"));
    CHECK(stems("casa").empty() && stems("me").empty() && stems("").empty());
}

static void test_screen_text(){
    // Wrapped between words, so joined with a space
    CHECK(join_lines({"No sé qué", "está pasando"}, ES) == "No sé qué está pasando");
    CHECK(join_lines({"Vete, por favor,", "¿vale?"}, ES) == "Vete, por favor, ¿vale?");
    CHECK(join_lines({"Ya voy.", "Espera."}, ES) == "Ya voy.\nEspera.");
    CHECK(join_lines({"", "¿Qué?", "", "Sí"}, ES) == "¿Qué?\nSí");
    // Japanese as it was
    CHECK(join_lines({"No sé qué", "está pasando"}) == "No sé quéestá pasando");

    // A short word after ? or ! is the next sentence, not an arrow
    CHECK(tidy_line("¿Qué? Sí", false, ES) == "¿Qué? Sí");
    CHECK(tidy_line("¿Qué? Sí", true, ES) == "¿Qué? Sí");
    CHECK(tidy_line("¡Ven! Y", true, ES) == "¡Ven! Y");
    CHECK(tidy_line("Vale. 2", false, ES) == "Vale. 2");
    CHECK(tidy_line("Ó", false, ES) == "Ó");
    // An arrow still goes
    CHECK(tidy_line("Ya está. ↓", false, ES) == "Ya está.");
    CHECK(tidy_line("«Ven aquí» >", false, ES) == "«Ven aquí»");
    CHECK(tidy_line("↓", false, ES).empty() && tidy_line("", false, ES).empty() && tidy_line("  ", false, ES).empty());

    // A line of only small letters over one with tall ones isn't furigana,
    // and a letter on its own isn't a column
    const std::vector<Rect> boxes{{.x = 100, .y = 360, .w = 900, .h = 40}, {.x = 300, .y = 335, .w = 120, .h = 24},
                                  {.x = 1100, .y = 360, .w = 14, .h = 38}};
    const std::vector<TextLine> lines = layout_lines(boxes, ES);
    CHECK(lines.size() == 2);
    if (lines.size() == 2){
        CHECK(lines[0].boxes == std::vector<size_t>({1}) && !lines[0].vertical);
        CHECK(lines[1].boxes == std::vector<size_t>({0, 2}) && !lines[1].vertical);
    }
}

static void test_transcript(){
    const auto unsure = [](const std::vector<TranscriptToken>& tokens){
        const Transcript transcript = make_transcript(tokens);
        std::vector<std::string> words;
        for (const UnsureWord& word : transcript.unsure)
            words.push_back(transcript.text.substr(word.begin, word.end - word.begin));
        return words;
    };
    // The whole word, not only the token from its accented letter on
    CHECK((unsure({{" Una", 0.9f}, {" canci", 0.9f}, {"ón", 0.3f}, {" de", 0.9f}}) == std::vector<std::string>{"canción"}));
    CHECK((unsure({{" ma", 0.3f}, {"ñana", 0.9f}, {".", 0.9f}}) == std::vector<std::string>{"mañana"}));
    CHECK((unsure({{" est", 0.9f}, {"\xC3", 0.4f}, {"\xA1", 0.9f}, {" aqu", 0.9f}, {"í", 0.9f}}) == std::vector<std::string>{"está"}));
    // ¿ and a space still end one
    CHECK((unsure({{" ¿", 0.2f}, {"Qu", 0.9f}, {"é", 0.9f}, {" é", 0.3f}, {"l", 0.9f}, {"?", 0.1f}}) == std::vector<std::string>{"él"}));
}

static std::string srt(const std::string& text){
    return "1\n00:00:01,000 --> 00:00:02,000\n" + text + "\n";
}

template <typename Run>
static bool throws(const Run& run){
    try {
        run();
    } catch (const std::runtime_error&){
        return true;
    }
    return false;
}

static void test_subtitles(){
    // Windows-1252, as older files are: ¿Qué pasó, Íñigo? “Sí”… 5 €
    const std::string old = srt("\xBFQu\xE9 pas\xF3, \xCD\xF1igo? \x93S\xED\x94\x85 5 \x80");
    const std::vector<SubtitleLine> lines = parse_subtitles(old, ES);
    CHECK(lines.size() == 1 && lines[0].text == "¿Qué pasó, Íñigo? “Sí”… 5 €");
    // UTF-8 is still UTF-8
    CHECK(parse_subtitles(srt("¿Qué pasó?"), ES)[0].text == "¿Qué pasó?");
    // Not taken for Spanish while learning Japanese, nor Japanese for
    // Spanish: 0x81 is no character in Windows-1252, and starts 、 and 。
    CHECK(throws([&]{ parse_subtitles(old); }));
    CHECK(throws([]{ parse_subtitles(srt("\x82\xCD\x82\xA2\x81\x42"), ES); }));

    // A space where the line was broken, and between two lines
    const std::vector<SubtitleLine> two{{1, 2, "No sé qué\nestá pasando"}, {2, 3, "en esta casa."}, {8, 9, "¡ÁNIMO!"}};
    std::optional<SubtitleMatch> match = match_subtitles(two, "No sé qué está pasando en esta casa", {}, 0.5, 3, ES);
    CHECK(match && match->text == "No sé qué está pasando en esta casa." && match->end == 2);
    // Capitals with accents, ¡ and ¿ don't count
    match = match_subtitles(two, "ánimo", {}, 0.5, 3, ES);
    CHECK(match && match->begin == 2 && match->score == 1);
    CHECK(unbroken_line("No sé qué\nestá", ES) == "No sé qué está");
    CHECK(unbroken_line("まだ\n終わってない", Language::Japanese) == "まだ終わってない");
}

// They're told which language it is, rather than guessing or taking it for
// Japanese
static void test_translators(){
    const auto spanish = nlohmann::json::parse(deepl_request("¿Qué \"es\"?", ES));
    CHECK(spanish.at("source_lang") == "ES" && spanish.at("target_lang") == "EN-US");
    CHECK(spanish.at("text") == nlohmann::json::array({"¿Qué \"es\"?"}));
    CHECK(nlohmann::json::parse(deepl_request("中国", Language::Japanese)).at("source_lang") == "JA");
    CHECK(mymemory_url("sí", ES) == "https://api.mymemory.translated.net/get?q=s%C3%AD&langpair=es%7Cen");
    CHECK(mymemory_url("猫", Language::Japanese) == "https://api.mymemory.translated.net/get?q=%E7%8C%AB&langpair=ja%7Cen");
}

static void test_cards(){
    using Fields = std::vector<std::string>;
    // Its own note type, with only the parts a Spanish word has
    CHECK(kodama_fields(ES) == Fields({"Word", "Meaning", "Sentence", "Audio", "Picture"}));
    CHECK(kodama_fields().size() == CARD_PART_COUNT);
    CardTarget target = default_card_target(ES);
    CHECK(target.note_type == "Kodama Spanish" && target.deck.empty() && target.reading_field.empty());
    for (size_t i = 0; i < CARD_PART_COUNT; ++i){
        const auto part = static_cast<CardPart>(i);
        CHECK(field_for(target, part) == (has_card_part(ES, part) ? CARD_PART_NAMES[i] : ""));
        CHECK(has_card_part(Language::Japanese, part));
    }
    const CardContent card{.word = "vivir", .reading = "", .pitch_accents = {}, .meaning = "[verb]\n1. to live",
                           .glossary_html = "", .sentence = "Vivieron allí.", .highlight = "Vivieron", .audio_file = "",
                           .picture_file = "", .word_audio_file = ""};
    const auto fields = format_card(card, target);
    CHECK(fields.size() == 3 && fields[0].first == "Word" && fields[0].second == "vivir");
    CHECK(fields.size() == 3 && fields[2].first == "Sentence" && fields[2].second.find(">Vivieron</span> allí.") != std::string::npos);
}

int main(){
    test_languages();
    test_lookup_text();
    test_whole_words();
    test_screen_text();
    test_transcript();
    test_subtitles();
    test_translators();
    test_cards();
    if (failures == 0) std::puts("All Spanish tests passed");
    return failures;
}
