#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

#include "core/api.h"
#include "core/language.h"
#include "core/shortcut.h"

// What the settings window changes and the rest of the app reads, saved
// as JSON. Grouped like the window's categories, each group an object in
// the file:
//
//   {"anki": {"deck": "Mining"},
//    "api": {"auto_translate": true, "auto_translate_mymemory": false, "deepl_key": "...",
//            "last_api": "jisho", "line_translator": "mymemory", "mymemory_email": ""},
//    "buffer": {"seconds": 30, "capture_half": "screen"},
//    "controller": {"capture": "Back+A"},
//    "general": {"scroll_speed": 50, "dark_mode": false, "keep_stashed": false, "language": "ja"},
//    "history": {"capacity": 100},
//    "languages": {"es": {"anki": {"deck": "Spanish", ...}, "update_declined": 0}},
//    "main_window": {"saved": true, "x": 510, "y": 244},
//    "screen_text": {"areas": {"fate.exe": {"x": 0.1, ...}}},
//    "speech": {"whisper_model": "small", "use_gpu": true},
//    "updates": {"check": true},
//    "windows": {"settings": {"saved": true, "x": 640, "y": 300}, ...}, "version": 2}
//
// The field names are the JSON keys, so renaming one changes the file
// format. A field's default is what it gets when the file doesn't have it.

// The General category
struct GeneralSettings {
    // The language being learnt. Saved by its id. One this version doesn't
    // know is Japanese.
    Language language = Language::Japanese;
    // Pixels a scrolling area moves per notch of the mouse wheel. Between
    // MIN_SCROLL_SPEED and MAX_SCROLL_SPEED.
    int scroll_speed = 50;
    // Whether the app has the dark theme rather than the light one
    bool dark_mode = false;
    // Whether a stashed line opened in the capture window starts with Keep
    // it stashed ticked, so adding a card from it leaves it in the stash
    bool keep_stashed = false;

    static constexpr int MIN_SCROLL_SPEED = 4;
    static constexpr int MAX_SCROLL_SPEED = 100;
};

// The API category
struct ApiSettings {
    // Empty when there's none
    std::string deepl_key;
    // The API last picked on the main screen, which it starts with next
    // time. Saved by its id, like in the history.
    Api last_api = Api::Jisho;
    // Who translates a transcript, or text read on the screen: MyMemory,
    // which works without a key, or DeepL. Saved like last_api. A file from
    // before there was a choice has DeepL if there's a key for it
    // (convert()), since that's what translated them.
    Api line_translator = Api::MyMemory;
    // An email address MyMemory can reach the user at, which gets them ten
    // times as many characters a day. Empty for none.
    std::string mymemory_email;
    // Whether such a line is translated as soon as it's there, without
    // pressing Translate, when DeepL does it. Only with a key: without one
    // it isn't, rather than asking for one every time.
    bool auto_translate = true;
    // The same when MyMemory does. Off until the user ticks it: MyMemory is
    // chosen at first, and what's heard isn't sent anywhere unasked.
    bool auto_translate_mymemory = false;
};

// The History category
struct HistorySettings {
    // How many searches the history keeps: the newest ones. Between
    // MIN_CAPACITY and MAX_CAPACITY.
    int capacity = 100;

    static constexpr int MIN_CAPACITY = 10;
    static constexpr int MAX_CAPACITY = 1000;
};

// The Speech category
struct SpeechSettings {
    // The id of the whisper model to transcribe with, e.g. "small", from
    // WHISPER_MODELS. Empty when none is chosen. It may not be downloaded
    // (yet, or any more).
    std::string whisper_model;
    // The name of the microphone to record from, as list_input_devices()
    // gives it. Empty for the system's default one, which is also used
    // when this one isn't plugged in.
    std::string input_device;
    // Whether whisper runs on the GPU, when there's one and the model fits
    // in its memory. Much faster, but takes video memory from what else
    // runs, e.g. the game, while the model is loaded.
    bool use_gpu = true;
};

