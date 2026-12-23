#include "ui/main_window.h"

#include <algorithm>
#include <exception>
#include <format>
#include <iterator>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/fl_draw.H>

#include "core/deepl.h"
#include "core/lookup_text.h"
#include "core/mymemory.h"
#include "core/recorder.h"
#include "core/settings.h"
#include "core/whisper_models.h"
#include "core/word_lookup.h"
#include "ui/capturer.h"
#include "ui/clipboard.h"
#include "ui/dictionary_updater.h"
#include "ui/history_store.h"
#include "ui/history_window.h"
#include "ui/icons.h"
#include "ui/info_window.h"
#include "ui/jisho_format.h"
#include "ui/key_hint.h"
#include "ui/search_bar.h"
#include "ui/settings_store.h"
#include "ui/settings_window.h"
#include "ui/shared_transcriber.h"
#include "ui/stash_store.h"
#include "ui/stash_window.h"
#include "ui/theme.h"
#include "ui/smooth_scroll.h"
#include "ui/update_notice.h"
#include "ui/wrapped_text.h"

#include "kodama_version.h"

// Makes and shows a window. If that fails, says why in a dialog and the app
// goes on, rather than closing with nothing said: an exception out of an
// FLTK callback would end the app.
template <class Open>
static void open_window(const char* name, Open open){
    try {
        open();
    } catch (const std::exception& e){
        fl_alert("Couldn't open %s:\n\n%s\n\nIf it keeps happening, a screenshot of this helps fix it.", name,
                 e.what());
    }
}

// Space around the search bar and results box
static constexpr int MARGIN = 10;
// Between the round buttons in the top-right corner
static constexpr int ICON_BTN_GAP = 6;
// Seconds between checks on a recording
static constexpr double RECORD_TICK = 0.1;
// The greeting above the search bar, and the gap between them
static constexpr int GREETING_SIZE = 28, GREETING_H = 40, GREETING_GAP = 14;
// The line over words found by what they mean
static const TextStyle BY_MEANING{FL_HELVETICA_BOLD, 13, DIM};
// What the greeting says: one of these, picked at random on startup
static constexpr const char* GREETINGS[] = {
    "おかえり。",
    "What did you hear?",
    "A new Kanji?",
    "What did you see?",
    "日本語上手ですね！",
    "やれやれだぜ",
    "木霊",
    "どうぞ。",
    "もう一回？",
    "Say that again?",
    "Caught a word?",
    "何て言った？",
    "Read anything good?",
    "こだま、こだま…",
    "ちょっと待って…",
    "Which one was it?",
    "一歩ずつ。",
};
// The same while learning Spanish
static constexpr const char* SPANISH_GREETINGS[] = {
    "¡Hola!",
    "What did you hear?",
    "What did you see?",
    "¿Qué has dicho?",
    "¿Otra vez?",
    "Say that again?",
    "Caught a word?",
    "Poco a poco.",
    "Read anything good?",
    "Paso a paso.",
    "Which one was it?",
    "¿Cómo se dice?",
};

// One of language's greetings. They last for the whole program.
static const char* pick_greeting(Language language){
    std::random_device seed;
    const auto one_of = [&](const auto& greetings){
        std::uniform_int_distribution<size_t> pick(0, std::size(greetings) - 1);
        return greetings[pick(seed)];
    };
    switch (language){
    case Language::Japanese: break;
    case Language::Spanish: return one_of(SPANISH_GREETINGS);
    }
    return one_of(GREETINGS);
}

// The language switch, wide enough for "Japanese"
static constexpr int LANGUAGE_W = 97;
// The dictionary's note, right of the listening dot
static constexpr int DICTIONARY_NOTE_W = 250;
// The shortcuts' row under the search bar, and the gap between them
static constexpr int HINTS_H = 22, HINTS_GAP = 14;
// The row along the bottom: the listening dot, and the update notice
static constexpr int STATUS_H = 20;

// An icon button with a count on its corner in cognac, like a mail app's
// unread badge. Nothing is drawn while the count is 0.
class CountButton : public Fl_Button {
public:
    CountButton(int x, int y, int w, int h) : Fl_Button(x, y, w, h){}

