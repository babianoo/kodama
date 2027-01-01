#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "core/anki_fields.h"
#include "ui/framed_window.h"
#include "ui/global_hotkey.h"

// Only pointers and references to these are stored here, so the full
// headers are included in settings_window.cpp instead.
class Capturer;
class ClipboardInput;
class ControllerInput;
class DictionaryUpdater;
class FrequencyDownloader;
class HistoryStore;
class ModelDownloader;
class SettingsStore;
class ShortcutInput;
class SmoothScroll;
class WrappedText;
class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Choice;
class Fl_Group;
class Fl_Progress;
class Fl_Widget;
struct WhisperModel;

// The window the gear button opens: a sidebar of categories on the left,
// and on the right the page of the selected one. The General page has the
// DeepL key and whether captures are translated by themselves, how many
// searches the history keeps with a button that clears it, and the mouse
// wheel's scroll speed. The Speech-to-Text page has the whisper models, a
// row each to download, delete and choose one, whether it runs on the GPU,
// and the microphone to record from. The Recording page has the rolling
// buffer of what the computer plays: whether it records, how long, whether
// it's recording now; then what stashing a line does. The Shortcuts page
// has the capture, screen capture and stash shortcuts (on Linux, the
// commands to bind to keys); on Windows, then the same for a game
// controller, with whether one is connected. The Anki page has the deck
// and note type to add cards to, which field gets each part of a card,
// both listed from Anki, the picture's quality, and where the word's audio
// comes from (JapanesePod101, off by default, and a URL of the user's
// own). The Sources page, set apart at the bottom of the sidebar, says
// which dictionary words are looked up in, how old it is, with a button to
// get the latest; then the frequency list shown beside each word, with a
// button to download or delete it; and credits where they're from as
// their licences ask.
//
// Each setting is one short line; what it does in more detail is in its
// tooltip. Changes go into the SettingsStore it was given as they're made,
// which saves them: there's no Apply button.
class SettingsWindow {
public:
    // All of them have to outlive the window
    SettingsWindow(SettingsStore& settings, HistoryStore& history, ModelDownloader& downloader,
                   Capturer& capturer, DictionaryUpdater& dictionary, FrequencyDownloader& frequencies);
    // Stops listening to history, downloader and dictionary
    ~SettingsWindow();

    // One settings window per app: copying makes no sense
    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    // Opens the window, or raises it if it's already open. It opens on the
    // category that was selected last.
    void show();
    // The same, on the Speech-to-Text page, e.g. when there's no model to
    // transcribe with
    void show_speech_to_text();

private:
    // A whisper model's row on the Speech-to-Text page, left to right
    struct ModelRow {
        // Radio button: chooses the model to transcribe with. Only active
        // when it's installed.
        Fl_Button* choose = nullptr;
        // The download size, or in its place while downloading, progress
        Fl_Box* size = nullptr;
        Fl_Progress* progress = nullptr;
        // Download, Cancel, Retry or Delete
        Fl_Button* action = nullptr;
        // "Recommended", under the name. Only the models that are on some
        // computer have one, and it's hidden unless they are on this one.
        Fl_Box* note = nullptr;
        // As of the last refresh, to tell when a download has just finished
        bool downloading = false;
    };

    SettingsStore& settings;
    HistoryStore& history;
    ModelDownloader& downloader;
    Capturer& capturer;
    DictionaryUpdater& dictionary;
    FrequencyDownloader& frequencies;
    // From history.add_listener, downloader.add_listener,
    // settings.add_listener and dictionary.add_listener
    int dictionary_listener = -1;
    int history_listener = -1;
    int downloader_listener = -1;
    int settings_listener = -1;

    // Owned by SettingsWindow as a member, so no new/delete anywhere.
    // Closing the window only hides it, so its settings stay as they were.
    FramedWindow win{600, 638, "Settings"};

