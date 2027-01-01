#include "ui/settings_window.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <format>
#include <initializer_list>
#include <iterator>
#include <string>

// FLTK
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Progress.H>

#include "core/anki_connect.h"
#include "core/controller_combo.h"
#include "core/dictionary_files.h"
#include "core/kodama_note_type.h"
#include "core/pitch_accent.h"
#include "core/recorder.h"
#include "core/settings.h"
#include "core/transcriber.h"
#include "core/whisper_models.h"
// Made at build time from git describe (cmake/version.cmake)
#include "kodama_version.h"
#include "ui/capturer.h"
#include "ui/category_button.h"
#include "ui/clipboard_input.h"
#include "ui/controller_input.h"
#include "ui/controller_listener.h"
#include "ui/dictionary_updater.h"
#include "ui/frequency_downloader.h"
#include "ui/global_hotkey.h"
#include "ui/history_store.h"
#include "ui/icons.h"
#include "ui/label_text.h"
#include "ui/model_downloader.h"
#include "ui/radio_button.h"
#include "ui/settings_store.h"
#include "ui/shortcut_input.h"
#include "ui/smooth_scroll.h"
#include "ui/theme.h"
#include "ui/window_place.h"
#include "ui/wrapped_text.h"

// In sidebar order. General has the DeepL key, the history and scrolling;
// Recording the rolling buffer and stashing; Shortcuts both hotkeys,
// from the keyboard and a controller.
// Sources isn't settings but what the app is built on, so it sits apart,
// at the bottom of the sidebar under a line.
static constexpr const char* CATEGORY_NAMES[] = {"General", "Speech-to-Text", "Recording", "Shortcuts", "Anki",
                                                 "Sources"};
// Indexes into CATEGORY_NAMES
enum Category : size_t { GENERAL, SPEECH_TO_TEXT, RECORDING, SHORTCUTS, ANKI, SOURCES };

static constexpr int SIDEBAR_W = 160;
// Between the line over Sources and Sources
static constexpr int SOURCES_GAP = 8;
// The Sources page's button, wide enough for "Check for updates"
static constexpr int DICTIONARY_BTN_W = 150;
static constexpr int CATEGORY_H = 36;
// Space around the sidebar's list and a page's contents
static constexpr int MARGIN = 20;
// Above the first category, and a page's first row, which lines up with
// it: a sliver, so they start just under the title bar
static constexpr int TOP = 4;

static const Fl_Color ERROR_COLOR = ERROR_RED;

// A row on the Speech-to-Text page, and its button
static constexpr int MODEL_ROW_H = 34;
static constexpr int MODEL_BTN_W = 80, MODEL_BTN_H = 26;
// "Recommended" under a model's name, in line with it: right of the radio
// button's circle, less the 3 px FLTK leaves before a label. It starts in
// the row, just under the name.
static constexpr int MODEL_NOTE_X = 17, MODEL_NOTE_Y = 25, MODEL_NOTE_H = 16;
// The size or progress column, left of the button
static constexpr int MODEL_STATUS_W = 110;

// On the General page: the box for how many searches to keep, wide
// enough for 1000, and the button that clears them
static constexpr int CAPACITY_W = 80;
static constexpr int CLEAR_BTN_W = 120;

// On the Shortcuts page: a shortcut's box, wide enough for
// Win+Ctrl+Alt+Shift+PageDown
static constexpr int SHORTCUT_W = 220;

// Most settings are a row: a label on the left, LABEL_W wide, and its box
// right of it. Rows are ROW_H apart, groups of them GROUP_GAP more.
static constexpr int LABEL_W = 120;
static constexpr int ROW_H = PILL_H + 6;
static constexpr int GROUP_GAP = 14;

// A row's label. What a setting does in more detail goes in a tooltip, on
// the label and its box, rather than a line of its own under them.
static Fl_Box* row_label(int left, int y, const char* text){
    Fl_Box* label = new Fl_Box(left, y, LABEL_W, PILL_H, text);
    label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    return label;
}

static void set_tip(std::initializer_list<Fl_Widget*> widgets, const std::string& tip){
    for (Fl_Widget* w : widgets) w->copy_tooltip(tip.c_str());
}

// A small grey line, e.g. a status under a setting
static Fl_Box* dim_line(int x, int y, int w, int h, const char* text = nullptr){
    Fl_Box* line = new Fl_Box(x, y, w, h, text);
    line->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    line->labelsize(12);
    line->labelcolor(DIM);
    return line;
}

// A box for a whole number, applied on Enter or leaving it: on every
// keystroke, typing 150 would go through 1, which would e.g. delete all but
// the newest searches
static ClipboardInput* number_input(int x, int y){
    auto* input = new ClipboardInput(x, y, CAPACITY_W, PILL_H);
    input->type(FL_INT_INPUT);
    input->when(FL_WHEN_ENTER_KEY | FL_WHEN_RELEASE);
    return input;
}

// Replaces choice's items with labels, and selects item selected
static void set_items(Fl_Choice& choice, const std::vector<std::string>& labels, int selected){
    choice.clear();
    for (size_t i = 0; i < labels.size(); ++i){
        // add() reads '/', '&', '\' and more in a label as menu syntax,
        // and a device or deck name can have them. So each is added as a
        // unique placeholder (add() replaces an item with the same label),
        // then replace() sets the text as it is. '&' and '@' still mean
        // something when drawn, underlining the next letter and a symbol,
        // so they're doubled.
        const int index = choice.add(std::format("item{}", i).c_str());
        std::string text;
        for (char c : label_text(labels[i])){
            text += c;
            if (c == '&') text += '&';
        }
        choice.replace(index, text.c_str());
    }
    choice.value(selected);
    choice.redraw();
}

// Where model is in WHISPER_MODELS, and so in model_rows
static size_t index_of(const WhisperModel& model){
    return static_cast<size_t>(&model - WHISPER_MODELS.data());
}

SettingsWindow::SettingsWindow(SettingsStore& settings, HistoryStore& history, ModelDownloader& downloader,
                               Capturer& capturer, DictionaryUpdater& dictionary,
                               FrequencyDownloader& frequencies)
    : settings(settings), history(history), downloader(downloader), capturer(capturer), dictionary(dictionary),
      frequencies(frequencies){
    // win is the current group here, like in MainWindow

    // Its own group so the radio buttons only deselect each other
    Fl_Group* sidebar = new Fl_Group(0, 0, SIDEBAR_W, win.h());
    sidebar->box(FL_FLAT_BOX);
    sidebar->color(sidebar_color());
    for (size_t i = 0; i < std::size(CATEGORY_NAMES); ++i){
        int y = TOP + static_cast<int>(i) * CATEGORY_H;
        if (i == SOURCES){
            // At the bottom, as far from the edge as the first is from the
            // top, with a line over it as wide as the names
            y = win.h() - MARGIN - CATEGORY_H;
            new BlendBox(MARGIN, y - SOURCES_GAP, SIDEBAR_W - 2 * MARGIN, 1, FL_FOREGROUND_COLOR, sidebar_color(), 0.2f);
        }
        Fl_Button* category = new CategoryButton(0, y, SIDEBAR_W, CATEGORY_H, CATEGORY_NAMES[i], MARGIN);
        category->callback(on_category, this);
        categories.push_back(category);
    }
    sidebar->end();

    const int page_x = SIDEBAR_W, page_w = win.w() - SIDEBAR_W;
    for (size_t i = 0; i < std::size(CATEGORY_NAMES); ++i){
        Fl_Group* page = new Fl_Group(page_x, 0, page_w, win.h());
        if (i == GENERAL) add_general_settings(page_x, page_w);
        if (i == SPEECH_TO_TEXT) add_speech_settings(page_x, page_w);
        if (i == RECORDING) add_recording_settings(page_x, page_w);
        if (i == SHORTCUTS) add_shortcut_settings(page_x, page_w);
        if (i == ANKI) add_anki_settings(page_x, page_w);
        if (i == SOURCES) add_sources(page_x, page_w);

        page->end();
        page->hide();    // Shown by select()
        pages.push_back(page);
    }

    select(0);

    // No resizable() on purpose: FLTK then keeps the window at a fixed size.
    win.end();
    win.add_title_bar();
    win.callback(on_close, this);
    remember_place(win, settings, &WindowPlaces::settings);

    // While the window is closed too, so a download that finishes then
    // still becomes the chosen model if there's none
    downloader_listener = downloader.add_listener([this](const WhisperModel& model){ refresh_model(model); });
    history_listener = history.add_listener([this]{ refresh_history(); });
    refresh_history();
    // After the Capturer's own listener, which applies the change first
    settings_listener = settings.add_listener([this]{
        refresh_buffer();
        if (this->settings.get().general.language != shown_language) refresh_language();
    });
    refresh_language();
    // While the window is closed too, so it's right when it opens
    if (ControllerListener* controller = capturer.controller())
        controller->on_connected = [this]{ refresh_controller(); };
    refresh_controller();
    dictionary_listener = dictionary.add_listener([this]{ refresh_sources(); });
    frequencies.on_change([this]{ refresh_sources(); });
    frequencies.look();
}

SettingsWindow::~SettingsWindow(){
    // E.g. typed, then the app quit from the main window. The stores
    // outlive the window, and save it after.
    apply_scroll_speed();
    apply_capacity();
    apply_buffer_seconds();
    apply_quality();
    history.remove_listener(history_listener);
    downloader.remove_listener(downloader_listener);
    settings.remove_listener(settings_listener);
    dictionary.remove_listener(dictionary_listener);
    frequencies.on_change(nullptr);
    if (ControllerListener* controller = capturer.controller()) controller->on_connected = nullptr;
}

// Who can translate lines, in translator_choice's order
static constexpr Api TRANSLATORS[] = {Api::MyMemory, Api::DeepL};

