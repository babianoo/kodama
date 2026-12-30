#include "ui/capture_window.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/fl_draw.H>

#include "core/stash.h"
#include "ui/audio_pane.h"
#include "ui/bring_to_front.h"
#include "ui/card_window.h"
#include "ui/key_hint.h"
#include "ui/label_text.h"
#include "ui/lookup_panels.h"
#include "ui/mode_switch.h"
#include "ui/screen_pane.h"
#include "ui/settings_store.h"
#include "ui/theme.h"
#include "ui/window_place.h"

// Space around and between things
static constexpr int MARGIN = 10;
// The switch between the halves, at the top
static constexpr int SWITCH_W = 200, SWITCH_H = 28;
// The Stash button, with its key
static constexpr int STASH_W = 120;
// Where the halves start
static constexpr int PANE_Y = MARGIN + SWITCH_H + MARGIN;
// The switch's index of each half
static constexpr int AUDIO = 0, SCREEN = 1;

// The clock, in seconds since 1970 (UTC)
static double clock_now(){
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Space anywhere in the window, as a shortcut: pressed is called, and says
// whether it was used. Not drawn, and takes no room.
class SpaceKey : public Fl_Widget {
public:
    explicit SpaceKey(std::function<bool()> pressed) : Fl_Widget(0, 0, 0, 0), pressed(std::move(pressed)){}

    void draw() override {}

    int handle(int event) override {
        if (event == FL_SHORTCUT && Fl::event_key() == ' ' && !Fl::event_state(FL_CTRL | FL_ALT | FL_META))
            return pressed() ? 1 : 0;
        return 0;
    }

private:
    std::function<bool()> pressed;
};

CaptureWindow::CaptureWindow(SettingsStore& settings, SharedTranscriber& transcriber, TranslationMemory& translations)
    : settings(settings), translations(translations){
    // win is the current group here, like in MainWindow
    const int inner_w = win.w() - 2 * MARGIN;
    mode_switch = new ModeSwitch(MARGIN, MARGIN, SWITCH_W, SWITCH_H, "Audio", "Screen");
    mode_switch->tooltip("Switch between what was heard and what was on the screen (F2). "
                         "A dot says the other one has text.");
    // Only called when the user switches, not by open(). The shortcut then
    // opens the next capture on that half.
    mode_switch->callback([](Fl_Widget*, void* data){
        CaptureWindow* self = static_cast<CaptureWindow*>(data);
        const char* half = self->mode() == CaptureMode::Audio ? BufferSettings::CAPTURE_AUDIO
                                                              : BufferSettings::CAPTURE_SCREEN;
        self->settings.update([half](Settings& s){ s.buffer.capture_half = half; });
        self->show_mode();
    }, this);

    const int hint_x = MARGIN + SWITCH_W + MARGIN;
    mode_hint = new KeyHints(hint_x, MARGIN, inner_w - SWITCH_W - MARGIN, SWITCH_H,
                             {{"F2", "switches"}, {"Space", "plays the selected audio"}});
    // As wide as the hints are, so the note after them has room
    mode_hint->size(mode_hint->natural_w(), SWITCH_H);

    // In the rest of the row, on the right, in cognac: the card just added
    const int note_x = hint_x + mode_hint->w() + MARGIN;
    added_note = new Fl_Box(note_x, MARGIN, MARGIN + inner_w - note_x, SWITCH_H);
    added_note->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    added_note->labelsize(13);
    added_note->labelcolor(COGNAC);

    // At the very right, over the note's end, for a stashed line only.
    // Wide enough for its box and label.
    keep_check = new Fl_Check_Button(0, MARGIN, 0, SWITCH_H, "Keep it stashed");
    int label_w = 0, label_h = 0;
    keep_check->measure_label(label_w, label_h);
    const int keep_w = label_w + SWITCH_H;
    keep_check->resize(MARGIN + inner_w - keep_w, MARGIN, keep_w, SWITCH_H);
    keep_check->clear_visible_focus();
    keep_check->tooltip("Leave the line in the stash after adding a card from it, e.g. to make another later. "
                        "Settings > General can tick it for every line.");
    keep_check->hide();

    // In the same place, for a capture that isn't stashed
    stash_btn = new KeyButton(MARGIN + inner_w - STASH_W, MARGIN, STASH_W, SWITCH_H, "Stash", "Ctrl+S");
    stash_btn->clear_visible_focus();
    stash_btn->shortcut(FL_CTRL | 's');
    stash_btn->tooltip("Keep this line in the stash, with its screenshots, and what's transcribed and translated, "
                       "to look at later (Ctrl+S)");
    stash_btn->callback([](Fl_Widget*, void* data){ static_cast<CaptureWindow*>(data)->stash_line(); }, this);

    // Each its own group in win, one shown at a time. A hidden one gets
    // no shortcuts, so Enter, Space and the rest act on the one shown.
    audio = std::make_unique<AudioPane>(MARGIN, PANE_Y, inner_w, settings, transcriber, translations);
    audio->on_resize([this]{ if (mode() == CaptureMode::Audio) fit_to_mode(); });
    audio->on_add_to_anki([this]{ add_to_anki(); });
    audio->on_text_change([this]{ refresh_dots(); });

    audio->on_transcribed([this](const TranscribedSection& section){
        if (keeper && keeper->transcribed) keeper->transcribed(section);
    });
    audio->on_deleted([this](const TranscribedSection& section){
        if (keeper && keeper->deleted) keeper->deleted(section);
    });

    screen = std::make_unique<ScreenPane>(MARGIN, PANE_Y, inner_w, settings, translations);
    screen->on_add_to_anki([this]{ add_to_anki(); });
    screen->on_text_change([this]{ refresh_dots(); });
    screen->group()->hide();

    // Space plays the audio selected on the waveform, or stops it, in the
    // screen half too, e.g. to hear a visual novel's line while reading it.
    // In the audio half its Play button takes Space itself.
    new SpaceKey([this]{
        if (mode() != CaptureMode::Screen) return false;
        audio->toggle_playing();
        return true;
    });

    // No resizable() on purpose: FLTK then keeps the window at a fixed
    // size, which also makes tiling window managers float it
    win.end();
    win.add_title_bar();
    // Under the bar, so its height counts
    fit_to_mode();
    win.callback(on_close, this);
    remember_place(win, settings, &WindowPlaces::capture);
}

CaptureWindow::~CaptureWindow(){
    stop_bringing_to_front(win);
    // The panes then go with the members, stopping and joining their
    // threads. Their results are never handled: Fl::run() has returned by
    // now.
}

void CaptureWindow::open(Capture new_capture, CaptureMode wanted){
    capture = std::move(new_capture);
    if (capture.captured_at <= 0) capture.captured_at = clock_now();
    ++opened;
    // That was another capture's card
    added_word.clear();
    added_deck.clear();
    just_stashed = false;
    keeper = std::make_shared<LineKeeper>(std::move(capture.keeper));
    keep_check->value(settings.get().general.keep_stashed);
    // The stash is of what was heard
    if (capture.stash && !capture.audio.empty()) stash_btn->activate();
    else stash_btn->deactivate();
    refresh_stash();
    if (capture.language != Language::Japanese)
        capture.title += std::format(" · {}", language_info(capture.language).name);
    // Borrowed by the window, so kept in a member
    win.label(capture.title.c_str());

    // Before there's text to translate
    for (LookupPanels* panels : {&audio->panels(), &screen->panels()})
        panels->on_translated([keeper = keeper](const SavedTranslation& translation){
            if (keeper->translated) keeper->translated(translation);
        });
    // The audio is the pane's; the frames are borrowed by the screen's
    audio->open(std::move(capture.audio), capture.rate, capture.selection_seconds, std::move(capture.sections),
                capture.selection, capture.captured_at, capture.language);
    capture.audio = {};
    capture.sections = {};
    screen->open(&capture.frames, capture.captured_at, capture.app, capture.screenshot_error, capture.language);

    // A half with nothing to show can't be chosen
    const bool has_audio = audio->has_audio(), has_screen = !capture.frames.empty();
    mode_switch->enable(AUDIO, has_audio);
    mode_switch->enable(SCREEN, has_screen);
    CaptureMode mode = wanted;
    if (mode == CaptureMode::Audio && !has_audio && has_screen) mode = CaptureMode::Screen;
    else if (mode == CaptureMode::Screen && !has_screen && has_audio) mode = CaptureMode::Audio;
    mode_switch->value(mode == CaptureMode::Audio ? AUDIO : SCREEN);
    show_mode();
    // So switching to it shows the text at once
    if (mode == CaptureMode::Audio) screen->read_ahead();

    // A window that's already open is refreshed where it is, not hidden
    // and shown anew, so it keeps its place on the screen. show() then
    // only raises it. Wayland doesn't let an app do that: there it stays
    // behind what covers it.
    win.show();
    // On Windows that isn't enough, e.g. over a fullscreen game
    bring_to_front(win);
}

CaptureMode CaptureWindow::mode() const {
    return mode_switch->value() == AUDIO ? CaptureMode::Audio : CaptureMode::Screen;
}

void CaptureWindow::show_mode(){
    if (mode() == CaptureMode::Audio){
        screen->group()->hide();
        screen->hidden();
        audio->group()->show();
        audio->shown();
    } else {
        // Whatever is playing goes on: Space stops it in either half
        audio->group()->hide();
        screen->group()->show();
        screen->shown();
    }
    fit_to_mode();
    refresh_dots();
    win.redraw();
}

void CaptureWindow::fit_to_mode(){
    const int pane_h = mode() == CaptureMode::Audio ? audio->height() : screen->height();
    const int new_h = win.title_bar_h() + PANE_Y + pane_h + MARGIN;
    if (new_h == win.h()) return;

    // The window doesn't resize, so its size range is set first: a window
    // manager may hold it to the old one
    win.size_range(win.w(), new_h, win.w(), new_h);
    if (!win.shown()){
        win.size(win.w(), new_h);
        return;
    }
    // Grown down, but not past the bottom of the screen: moved up instead,
    // as far as the top
    int sx, sy, sw, sh;
    Fl::screen_work_area(sx, sy, sw, sh, win.screen_num());
    const int title_h = std::max(0, win.decorated_h() - win.h());
    int new_y = win.y();
    if (new_y + new_h > sy + sh) new_y = std::max(sy + title_h, sy + sh - new_h);
    win.resize(win.x(), new_y, win.w(), new_h);
}

void CaptureWindow::refresh_dots(){
    const CaptureMode shown = mode();
    mode_switch->dot(AUDIO, shown != CaptureMode::Audio && !audio->panels().text().empty());
    mode_switch->dot(SCREEN, shown != CaptureMode::Screen && !screen->panels().text().empty());
}

void CaptureWindow::add_to_anki(){
    const bool from_audio = mode() == CaptureMode::Audio;
    LookupPanels& panels = from_audio ? audio->panels() : screen->panels();
    if (panels.text().empty()) return;
    // Space would reach this window, not the card's
    audio->stop_playing();

    CardDraft draft;
    panels.fill(draft);
    draft.source = from_audio ? CardSource::Audio : CardSource::Screen;
    // The line selected on the waveform, which the card window can leave
    // out
    draft.audio = audio->selection();
    draft.rate = audio->rate();
    // A copy, which shares the pictures: more than one card can be made
    // from a capture. The one shown at first is the one the text was read
    // from, or for a line heard, the one of the selection's middle.
    draft.frames = capture.frames;
    draft.screenshot_error = capture.screenshot_error;
    draft.captured_at = capture.captured_at;
    if (!from_audio) draft.frame = screen->frame();
    else if (!draft.audio.empty()) draft.frame = nearest_frame(capture.frames, audio->selection_time());
    else draft.frame = static_cast<int>(capture.frames.size()) - 1;

    if (!card_win) card_win = std::make_unique<CardWindow>(settings);
    // A copy of the capture's own, which a new capture would replace
    card_win->open(std::move(draft), [this, unstash = keeper->unstash, from = opened](const AddedCard& card){
        const bool same = from == opened;
        if (unstash){
            // The box goes with the capture; one replaced meanwhile had
            // what the settings say
            const bool keep = same ? keep_check->value() != 0 : settings.get().general.keep_stashed;
            if (!keep){
                unstash();
                // Gone from the stash, so there's nothing left to keep, but it
                // can be stashed again
                if (same){
                    if (keeper) *keeper = {};
                    refresh_stash();
                }
            }
        }
        show_added(card);
    });
}

void CaptureWindow::refresh_stash(){
    if (keeper && keeper->unstash){
        stash_btn->hide();
        keep_check->show();
    } else {
        keep_check->hide();
        stash_btn->show();
    }
    fit_added_note();
}

void CaptureWindow::stash_line(){
    if (!capture.stash || !keeper || keeper->unstash || !audio->has_audio()) return;

    StashCapture line{.audio = audio->all_audio(), .rate = audio->rate(), .selection_seconds = capture.selection_seconds,
                      .screenshot = nullptr, .screenshot_error = capture.screenshot_error, .app = capture.app,
                      .time = static_cast<std::int64_t>(std::floor(capture.captured_at)), .frames = capture.frames,
                      .precise_time = capture.captured_at, .language = capture.language,
                      .lines = audio->transcribed(), .translations = {}, .selection = audio->to_reopen()};
    // Everything of it that was translated: what was heard, the subtitles'
    // line in its place, and what was read
    const auto add_translations = [&](const std::string& text){
        for (SavedTranslation& translation : translations.all_of(text, capture.language))
            add_translation(line.translations, std::move(translation));
    };
    for (const TranscribedSection& section : line.lines) add_translations(section.transcript.text);
    add_translations(audio->panels().text());
    for (const std::optional<std::string>& text : screen->read_texts())
        if (text) add_translations(*text);

    try {
        // The one taken with the capture is the last, unless it couldn't be
        Image screenshot;
        if (capture.screenshot_error.empty() && !capture.frames.empty()){
            screenshot = capture.frames.back().picture();
            line.screenshot = &screenshot;
            line.frames = line.frames.first(line.frames.size() - 1);
        }
        LineKeeper stashed = capture.stash(line);
        // What it was kept by goes on, e.g. for the next capture it's in
        const auto both = [](const auto& before, const auto& now){
            return [before, now](const TranscribedSection& section){
                before(section);
                now(section);
            };
        };
        if (keeper->transcribed) stashed.transcribed = both(keeper->transcribed, stashed.transcribed);
        if (keeper->deleted) stashed.deleted = both(keeper->deleted, stashed.deleted);
        *keeper = std::move(stashed);
    } catch (const std::exception& e){
        // Modal: waits for OK before returning
        fl_alert("Couldn't stash the line:\n\n%s", e.what());
        return;
    }
    // They just asked to keep it, so a card doesn't take it out again
    // unless they untick it
    keep_check->value(1);
    just_stashed = true;
    refresh_stash();
}

void CaptureWindow::fit_added_note(){
    const Fl_Widget* const right = keep_check->visible() ? static_cast<Fl_Widget*>(keep_check) : stash_btn;
    const int end = right->x() - MARGIN;
    added_note->size(std::max(0, end - added_note->x()), added_note->h());

    // The longest wording that fits, so a long deck name or word doesn't
    // cut its start off. The whole sentence is then the tooltip.
    std::vector<std::string> wordings;
    if (just_stashed) wordings = {"Stashed, to look at later.", "Stashed."};
    else if (!added_deck.empty()){
        if (added_word.empty()){
            wordings = {std::format("Added to your {} deck.", added_deck), std::format("Added to {}.", added_deck),
                        "Added."};
        } else {
            wordings = {std::format("Added. {} is in your {} deck.", added_word, added_deck),
                        std::format("{} is in your {} deck.", added_word, added_deck),
                        std::format("Added {} to {}.", added_word, added_deck), std::format("Added {}.", added_word),
                        "Added."};
        }
    }
    // An inside label is drawn 3 px in from each side
    const int room = added_note->w() - 6;
    fl_font(added_note->labelfont(), added_note->labelsize());
    size_t chosen = 0;
    while (chosen + 1 < wordings.size() && fl_width(wordings[chosen].c_str()) > room) ++chosen;
    added_note->copy_label(wordings.empty() ? "" : label_text(wordings[chosen]).c_str());
    added_note->copy_tooltip(chosen > 0 ? wordings.front().c_str() : nullptr);
    win.redraw();
}

void CaptureWindow::show_added(const AddedCard& card){
    added_word = card.word;
    added_deck = card.deck;
    just_stashed = false;
    fit_added_note();
}

void CaptureWindow::on_close(Fl_Widget*, void* data){
    CaptureWindow* self = static_cast<CaptureWindow*>(data);
    // Escape while transcribing or reading only cancels that
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape){
        if (self->mode() == CaptureMode::Audio && self->audio->busy()){
            self->audio->cancel_and_say();
            return;
        }
        if (self->mode() == CaptureMode::Screen && self->screen->busy()){
            self->screen->cancel();
            self->screen->panels().show_note("Cancelled. Press Enter to read it again.");
            return;
        }
    }

    self->audio->close();
    self->screen->close();
    self->audio->panels().on_translated(nullptr);
    self->screen->panels().on_translated(nullptr);
    self->win.hide();
    stop_bringing_to_front(self->win);
    // Not kept any longer than it's needed
    self->capture = {};
    self->keeper.reset();
}