    void count(size_t n){
        if (n == count_) return;
        count_ = n;
        // The badge sticks out of the button, so what's around it is
        // redrawn too, to clear one that got smaller or went
        if (parent()) parent()->redraw();
        else redraw();
    }

protected:
    void draw() override {
        Fl_Button::draw();
        if (count_ == 0) return;
        const std::string text = count_ > 99 ? "99+" : std::to_string(count_);
        fl_font(FL_HELVETICA_BOLD, 10);
        // On the corner, sticking out of it, so it doesn't cover the icon.
        // FLTK doesn't clip a widget to its bounds, and the window draws
        // its children after its background, so it stays on top.
        const int badge_h = 16, overhang = 5;
        const int badge_w = std::max(badge_h, static_cast<int>(fl_width(text.c_str())) + 8);
        const int bx = x() + w() - badge_w + overhang, by = y() - overhang;
        fill_pill(bx, by, badge_w, badge_h, COGNAC);
        fl_color(FL_WHITE);
        fl_draw(text.c_str(), bx, by, badge_w, badge_h, FL_ALIGN_CENTER);
    }

private:
    size_t count_ = 0;
};

// In the bottom-left corner: a dot, red with a pale ring while the app is
// listening and grey while it isn't. What that means is its tooltip.
class StatusLine : public Fl_Widget {
public:
    static constexpr int DOT = 8, RING = 3, W = DOT + 2 * RING;

    StatusLine(int x, int y, int h) : Fl_Widget(x, y, W, h){
        box(FL_NO_BOX);
    }

    void listening(bool on, const std::string& text){
        copy_tooltip(text.c_str());
        if (on == on_) return;
        on_ = on;
        redraw();
    }

    // For the tooltip, as Fl_Box does: FLTK only shows one for a widget
    // that takes the mouse coming in
    int handle(int event) override {
        return event == FL_ENTER || event == FL_LEAVE ? 1 : Fl_Widget::handle(event);
    }

protected:
    void draw() override {
        fl_color(parent() ? parent()->color() : FL_BACKGROUND_COLOR);
        fl_rectf(x(), y(), w(), h());
        const int middle = y() + h() / 2;
        if (on_)
            fill_pill(x(), middle - DOT / 2 - RING, W, W, fl_color_average(ERROR_RED, SURFACE, 0.18f));
        fill_pill(x() + RING, middle - DOT / 2, DOT, DOT, on_ ? ERROR_RED : LINE);
    }

private:
    bool on_ = false;
};

static Fl_Button* icon_button(int x, const char* svg, const char* tooltip, bool counted = false){
    Fl_Button* btn = counted ? new CountButton(x, MARGIN, PILL_H, PILL_H) : new Fl_Button(x, MARGIN, PILL_H, PILL_H);
    // Same box as the Search button; on a square button it's a circle.
    // Pressed it becomes FL_ROUND_DOWN_BOX, which has the same shape.
    // (FL_ROUNDED_BOX's pressed look is a square, whose corners stay
    // behind on release.)
    btn->box(FL_ROUND_UP_BOX);
    // The button only borrows the image, which is kept for the whole
    // program
    btn->image(icon_image(svg, 16));
    btn->tooltip(tooltip);
    btn->clear_visible_focus();    // No dotted focus ring after a click
    return btn;
}