// The language being learnt. Who translates captures, whether they're
// translated by themselves, the DeepL key with an eye button on its right,
// and the email address for MyMemory. Then how many searches to keep, with the
// button that clears them and how many there are. Then the mouse wheel's
// scroll speed, whether the theme is dark, and whether stashed lines are
// kept after a card is made from them.
void SettingsWindow::add_general_settings(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    const int box_x = left + LABEL_W;
    // Lines up with the first category in the sidebar
    int y = TOP + (CATEGORY_H - PILL_H) / 2;

    Fl_Box* language_label = row_label(left, y, "Language");
    language_choice = new Fl_Choice(box_x, y, 140, PILL_H);
    for (const LanguageInfo& language : LANGUAGES) language_choice->add(language.name);
    language_choice->clear_visible_focus();
    language_choice->callback(on_language, this);
    set_tip({language_label, language_choice},
            "The language you're learning: what captures are transcribed, looked up and translated from.\nEach has "
            "its own deck, note type and fields in Settings > Anki. Lines already stashed keep theirs.\nThe others "
            "than Japanese are experimental. Their dictionary is downloaded when you first pick them.");
    y += ROW_H + GROUP_GAP;

    Fl_Box* translator_label = row_label(left, y, "Translate with");
    translator_choice = new Fl_Choice(box_x, y, 140, PILL_H);
    for (Api api : TRANSLATORS) translator_choice->add(API_NAMES[static_cast<size_t>(api)]);
    translator_choice->value(static_cast<int>(std::ranges::find(TRANSLATORS, settings.get().api.line_translator)
                                              - std::begin(TRANSLATORS)));
    translator_choice->clear_visible_focus();
    translator_choice->callback(on_translator, this);
    set_tip({translator_label, translator_choice},
            "Who translates the lines you capture or stash, and text read on the screen.\nMyMemory needs no key. "
            "DeepL translates better, but needs one, which is free.\nA line that's been translated keeps its "
            "translation, so it doesn't count twice.");
    y += ROW_H;

    auto_translate_check = new Fl_Check_Button(box_x, y, right - box_x, PILL_H, "Translate automatically");
    auto_translate_check->clear_visible_focus();
    auto_translate_check->callback(on_auto_translate, this);
    refresh_auto_translate();
    y += ROW_H;

    Fl_Box* key_label = row_label(left, y, "DeepL API key");
    // Same height as the search bar; the button is square, like the gear
    const int eye_x = right - PILL_H;
    key_input = new ClipboardInput(box_x, y, eye_x - 6 - box_x, PILL_H);
    key_input->value(settings.get().api.deepl_key.c_str());
    // On every keystroke, so the key is in use as soon as it's typed
    key_input->when(FL_WHEN_CHANGED);
    key_input->callback(on_key_changed, this);
    set_tip({key_label, key_input}, "For translating with DeepL. If empty, the DEEPL_API_KEY environment variable is used.");

    key_visibility_btn = new Fl_Button(eye_x, y, PILL_H, PILL_H);
    key_visibility_btn->box(FL_ROUND_UP_BOX);    // Round, like the gear
    key_visibility_btn->clear_visible_focus();   // No dotted focus ring after a click
    key_visibility_btn->callback(on_key_visibility, this);
    set_key_hidden(true);
    y += ROW_H;

    Fl_Box* email_label = row_label(left, y, "MyMemory email");
    email_input = new ClipboardInput(box_x, y, right - box_x, PILL_H);
    email_input->value(settings.get().api.mymemory_email.c_str());
    email_input->when(FL_WHEN_CHANGED);
    email_input->callback(on_email_changed, this);
    set_tip({email_label, email_input},
            "Optional. MyMemory translates 5,000 characters a day, or 50,000 with an email address it can reach you "
            "at.\nIt's sent to MyMemory with each text it translates, and to nobody else.");
    y += ROW_H + GROUP_GAP;

    Fl_Box* capacity_label = row_label(left, y, "History size");
    capacity_input = number_input(box_x, y);
    capacity_input->value(settings.get().history.capacity);
    // Also when the page or window is left: see apply_capacity()
    capacity_input->callback(on_capacity, this);
    set_tip({capacity_label, capacity_input},
            std::format("How many searches to keep, from {} to {}. Lowering it deletes the oldest ones over it.",
                        HistorySettings::MIN_CAPACITY, HistorySettings::MAX_CAPACITY));

    const int clear_x = box_x + CAPACITY_W + 8;
    clear_history_btn = new Fl_Button(clear_x, y + (PILL_H - MODEL_BTN_H) / 2, CLEAR_BTN_W, MODEL_BTN_H,
                                      "Clear History");
    clear_history_btn->box(FL_ROUND_UP_BOX);
    clear_history_btn->clear_visible_focus();
    clear_history_btn->callback(on_clear_history, this);

    const int count_x = clear_x + CLEAR_BTN_W + 8;
    history_count = dim_line(count_x, y, right - count_x, PILL_H);
    y += ROW_H + GROUP_GAP;

    Fl_Box* speed_label = row_label(left, y, "Scroll speed");
    scroll_speed_input = number_input(box_x, y);
    scroll_speed_input->value(settings.get().general.scroll_speed);
    scroll_speed_input->callback(on_scroll_speed, this);
    set_tip({speed_label, scroll_speed_input},
            std::format("Pixels per mouse wheel notch, from {} to {}.",
                        GeneralSettings::MIN_SCROLL_SPEED, GeneralSettings::MAX_SCROLL_SPEED));
    y += ROW_H + GROUP_GAP;

    Fl_Box* look_label = row_label(left, y, "Appearance");
    dark_mode_check = new Fl_Check_Button(box_x, y, right - box_x, PILL_H, "Dark mode");
    dark_mode_check->value(settings.get().general.dark_mode);
    dark_mode_check->clear_visible_focus();
    dark_mode_check->callback(on_dark_mode, this);
    set_tip({look_label, dark_mode_check}, "Dark windows with light text, e.g. for playing at night.");
    y += ROW_H + GROUP_GAP;

    Fl_Box* stash_label = row_label(left, y, "Stash");
    keep_stashed_check = new Fl_Check_Button(box_x, y, right - box_x, PILL_H, "Keep every stashed line");
    keep_stashed_check->value(settings.get().general.keep_stashed);
    keep_stashed_check->clear_visible_focus();
    keep_stashed_check->callback(on_keep_stashed, this);
    set_tip({stash_label, keep_stashed_check},
            "Ticks Keep it stashed on each stashed line you open, so adding a card from it leaves it in the "
            "stash.\nOff, it starts unticked, and adding a card takes the line out.");
}

void SettingsWindow::on_language(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const auto language = static_cast<Language>(self->language_choice->value());
    if (language != self->settings.get().general.language)
        self->settings.update([language](Settings& s){ s.general.language = language; });
}

void SettingsWindow::refresh_language(){
    shown_language = settings.get().general.language;
    const LanguageInfo& info = language_info(shown_language);
    language_choice->value(static_cast<int>(shown_language));

    // Japanese is the one there always was, so it isn't named
    const bool japanese = shown_language == Language::Japanese;
    deck_label->copy_label(japanese ? "Deck" : std::format("{} deck", info.name).c_str());
    dictionary_label->copy_label(japanese ? "Dictionary" : info.name);
    set_tip({dictionary_label, dictionary_name}, japanese
        ? "Words are looked up in this file on your computer. Without one, on jisho.org."
        : std::format("{} words are looked up in this file on your computer. Without one, they can't be.", info.name));
    const char* const frequency_title = frequency_source(shown_language).title;
    set_tip({frequency_label, frequency_name}, japanese
        ? std::format("How common each word is, shown beside it as Yomitan shows it, e.g. \"{} 312, 19896㋕\" "
                      "for 読む: its rank among the words on jpdb.io, lower being more common, and with ㋕ "
                      "its rank written in kana.", frequency_title)
        : std::format("How common each word is, shown beside it, e.g. \"{} 111\" for hola: its rank among the words "
                      "in film and TV subtitles, lower being more common. A verb's forms count towards it.\nIt also "
                      "puts the words found by an English one in a better order.", frequency_title));
    // Null while the constructor makes it
    // Parts its cards don't have can't be given a field
    for (size_t i = 0; i < CARD_PART_COUNT; ++i){
        if (has_card_part(shown_language, static_cast<CardPart>(i))) field_choices[i]->activate();
        else field_choices[i]->deactivate();
    }
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{jpod101_check, word_audio_url_input}){
        if (has_card_part(shown_language, CardPart::WordAudio)) w->activate();
        else w->deactivate();
    }
    // Its own deck and fields, listed again now or when the page is looked at
    anki_listed = false;
    if (win.shown() && pages[ANKI]->visible()) refresh_anki();
    refresh_sources();
    win.redraw();
}

void SettingsWindow::on_keep_stashed(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->keep_stashed_check->value();
    self->settings.update([on](Settings& s){ s.general.keep_stashed = on; });
}

void SettingsWindow::on_dark_mode(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->dark_mode_check->value();
    // The listener main() adds switches the theme, in every window
    self->settings.update([on](Settings& s){ s.general.dark_mode = on; });
}

void SettingsWindow::on_scroll_speed(Fl_Widget*, void* data){
    static_cast<SettingsWindow*>(data)->apply_scroll_speed();
}

void SettingsWindow::apply_scroll_speed(){
    // Empty, or not a number: put back as it was
    int speed = settings.get().general.scroll_speed;
    try {
        speed = std::stoi(scroll_speed_input->value());
    } catch (const std::exception&){}

    if (speed != settings.get().general.scroll_speed)
        settings.update([speed](Settings& s){ s.general.scroll_speed = speed; });
    // Clamped by update(), and shown that way
    scroll_speed_input->value(settings.get().general.scroll_speed);
}

void SettingsWindow::refresh_history(){
    const size_t count = history.entries().size();
    history_count->copy_label(std::format("{} saved", count).c_str());
    if (count == 0) clear_history_btn->deactivate();
    else clear_history_btn->activate();
}

void SettingsWindow::on_capacity(Fl_Widget*, void* data){
    static_cast<SettingsWindow*>(data)->apply_capacity();
}