// The Buffer category: the rolling buffer of what the computer plays
struct BufferSettings {
    // Whether it records at all. Off, nothing is kept.
    bool enabled = true;
    // How much it keeps, the newest. Between MIN_SECONDS and MAX_SECONDS.
    int seconds = 30;
    // How much of the end of a capture is selected when it opens. Between
    // 1 and seconds.
    int selection_seconds = 8;
    // The capture shortcut on Windows, as parse_shortcut reads it. Unused
    // on Linux, where the desktop owns the key.
    std::string shortcut = DEFAULT_SHORTCUT;
    // The half of the capture window the shortcut opens it on: the one
    // last switched to there, CAPTURE_AUDIO or CAPTURE_SCREEN
    std::string capture_half = CAPTURE_AUDIO;
    // The same for stashing a capture to look at later
    std::string stash_shortcut = DEFAULT_STASH_SHORTCUT;
    // Whether stashing plays a short chime, so it's heard to have worked
    // without looking away from the video
    bool stash_chime = true;
    // Whether a stashed line's selection is transcribed as soon as it's
    // stashed, so the stash shows what it says. Off by default: whisper
    // then runs while the user is still watching, taking CPU, or the GPU
    // and its memory from a game.
    bool stash_transcribe = false;
    // Whether a screenshot is kept every screenshot_seconds while it
    // records, so a card's picture can be picked from around the line, not
    // only the moment the shortcut was pressed. Between
    // MIN_SCREENSHOT_SECONDS and MAX_SCREENSHOT_SECONDS.
    bool screenshots = true;
    int screenshot_seconds = 3;

    static constexpr const char* CAPTURE_AUDIO = "audio";
    static constexpr const char* CAPTURE_SCREEN = "screen";
    static constexpr int MIN_SECONDS = 10;
    static constexpr int MAX_SECONDS = 120;
    static constexpr int MIN_SCREENSHOT_SECONDS = 1;
    static constexpr int MAX_SCREENSHOT_SECONDS = 60;
};

// Where the cards of one language go in Anki. The defaults are the Japanese
// ones; default_card_target() has each language's.
struct CardTarget {
    // As Anki names it. Empty when none is chosen.
    std::string deck;
    // As Anki names it. The app's own for the language
    // (LanguageInfo::note_type) unless another is chosen; sanitize() puts
    // it back when it's empty.
    std::string note_type = "Kodama";
    // The fields of note_type that get each part of a card. Empty for one
    // that goes nowhere. By default, the Kodama note type's.
    std::string word_field = "Word";
    std::string reading_field = "Reading";
    // The reading drawn with where its pitch goes. A file saved before
    // there were pitch accents has it empty unless its note type is the
    // Kodama one (convert()).
    std::string pitch_accent_field = "Pitch accent";
    // How the word is often read in compounds. Empty in an older file, like
    // pitch_accent_field.
    std::string compounds_field = "Compounds";
    // The word said on its own. A file saved before there was word audio
    // has it empty unless its note type is the Kodama one (convert()).
    std::string word_audio_field = "Word audio";
    std::string meaning_field = "Meaning";
    std::string sentence_field = "Sentence";
    std::string audio_field = "Audio";
    std::string picture_field = "Picture";
};

// The Anki category: where captures are added as cards, and what's the same
// for every language's. Its CardTarget is the Japanese one, as it was
// before there were others; theirs are in Settings::languages, and
// card_target() gives the right one.
struct AnkiSettings : CardTarget {
    // The picture's JPEG quality, from MIN_QUALITY to MAX_QUALITY: higher
    // is sharper, but takes more space in the collection
    int picture_quality = 85;
    // The last crop of a screenshot, as fractions of its width and height,
    // so it still fits after the resolution changes. crop_w == 0 when
    // there's none yet. The video is usually in the same place next time.
    double crop_x = 0, crop_y = 0, crop_w = 0, crop_h = 0;
    // Whether a card of text read on the screen gets the audio selected on
    // the waveform, as the last one did: a visual novel's voice line, but
    // only music in a game without voices. A card of what was heard always
    // starts with it.
    bool screen_card_audio = true;
    // Whether a card's audio is brought to CARD_LOUDNESS (loudness.h), so
    // it doesn't depend on how loud the player was
    bool even_loudness = true;
    // Where a card's word audio is fetched from (word_audio.h): a URL of
    // the user's own, with {term} and {reading} in it, and JapanesePod101.
    // Neither by default: JapanesePod101's recordings are theirs, with no
    // licence, so it's only asked once the user turns it on.
    std::string word_audio_url;
    bool word_audio_jpod101 = false;

    static constexpr int MIN_QUALITY = 1;
    static constexpr int MAX_QUALITY = 100;
};

// Part of a screenshot, as fractions of its width and height, so it still
// fits after the resolution changes. w == 0 when there's none.
struct ScreenArea {
    double x = 0, y = 0, w = 0, h = 0;

    bool empty() const { return w <= 0 || h <= 0; }
    bool operator==(const ScreenArea&) const = default;
};

