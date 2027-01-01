// Tests that settings and history files load as they did before there were
// languages other than Japanese, and that what's saved now still has what
// Kodama 0.5.6 reads, where it was: a beta shares its files with the version
// it's installed over. The stash's are in stash_test.cpp. No framework, like
// sample_ring_test.cpp.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>

// JSON
#include <nlohmann/json.hpp>

#include "core/history.h"
#include "core/settings.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static constexpr Language ES = Language::Spanish;

static void write_file(const fs::path& file, const std::string& text){
    std::ofstream(file, std::ios::binary) << text;
}

static json read_json(const fs::path& file){
    std::ifstream in(file);
    return json::parse(in);
}

// As 0.5.6 saves them, with everything changed that means something here
static const char* const SETTINGS_056 = R"({
    "anki": {
        "audio_field": "SentenceAudio", "crop_h": 0.5, "crop_w": 0.5, "crop_x": 0.25, "crop_y": 0.25,
        "deck": "Mining", "even_loudness": false, "meaning_field": "MainDefinition", "note_type": "Lapis",
        "picture_field": "Picture", "picture_quality": 70, "pitch_accent_field": "", "reading_field": "ExpressionReading",
        "screen_card_audio": false, "sentence_field": "Sentence", "word_audio_field": "ExpressionAudio",
        "word_audio_jpod101": true, "word_audio_url": "http://localhost:5050/?term={term}", "word_field": "Expression"
    },
    "api": {"auto_translate": false, "deepl_key": "key:fx", "last_api": "deepl"},
    "buffer": {"capture_half": "screen", "enabled": true, "screenshot_seconds": 3, "screenshots": true, "seconds": 45,
               "selection_seconds": 8, "shortcut": "Win+Alt+C", "stash_chime": true, "stash_shortcut": "Win+Alt+Z",
               "stash_transcribe": true},
    "controller": {"capture": "", "stash": ""},
    "dictionary": {"update_declined": 1793000000},
    "general": {"dark_mode": true, "keep_stashed": true, "scroll_speed": 30},
    "history": {"capacity": 200},
    "main_window": {"saved": true, "x": 510, "y": 244},
    "screen_text": {"areas": {"fate.exe": {"h": 0.3, "w": 0.8, "x": 0.1, "y": 0.6}}},
    "speech": {"input_device": "", "use_gpu": false, "whisper_model": "small"},
    "updates": {"check": false},
    "version": 2,
    "windows": {"settings": {"saved": true, "x": 640, "y": 300}}
})";

// Whether every key of old is in now with the same value, however deep
static bool contains(const json& now, const json& old){
    if (!old.is_object()) return now == old;
    for (const auto& [key, value] : old.items())
        if (!now.contains(key) || !contains(now[key], value)) return false;
    return true;
}