MainWindow::MainWindow(SettingsStore& settings, HistoryStore& history, ModelDownloader& downloader,
                       Capturer& capturer, SharedTranscriber& transcriber, StashStore& stash,
                       DictionaryUpdater& dictionary)
    : settings(settings), history(history), downloader(downloader), capturer(capturer), dictionary(dictionary),
      stash(stash),
      transcriber(transcriber){
    // win is constructed (as a member) before this body runs, so it's
    // the current group here: widgets created below are added to it.

    // Centered, a bit above the middle
    const int bar_w = 600;
    const int bar_x = (win.w() - bar_w) / 2, bar_y = win.h() * 2 / 5;

    // Above the bar until the first search: a hello, a different one each
    // time. The strings are static, so the box can keep the pointer.
    shown_language = settings.get().general.language;
    greeting = new Fl_Box(0, bar_y - GREETING_GAP - GREETING_H, win.w(), GREETING_H, pick_greeting(shown_language));
    greeting->labelfont(FL_HELVETICA_BOLD);
    greeting->labelsize(GREETING_SIZE);
    greeting->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE);

    search_bar = new SearchBar(bar_x, bar_y, bar_w);
    search_bar->callback(on_search, this);

    // Under the bar until the first search: the shortcuts, so they're
    // learnt without opening the settings. Placed by refresh_hints().
    key_hints = new KeyHints(bar_x, bar_y + search_bar->h() + HINTS_GAP, bar_w, HINTS_H, {});

    // In the bottom-left corner, always
    status_line = new StatusLine(MARGIN + 4, win.h() - MARGIN - STATUS_H, STATUS_H);

    // Right of it, only while there's something to say
    const int note_x = status_line->x() + status_line->w() + 6;
    dictionary_note = new Fl_Box(note_x, status_line->y(), DICTIONARY_NOTE_W, STATUS_H);
    dictionary_note->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    dictionary_note->labelsize(12);
    dictionary_note->labelcolor(DIM);
    dictionary_note->hide();

    // In the middle of the same row, once a newer Kodama is found: show()
    // asks. The results make room for it.
    update_notice = new UpdateNotice(win.w() / 2, status_line->y() + (STATUS_H - UpdateNotice::H) / 2);
    update_notice->on_visibility_change([this]{ place_results(); });

    // Fills the space under the bar, same width, down to the status line
    const int results_y = bar_y + search_bar->h() + MARGIN;
    results = new SmoothScroll(bar_x, results_y, bar_w, results_bottom() - results_y);
    // Blends into the window: no border, window's color. Still a flat box,
    // not FL_NO_BOX, since it has to repaint what scrolling uncovers.
    results->box(FL_FLAT_BOX);
    results->color(FL_BACKGROUND_COLOR);
    // Inside the box's border, and stops before the scrollbar
    results_text = new WrappedText(bar_x + Fl::box_dx(results->box()),
                                   results_y + Fl::box_dy(results->box()),
                                   results->content_w());
    results_text->color(FL_BACKGROUND_COLOR);
    results->end();
    results->hide();    // Shown by move_bar_to_top() on the first search
    // Long text makes the bar taller; the results start under it
    search_bar->on_height_change([this]{ place_results(); });
    // Only the scrollbar under the mouse shows, so the bar's and the
    // results' don't look like two of the same
    search_bar->on_input_hover([this](bool hovered){ results->show_scrollbar(!hovered); });
    // Record Input in the "+" menu, and the red "+" that stops it
    search_bar->on_record([this]{ on_record(); });
    // Starts with the API picked last time, and remembers the one picked
    search_bar->set_api(settings.get().api.last_api);
    search_bar->on_api_change([this]{ remember_api(); });

    // Settings button in the top-right corner, History left of it, then
    // the stash
    // In from the edge as far as the status line
    const int settings_x = win.w() - MARGIN - 4 - PILL_H;
    icon_button(settings_x, ICON_SETTINGS, "Settings")->callback(on_settings, this);
    icon_button(settings_x - ICON_BTN_GAP - PILL_H, ICON_HISTORY, "History")->callback(on_history, this);
    stash_btn = icon_button(settings_x - 2 * (ICON_BTN_GAP + PILL_H), ICON_STASH, "Stash", true);
    stash_btn->callback(on_stash, this);
    stash_listener = stash.add_listener([this]{ refresh_stash_button(); });
    refresh_stash_button();

    // How to use the app, in the top-left corner, as far in as the
    // settings button is on the right
    icon_button(MARGIN + 4, ICON_INFO, "How to use Kodama")->callback(on_info, this);

    // The language being learnt, right of it
    language_choice = new Fl_Choice(MARGIN + 4 + PILL_H + ICON_BTN_GAP, MARGIN, LANGUAGE_W, PILL_H);
    for (const LanguageInfo& language : LANGUAGES) language_choice->add(language.name);
    language_choice->clear_visible_focus();
    language_choice->tooltip("The language you're learning: what captures are transcribed, looked up and translated "
                             "from, and which deck cards go to.\nThe others than Japanese are experimental.");
    language_choice->callback(on_language, this);
    search_bar->set_language(shown_language);
    refresh_language();

    // The shortcuts and whether it's listening follow the settings
    settings_listener = settings.add_listener([this]{
        refresh_hints();
        refresh_status();
        refresh_language();
        // Turned off: one already shown goes too
        if (!this->settings.get().updates.check) update_notice->dismiss();
    });
    refresh_hints();
    refresh_status();
    dictionary_listener = dictionary.add_listener([this]{ refresh_dictionary_note(); });

    // No resizable() on purpose: FLTK then keeps the window at a fixed size.
    win.end();
    // The only window with the logo: the others are the app's too, and
    // say what they are in their titles
    win.add_title_bar(true);
    win.callback(on_close, this);
}