    // Created with new in the constructor and added to win, which deletes
    // them when it dies. Both are in sidebar order: categories[i] shows
    // pages[i].
    std::vector<Fl_Button*> categories;
    // All in the same spot, right of the sidebar; only one is shown
    std::vector<Fl_Group*> pages;
    // On the General page: the language being learnt, by LANGUAGES
    Fl_Choice* language_choice = nullptr;
    // What the pages show the settings of, from the settings
    Language shown_language = Language::Japanese;
    // On the General page, like the history and the DeepL key. Applied
    // like capacity_input.
    ClipboardInput* scroll_speed_input = nullptr;
    // On the General page. How many searches there are is shown next to
    // the button that clears them.
    ClipboardInput* capacity_input = nullptr;
    Fl_Button* clear_history_btn = nullptr;
    Fl_Box* history_count = nullptr;
    // On the General page. Starts hidden; key_visibility_btn toggles that.
    ClipboardInput* key_input = nullptr;
    Fl_Button* key_visibility_btn = nullptr;
    // Also there: who translates transcripts and screen text, by
    // TRANSLATORS, and the address MyMemory gets for its larger daily
    // amount
    Fl_Choice* translator_choice = nullptr;
    ClipboardInput* email_input = nullptr;
    // Also there: whether they're translated without pressing Translate.
    // It's of the service chosen, as each has its own.
    Fl_Check_Button* auto_translate_check = nullptr;
    // On the General page too
    Fl_Check_Button* dark_mode_check = nullptr;
    // Also there: whether stashed lines start with Keep it stashed ticked
    Fl_Check_Button* keep_stashed_check = nullptr;
    // On the Speech-to-Text page, indexed like WHISPER_MODELS
    std::vector<ModelRow> model_rows;
    // Also there: "Default", then the microphones. mic_names[i] is what
    // item i saves, "" for Default.
    Fl_Choice* mic_choice = nullptr;
    std::vector<std::string> mic_names;
    // Also there: whether whisper runs on the GPU
    Fl_Check_Button* gpu_check = nullptr;
    // On the Recording page. The numbers are applied like capacity_input's.
    Fl_Check_Button* buffer_enabled = nullptr;
    ClipboardInput* buffer_seconds_input = nullptr;
    ClipboardInput* selection_seconds_input = nullptr;
    // Recording, off, or why it can't record
    Fl_Box* buffer_status = nullptr;
    // Also there: whether a screenshot is kept every few seconds, and how
    // many seconds apart, applied like capacity_input
    Fl_Check_Button* screenshots_check = nullptr;
    ClipboardInput* screenshot_seconds_input = nullptr;
    // Each shortcut, by HotkeyAction, on the Shortcuts page. The boxes are
    // on Windows only.
    std::array<ShortcutInput*, HOTKEY_ACTION_COUNT> shortcut_inputs{};
    // Under them, how to set them, or in red why one can't be received,
    // if one can't. hotkey_help is the first.
    Fl_Box* hotkey_note = nullptr;
    const char* hotkey_help = "";
    // Under them, the controller's, by HotkeyAction. Windows only.
    std::array<ControllerInput*, HOTKEY_ACTION_COUNT> controller_inputs{};
    // Whether a controller is connected, or why they can't be read
    Fl_Box* controller_status = nullptr;
    // On the Recording page too
    Fl_Check_Button* stash_chime_check = nullptr;
    Fl_Check_Button* stash_transcribe_check = nullptr;
    // On the Anki page. The names are what each item of the dropdowns
    // saves; a field's dropdown starts with "(none)", which saves "".
    Fl_Box* deck_label = nullptr;
    Fl_Choice* deck_choice = nullptr;
    Fl_Choice* note_type_choice = nullptr;
    std::array<Fl_Choice*, CARD_PART_COUNT> field_choices{};
    std::vector<std::string> deck_names, note_type_names, field_names;
    // Applied like capacity_input
    ClipboardInput* quality_input = nullptr;
    // Whether cards' audio is brought to one loudness
    Fl_Check_Button* even_loudness_check = nullptr;
    // Where the word's audio comes from. The URL is saved as it's typed.
    Fl_Check_Button* jpod101_check = nullptr;
    ClipboardInput* word_audio_url_input = nullptr;
    // Whether Anki could be reached, or why not
    Fl_Box* anki_status = nullptr;
    // The lists have been asked from Anki since the window was opened
    bool anki_listed = false;
    // On the Sources page, under the version: whether the app asks GitHub
    // at start whether a newer one is out
    Fl_Check_Button* update_check = nullptr;
    // Also there: the dictionary's name, then its age or how an
    // update is going, with the progress in the age's place
    Fl_Box* dictionary_label = nullptr;
    Fl_Box* dictionary_name = nullptr;
    Fl_Box* dictionary_status = nullptr;
    Fl_Progress* dictionary_progress = nullptr;
    // Check for updates, or Cancel
    Fl_Button* dictionary_btn = nullptr;
    // Under them, the same for the frequency list, whose button downloads
    // it, cancels that, or deletes it
    Fl_Box* frequency_label = nullptr;
    Fl_Box* frequency_name = nullptr;
    Fl_Box* frequency_status = nullptr;
    Fl_Progress* frequency_progress = nullptr;
    Fl_Button* frequency_btn = nullptr;
    // Where the dictionary is from and under which licences. The text is
    // the scroll's only child.
    SmoothScroll* credits_scroll = nullptr;
    WrappedText* credits = nullptr;
    // What credits was last filled in for, to only do it again when the
    // dictionary changes
    std::string credits_for;