void SettingsWindow::apply_capacity(){
    // Empty, or not a number: put back as it was
    int capacity = settings.get().history.capacity;
    try {
        capacity = std::stoi(capacity_input->value());
    } catch (const std::exception&){}

    if (capacity != settings.get().history.capacity){
        settings.update([capacity](Settings& s){ s.history.capacity = capacity; });
        history.set_capacity(static_cast<size_t>(settings.get().history.capacity));
    }
    // Clamped by update(), and shown that way
    capacity_input->value(settings.get().history.capacity);
}

void SettingsWindow::on_close(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    // Typed but not applied yet: closing is done with it too
    self->apply_scroll_speed();
    self->apply_capacity();
    self->apply_buffer_seconds();
    self->apply_quality();
    self->stop_shortcuts_waiting();
    self->win.hide();
}

void SettingsWindow::on_clear_history(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const size_t count = self->history.entries().size();
    const std::string question = std::format("Delete all {} search{} from the history?\n\nThis can't be undone.",
                                             count, count == 1 ? "" : "es");
    // Modal: waits for an answer before returning
    if (fl_choice("%s", "Cancel", "Delete", nullptr, question.c_str()) != 1) return;
    self->history.clear();
}

// Whisper models: a heading, then a row per model: a radio button
// labelled with the model's name, its size, and a button. The one to take
// says so under its name. Under them whether whisper runs on the GPU, and
// the microphone.
void SettingsWindow::add_speech_settings(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    // Lines up with the first category in the sidebar, like the General page
    int y = TOP + (CATEGORY_H - 20) / 2;

    Fl_Box* label = new Fl_Box(left, y, right - left, 20, "Whisper model");
    label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    std::string models_tip = "Larger models are more accurate, but slower and use more memory.";
    // Not worth failing over: the folder is only shown, not needed here
    try {
        models_tip += std::format("\nSaved in {}", models_dir().string());
    } catch (const std::exception&){}
    set_tip({label}, models_tip);
    y += label->h() + 4;

    const int btn_x = right - MODEL_BTN_W;
    const int status_x = btn_x - 8 - MODEL_STATUS_W;
    for (const WhisperModel& model : WHISPER_MODELS){
        ModelRow row;

        // Not in a group of their own: radio buttons only deselect the
        // ones in the same group, which is the page for all of them
        row.choose = new RadioButton(left, y, status_x - 8 - left, MODEL_ROW_H);
        row.choose->copy_label(std::string(model.id).c_str());
        row.choose->clear_visible_focus();
        row.choose->callback(on_model_chosen, this);

        row.size = new Fl_Box(status_x, y, MODEL_STATUS_W, MODEL_ROW_H);
        row.size->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

        row.progress = new Fl_Progress(status_x, y + (MODEL_ROW_H - 18) / 2, MODEL_STATUS_W, 18);
        row.progress->minimum(0);
        row.progress->maximum(1);
        row.progress->selection_color(ACCENT);
        row.progress->labelsize(12);
        row.progress->hide();

        row.action = new Fl_Button(btn_x, y + (MODEL_ROW_H - MODEL_BTN_H) / 2, MODEL_BTN_W, MODEL_BTN_H);
        row.action->box(FL_ROUND_UP_BOX);
        row.action->clear_visible_focus();
        row.action->callback(on_model_action, this);

        // Under the name, as the longest ones leave no room beside them.
        // Not part of the button's label, which is greyed out until the
        // model is downloaded: that's when it matters which to take.
        // Each model that can be the one to take has room for it, so the
        // rows stay where they are when another one is.
        int row_h = MODEL_ROW_H;
        if (&model == &recommended_model(0) || &model == &recommended_model(UINT64_MAX)){
            row.note = dim_line(left + MODEL_NOTE_X, y + MODEL_NOTE_Y, row.choose->w() - MODEL_NOTE_X, MODEL_NOTE_H, "Recommended");
            row.note->labelcolor(ACCENT);
            row_h = MODEL_NOTE_Y + MODEL_NOTE_H;
        }

        model_rows.push_back(row);
        y += row_h;
    }
    y += GROUP_GAP;

    // Whether whisper runs on the GPU, and which one. Without one, e.g. in
    // a build without GPU support, it can't be turned on.
    const std::string gpu = Transcriber::gpu_name();
    gpu_check = new Fl_Check_Button(left, y, right - left, PILL_H);
    // In the label when there's none: an inactive button shows no tooltip
    const std::string gpu_label = gpu.empty() ? std::string("Transcribe on the GPU (none found)")
                                              : std::format("Transcribe on the GPU ({})", gpu);
    gpu_check->copy_label(gpu_label.c_str());
    gpu_check->value(!gpu.empty() && settings.get().speech.use_gpu);
    gpu_check->clear_visible_focus();
    gpu_check->callback(on_gpu_toggled, this);
    set_tip({gpu_check}, "Much faster, but takes video memory while the model is loaded.");
    if (gpu.empty()) gpu_check->deactivate();
    refresh_recommended();
    y += ROW_H;

    // Filled by refresh_microphones(), since what's plugged in changes
    row_label(left, y, "Microphone");
    mic_choice = new Fl_Choice(left + LABEL_W, y, right - left - LABEL_W, PILL_H);
    mic_choice->clear_visible_focus();
    mic_choice->callback(on_mic_chosen, this);
}

void SettingsWindow::show(){
    // A model may have been deleted or added outside the app meanwhile
    refresh_models();
    refresh_microphones();
    refresh_buffer();
    // Decks may have been added in Anki meanwhile
    anki_listed = false;
    if (pages[ANKI]->visible()) refresh_anki();
    win.show();
    // Once the window is there: its text can only be laid out then
    refresh_sources();
}

void SettingsWindow::show_speech_to_text(){
    select(SPEECH_TO_TEXT);
    show();
}

void SettingsWindow::on_category(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const auto it = std::ranges::find(self->categories, w);
    self->select(it - self->categories.begin());
}

void SettingsWindow::select(size_t i){
    // Leaving the General, Recording or Anki page is done with it too. The box keeps focus while hidden, so it wouldn't hear about it
    // otherwise.
    apply_scroll_speed();
    apply_capacity();
    apply_buffer_seconds();
    apply_quality();
    stop_shortcuts_waiting();
    // Already done when the category was clicked, but not when it's
    // selected from code
    categories[i]->setonly();
    for (size_t p = 0; p < pages.size(); ++p){
        if (p == i) pages[p]->show();
        else pages[p]->hide();
    }
    // Asked when the page is first looked at, not every time the window
    // opens: it's only needed here
    if (i == ANKI && !anki_listed) refresh_anki();
    if (i == SOURCES) refresh_sources();
}

void SettingsWindow::on_key_changed(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    // As typed: update() trims it
    self->settings.update([self](Settings& s){ s.api.deepl_key = self->key_input->value(); });
}

void SettingsWindow::on_email_changed(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    // As typed: update() trims it, and it's only sent once it's whole
    self->settings.update([self](Settings& s){ s.api.mymemory_email = self->email_input->value(); });
}

void SettingsWindow::on_translator(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const Api api = TRANSLATORS[self->translator_choice->value()];
    self->settings.update([api](Settings& s){ s.api.line_translator = api; });
    self->refresh_auto_translate();
}

void SettingsWindow::refresh_auto_translate(){
    const ApiSettings& api = settings.get().api;
    const bool deepl = api.line_translator == Api::DeepL;
    auto_translate_check->value(deepl ? api.auto_translate : api.auto_translate_mymemory);
    set_tip({auto_translate_check},
            std::format("Sends each transcript and screen text to {} as soon as it's there, which counts towards {}.\n"
                        "Off, only Translate (Ctrl+T) does.", API_NAMES[static_cast<size_t>(api.line_translator)],
                        deepl ? "the key's quota" : "what it translates a day"));
}

void SettingsWindow::on_auto_translate(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->auto_translate_check->value();
    // From the next transcript or screen read on
    self->settings.update([on](Settings& s){
        (s.api.line_translator == Api::DeepL ? s.api.auto_translate : s.api.auto_translate_mymemory) = on;
    });
}

void SettingsWindow::on_key_visibility(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    self->set_key_hidden(self->key_input->input_type() != FL_SECRET_INPUT);
}

void SettingsWindow::set_key_hidden(bool hidden){
    // Kept for the whole program; the button only borrows them
    Fl_Image* show_icon = icon_image(ICON_SHOW, 18);
    Fl_Image* hide_icon = icon_image(ICON_HIDE, 18);

    key_input->type(hidden ? FL_SECRET_INPUT : FL_NORMAL_INPUT);
    key_input->redraw();
    // The icon shows what clicking does
    key_visibility_btn->image(hidden ? show_icon : hide_icon);
    key_visibility_btn->tooltip(hidden ? "Show key" : "Hide key");
    key_visibility_btn->redraw();
}

void SettingsWindow::on_model_chosen(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const WhisperModel& model = WHISPER_MODELS[self->model_row_of(w)];
    self->settings.update([&model](Settings& s){ s.speech.whisper_model = model.id; });
}

void SettingsWindow::on_model_action(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const WhisperModel& model = WHISPER_MODELS[self->model_row_of(w)];

    if (self->downloader.state(model).status == ModelDownloader::Status::Downloading){
        self->downloader.cancel(model);
        // Until the download has stopped, which refreshes the row
        w->deactivate();
    } else if (is_installed(model)){
        self->delete_model(model);
    } else {
        // Download, or Retry after a failure
        self->downloader.start(model);
    }
}

size_t SettingsWindow::model_row_of(const Fl_Widget* w) const {
    const auto it = std::ranges::find_if(model_rows, [w](const ModelRow& row){
        return row.choose == w || row.action == w;
    });
    return static_cast<size_t>(it - model_rows.begin());
}

