#include "core/settings.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <vector>

#include "core/atomic_write.h"
#include "core/bad_file.h"
#include "core/controller_combo.h"
#include "core/shortcut.h"
#include "core/whisper_models.h"

// JSON
#include <nlohmann/json.hpp>

using json = nlohmann::json;
namespace fs = std::filesystem;

// Written into the file. Bump it when a field is renamed or changes
// meaning, so load_settings can tell an older file apart and convert it.
// 2: the screen capture's shortcuts went, the capture's opening on the
// half last shown instead.
static constexpr int VERSION = 2;

// Saved by its id, not its number, so reordering Api can't change what an
// old file says. One it doesn't know (e.g. from a newer version) is
// Jisho, rather than failing the whole file like a wrong type would.
static void to_json(json& j, Api api){
    j = API_IDS[static_cast<size_t>(api)];
}

static void from_json(const json& j, Api& api){
    const auto found = std::ranges::find(API_IDS, j.get<std::string>());
    api = found == std::end(API_IDS) ? Api::Jisho : static_cast<Api>(found - std::begin(API_IDS));
}

// The same for the language being learnt
static void to_json(json& j, Language language){
    j = language_info(language).id;
}

static void from_json(const json& j, Language& language){
    language = find_language(j.get<std::string>()).value_or(Language::Japanese);
}

// to_json and from_json for each struct, which json(settings) and
// get<Settings>() use. A field is only saved if it's listed here.
// _WITH_DEFAULT: a key the file doesn't have keeps the field's default
// instead of throwing.
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CardTarget, deck, note_type, word_field, reading_field,
                                                pitch_accent_field, compounds_field, word_audio_field, meaning_field,
                                                sentence_field, audio_field, picture_field)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(AnkiSettings, deck, note_type, word_field, reading_field,
                                                pitch_accent_field, compounds_field, word_audio_field, meaning_field,
                                                sentence_field, audio_field, picture_field, picture_quality, crop_x, crop_y,
                                                crop_w, crop_h, screen_card_audio, even_loudness, word_audio_url,
                                                word_audio_jpod101)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ApiSettings, auto_translate, auto_translate_mymemory, deepl_key, last_api,
                                                line_translator, mymemory_email)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(BufferSettings, enabled, seconds, selection_seconds, shortcut,
                                                capture_half, stash_shortcut, stash_chime, stash_transcribe,
                                                screenshots, screenshot_seconds)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ControllerSettings, capture, stash)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(DictionarySettings, update_declined)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GeneralSettings, language, scroll_speed, dark_mode, keep_stashed)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LanguageSettings, anki, update_declined, get_frequencies)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(HistorySettings, capacity)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(WindowPlace, saved, x, y)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(WindowPlaces, settings, history, stash, info, capture, card)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SpeechSettings, whisper_model, input_device, use_gpu)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScreenArea, x, y, w, h)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScreenTextSettings, areas)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(UpdateSettings, check)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Settings, anki, api, buffer, controller, dictionary, general, history,
                                                languages, main_window, screen_text, speech, updates, windows)

// Turns what an older version saved, j, into what this one reads
static void convert(json& j){
    if (!j.is_object()) return;
    const auto version = j.find("version");
    if (version == j.end() || !version->is_number_integer() || version->get<int>() < 2){
        // The screen capture's controller buttons are the capture's now,
        // unless it had its own. Its key goes: the capture's is always
        // saved, so it's there to keep.
        const auto controller = j.find("controller");
        if (controller != j.end() && controller->is_object()){
            const auto capture = controller->find("capture");
            const auto read_screen = controller->find("read_screen");
            const bool has_capture = capture != controller->end() && capture->is_string() && !capture->get<std::string>().empty();
            if (!has_capture && read_screen != controller->end() && read_screen->is_string())
                (*controller)["capture"] = *read_screen;
        }
    }

    // Saved before there was a choice of who translates lines: DeepL did, so
    // it still does for those with a key
    const auto api = j.find("api");
    if (api != j.end() && api->is_object() && !api->contains("line_translator")){
        const auto key = api->find("deepl_key");
        const bool saved_key = key != api->end() && key->is_string()
                            && key->get<std::string>().find_first_not_of(" \t\r\n") != std::string::npos;
        const char* const env_key = std::getenv("DEEPL_API_KEY");
        if (saved_key || (env_key && *env_key)) (*api)["line_translator"] = Api::DeepL;
    }

    // Saved before cards had word audio, the pitch accent, or readings in
    // compounds. The default field is the Kodama note type's, which another
    // note type is unlikely to have, so with another one the part goes
    // nowhere until a field is chosen.
    const auto anki = j.find("anki");
    if (anki != j.end() && anki->is_object()){
        const auto note_type = anki->find("note_type");
        const bool kodama = note_type == anki->end() || !note_type->is_string()
                         || note_type->get<std::string>() == AnkiSettings{}.note_type
                         || note_type->get<std::string>().empty();
        for (const char* field : {"word_audio_field", "pitch_accent_field", "compounds_field"})
            if (!kodama && !anki->contains(field)) (*anki)[field] = "";
    }

    // The other languages' cards. A key that's missing gets that language's
    // default, not the Japanese one CardTarget has.
    const auto languages = j.find("languages");
    if (languages != j.end() && languages->is_object()){
        for (const auto& [id, saved] : languages->items()){
            const std::optional<Language> language = find_language(id);
            if (!language || !saved.is_object() || !saved.contains("anki") || !saved["anki"].is_object()) continue;
            json target = default_card_target(*language);
            target.update(saved["anki"]);
            saved["anki"] = std::move(target);
        }
    }
}