MainWindow::~MainWindow(){
    Fl::remove_timeout(on_record_tick, this);
    stash.remove_listener(stash_listener);
    settings.remove_listener(settings_listener);
    dictionary.remove_listener(dictionary_listener);
    // The members then go in reverse order: transcription_thread is
    // stopped and joined, and recorder stops a recording still running
}

void MainWindow::on_record(){
    switch (search_bar->record_state()){
    case RecordState::Idle: start_recording(); break;
    case RecordState::Recording: stop_recording(); break;
    // The "+" button is greyed out meanwhile
    case RecordState::Transcribing: break;
    }
}

void MainWindow::start_recording(){
    // Checked first, so nobody talks for nothing
    const WhisperModel* model = find_model(settings.get().speech.whisper_model);
    if (!model || !is_installed(*model)){
        // Modal: waits for an answer before returning
        if (fl_choice("No whisper model is ready to turn speech into text.\n\n"
                      "Download one in Settings > Speech-to-Text, then record again.",
                      "Cancel", "Open Settings", nullptr) == 1)
            open_window("Settings", [this]{ settings_window().show_speech_to_text(); });
        return;
    }

    try {
        if (!recorder) recorder = std::make_unique<Recorder>();
        recorder->start(settings.get().speech.input_device);
    } catch (const std::exception& e){
        fl_alert("%s", e.what());
        return;
    }

    search_bar->record_state(RecordState::Recording);
    Fl::add_timeout(RECORD_TICK, on_record_tick, this);

    // The thread uses the model from now on
    transcriber.hold();
    // Loading the model alone takes seconds, so it starts now, while they
    // talk, and not on the UI thread. The thread then waits for the
    // recording, and only hands its result back through Fl::awake(). The
    // previous one has already ended: the state was Idle again only after
    // its result came in. model points into WHISPER_MODELS, which lives
    // for the whole program.
    const bool gpu = settings.get().speech.use_gpu;
    transcription_thread = std::jthread([this, model, gpu,
                                        spoken = language_info(settings.get().general.language).whisper](std::stop_token stop){
        try {
            transcriber.prepare(*model, gpu, stop);
        } catch (const std::exception&){
            // Reported once there's a recording: transcribe() tries again.
            // Stopped, the wait below returns at once.
        }

        std::vector<float> samples;
        {
            std::unique_lock lock(recorded_mutex);
            // False if stopped first: the window is closing, and nobody's
            // waiting for the result
            if (!recorded_ready.wait(lock, stop, [this]{ return recorded.has_value(); })) return;
            samples = std::move(*recorded);
            recorded.reset();
        }

        auto* result = new Transcription{.win = this, .text = {}};
        try {
            // Nothing recorded is nothing said, even if the model failed
            // The search bar only takes the text
            if (!samples.empty()) result->text = transcriber.transcribe(*model, gpu, samples, spoken, stop).text;
        } catch (const TranscriptionCancelled&){
            delete result;
            return;
        } catch (const std::exception& e){
            result->error = e.what();
        }
        Fl::awake(on_transcribed, result);
    });
}

void MainWindow::on_record_tick(void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    if (self->recorder->full()){
        self->stop_recording();
        return;
    }
    self->search_bar->record_time(static_cast<int>(self->recorder->seconds()));
    Fl::repeat_timeout(RECORD_TICK, on_record_tick, data);
}

void MainWindow::stop_recording(){
    Fl::remove_timeout(on_record_tick, this);
    std::vector<float> samples = recorder->stop();
    // Even if it's empty, so the thread ends. It's Transcribing until then,
    // which with nothing recorded is only as long as the model takes to
    // finish loading.
    search_bar->record_state(RecordState::Transcribing);
    {
        std::lock_guard lock(recorded_mutex);
        recorded = std::move(samples);
    }
    recorded_ready.notify_one();
}

void MainWindow::on_transcribed(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<Transcription> result(static_cast<Transcription*>(data));
    MainWindow* self = result->win;
    // Its last act was queueing this, so joining takes no time
    self->transcription_thread.join();
    self->search_bar->record_state(RecordState::Idle);
    self->transcriber.release();

    if (!result->error.empty()) fl_alert("Couldn't turn the speech into text:\n\n%s", result->error.c_str());
    // In the box to check before searching: whisper gets words wrong,
    // the small models especially
    else if (!result->text.empty()) self->search_bar->set_text(result->text);
}