void SettingsWindow::refresh_model(const WhisperModel& model){
    ModelRow& row = model_rows[index_of(model)];
    const ModelDownloader::State& state = downloader.state(model);
    const bool downloading = state.status == ModelDownloader::Status::Downloading;
    const bool installed = is_installed(model);

    // A download that just finished becomes the chosen model if there's
    // none, so the first one works without another click
    if (row.downloading && !downloading && installed && settings.get().speech.whisper_model.empty())
        settings.update([&model](Settings& s){ s.speech.whisper_model = model.id; });
    row.downloading = downloading;

    // Only an installed model can be chosen. A chosen one that's gone,
    // e.g. deleted outside the app, stays selected but inactive.
    row.choose->value(settings.get().speech.whisper_model == model.id);
    if (installed) row.choose->activate();
    else row.choose->deactivate();

    row.action->activate();
    if (downloading){
        row.size->hide();
        row.progress->show();
        // The server sends the size with its first bytes
        if (state.total){
            row.progress->value(static_cast<float>(static_cast<double>(state.received) / static_cast<double>(state.total)));
            row.progress->copy_label(std::format("{}%", state.received * 100 / state.total).c_str());
        } else {
            row.progress->value(0);
            row.progress->copy_label("Starting...");
        }
        row.action->copy_label("Cancel");
    } else {
        row.progress->hide();
        row.size->show();
        if (state.status == ModelDownloader::Status::Failed){
            row.size->copy_label("Download failed");
            row.size->labelcolor(ERROR_COLOR);
            row.size->copy_tooltip(state.error.c_str());
            row.action->copy_label("Retry");
        } else {
            row.size->copy_label(std::string(model.size).c_str());
            row.size->labelcolor(DIM);
            row.size->tooltip(nullptr);
            row.action->copy_label(installed ? "Delete" : "Download");
        }
    }

    row.choose->redraw();
    row.size->redraw();
    row.progress->redraw();
    row.action->redraw();
}

void SettingsWindow::refresh_models(){
    for (const WhisperModel& model : WHISPER_MODELS) refresh_model(model);
}

void SettingsWindow::delete_model(const WhisperModel& model){
    // A large one takes minutes to download again
    const std::string question = std::format("Delete the {} model?\n\nUsing it again means downloading {} again.",
                                             model.id, model.size);
    // Modal: waits for an answer before returning. Escape is Cancel.
    if (fl_choice("%s", "Cancel", "Delete", nullptr, question.c_str()) != 1) return;

    try {
        remove_model(model);
    } catch (const std::exception& e){
        fl_alert("Couldn't delete the %s model:\n\n%s", std::string(model.id).c_str(), e.what());
    }

    // Nothing to transcribe with any more
    if (!is_installed(model) && settings.get().speech.whisper_model == model.id)
        settings.update([](Settings& s){ s.speech.whisper_model.clear(); });
    refresh_model(model);
}

void SettingsWindow::on_mic_chosen(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const int i = self->mic_choice->value();
    if (i < 0 || i >= static_cast<int>(self->mic_names.size())) return;
    const std::string name = self->mic_names[static_cast<size_t>(i)];
    self->settings.update([&name](Settings& s){ s.speech.input_device = name; });
}

void SettingsWindow::refresh_microphones(){
    const std::string saved = settings.get().speech.input_device;
    const std::vector<std::string> plugged_in = list_input_devices();

    mic_names = {""};
    mic_names.insert(mic_names.end(), plugged_in.begin(), plugged_in.end());
    // The saved one stays in the list while it's unplugged, so opening the
    // window then doesn't lose the choice. Recording uses the default
    // meanwhile.
    const bool saved_missing = !saved.empty() && std::ranges::find(plugged_in, saved) == plugged_in.end();
    if (saved_missing) mic_names.push_back(saved);

    std::vector<std::string> labels;
    for (size_t i = 0; i < mic_names.size(); ++i){
        std::string label = i == 0 ? "Default" : mic_names[i];
        if (saved_missing && i == mic_names.size() - 1) label += " (not plugged in)";
        labels.push_back(std::move(label));
    }
    const auto selected = std::ranges::find(mic_names, saved);
    set_items(*mic_choice, labels, static_cast<int>(selected - mic_names.begin()));
}

// Whether the rolling buffer records, how long it keeps and how much a
// capture starts with selected, and whether it's recording now. Then
// whether screenshots are kept every few seconds, and what happens when a
// line is stashed.
void SettingsWindow::add_recording_settings(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    const int box_x = left + LABEL_W;
    // Lines up with the first category in the sidebar, like the General page
    int y = TOP + (CATEGORY_H - PILL_H) / 2;

    buffer_enabled = new Fl_Check_Button(left, y, right - left, PILL_H,
                                         "Keep the last seconds of what the computer plays");
    buffer_enabled->value(settings.get().buffer.enabled);
    buffer_enabled->clear_visible_focus();
    buffer_enabled->callback(on_buffer_enabled, this);
    set_tip({buffer_enabled}, "Only kept in memory. Nothing is saved unless you stash it or add it to a card.");
    y += ROW_H;

    // Like the capacity: typing 60 goes through 6, which would forget what
    // was recorded twice
    Fl_Box* seconds_label = row_label(left, y, "Seconds to keep");
    buffer_seconds_input = number_input(box_x, y);
    buffer_seconds_input->value(settings.get().buffer.seconds);
    buffer_seconds_input->callback(on_buffer_seconds, this);
    set_tip({seconds_label, buffer_seconds_input},
            std::format("From {} to {}. Changing it forgets what was kept.",
                        BufferSettings::MIN_SECONDS, BufferSettings::MAX_SECONDS));
    y += ROW_H;

    Fl_Box* selection_label = row_label(left, y, "Selected at first");
    selection_seconds_input = number_input(box_x, y);
    selection_seconds_input->value(settings.get().buffer.selection_seconds);
    selection_seconds_input->callback(on_buffer_seconds, this);
    set_tip({selection_label, selection_seconds_input},
            "Seconds at the end of a capture that start selected, to send to whisper as they are.");
    y += ROW_H;

    buffer_status = new Fl_Box(left, y, right - left, 20);
    buffer_status->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    buffer_status->labelsize(12);
    y += buffer_status->h() + GROUP_GAP;

    const std::string screenshots_tip =
        "So a card's picture can be picked from around the line, not only the moment you pressed the shortcut.\n"
        "Only kept in memory, for as long as the audio, unless you stash the line."
#ifndef _WIN32
        "\nNeeds grim or KDE: the screenshot portal is too slow to ask every few seconds."
#endif
        ;
    screenshots_check = new Fl_Check_Button(left, y, right - left, PILL_H,
                                            "Keep a screenshot every few seconds while recording");
    screenshots_check->value(settings.get().buffer.screenshots);
    screenshots_check->clear_visible_focus();
    screenshots_check->callback(on_screenshots, this);
    set_tip({screenshots_check}, screenshots_tip);
    y += ROW_H;

    Fl_Box* every_label = row_label(left, y, "Seconds apart");
    screenshot_seconds_input = number_input(box_x, y);
    screenshot_seconds_input->value(settings.get().buffer.screenshot_seconds);
    screenshot_seconds_input->callback(on_screenshot_seconds, this);
    if (!settings.get().buffer.screenshots) screenshot_seconds_input->deactivate();
    set_tip({every_label, screenshot_seconds_input},
            std::format("From {} to {}. Fewer seconds give more to pick from, but take more of the computer's time.",
                        BufferSettings::MIN_SCREENSHOT_SECONDS, BufferSettings::MAX_SCREENSHOT_SECONDS));
    y += ROW_H + GROUP_GAP;

    const std::string stash_tip = "A stashed line is saved on this computer, its audio and screenshots, until a "
                                  "card is made from it or it's deleted.\nAbout 3 MB for 30 seconds, and as much "
                                  "again with a screenshot every few seconds.";
    stash_chime_check = new Fl_Check_Button(left, y, right - left, PILL_H, "Chime when a line is stashed");
    stash_chime_check->value(settings.get().buffer.stash_chime);
    stash_chime_check->clear_visible_focus();
    stash_chime_check->callback(on_stash_chime, this);
    set_tip({stash_chime_check}, stash_tip);
    y += ROW_H;

    stash_transcribe_check = new Fl_Check_Button(left, y, right - left, PILL_H,
                                                 "Transcribe stashed lines right away");
    stash_transcribe_check->value(settings.get().buffer.stash_transcribe);
    stash_transcribe_check->clear_visible_focus();
    stash_transcribe_check->callback(on_stash_transcribe, this);
    set_tip({stash_transcribe_check}, "So the stash shows what each line says. Whisper then runs while you "
                                      "watch, which can slow down a game.");
}

// The label, and what the shortcut does, for each HotkeyAction
struct HotkeyText {
    const char* label;
    const char* tip;
};
static constexpr HotkeyText HOTKEY_TEXTS[HOTKEY_ACTION_COUNT] = {
    {"Capture", "Opens what the computer just played and what's on the screen, to look up and add to Anki.\n"
                "It opens on the side you last switched to: Audio to transcribe the line, Screen to read the "
                "text, e.g. in a game or visual novel. F2 switches.\nThe models that read the screen "
                "(PaddleOCR, about 30 MB) are downloaded the first time."},
    {"Stash", "Saves what a capture would open without stopping anything, to look at after the episode.\n"
              "Open them with the stash button in the main window."},
};

// The setting that holds action's shortcut on Windows, in s, which is
// Settings or const Settings
template <typename S>
static auto& shortcut_setting(S& s, HotkeyAction action){
    switch (action){
    case HotkeyAction::Capture: return s.buffer.shortcut;
    case HotkeyAction::Stash: return s.buffer.stash_shortcut;
    }
    return s.buffer.shortcut;
}

// The same for the controller's
template <typename S>
static auto& controller_setting(S& s, HotkeyAction action){
    switch (action){
    case HotkeyAction::Capture: return s.controller.capture;
    case HotkeyAction::Stash: return s.controller.stash;
    }
    return s.controller.capture;
}

// Over each group of shortcuts: the keyboard's, then the controller's
static constexpr int HEADING_H = 20;

static Fl_Box* section_heading(int left, int y, const char* text){
    Fl_Box* heading = new Fl_Box(left, y, LABEL_W, HEADING_H, text);
    heading->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    heading->labelfont(FL_HELVETICA_BOLD);
    return heading;
}