Settings load_settings(const fs::path& file){
    std::ifstream in(file);
    if (!in) return {};

    try {
        // Keys it doesn't know, like "version", are ignored
        json j = json::parse(in);
        convert(j);
        Settings settings = j.get<Settings>();
        sanitize(settings);
        return settings;
    } catch (const json::exception& e){
        // Not JSON, or a value of the wrong type, which fails the whole
        // file
        in.close();
        set_aside_bad_file(file, e.what(), "the settings start from the defaults");
        return {};
    }
}

void save_settings(const fs::path& file, const Settings& settings){
    json j = settings;
    j["version"] = VERSION;
    write_file_atomically(file, j.dump(4) + '\n');
}

void sanitize(Settings& settings){
    // DeepL rejects a key with the spaces or line break it may be pasted
    // with, and MyMemory an email address
    for (std::string* pasted : {&settings.api.deepl_key, &settings.api.mymemory_email}){
        pasted->erase(pasted->find_last_not_of(" \t\r\n") + 1);
        pasted->erase(0, pasted->find_first_not_of(" \t\r\n"));
    }
    // Jisho looks words up, and is what an id it doesn't know is read as
    if (settings.api.line_translator != Api::DeepL) settings.api.line_translator = Api::MyMemory;

    // E.g. edited by hand
    int& scroll_speed = settings.general.scroll_speed;
    scroll_speed = std::clamp(scroll_speed, GeneralSettings::MIN_SCROLL_SPEED, GeneralSettings::MAX_SCROLL_SPEED);
    int& capacity = settings.history.capacity;
    capacity = std::clamp(capacity, HistorySettings::MIN_CAPACITY, HistorySettings::MAX_CAPACITY);
    BufferSettings& buffer = settings.buffer;
    buffer.seconds = std::clamp(buffer.seconds, BufferSettings::MIN_SECONDS, BufferSettings::MAX_SECONDS);
    buffer.selection_seconds = std::clamp(buffer.selection_seconds, 1, buffer.seconds);
    buffer.screenshot_seconds = std::clamp(buffer.screenshot_seconds, BufferSettings::MIN_SCREENSHOT_SECONDS,
                                           BufferSettings::MAX_SCREENSHOT_SECONDS);
    if (buffer.capture_half != BufferSettings::CAPTURE_SCREEN) buffer.capture_half = BufferSettings::CAPTURE_AUDIO;
    // Written the one way, so a change can be told by comparing. One that
    // can't be read is replaced, so there's always one.
    const std::optional<Shortcut> shortcut = parse_shortcut(buffer.shortcut);
    buffer.shortcut = shortcut ? format_shortcut(*shortcut) : DEFAULT_SHORTCUT;
    const std::optional<Shortcut> stash_shortcut = parse_shortcut(buffer.stash_shortcut);
    buffer.stash_shortcut = stash_shortcut ? format_shortcut(*stash_shortcut) : DEFAULT_STASH_SHORTCUT;
    // The same for the controller's, which can be none. One that can't be
    // read, or that an earlier one has too, is none.
    std::vector<ControllerButtons> combos;
    for (std::string* combo : {&settings.controller.capture, &settings.controller.stash}){
        const ControllerButtons buttons = parse_controller_combo(*combo).value_or(0);
        const bool taken = std::ranges::find(combos, buttons) != combos.end();
        *combo = buttons && !taken ? format_controller_combo(buttons) : "";
        combos.push_back(buttons);
    }

    AnkiSettings& anki = settings.anki;
    // E.g. saved by a version that had no note type of its own, before one
    // was chosen. The fields went with no note type, so they mean nothing.
    const auto fill_note_type = [](CardTarget& target, Language language){
        if (!target.note_type.empty()) return;
        const std::string deck = target.deck;
        target = default_card_target(language);
        target.deck = deck;
    };
    fill_note_type(anki, Language::Japanese);
    for (auto& [id, language_settings] : settings.languages)
        if (const std::optional<Language> language = find_language(id)) fill_note_type(language_settings.anki, *language);

    // E.g. pasted with a line break
    std::string& url = anki.word_audio_url;
    url.erase(url.find_last_not_of(" \t\r\n") + 1);
    url.erase(0, url.find_first_not_of(" \t\r\n"));

    // A crop that doesn't fit in a screenshot is no crop
    anki.picture_quality = std::clamp(anki.picture_quality, AnkiSettings::MIN_QUALITY, AnkiSettings::MAX_QUALITY);
    const bool fits = anki.crop_x >= 0 && anki.crop_y >= 0 && anki.crop_w > 0 && anki.crop_h > 0
                   && anki.crop_x + anki.crop_w <= 1.0001 && anki.crop_y + anki.crop_h <= 1.0001;
    if (!fits) anki.crop_x = anki.crop_y = anki.crop_w = anki.crop_h = 0;

    // An area that doesn't fit in a screenshot is no area
    std::erase_if(settings.screen_text.areas, [](const auto& entry){
        const ScreenArea& a = entry.second;
        return a.empty() || a.x < 0 || a.y < 0 || a.x + a.w > 1.0001 || a.y + a.h > 1.0001;
    });

    // An id the app doesn't offer, e.g. one a version with other models
    // saved, or a typo in the file. Clearing it means nothing has to check
    // find_model() for nullptr before using it.
    std::string& model = settings.speech.whisper_model;
    if (!model.empty() && !find_model(model)) model.clear();
}