SettingsWindow& MainWindow::settings_window(){
    if (!settings_win)
        settings_win = std::make_unique<SettingsWindow>(settings, history, downloader, capturer, dictionary);
    return *settings_win;
}

HistoryWindow& MainWindow::history_window(){
    if (!history_win) history_win = std::make_unique<HistoryWindow>(history, settings, [this](const std::string& query, Api api, Language language){
            search_again(query, api, language);
        });
    return *history_win;
}

InfoWindow& MainWindow::info_window(){
    if (!info_win) info_win = std::make_unique<InfoWindow>(settings);
    return *info_win;
}

StashWindow& MainWindow::stash_window(){
    if (!stash_win) stash_win = std::make_unique<StashWindow>(stash, settings, [this](const StashEntry& entry){
            capturer.open_stashed(entry);
        });
    return *stash_win;
}

void MainWindow::refresh_stash_button(){
    const size_t count = stash.entries().size();
    static_cast<CountButton*>(stash_btn)->count(count);
    // Kept by the button as given, so it's copied into a member
    stash_tooltip = count == 0 ? "Stash: lines saved to look at later" :
                    std::format("Stash: {} {} to look at", count, count == 1 ? "line" : "lines");
    stash_btn->tooltip(stash_tooltip.c_str());
}

void MainWindow::refresh_hints(){
    std::vector<std::pair<std::string, std::string>> hints;
#ifdef _WIN32
    // On Linux the desktop owns the keys, and the app doesn't know them
    const Settings& s = settings.get();
    const auto add = [&](const std::string& shortcut, const char* what){
        if (!shortcut.empty()) hints.emplace_back(shortcut, what);
    };
    // Without the buffer the capture only reads the screen, and there's
    // nothing to stash
    add(s.buffer.shortcut, s.buffer.enabled ? "catch a line" : "read the screen");
    if (s.buffer.enabled) add(s.buffer.stash_shortcut, "save it for later");
#endif
    key_hints->hints(std::move(hints));
    // Centered under the bar
    const int hints_w = std::min(key_hints->natural_w(), win.w() - 2 * MARGIN);
    key_hints->resize((win.w() - hints_w) / 2, key_hints->y(), hints_w, key_hints->h());
    win.redraw();
}

void MainWindow::on_language(Fl_Widget*, void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    const auto language = static_cast<Language>(self->language_choice->value());
    // refresh_language() then shows it, and the DictionaryUpdater gets its
    // dictionary if there's none yet
    if (language != self->settings.get().general.language)
        self->settings.update([language](Settings& s){ s.general.language = language; });
}

void MainWindow::refresh_language(){
    const Language language = settings.get().general.language;
    language_choice->value(static_cast<int>(language));
    if (language == shown_language) return;
    shown_language = language;
    search_bar->set_language(language);
    greeting->label(pick_greeting(language));
    refresh_dictionary_note();
    win.redraw();
}

void MainWindow::refresh_dictionary_note(){
    using Status = DictionaryUpdater::Status;
    const DictionaryUpdater::State& state = dictionary.state();
    const char* const name = language_info(shown_language).name;
    std::string note, tip;
    bool failed = false;
    if (shown_language == Language::Japanese || dictionary.installed()){
        // Nothing to say
    } else if (state.language != shown_language || state.status == Status::Checking){
        note = std::format("Looking for the {} dictionary...", name);
    } else if (state.status == Status::Downloading || state.status == Status::Converting){
        const std::string percent = state.total ? std::format(": {}%", state.done * 100 / state.total) : "...";
        note = std::format("{} the {} dictionary{}", state.status == Status::Downloading ? "Downloading" : "Unpacking", name, percent);
        tip = std::format("About {} MB, once. Words can be looked up when it's done.", language_info(shown_language).dictionary_mb);
    } else {
        failed = true;
        note = state.status == Status::Failed ? std::format("Couldn't get the {} dictionary", name)
                                              : std::format("No {} dictionary yet", name);
        tip = "Settings > Sources downloads it.";
        if (!state.error.empty()) tip = state.error + "\n\n" + tip;
    }
    dictionary_note->copy_label(note.c_str());
    dictionary_note->copy_tooltip(tip.empty() ? nullptr : tip.c_str());
    dictionary_note->labelcolor(failed ? ERROR_RED : DIM);
    if (note.empty()) dictionary_note->hide();
    else dictionary_note->show();
    // It has no background of its own
    win.redraw();
}