// The keyboard's shortcuts: a row each, then a note on how to set them,
// or why one can't be received. On Windows, then the controller's, spaced
// the same: a heading with whether one is connected, a row each, and how
// to set them.
void SettingsWindow::add_shortcut_settings(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    const int box_x = left + LABEL_W;

    // On Linux, the command to bind to a key, in a box it can be copied
    // from. None on Windows, where the app takes the key itself. The
    // controller's are Windows only for now, so Linux has no headings.
    const bool commands = !hotkey_command(HotkeyAction::Capture).empty();
    // Lines up with the first category in the sidebar, like the General
    // and Speech-to-Text pages
    int y = TOP + (CATEGORY_H - (commands ? PILL_H : HEADING_H)) / 2;
    if (!commands){
        section_heading(left, y, "Keyboard");
        y += HEADING_H + 4;
    }
    for (HotkeyAction action : HOTKEY_ACTIONS){
        const size_t index = static_cast<size_t>(action);
        const HotkeyText& text = HOTKEY_TEXTS[index];
        Fl_Box* label = row_label(left, y, text.label);

        Fl_Widget* box;
        if (commands){
            auto* command_box = new ClipboardInput(box_x, y, right - box_x, PILL_H);
            command_box->value(hotkey_command(action).c_str());
            command_box->readonly(1);
            box = command_box;
        } else {
            ShortcutInput* input = new ShortcutInput(box_x, y, SHORTCUT_W, PILL_H);
            input->shortcut(shortcut_setting(settings.get(), action));
            input->callback(on_shortcut, this);
            // Otherwise pressing the shortcut there would capture
            input->on_waiting = [this](bool waiting){ capturer.pause_hotkey(waiting); };
            shortcut_inputs[index] = input;
            box = input;
        }
        set_tip({label, box}, text.tip);
        y += ROW_H;
    }

    // Wayland lets no app grab a key for itself. Why a shortcut can't be
    // received, if one can't, goes in its place: see refresh_buffer().
    hotkey_help = commands ? "Bind a key to each command in your desktop's settings,\n"
                             "e.g. in hyprland.conf: bind = SUPER, A, exec, <the command>"
                           : "Click a box, then press the keys. They work in any app, even fullscreen.";
    hotkey_note = dim_line(left, y, right - left, commands ? 32 : 18, hotkey_help);
    // Cut off at its height, rather than over the controller's: the
    // tooltip has a long error in full
    hotkey_note->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_INSIDE | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    if (commands) return;
    y += hotkey_note->h() + GROUP_GAP;

    // Filled by refresh_controller(), since it changes as one is
    // connected and disconnected
    const std::string controller_tip =
        "Buttons held together on a controller, e.g. Back+A, work like the keys: in any app, even fullscreen.\n"
        "The game still gets the buttons too, so pick ones it doesn't use.\n"
        "Xbox controllers work, and others that act like one (XInput), e.g. a PlayStation one through DS4Windows.";
    Fl_Box* heading = section_heading(left, y, "Controller");
    controller_status = dim_line(box_x, y, right - box_x, HEADING_H);
    set_tip({heading, controller_status}, controller_tip);
    y += HEADING_H + 4;

    ControllerListener* listener = capturer.controller();
    for (HotkeyAction action : HOTKEY_ACTIONS){
        const size_t index = static_cast<size_t>(action);
        const HotkeyText& text = HOTKEY_TEXTS[index];
        Fl_Box* label = row_label(left, y, text.label);

        auto* input = new ControllerInput(box_x, y, SHORTCUT_W, PILL_H, listener);
        input->callback(on_controller, this);
        // Not two for the same buttons: only one would press
        input->problem = [this, action](ControllerButtons buttons) -> std::string {
            for (HotkeyAction other : HOTKEY_ACTIONS){
                if (other == action) continue;
                const std::string& combo = controller_setting(settings.get(), other);
                if (parse_controller_combo(combo) == buttons)
                    return std::format("{} has them", HOTKEY_TEXTS[static_cast<size_t>(other)].label);
            }
            return "";
        };
        if (!listener) input->deactivate();
        set_tip({label, input}, text.tip);
        controller_inputs[index] = input;
        y += ROW_H;
    }

    dim_line(left, y, right - left, 18, "Click a box, then press the buttons together. Delete clears it.");
}

void SettingsWindow::stop_shortcuts_waiting(){
    for (ShortcutInput* input : shortcut_inputs)
        if (input) input->stop_waiting();
    for (ControllerInput* input : controller_inputs)
        if (input) input->stop_waiting();
}

void SettingsWindow::on_controller(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    for (HotkeyAction action : HOTKEY_ACTIONS){
        ControllerInput* input = self->controller_inputs[static_cast<size_t>(action)];
        if (input != w) continue;
        const std::string combo = format_controller_combo(input->combo());
        // The Capturer hears of it and gives it to the controller listener
        self->settings.update([&combo, action](Settings& s){ controller_setting(s, action) = combo; });
    }
}

void SettingsWindow::refresh_controller(){
    if (!controller_status) return;
    for (HotkeyAction action : HOTKEY_ACTIONS)
        controller_inputs[static_cast<size_t>(action)]->combo(
            parse_controller_combo(controller_setting(settings.get(), action)).value_or(0));

    const ControllerListener* listener = capturer.controller();
    if (!listener){
        controller_status->copy_label(capturer.controller_error().c_str());
        controller_status->labelcolor(ERROR_COLOR);
    } else {
        controller_status->copy_label(listener->connected() ? "Connected" : "None connected");
        controller_status->labelcolor(DIM);
    }
    controller_status->redraw();
}

void SettingsWindow::on_stash_transcribe(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool transcribe = self->stash_transcribe_check->value();
    // From the next stash on; lines already stashed stay as they are
    self->settings.update([transcribe](Settings& s){ s.buffer.stash_transcribe = transcribe; });
}

void SettingsWindow::on_buffer_enabled(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool enabled = self->buffer_enabled->value();
    self->settings.update([enabled](Settings& s){ s.buffer.enabled = enabled; });
}

void SettingsWindow::on_gpu_toggled(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool use_gpu = self->gpu_check->value();
    // The model is loaded again for the next transcription
    self->settings.update([use_gpu](Settings& s){ s.speech.use_gpu = use_gpu; });
    self->refresh_recommended();
}

void SettingsWindow::refresh_recommended(){
    const WhisperModel& recommended = recommended_model(gpu_check->value() ? Transcriber::video_memory() : 0);
    for (const WhisperModel& model : WHISPER_MODELS){
        Fl_Box* note = model_rows[index_of(model)].note;
        if (!note) continue;
        if (&model == &recommended) note->show();
        else note->hide();
    }
}

void SettingsWindow::on_shortcut(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    for (HotkeyAction action : HOTKEY_ACTIONS){
        ShortcutInput* input = self->shortcut_inputs[static_cast<size_t>(action)];
        if (input != w) continue;
        const std::string shortcut = input->shortcut();
        // The Capturer hears of it and registers it; refresh_buffer() then
        // shows whether that worked
        self->settings.update([&shortcut, action](Settings& s){ shortcut_setting(s, action) = shortcut; });
    }
}

void SettingsWindow::on_stash_chime(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool chime = self->stash_chime_check->value();
    self->settings.update([chime](Settings& s){ s.buffer.stash_chime = chime; });
}

void SettingsWindow::on_buffer_seconds(Fl_Widget*, void* data){
    static_cast<SettingsWindow*>(data)->apply_buffer_seconds();
}

void SettingsWindow::on_screenshots(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->screenshots_check->value();
    // Off forgets the ones kept
    self->settings.update([on](Settings& s){ s.buffer.screenshots = on; });
    if (on) self->screenshot_seconds_input->activate();
    else self->screenshot_seconds_input->deactivate();
}

void SettingsWindow::on_screenshot_seconds(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    // Empty, or not a number: put back as it was
    int seconds = self->settings.get().buffer.screenshot_seconds;
    try {
        seconds = std::stoi(self->screenshot_seconds_input->value());
    } catch (const std::exception&){}
    if (seconds != self->settings.get().buffer.screenshot_seconds)
        self->settings.update([seconds](Settings& s){ s.buffer.screenshot_seconds = seconds; });
    // Clamped by update(), and shown that way
    self->screenshot_seconds_input->value(self->settings.get().buffer.screenshot_seconds);
}

void SettingsWindow::apply_buffer_seconds(){
    // Empty, or not a number: put back as it was
    const BufferSettings& saved = settings.get().buffer;
    int seconds = saved.seconds, selection = saved.selection_seconds;
    try {
        seconds = std::stoi(buffer_seconds_input->value());
    } catch (const std::exception&){}
    try {
        selection = std::stoi(selection_seconds_input->value());
    } catch (const std::exception&){}

    if (seconds != saved.seconds || selection != saved.selection_seconds)
        settings.update([seconds, selection](Settings& s){
            s.buffer.seconds = seconds;
            s.buffer.selection_seconds = selection;
        });
    // Clamped by update(), and shown that way
    buffer_seconds_input->value(settings.get().buffer.seconds);
    selection_seconds_input->value(settings.get().buffer.selection_seconds);
}

void SettingsWindow::refresh_buffer(){
    buffer_enabled->value(settings.get().buffer.enabled);
    if (capturer.recording()){
        buffer_status->copy_label(std::format("Recording. The last {} seconds are kept.",
                                              settings.get().buffer.seconds).c_str());
        buffer_status->labelcolor(DIM);
    } else if (!settings.get().buffer.enabled){
        buffer_status->copy_label("Off. Nothing is recorded.");
        buffer_status->labelcolor(DIM);
    } else {
        buffer_status->copy_label(std::format("Not recording: {}", label_text(capturer.error())).c_str());
        buffer_status->labelcolor(ERROR_COLOR);
    }
    buffer_status->redraw();

    // Why shortcuts can't be received, in the note's place: the first
    // one's, with which it is, or once if it's the same for all, e.g.
    // another copy of the app has them. The tooltip has each in full.
    std::string error, all_errors;
    bool same_for_all = true;
    for (HotkeyAction action : HOTKEY_ACTIONS){
        const std::string& why = capturer.hotkey_error(action);
        same_for_all = same_for_all && why == capturer.hotkey_error(HotkeyAction::Capture);
        if (why.empty()) continue;
        const std::string line = std::format("{}: {}", HOTKEY_TEXTS[static_cast<size_t>(action)].label, why);
        if (error.empty()) error = line;
        all_errors += (all_errors.empty() ? "" : "\n") + line;
    }
    if (!error.empty() && same_for_all){
        error = capturer.hotkey_error(HotkeyAction::Capture);
        all_errors = error;
    }
    hotkey_note->copy_label(error.empty() ? hotkey_help : error.c_str());
    hotkey_note->labelcolor(error.empty() ? DIM : ERROR_COLOR);
    hotkey_note->copy_tooltip(error.empty() ? nullptr : all_errors.c_str());
    hotkey_note->redraw();
    refresh_controller();
    if (screenshots_check) screenshots_check->value(settings.get().buffer.screenshots);
    if (stash_chime_check) stash_chime_check->value(settings.get().buffer.stash_chime);
    if (stash_transcribe_check) stash_transcribe_check->value(settings.get().buffer.stash_transcribe);
}