static void test_settings(const fs::path& folder){
    const fs::path file = folder / "settings.json";
    write_file(file, SETTINGS_056);
    Settings s = load_settings(file);
    CHECK(!fs::exists(folder / "settings.json.bad"));
    // One without a language is Japanese, and what's under "anki" is
    // Japanese's
    CHECK(s.general.language == Language::Japanese && s.languages.empty());
    CHECK(card_target(s, Language::Japanese).deck == "Mining" && s.anki.note_type == "Lapis");
    CHECK(s.anki.word_field == "Expression" && s.anki.pitch_accent_field.empty() && s.anki.picture_quality == 70);
    // Saved before cards had it, with another note type than Kodama's
    CHECK(s.anki.compounds_field.empty());
    CHECK(s.anki.word_audio_jpod101 && !s.anki.even_loudness && s.anki.crop_w == 0.5);
    // DeepL translated its lines, so it still does
    CHECK(s.api.line_translator == Api::DeepL && !s.api.auto_translate && s.api.mymemory_email.empty());
    CHECK(s.api.last_api == Api::DeepL && s.general.scroll_speed == 30 && s.general.dark_mode);
    CHECK(dictionary_declined(s, Language::Japanese) == 1793000000);
    // Spanish starts with cards of its own
    const Settings& read = s;
    CHECK(card_target(read, ES).deck.empty() && card_target(read, ES).note_type == "Kodama Spanish");
    CHECK(dictionary_declined(read, ES) == 0);

    // Saved as it is, nothing there was has changed
    save_settings(file, s);
    CHECK(contains(read_json(file), json::parse(SETTINGS_056)));

    // Nor once Spanish is used
    s.general.language = ES;
    card_target(s, ES).deck = "Español";
    card_target(s, ES).word_field = "Front";
    set_dictionary_declined(s, ES, 5);
    save_settings(file, s);
    CHECK(contains(read_json(file), json::parse(SETTINGS_056)));
    // Which 0.5.6 takes to be a file of its own, and leaves out the rest
    CHECK(read_json(file)["version"] == 2);

    s = load_settings(file);
    CHECK(s.general.language == ES && card_target(s, ES).deck == "Español" && card_target(s, ES).word_field == "Front");
    CHECK(card_target(s, ES).meaning_field == "Meaning" && card_target(s, ES).reading_field.empty());
    CHECK(dictionary_declined(s, ES) == 5 && dictionary_declined(s, Language::Japanese) == 1793000000);
    CHECK(s.anki.deck == "Mining" && s.anki.word_field == "Expression");

    // Part of one, e.g. from a version with fewer fields: the rest is
    // Spanish's default, not Japanese's. A language this version doesn't
    // know keeps what it has.
    write_file(file, R"({"general": {"language": "xx"},
                         "languages": {"es": {"anki": {"deck": "D"}}, "xx": {"anki": {"deck": "Other"}}}})");
    s = load_settings(file);
    CHECK(s.general.language == Language::Japanese);
    CHECK(card_target(s, ES).deck == "D" && card_target(s, ES).note_type == "Kodama Spanish");
    CHECK(card_target(s, ES).reading_field.empty() && card_target(s, ES).word_field == "Word");
    save_settings(file, s);
    CHECK(read_json(file)["languages"]["xx"]["anki"]["deck"] == "Other");
    // No note type is the app's own, and the deck is kept
    write_file(file, R"({"languages": {"es": {"anki": {"deck": "D", "note_type": "", "word_field": "Front"}}}})");
    s = load_settings(file);
    CHECK(card_target(s, ES).deck == "D" && card_target(s, ES).note_type == "Kodama Spanish");
    CHECK(card_target(s, ES).word_field == "Word" && card_target(s, ES).pitch_accent_field.empty()
          && card_target(s, ES).compounds_field.empty());

    // The frequency list comes by itself until it's deleted, and Japanese's
    // never does
    CHECK(gets_frequencies(s, ES) && !gets_frequencies(s, Language::Japanese));
    set_gets_frequencies(s, ES, false);
    set_gets_frequencies(s, Language::Japanese, true);
    save_settings(file, s);
    s = load_settings(file);
    CHECK(!gets_frequencies(s, ES) && !gets_frequencies(s, Language::Japanese));
    CHECK(card_target(s, ES).note_type == "Kodama Spanish");

    // Without a key, it's MyMemory that translates lines, though not by
    // itself until that's ticked. A key in the environment is one too.
    if (!std::getenv("DEEPL_API_KEY")){
        write_file(file, R"({"api": {"auto_translate": true, "deepl_key": " "}})");
        s = load_settings(file);
        CHECK(s.api.line_translator == Api::MyMemory && !s.api.auto_translate_mymemory);
    }
    // Chosen since, it stays, key or not
    write_file(file, R"({"api": {"deepl_key": "k", "line_translator": "mymemory", "mymemory_email": " me@example.com\n"}})");
    s = load_settings(file);
    CHECK(s.api.line_translator == Api::MyMemory && s.api.mymemory_email == "me@example.com");
    // Jisho can't, nor can one this version doesn't know
    write_file(file, R"({"api": {"line_translator": "babelfish"}})");
    CHECK(load_settings(file).api.line_translator == Api::MyMemory);

    // Without a file
    s = load_settings(folder / "none.json");
    CHECK(s.api.line_translator == Api::MyMemory);
    CHECK(s.general.language == Language::Japanese && s.anki.note_type == "Kodama" && s.anki.reading_field == "Reading");
}

static void test_history(const fs::path& folder){
    const fs::path file = folder / "history.json";
    const char* const old = R"({"entries": [
        {"api": "jisho", "query": "兄弟", "time": 1793012345},
        {"api": "deepl", "query": "no", "time": 1793012000, "translation": "'s"}], "version": 1})";
    write_file(file, old);
    std::vector<HistoryEntry> entries = load_history(file);
    CHECK(entries.size() == 2);
    if (entries.size() != 2) return;
    CHECK(entries[0].query == "兄弟" && entries[0].language == Language::Japanese);
    CHECK(entries[1].language == Language::Japanese && entries[1].translation == "'s");

    // The same text in two languages is two searches, each with its own
    // translation
    CHECK(!find_translation(entries, "no", ES));
    entries.insert(entries.begin(), {.query = "no", .api = Api::DeepL, .language = ES, .time = 1793020000, .translation = "no"});
    CHECK(find_translation(entries, "no", ES) && *find_translation(entries, "no", ES) == "no");
    CHECK(*find_translation(entries, "no", Language::Japanese) == "'s");
    CHECK(!find_translation(entries, "兄弟", Language::Japanese));

    save_history(file, entries);
    const json saved = read_json(file);
    CHECK(saved["version"] == 1 && saved["entries"].size() == 3);
    CHECK(saved["entries"][0]["language"] == "es" && saved["entries"][1]["language"] == "ja");
    CHECK(contains(saved["entries"][2], json::parse(old)["entries"][1]));
    entries = load_history(file);
    CHECK(entries.size() == 3 && entries[0].language == ES && entries[0].translation == "no");

    // From a newer version, in a language this one can't look up
    write_file(file, R"({"entries": [{"api": "jisho", "language": "xx", "query": "a", "time": 1},
                                     {"api": "jisho", "language": "es", "query": "b", "time": 1}], "version": 1})");
    entries = load_history(file);
    CHECK(entries.size() == 1 && entries[0].query == "b");
}

int main(){
    const fs::path folder = fs::temp_directory_path() / std::format("kodama_saved_files_test_{}",
        std::chrono::steady_clock::now().time_since_epoch().count());
    fs::create_directories(folder);
    try {
        test_settings(folder);
        test_history(folder);
    } catch (const std::exception& e){
        std::fprintf(stderr, "Threw: %s\n", e.what());
        ++failures;
    }
    fs::remove_all(folder);
    if (failures == 0) std::puts("All saved files tests passed");
    return failures;
}