void MainWindow::refresh_status(){
    const BufferSettings& buffer = settings.get().buffer;
    if (capturer.recording())
        status_line->listening(true, std::format("Listening. The last {} s are kept, in memory only.", buffer.seconds));
    else if (buffer.enabled)
        status_line->listening(false, "Not listening: the computer's audio couldn't be recorded.");
    else
        status_line->listening(false, "Not listening. Turn it on in Settings > Recording.");
}

void MainWindow::show(int argc, char** argv){
    // Where it was when the app last quit. The window keeps it on a screen,
    // which may have changed since. Wayland doesn't let an app place its
    // window: there the desktop does.
    const WindowPlace& saved = settings.get().main_window;
    if (saved.saved) win.place(saved.x, saved.y);
    win.show(argc, argv);
    clipboard_init();    // Needs the display, which show() opens

    // Whether a newer Kodama is out, in the background: the window is
    // usable meanwhile, and nothing shows if it can't be found out
    if (settings.get().updates.check)
        update_notice->check(KODAMA_VERSION, [this]{ return settings.get().updates.check; });
}

void MainWindow::on_search(Fl_Widget*, void* data){
    static_cast<MainWindow*>(data)->search();
}

void MainWindow::search_again(const std::string& query, Api api, Language language){
    if (language != settings.get().general.language)
        settings.update([language](Settings& s){ s.general.language = language; });
    search_bar->set_text(query);
    search_bar->set_api(api);
    remember_api();
    search();
    // In front of the history window, so the result can be seen. Wayland
    // doesn't let an app raise its own window, so there it stays behind.
    win.show();
}

void MainWindow::remember_position(){
    // Minimized, e.g. closed from the taskbar, it's nowhere to open again:
    // the last place it was seen is kept
    if (!win.shown() || !win.visible()) return;
    const int x = win.x(), y = win.y();
    const WindowPlace& saved = settings.get().main_window;
    // update() saves the file, so not when nothing changed
    if (saved.saved && saved.x == x && saved.y == y) return;
    settings.update([x, y](Settings& s){ s.main_window = {true, x, y}; });
}

void MainWindow::remember_api(){
    const Api api = search_bar->api();
    // update() saves the file, so not when nothing changed
    if (settings.get().api.last_api != api) settings.update([api](Settings& s){ s.api.last_api = api; });
}

void MainWindow::search(){
    // Without the spaces and line breaks around it, so "兄弟 " and "兄弟"
    // are one search in the history. A word is also looked up without the
    // punctuation around it, e.g. 食べる。 copied from a sentence.
    const Api api = search_bar->api();
    const Language language = settings.get().general.language;
    std::string keyword = api == Api::Jisho ? search_text(search_bar->text(), language) : trimmed_text(search_bar->text());
    if (keyword.empty()) return;

    // Translated before: shown from the history, without asking DeepL,
    // so it doesn't use up the monthly quota. Works without a key too.
    const std::string* cached = api == Api::DeepL ? history.cached_translation(keyword, language) : nullptr;

    // Checked before anything changes on screen: without a key there's no
    // search at all. Copied for the search thread, since the settings may
    // change while it runs.
    std::string deepl_key;
    if (api == Api::DeepL && !cached){
        deepl_key = effective_deepl_key(settings.get());
        if (deepl_key.empty()){
            // Modal: waits for OK before returning
            fl_alert("%s", DEEPL_NO_KEY);
            return;
        }
    }

    // Down to one line, so a long text doesn't take space from the results
    search_bar->collapse();
    move_bar_to_top();

    const unsigned id = ++latest_search;

    if (cached){
        // Copied: adding the search to the history replaces the entry
        // cached points into
        show_result({.win = this, .id = id, .keyword = keyword, .api = api, .language = language,
                     .translation = *cached});
        return;
    }

    // Not the keyword itself: a long paragraph would fill the results area
    show_text(api == Api::Jisho ? "Searching..." : "Translating...");

    // The request can take seconds, and FLTK only redraws between
    // callbacks, so doing it here would freeze the window. The thread gets
    // copies of what it needs; it never touches a widget itself.
    std::thread([this, id, api, language, keyword = std::move(keyword), deepl_key = std::move(deepl_key)]{
        auto* result = new SearchResult{.win = this, .id = id, .keyword = keyword, .api = api, .language = language};
        try {
            if (api == Api::DeepL) result->translation = deepl_translate(keyword, language, deepl_key);
            else if (api == Api::MyMemory) result->translation = mymemory_translate(keyword, language);
            // The whole of what's typed, not just its start
            else result->lookup = look_up_word(keyword, false, language);
        } catch (const std::exception& e){
            result->error = e.what();
        }

        // Queues on_search_done to run on the UI thread, which then owns
        // result. Widgets may only be changed from there.
        Fl::awake(on_search_done, result);
    }).detach();    // Nothing waits for it; it ends on its own after awake()
}