// A row's label, and a dropdown filling the rest of the row
static Fl_Choice* labelled_choice(int left, int y, int w, const char* label_text, Fl_Box** label = nullptr){
    Fl_Box* const box = row_label(left, y, label_text);
    if (label) *label = box;
    auto* choice = new Fl_Choice(left + LABEL_W, y, w - LABEL_W, PILL_H);
    choice->clear_visible_focus();
    return choice;
}

// The deck and note type, then a dropdown per part of a card for the field
// it goes in, then a button that asks Anki again and whether it answered
void SettingsWindow::add_anki_settings(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    // Lines up with the first category in the sidebar, like the General page
    int y = TOP + (CATEGORY_H - PILL_H) / 2;

    deck_choice = labelled_choice(left, y, right - left, "Deck", &deck_label);
    deck_choice->callback(on_deck_chosen, this);
    y += ROW_H;
    note_type_choice = labelled_choice(left, y, right - left, "Note type");
    note_type_choice->callback(on_note_type_chosen, this);
    set_tip({note_type_choice}, "Each part of a card goes in the note type's field chosen below.");
    y += ROW_H + GROUP_GAP;

    for (size_t i = 0; i < CARD_PART_COUNT; ++i){
        field_choices[i] = labelled_choice(left, y, right - left, CARD_PART_NAMES[i]);
        field_choices[i]->callback(on_field_chosen, this);
        y += ROW_H;
    }

    // Under the Picture field, which it's about
    Fl_Box* quality_label = row_label(left, y, "Picture quality");
    quality_input = number_input(left + LABEL_W, y);
    quality_input->value(settings.get().anki.picture_quality);
    quality_input->callback(on_quality, this);
    set_tip({quality_label, quality_input},
            std::format("The picture's JPEG quality, from {} to {}. Higher is sharper, but takes more space in Anki.",
                        AnkiSettings::MIN_QUALITY, AnkiSettings::MAX_QUALITY));
    y += ROW_H;

    even_loudness_check = new Fl_Check_Button(left, y, right - left, PILL_H, "Even out the audio's loudness");
    even_loudness_check->value(settings.get().anki.even_loudness);
    even_loudness_check->clear_visible_focus();
    even_loudness_check->callback(on_even_loudness, this);
    set_tip({even_loudness_check}, "Brings each card's audio to the same loudness, however loud the video was "
                                   "playing. Play in the card window lets you hear it as the card gets it.");
    y += ROW_H;

    // Where the word's audio comes from: nowhere until one is set
    jpod101_check = new Fl_Check_Button(left, y, right - left, PILL_H, "Word audio from JapanesePod101");
    jpod101_check->value(settings.get().anki.word_audio_jpod101);
    jpod101_check->clear_visible_focus();
    jpod101_check->callback(on_jpod101, this);
    set_tip({jpod101_check}, "Fetches the word said on its own from JapanesePod101.com when a card is made, as "
                             "Yomitan does. The recordings are theirs: Kodama comes with none, and this stops "
                             "working if they stop it. Many words written in kana only aren't there.");
    y += ROW_H;
    Fl_Box* url_label = row_label(left, y, "Word audio URL");
    word_audio_url_input = new ClipboardInput(left + LABEL_W, y, right - left - LABEL_W, PILL_H);
    word_audio_url_input->value(settings.get().anki.word_audio_url.c_str());
    word_audio_url_input->when(FL_WHEN_CHANGED);
    word_audio_url_input->callback(on_word_audio_url, this);
    set_tip({url_label, word_audio_url_input},
            "A source of word audio of your own, asked before JapanesePod101: a URL with {term} and {reading} in "
            "it, as in Yomitan, e.g. a local audio server's:\nhttp://localhost:5050/?term={term}&reading={reading}\n"
            "It can answer with the audio itself, or with a list of recordings as Yomitan's \"Custom URL (JSON)\" "
            "takes. Empty for none.");
    y += ROW_H;

    auto* reload = new Fl_Button(left, y, CLEAR_BTN_W, MODEL_BTN_H, "Ask Anki again");
    reload->box(FL_ROUND_UP_BOX);
    reload->clear_visible_focus();
    reload->callback(on_anki_reload, this);

    // Under the button, since an error can take two lines
    y += MODEL_BTN_H + 4;
    anki_status = new Fl_Box(left, y, right - left, win.h() - y - 4);
    anki_status->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    anki_status->labelsize(12);
}

// Lists names in choice with saved selected. saved stays in the list even
// if names doesn't have it, e.g. Anki isn't open, so the choice isn't lost.
// With none_label, the first item is that and saves "". Returns what each
// item saves.
static std::vector<std::string> list_names(Fl_Choice& choice, std::vector<std::string> names,
                                           const std::string& saved, const char* none_label){
    if (!saved.empty() && std::ranges::find(names, saved) == names.end()) names.push_back(saved);
    if (none_label) names.insert(names.begin(), "");

    std::vector<std::string> labels = names;
    if (none_label) labels.front() = none_label;
    const auto selected = std::ranges::find(names, saved);
    set_items(choice, labels, selected == names.end() ? -1 : static_cast<int>(selected - names.begin()));
    return names;
}

// The fields of note_type, as Anki has them. language's Kodama note type has
// its own until Anki has it, which is from its first card on.
static std::vector<std::string> note_type_fields(const std::string& note_type, Language language){
    try {
        return anki_model_field_names(note_type);
    } catch (const std::exception&){
        if (note_type == language_info(language).note_type) return kodama_fields(language);
        throw;
    }
}

void SettingsWindow::refresh_anki(){
    const CardTarget& saved = card_target(settings.get(), shown_language);
    const char* const own_note_type = language_info(shown_language).note_type;
    std::vector<std::string> decks, note_types;
    // Blocks until Anki answers, which is quick: it's on this machine, and
    // when it isn't open the connection is refused at once
    try {
        decks = anki_deck_names();
        note_types = anki_model_names();
        anki_status->copy_label("Connected to Anki.");
        anki_status->labelcolor(DIM);
        anki_status->tooltip(nullptr);
    } catch (const std::exception& e){
        // Its first line, which says what happened; the details, under it,
        // in the tooltip
        const std::string error = e.what();
        anki_status->copy_label(label_text(error.substr(0, error.find('\n'))).c_str());
        anki_status->copy_tooltip(error.c_str());
        anki_status->labelcolor(ERROR_COLOR);
    }
    anki_status->redraw();
    anki_listed = true;

    // Always there to choose, even before Anki has it
    const bool anki_has_saved = std::ranges::find(note_types, saved.note_type) != note_types.end();
    if (std::ranges::find(note_types, own_note_type) == note_types.end())
        note_types.insert(note_types.begin(), own_note_type);

    deck_names = list_names(*deck_choice, decks, saved.deck, nullptr);
    note_type_names = list_names(*note_type_choice, note_types, saved.note_type, nullptr);
    field_names.clear();
    if (anki_has_saved || saved.note_type == own_note_type){
        try {
            field_names = note_type_fields(saved.note_type, shown_language);
        } catch (const std::exception&){
            // Only the saved ones are listed then
        }
    }
    refresh_fields();
}

void SettingsWindow::refresh_fields(){
    const CardTarget& saved = card_target(settings.get(), shown_language);
    for (size_t i = 0; i < CARD_PART_COUNT; ++i){
        const std::string& field = field_for(saved, static_cast<CardPart>(i));
        list_names(*field_choices[i], field_names, field, "(none)");
    }
}

void SettingsWindow::on_deck_chosen(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const int i = self->deck_choice->value();
    if (i < 0 || i >= static_cast<int>(self->deck_names.size())) return;
    const std::string deck = self->deck_names[static_cast<size_t>(i)];
    self->settings.update([&deck, self](Settings& s){ card_target(s, self->shown_language).deck = deck; });
}

void SettingsWindow::on_note_type_chosen(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const int i = self->note_type_choice->value();
    if (i < 0 || i >= static_cast<int>(self->note_type_names.size())) return;
    const std::string note_type = self->note_type_names[static_cast<size_t>(i)];
    if (note_type == card_target(self->settings.get(), self->shown_language).note_type) return;

    try {
        self->field_names = note_type_fields(note_type, self->shown_language);
    } catch (const std::exception& e){
        self->field_names.clear();
        fl_alert("Couldn't list the note type's fields:\n\n%s", label_text(e.what()).c_str());
    }
    // The old note type's fields mean nothing in this one, so each part
    // goes where its name fits best, to be checked and changed
    const auto guesses = guess_fields(self->field_names);
    self->settings.update([&](Settings& s){
        CardTarget& target = card_target(s, self->shown_language);
        target.note_type = note_type;
        for (size_t p = 0; p < CARD_PART_COUNT; ++p){
            const auto part = static_cast<CardPart>(p);
            field_for(target, part) = has_card_part(self->shown_language, part) ? guesses[p] : "";
        }
    });
    self->refresh_fields();
}