// The Screen Text category: reading text on the screen (OCR)
struct ScreenTextSettings {
    // The part of the screen to read in each game, by the program that had
    // the focus (focused_app()), "" for any when the desktop doesn't say.
    // Chosen in the capture window's screen half; a game with none is read
    // whole.
    std::map<std::string, ScreenArea> areas;
};

// The controller shortcuts, on the Shortcuts page with the keyboard ones:
// the buttons held together on a game controller for each, as
// parse_controller_combo reads them. Empty for none, which they start as,
// since no buttons are free in every game. Windows only for now.
struct ControllerSettings {
    std::string capture;
    std::string stash;
};

// The dictionary words are looked up in. Not a category of the window:
// it has nothing to choose.
struct DictionarySettings {
    // When the user last said "later" to a newer dictionary, in seconds
    // since 1970, so the app doesn't ask again at every start. 0 if never.
    std::int64_t update_declined = 0;
};

// Telling the user a newer Kodama is out. On the Sources page, under the
// version.
struct UpdateSettings {
    // Whether the app asks GitHub at start whether a newer release is out,
    // and says so in the main window. Nothing is sent but the request.
    bool check = true;
};

// Where a window was last closed, so it opens there again. Not a category
// of the settings window: it has nothing to choose.
struct WindowPlace {
    // Whether x and y are one. Until the window is first closed, it opens
    // in the middle of the screen the mouse is on.
    bool saved = false;
    // The window's top-left corner, in FLTK's coordinates. Not checked
    // here: FramedWindow::show() keeps it on a screen, which may have
    // changed since.
    int x = 0, y = 0;
};

// The same for each of the other windows, which open from the main one or
// a shortcut
struct WindowPlaces {
    WindowPlace settings;
    WindowPlace history;
    WindowPlace stash;
    WindowPlace info;
    WindowPlace capture;
    WindowPlace card;
};

// What each language but Japanese has of its own. Japanese's are where they
// were before there were others: Settings::anki and Settings::dictionary.
struct LanguageSettings {
    CardTarget anki;
    // Like DictionarySettings::update_declined
    std::int64_t update_declined = 0;
    // Whether its frequency list is downloaded by itself on a switch to it.
    // Not once the user deleted it. Japanese's never is: its licence isn't
    // stated, so the user has to ask for it.
    bool get_frequencies = true;
};

struct Settings {
    AnkiSettings anki;
    ApiSettings api;
    BufferSettings buffer;
    ControllerSettings controller;
    DictionarySettings dictionary;
    GeneralSettings general;
    HistorySettings history;
    // By the language's id. Only the languages something was chosen for;
    // card_target() has the defaults of the others.
    std::map<std::string, LanguageSettings> languages;
    // Where the main window was when the app last quit
    WindowPlace main_window;
    ScreenTextSettings screen_text;
    SpeechSettings speech;
    UpdateSettings updates;
    WindowPlaces windows;
};

// Never throws: without a file, e.g. on the first run, the settings are
// all defaults. So they are with an unreadable one, which is renamed to
// <file>.bad first, so the user can fix it and the next save can't
// overwrite it.
Settings load_settings(const std::filesystem::path& file);

// Creates file's folder if needed. The old file is only replaced once the
// new one is completely written, so a crash mid-save can't leave half a
// file. Throws std::runtime_error or std::filesystem::filesystem_error.
void save_settings(const std::filesystem::path& file, const Settings& settings);

// Fixes values the rest of the app shouldn't have to check, e.g. the spaces
// a pasted key may come with. load_settings calls it, and so should
// whatever changes the settings.
void sanitize(Settings& settings);

// Where language's cards go until something else is chosen: no deck, and
// the app's own note type and its fields. A part its cards don't have, like
// a Spanish word's reading, goes in no field.
CardTarget default_card_target(Language language);

// Where language's cards go. The one to change is made from the defaults if
// there's none yet.
const CardTarget& card_target(const Settings& settings, Language language);
CardTarget& card_target(Settings& settings, Language language);

// When the user last said "later" to a newer dictionary for language, the
// same way
std::int64_t dictionary_declined(const Settings& settings, Language language);
void set_dictionary_declined(Settings& settings, Language language, std::int64_t time);

// LanguageSettings::get_frequencies, the same way. False in Japanese, where
// setting it does nothing.
bool gets_frequencies(const Settings& settings, Language language);
void set_gets_frequencies(Settings& settings, Language language, bool get);

// The DeepL key to search with: the saved one, or if there's none, the
// DEEPL_API_KEY environment variable, which is never saved. Empty when
// neither is set.
std::string effective_deepl_key(const Settings& settings);