void MainWindow::on_close(Fl_Widget*, void* data){
    // FLTK calls it for Escape too, which shouldn't quit the app
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
    static_cast<MainWindow*>(data)->remember_position();
    // Settings too: Fl::run() only returns once no window is shown, and
    // until then a recording would go on with nothing on screen. The
    // destructors then stop it, and cancel any download.
    while (Fl::first_window()) Fl::first_window()->hide();
}

void MainWindow::on_settings(Fl_Widget*, void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    open_window("Settings", [self]{ self->settings_window().show(); });
}

void MainWindow::on_history(Fl_Widget*, void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    open_window("History", [self]{ self->history_window().show(); });
}

void MainWindow::on_stash(Fl_Widget*, void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    open_window("the stash", [self]{ self->stash_window().show(); });
}

void MainWindow::on_info(Fl_Widget*, void* data){
    MainWindow* self = static_cast<MainWindow*>(data);
    open_window("the help", [self]{ self->info_window().show(); });
}

void MainWindow::on_search_done(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<SearchResult> result(static_cast<SearchResult*>(data));
    result->win->show_result(*result);
}

// Like Google: the bar starts in the middle and jumps to the top on the
// first search, and the results box appears in the space under it.
void MainWindow::move_bar_to_top(){
    const int top = win.title_bar_h() + MARGIN;
    if (search_bar->y() == top) return;

    // Moving a group moves its children (input, buttons) along with it
    search_bar->position(search_bar->x(), top);
    // What was around it in the middle goes: the results take the room
    greeting->hide();
    key_hints->hide();
    place_results();
    results->show();
    win.redraw();
}

int MainWindow::results_bottom() const {
    return (update_notice->visible() ? update_notice->y() : status_line->y()) - MARGIN;
}

void MainWindow::place_results(){
    const int results_y = search_bar->y() + search_bar->h() + MARGIN;
    results->resize(results->x(), results_y, results->w(), results_bottom() - results_y);
    // Still under the bar, before the first search
    key_hints->position(key_hints->x(), search_bar->y() + search_bar->h() + HINTS_GAP);
    win.redraw();
}

void MainWindow::show_result(const SearchResult& result){
    // A newer search started since this one; its result will come later
    if (result.id != latest_search) return;

    if (!result.error.empty()){
        // Not the keyword for a translation: it can be a whole paragraph
        show_text(result.api == Api::Jisho ? std::format("Couldn't look up {}.\n\n{}", result.keyword, result.error)
                                           : std::format("Couldn't translate it.\n\n{}", result.error));
    } else if (result.translation){
        show_text(*result.translation);
        history.add(result.keyword, result.api, result.language, result.translation);
    } else if (result.lookup.entries.empty()){
        // Not in the history: most likely a typo, and nothing to look at
        // again
        const char* const name = language_info(result.language).name;
        std::string text = std::format("Nothing found for {} in {}. Check how it's written, or try the word's dictionary "
                                       "form.", result.keyword, name);
        if (result.lookup.english_unknown)
            text += std::format("\n\nIf it's an English word: your {} dictionary is from before Kodama could look those "
                                "up. Settings > Sources can download it again.", name);
        show_text(text);
    } else {
        std::vector<TextSpan> spans = format_entries(result.lookup.entries);
        // Not what was typed, so it's said how they were found
        if (result.lookup.by_meaning)
            spans.insert(spans.begin(), TextSpan{std::format("{} words that mean \"{}\"\n\n",
                                                             language_info(result.language).name, result.keyword), BY_MEANING});
        show_text(spans);
        history.add(result.keyword, result.api, result.language);
    }
}

void MainWindow::show_text(std::string_view text){
    show_text(std::vector<TextSpan>{{std::string(text)}});
}

void MainWindow::show_text(const std::vector<TextSpan>& spans){
    results->scroll_to_top();
    results_text->text(spans);
    // Its scrollbar depends on the new text's height
    results->redraw();
}