CardTarget default_card_target(Language language){
    CardTarget target;
    target.note_type = language_info(language).note_type;
    switch (language){
    case Language::Japanese: break;
    case Language::Spanish:
        target.reading_field.clear();
        target.pitch_accent_field.clear();
        target.compounds_field.clear();
        target.word_audio_field.clear();
        break;
    }
    return target;
}

const CardTarget& card_target(const Settings& settings, Language language){
    if (language == Language::Japanese) return settings.anki;
    if (const auto found = settings.languages.find(language_info(language).id); found != settings.languages.end())
        return found->second.anki;
    // Made once each, since what's returned is only borrowed
    static const std::vector<CardTarget> defaults = []{
        std::vector<CardTarget> targets;
        for (size_t i = 0; i < std::size(LANGUAGES); ++i) targets.push_back(default_card_target(static_cast<Language>(i)));
        return targets;
    }();
    return defaults[static_cast<size_t>(language)];
}

// What settings has for language, made from the defaults if there's nothing
// yet. Not for Japanese.
static LanguageSettings& settings_of(Settings& settings, Language language){
    const auto [found, added] = settings.languages.try_emplace(language_info(language).id);
    if (added) found->second.anki = default_card_target(language);
    return found->second;
}

CardTarget& card_target(Settings& settings, Language language){
    if (language == Language::Japanese) return settings.anki;
    return settings_of(settings, language).anki;
}

std::int64_t dictionary_declined(const Settings& settings, Language language){
    if (language == Language::Japanese) return settings.dictionary.update_declined;
    const auto found = settings.languages.find(language_info(language).id);
    return found == settings.languages.end() ? 0 : found->second.update_declined;
}

void set_dictionary_declined(Settings& settings, Language language, std::int64_t time){
    if (language == Language::Japanese) settings.dictionary.update_declined = time;
    else settings_of(settings, language).update_declined = time;
}

bool gets_frequencies(const Settings& settings, Language language){
    if (language == Language::Japanese) return false;
    const auto found = settings.languages.find(language_info(language).id);
    return found == settings.languages.end() || found->second.get_frequencies;
}

void set_gets_frequencies(Settings& settings, Language language, bool get){
    if (language != Language::Japanese) settings_of(settings, language).get_frequencies = get;
}

std::string effective_deepl_key(const Settings& settings){
    if (!settings.api.deepl_key.empty()) return settings.api.deepl_key;
    const char* key = std::getenv("DEEPL_API_KEY");
    return key ? key : "";
}