    // Static because FLTK callbacks are plain functions; the
    // SettingsWindow comes in through data.
    static void on_category(Fl_Widget* w, void* data);
    static void on_language(Fl_Widget* w, void* data);
    static void on_capacity(Fl_Widget* w, void* data);
    static void on_scroll_speed(Fl_Widget* w, void* data);
    // The window's close button and Escape
    static void on_close(Fl_Widget* w, void* data);
    static void on_clear_history(Fl_Widget* w, void* data);
    static void on_key_changed(Fl_Widget* w, void* data);
    static void on_key_visibility(Fl_Widget* w, void* data);
    static void on_translator(Fl_Widget* w, void* data);
    static void on_email_changed(Fl_Widget* w, void* data);
    static void on_auto_translate(Fl_Widget* w, void* data);
    static void on_dark_mode(Fl_Widget* w, void* data);
    static void on_keep_stashed(Fl_Widget* w, void* data);
    static void on_update_check(Fl_Widget* w, void* data);
    static void on_model_chosen(Fl_Widget* w, void* data);
    static void on_model_action(Fl_Widget* w, void* data);
    static void on_mic_chosen(Fl_Widget* w, void* data);
    static void on_gpu_toggled(Fl_Widget* w, void* data);
    static void on_buffer_enabled(Fl_Widget* w, void* data);
    static void on_buffer_seconds(Fl_Widget* w, void* data);
    static void on_screenshots(Fl_Widget* w, void* data);
    static void on_screenshot_seconds(Fl_Widget* w, void* data);
    // Any of shortcut_inputs
    static void on_shortcut(Fl_Widget* w, void* data);
    // Any of controller_inputs
    static void on_controller(Fl_Widget* w, void* data);
    static void on_stash_chime(Fl_Widget* w, void* data);
    static void on_stash_transcribe(Fl_Widget* w, void* data);
    static void on_deck_chosen(Fl_Widget* w, void* data);
    static void on_note_type_chosen(Fl_Widget* w, void* data);
    static void on_field_chosen(Fl_Widget* w, void* data);
    static void on_anki_reload(Fl_Widget* w, void* data);
    static void on_quality(Fl_Widget* w, void* data);
    static void on_even_loudness(Fl_Widget* w, void* data);
    static void on_jpod101(Fl_Widget* w, void* data);
    static void on_word_audio_url(Fl_Widget* w, void* data);
    static void on_dictionary_action(Fl_Widget* w, void* data);
    static void on_frequency_action(Fl_Widget* w, void* data);

    // Add a page's settings to the current group, a page starting at x
    // that's w wide
    void add_general_settings(int x, int w);
    void add_speech_settings(int x, int w);
    void add_recording_settings(int x, int w);
    // A shortcut's box (Windows) or command (Linux) per HotkeyAction, then
    // hotkey_note. On Windows, then a box per HotkeyAction for the
    // controller's.
    void add_shortcut_settings(int x, int w);
    // Stops every shortcut box waiting for keys or buttons
    void stop_shortcuts_waiting();
    // Shows the controller's shortcuts as the settings have them, and
    // whether one is connected, which changes outside the window too
    void refresh_controller();
    void add_anki_settings(int x, int w);
    void add_sources(int x, int w);
    void select(size_t i);
    // Shows the language the settings have, and what's particular to it: its
    // deck, note type and fields, and its dictionary
    void refresh_language();
    // Shows whether the translator chosen translates by itself
    void refresh_auto_translate();
    // Shows how many searches there are, which changes with every search
    void refresh_history();
    // Saves the number typed in capacity_input, and deletes the oldest
    // searches over it. Does nothing if it hasn't changed.
    void apply_capacity();
    // Saves the scroll speed typed. Does nothing if it hasn't changed.
    void apply_scroll_speed();
    // Hides or shows the key, and switches the button's icon to match
    void set_key_hidden(bool hidden);
    // Where in model_rows the row with widget w is
    size_t model_row_of(const Fl_Widget* w) const;
    // Makes model's row show its download and whether it's installed and
    // chosen, which can change outside the window too
    void refresh_model(const WhisperModel& model);
    void refresh_models();
    // Marks the model to take on this computer, which depends on whether
    // whisper runs on the GPU
    void refresh_recommended();
    void delete_model(const WhisperModel& model);
    // Lists the microphones plugged in now, with the saved one selected
    void refresh_microphones();
    // Saves the numbers typed on the Recording page. Does nothing if they
    // haven't changed.
    void apply_buffer_seconds();
    // Shows whether the buffer is recording, which also changes when the
    // audio system comes or goes
    void refresh_buffer();
    // Lists the decks, note types and fields from Anki, with the saved
    // ones selected. If Anki can't be reached, only the saved ones are
    // listed, and anki_status says why.
    void refresh_anki();
    // Lists the saved note type's fields, as of the last refresh_anki()
    void refresh_fields();
    // Saves the picture quality typed. Does nothing if it hasn't changed.
    void apply_quality();
    // Shows which dictionary is installed, its age and how an update is
    // going, and the credits for it
    void refresh_sources();
};