void SettingsWindow::on_field_chosen(Fl_Widget* w, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const auto part = static_cast<size_t>(std::ranges::find(self->field_choices, w) - self->field_choices.begin());
    auto* choice = static_cast<Fl_Choice*>(w);
    const int i = choice->value();
    // The items are as list_names made them: "(none)", then field_names,
    // then maybe a saved field the note type doesn't have
    std::vector<std::string> names = self->field_names;
    names.insert(names.begin(), "");
    const std::string& saved = field_for(card_target(self->settings.get(), self->shown_language), static_cast<CardPart>(part));
    if (!saved.empty() && std::ranges::find(names, saved) == names.end()) names.push_back(saved);
    if (i < 0 || i >= static_cast<int>(names.size())) return;

    const std::string field = names[static_cast<size_t>(i)];
    self->settings.update([&](Settings& s){ field_for(card_target(s, self->shown_language), static_cast<CardPart>(part)) = field; });
}

void SettingsWindow::on_anki_reload(Fl_Widget*, void* data){
    static_cast<SettingsWindow*>(data)->refresh_anki();
}

void SettingsWindow::on_quality(Fl_Widget*, void* data){
    static_cast<SettingsWindow*>(data)->apply_quality();
}

void SettingsWindow::on_even_loudness(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool even = self->even_loudness_check->value();
    self->settings.update([even](Settings& s){ s.anki.even_loudness = even; });
}

void SettingsWindow::on_jpod101(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->jpod101_check->value();
    self->settings.update([on](Settings& s){ s.anki.word_audio_jpod101 = on; });
}

void SettingsWindow::on_word_audio_url(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    // As typed: update() trims it
    self->settings.update([self](Settings& s){ s.anki.word_audio_url = self->word_audio_url_input->value(); });
}

void SettingsWindow::apply_quality(){
    // Empty, or not a number: put back as it was
    int quality = settings.get().anki.picture_quality;
    try {
        quality = std::stoi(quality_input->value());
    } catch (const std::exception&){}

    if (quality != settings.get().anki.picture_quality)
        settings.update([quality](Settings& s){ s.anki.picture_quality = quality; });
    // Clamped by update(), and shown that way
    quality_input->value(settings.get().anki.picture_quality);
}

// ---- Sources ----

// Looks of the credits
static const TextStyle CREDIT{FL_HELVETICA, 13};
static const TextStyle CREDIT_HEADING{FL_HELVETICA_BOLD, 13};
static const TextStyle CREDIT_SMALL{FL_HELVETICA, 12, DIM};

// Kodama's version and whether to hear of a newer one, then the
// dictionary's name, then a line with its age
// (or an update's progress) and the button that looks for a newer one. The
// frequency list's the same. Under them, filling
// the rest of the page, where it's from and under which licences, in a
// scroll since it's longer than the page.
void SettingsWindow::add_sources(int x, int w){
    const int left = x + MARGIN, right = x + w - MARGIN;
    // Lines up with the first category in the sidebar, like the General page
    int y = TOP + (CATEGORY_H - 20) / 2;

    // Which Kodama this is, laid out like the dictionary under it
    Fl_Box* version_label = new Fl_Box(left, y, LABEL_W, 20, "Kodama");
    version_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    Fl_Box* version = new Fl_Box(left + LABEL_W, y, right - left - LABEL_W, 20, KODAMA_VERSION);
    version->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    set_tip({version_label, version},
            "This version of Kodama. After a release's number, e.g. 0.4.2-5-g75bc9bd, it was built 5 changes "
            "later, at change 75bc9bd. \"dirty\" at the end: built with changes not yet saved as one.");
    y += 20 + 6;

    // Under it, whether to hear of the next one
    update_check = new Fl_Check_Button(left + LABEL_W, y, right - left - LABEL_W, 20,
                                       "Tell me when a new version is out");
    update_check->value(settings.get().updates.check);
    update_check->clear_visible_focus();
    update_check->callback(on_update_check, this);
    set_tip({update_check}, "At each start, asks GitHub whether a newer Kodama has been released, and says so in the "
                            "main window. Nothing is sent but the request: no ID, nothing about you or your use.\n"
                            "It's the one thing Kodama asks the internet at every start, whatever you do.");
    y += 20 + GROUP_GAP;

    // Named and explained by refresh_language()
    dictionary_label = new Fl_Box(left, y, LABEL_W, 20);
    dictionary_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    dictionary_name = new Fl_Box(left + LABEL_W, y, right - left - LABEL_W, 20);
    dictionary_name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    y += 20 + 6;

    // From the left edge, under the label: "Looking for a newer one..."
    // doesn't fit beside it
    const int btn_x = right - DICTIONARY_BTN_W;
    dictionary_status = dim_line(left, y, btn_x - 8 - left, MODEL_BTN_H);
    dictionary_progress = new Fl_Progress(left, y + (MODEL_BTN_H - 18) / 2, btn_x - 8 - left, 18);
    dictionary_progress->minimum(0);
    dictionary_progress->maximum(1);
    dictionary_progress->selection_color(ACCENT);
    dictionary_progress->labelsize(12);
    dictionary_progress->hide();
    dictionary_btn = new Fl_Button(btn_x, y, DICTIONARY_BTN_W, MODEL_BTN_H);
    dictionary_btn->box(FL_ROUND_UP_BOX);
    dictionary_btn->clear_visible_focus();
    dictionary_btn->callback(on_dictionary_action, this);
    set_tip({dictionary_btn}, std::format("A new one comes out about monthly. The app also looks by itself when "
                                          "this one is over {} days old.", DICTIONARY_MAX_AGE_DAYS));
    y += MODEL_BTN_H + GROUP_GAP;

    // The frequency list, laid out the same. refresh_language() explains it.
    frequency_label = new Fl_Box(left, y, LABEL_W, 20, "Frequency");
    frequency_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    frequency_name = new Fl_Box(left + LABEL_W, y, right - left - LABEL_W, 20);
    frequency_name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    y += 20 + 6;
    frequency_status = dim_line(left, y, btn_x - 8 - left, MODEL_BTN_H);
    frequency_progress = new Fl_Progress(left, y + (MODEL_BTN_H - 18) / 2, btn_x - 8 - left, 18);
    frequency_progress->minimum(0);
    frequency_progress->maximum(1);
    frequency_progress->selection_color(ACCENT);
    frequency_progress->labelsize(12);
    frequency_progress->hide();
    frequency_btn = new Fl_Button(btn_x, y, DICTIONARY_BTN_W, MODEL_BTN_H);
    frequency_btn->box(FL_ROUND_UP_BOX);
    frequency_btn->clear_visible_focus();
    frequency_btn->callback(on_frequency_action, this);
    y += MODEL_BTN_H + GROUP_GAP;

    credits_scroll = new SmoothScroll(left, y, right - left, win.h() - MARGIN - y);
    credits_scroll->box(FL_FLAT_BOX);
    credits_scroll->color(FL_BACKGROUND_COLOR);
    credits = new WrappedText(left, y, credits_scroll->content_w());
    credits->color(FL_BACKGROUND_COLOR);
    credits_scroll->end();
}

void SettingsWindow::on_update_check(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    const bool on = self->update_check->value();
    // The main window's listener takes a notice already shown away
    self->settings.update([on](Settings& s){ s.updates.check = on; });
}

void SettingsWindow::on_dictionary_action(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    if (self->dictionary.busy()) self->dictionary.cancel();
    else self->dictionary.update();
}

void SettingsWindow::on_frequency_action(Fl_Widget*, void* data){
    SettingsWindow* self = static_cast<SettingsWindow*>(data);
    FrequencyDownloader& frequencies = self->frequencies;
    if (frequencies.busy()){
        frequencies.cancel();
    } else if (frequencies.installed()){
        // Modal: 0 is the first button, and Escape
        if (fl_choice("%s", "Keep it", "Delete", nullptr,
                      "Delete the frequency list? Words are then shown without how common they are.") == 1)
            frequencies.remove();
    } else {
        frequencies.download();
    }
}

// The credits, a piece at a time
struct Credits {
    std::vector<TextSpan> spans;

    void heading(const char* text){ spans.push_back({std::string(text) + '\n', CREDIT_HEADING}); }
    void line(const std::string& text){ spans.push_back({text + '\n', CREDIT}); }
    void link(const char* text){ spans.push_back({std::string(text) + "\n\n", CREDIT_SMALL}); }
    void font(){
        heading("IBM Plex Sans JP");
        line("Kodama's text is set in IBM Plex Sans JP, © IBM Corp., used under the SIL Open Font License 1.1, "
             "which comes with Kodama as IBMPlexSansJP-OFL.txt.");
        link("github.com/IBM/plex\nopenfontlicense.org");
    }
};

// The Spanish dictionary's: Wiktionary (CC BY-SA 4.0), as Kaikki reads it
// and wty lays it out. Then the frequency list's.
static std::vector<TextSpan> spanish_credit_spans(const std::string& file){
    Credits credits;
    credits.heading("Wiktionary");
    credits.line("The Spanish definitions, example sentences and word forms Kodama shows and puts on cards come from the "
                 "English Wiktionary, by its contributors, used under the Creative Commons Attribution-ShareAlike 4.0 "
                 "licence. On a card, each entry links to its page there.");
    credits.link("en.wiktionary.org\ncreativecommons.org/licenses/by-sa/4.0");
    credits.heading("Kaikki and wty");
    credits.line("Kaikki turns Wiktionary's pages into data, with wiktextract by Tatu Ylonen, and wty by yomidevs turns "
                 "that into a dictionary for Yomitan, under the same licence. It's downloaded from where wty publishes it.");
    credits.link("kaikki.org\ngithub.com/yomidevs/wiktionary-to-yomitan");
    credits.heading("Kodama's copy of it");
    credits.line("Kodama keeps it as one file, rearranged so a word can be found quickly. Its text isn't changed. "
                 "The file is under the same licence, so you may copy and share it on the same terms.");
    credits.link(file.empty() ? "Not installed" : file.c_str());
    credits.heading("How common words are");
    credits.line("The list you can download is frequency.csv from doozan's spanish_data, under the Creative Commons "
                 "Attribution-ShareAlike 3.0 licence. It's made from Hermit Dave's FrequencyWords, under "
                 "Attribution-ShareAlike 4.0, which counts the words of the subtitles on OpenSubtitles. Kodama keeps each "
                 "word's place in it, in a file under the same licence.");
    credits.link("github.com/doozan/spanish_data\ngithub.com/hermitdave/FrequencyWords\n"
                 "creativecommons.org/licenses/by-sa/3.0\ncreativecommons.org/licenses/by-sa/4.0");
    credits.font();
    return credits.spans;
}

// Where the dictionary is from, as its licences ask to be told: Jitendex's
// (CC BY-SA 4.0), and those of what it's built from. file is the app's
// copy of it, empty if there's none.
static std::vector<TextSpan> credit_spans(const DictionaryInfo* info, const std::string& file,
                                          const FrequencyInfo* frequency){
    Credits credits;
    std::vector<TextSpan>& spans = credits.spans;
    const auto heading = [&](const char* text){ credits.heading(text); };
    const auto line = [&](const std::string& text){ credits.line(text); };
    const auto link = [&](const char* text){ credits.link(text); };

    heading("Jitendex");
    line("The definitions, example sentences and readings Kodama shows and puts on cards come from Jitendex, "
         "by Stephen Kraus, used under the Creative Commons Attribution-ShareAlike 4.0 licence.");
    link("jitendex.org\ncreativecommons.org/licenses/by-sa/4.0");

    heading("Kodama's copy of it");
    line("Kodama keeps Jitendex as one file, rearranged so a word can be found quickly. Its text isn't changed. "
         "The file is under the same licence, so you may copy and share it on the same terms.");
    link(file.empty() ? "Not installed" : file.c_str());

    heading("JMdict");
    line("Jitendex is built from the JMdict dictionary files. These files are the property of the Electronic "
         "Dictionary Research and Development Group, and are used in conformance with the Group's licence.");
    link("edrdg.org\nedrdg.org/edrdg/licence.html");

    heading("Tatoeba");
    line("The example sentences are from Tatoeba, under the Creative Commons Attribution 2.0 France licence. "
         "On a card, each sentence links to its page on Tatoeba, which names who wrote it.");
    link("tatoeba.org\ncreativecommons.org/licenses/by/2.0/fr");

    heading("JmdictFurigana");
    line("Which reading goes over which kanji is from JmdictFurigana, under the Creative Commons "
         "Attribution-ShareAlike 4.0 licence.");
    link("github.com/Doublevil/JmdictFurigana");

    if (info && !info->attribution.empty()){
        heading("In Jitendex's own words");
        spans.push_back({info->attribution + "\n\n", CREDIT_SMALL});
    }

    const char* const frequency_title = frequency_source(Language::Japanese).title;
    heading(frequency_title);
    line(std::format("How common words are comes from {}, Kuuube's Yomitan dictionary of jpdb.io's frequency "
                     "list, by jpdb, Kuuube and Gecko. Its licence isn't stated, so Kodama doesn't come with it: "
                     "it's downloaded from where Kuuube publishes it when you ask for it.", frequency_title));
    link("jpdb.io\ngithub.com/Kuuuube/yomitan-dictionaries");
    if (frequency && !frequency->attribution.empty()){
        heading("In its own words");
        spans.push_back({frequency->attribution + "\n\n", CREDIT_SMALL});
    }

    heading("Kanjium");
    line("Where a word's pitch falls, shown in lookups and drawn on cards, comes from Kanjium's list of pitch "
         "accents, used under the Creative Commons Attribution-ShareAlike 4.0 licence. Kodama comes with it, "
         "packed into one file under the same licence.");
    // As Kanjium asks to be credited
    const std::shared_ptr<const PitchAccents> pitch = current_pitch_accents();
    if (pitch && !pitch->info().attribution.empty()) spans.push_back({pitch->info().attribution + '\n', CREDIT_SMALL});
    link("github.com/mifunetoshiro/kanjium\ncreativecommons.org/licenses/by-sa/4.0");

    heading("jisho.org");
    line("Without the dictionary file, or when it has nothing for a search, such as one in English, words are "
         "looked up on jisho.org instead.");
    spans.push_back({"\n", CREDIT});

    heading("JapanesePod101");
    line("Only when it's turned on in Settings > Anki, a card's word audio is fetched from JapanesePod101.com, "
         "as Yomitan fetches it. The recordings are Innovative Language Learning's. Kodama comes with none, and "
         "has no agreement with them.");
    link("japanesepod101.com");

    credits.font();
    return spans;
}

void SettingsWindow::refresh_sources(){
    // Laying out text needs the window on screen
    if (!win.shown()) return;
    const DictionaryUpdater::State& state = dictionary.state();
    const std::optional<DictionaryInfo>& info = dictionary.installed();
    using Status = DictionaryUpdater::Status;

    const bool japanese = shown_language == Language::Japanese;
    // Jitendex's title has its date in it; wty's is only a name
    dictionary_name->copy_label(!info ? "None installed" : japanese ? info->title.c_str()
                                : std::format("Wiktionary, {} {}", info->title, info->revision).c_str());

    const bool progressing = state.status == Status::Downloading || state.status == Status::Converting;
    dictionary_status->labelcolor(DIM);
    dictionary_status->tooltip(nullptr);
    if (progressing){
        dictionary_status->hide();
        dictionary_progress->show();
        // The language there was before a switch is finished first
        const std::string doing = std::string(state.status == Status::Downloading ? "Downloading" : "Converting")
                                + (state.language == shown_language ? "" : std::string(" ") + language_info(state.language).name);
        // The server sends the size with its first bytes
        if (state.total){
            dictionary_progress->value(static_cast<float>(static_cast<double>(state.done) / static_cast<double>(state.total)));
            dictionary_progress->copy_label(std::format("{} {}%", doing, state.done * 100 / state.total).c_str());
        } else {
            dictionary_progress->value(0);
            dictionary_progress->copy_label(std::format("{}...", doing).c_str());
        }
    } else {
        dictionary_progress->hide();
        dictionary_status->show();
        if (state.status == Status::Checking){
            dictionary_status->copy_label("Looking for a newer one...");
        } else if (state.status == Status::Failed){
            dictionary_status->copy_label("Couldn't update");
            dictionary_status->labelcolor(ERROR_COLOR);
            dictionary_status->copy_tooltip(state.error.c_str());
        } else if (!info){
            dictionary_status->copy_label(japanese ? "Words are looked up on jisho.org" : "Words can't be looked up yet");
        } else if (dictionary.installed_lacks_english()){
            dictionary_status->copy_label("Can't look up English words yet");
            dictionary_status->copy_tooltip("This dictionary was downloaded before Kodama could find a word by what it "
                                            "means in English. Downloading it again adds that.");
        } else {
            const int age = dictionary_age_days(*info);
            const std::string days = age == 1 ? "1 day old" : std::format("{} days old", age);
            dictionary_status->copy_label(state.up_to_date ? (days + ", the latest").c_str() : days.c_str());
        }
    }
    dictionary_btn->copy_label(dictionary.busy() ? "Cancel" : !info ? "Download"
                               : dictionary.installed_lacks_english() ? "Download again" : "Check for updates");

    // The frequency list, like the dictionary
    using FrequencyStatus = FrequencyDownloader::Status;
    const FrequencyDownloader::State& frequency_state = frequencies.state();
    const std::optional<FrequencyInfo>& frequency = frequencies.installed();
    frequency_name->copy_label(frequency ? frequency->title.c_str() : "None installed");
    frequency_status->labelcolor(DIM);
    frequency_status->tooltip(nullptr);
    if (frequency_state.status == FrequencyStatus::Downloading){
        frequency_status->hide();
        frequency_progress->show();
        const double done = frequency_state.total
            ? static_cast<double>(frequency_state.done) / static_cast<double>(frequency_state.total) : 0;
        frequency_progress->value(static_cast<float>(done));
        // The language there was before a switch is finished first
        const std::string doing = "Downloading" + (frequency_state.language == shown_language ? ""
                                                   : std::string(" ") + language_info(frequency_state.language).name);
        frequency_progress->copy_label(frequency_state.total
            ? std::format("{} {}%", doing, static_cast<int>(done * 100)).c_str() : (doing + "...").c_str());
    } else {
        frequency_progress->hide();
        frequency_status->show();
        if (frequency_state.status == FrequencyStatus::Converting){
            frequency_status->copy_label("Converting...");
        } else if (frequency_state.status == FrequencyStatus::Loading){
            frequency_status->copy_label("...");
        } else if (frequency_state.status == FrequencyStatus::Failed){
            frequency_status->copy_label("Couldn't download");
            frequency_status->labelcolor(ERROR_COLOR);
            frequency_status->copy_tooltip(frequency_state.error.c_str());
        } else if (frequency){
            frequency_status->copy_label("Shown beside each word");
        } else {
            const FrequencySource& source = frequency_source(shown_language);
            frequency_status->copy_label((japanese ? std::format("{} from jpdb.io, about {} MB", source.title, source.mb)
                                                   : std::format("From film and TV subtitles, {} MB", source.mb)).c_str());
        }
    }
    frequency_btn->copy_label(frequencies.busy() ? "Cancel" : frequency ? "Delete" : "Download");
    frequency_btn->activate();
    if (frequency_state.status == FrequencyStatus::Loading) frequency_btn->deactivate();

    // Only when it's another dictionary: setting the text scrolls it back
    // to the top
    const std::string file = dictionary.installed_path().string();
    const std::string key = std::string(language_info(shown_language).id) + '\n' + (info ? info->title : std::string()) + '\n' + file + '\n'
                          + (frequency ? frequency->revision : std::string());
    if (key != credits_for || credits_for.empty()){
        credits_for = key;
        credits_scroll->scroll_to_top();
        credits->text(!japanese ? spanish_credit_spans(file) : credit_spans(info ? &*info : nullptr, file, frequency ? &*frequency : nullptr));
    }

    dictionary_name->redraw();
    dictionary_status->redraw();
    dictionary_progress->redraw();
    dictionary_btn->redraw();
    frequency_name->redraw();
    frequency_status->redraw();
    frequency_progress->redraw();
    frequency_btn->redraw();
    credits_scroll->redraw();
}
