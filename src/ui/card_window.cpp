#include "ui/card_window.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <format>
#include <functional>
#include <initializer_list>
#include <memory>
#include <thread>
#include <utility>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>

#include "core/anki_connect.h"
#include "core/anki_fields.h"
#include "core/audio_decode.h"
#include "core/card_format.h"
#include "core/clip_player.h"
#include "core/kodama_note_type.h"
#include "core/local_time.h"
#include "core/lookup_text.h"
#include "core/loudness.h"
#include "core/media_encoding.h"
#include "core/settings.h"
#include "core/word_audio.h"
#include "ui/clip_wave.h"
#include "ui/clipboard_input.h"
#include "ui/crop_view.h"
#include "ui/frame_strip.h"
#include "ui/jisho_format.h"
#include "ui/label_text.h"
#include "ui/settings_store.h"
#include "ui/theme.h"
#include "ui/window_place.h"
#include "ui/wrapped_text.h"

static constexpr int MARGIN = 16;
// The labels' column, left of the fields
static constexpr int LABEL_W = 80;
static constexpr int ROW_GAP = 8;
// The word is bigger and bold, and its row a bit taller
static constexpr int WORD_H = 36, WORD_W = 200, WORD_SIZE = 20;
static constexpr int READING_SIZE = 16;
// The pitch accent's row, under the word: tall enough for the line over
// and under the reading
static constexpr int PITCH_H = 36;
// WrappedText's own padding, left of its text, which the pitch's drawing
// is moved left by so it lines up with the fields
static constexpr int PITCH_PAD = 6;
static constexpr int PLAY_W = 36;
// Right of the reading: the word's audio, or "Looking..." in its place
static constexpr int WORD_AUDIO_W = 80;
// Seconds after the word or reading was last typed in before its audio is
// fetched again, so it isn't for each letter
static constexpr double WORD_SETTLE = 0.7;
static constexpr int LENGTH_W = 56;
static constexpr int CHECK_W = 110;
static constexpr int BTN_W = 90, ADD_W = 110, BTN_H = 30;
static constexpr int CROP_H = 330;
// The white bar at the bottom with where the card goes and the buttons
static constexpr int FOOTER_H = 54;
// FLTK's symbols, drawn in the label's colour
static constexpr const char* PLAY_SYMBOL = "@>";
static constexpr const char* STOP_SYMBOL = "@-3square";
// Seconds between checks for the end of the audio while it plays
static constexpr double PLAY_TICK = 0.1;

// Pictures on cards are no taller than this, which keeps the collection
// small and is plenty on a phone
static constexpr int PICTURE_MAX_H = 480;
// Every card the app adds gets it, so they can be found in Anki
static constexpr const char* TAG = "kodama";

// What to ask when Anki refuses note as a duplicate: which card it has
// already, where, since when, and with what sentence, so it's clear
// whether this one is worth adding too. Anki only says it's a duplicate.
static std::string duplicate_question(const AnkiNote& note, const CardTarget& target){
    static constexpr const char* ADD_TOO = "Add this one anyway?";
    std::string first_field, value;
    try {
        // What Anki compares
        const std::vector<std::string> names = anki_model_field_names(note.model);
        if (!names.empty()) first_field = names.front();
        for (const auto& [name, html] : note.fields)
            if (name == first_field) value = html;
        const std::vector<AnkiNoteInfo> found = first_field.empty() ? std::vector<AnkiNoteInfo>{}
            : anki_find_notes(anki_field_search(note.model, first_field, value));

        if (!found.empty()){
            const AnkiNoteInfo& old = found.front();
            std::string decks;
            for (const std::string& deck : old.decks) decks += (decks.empty() ? "" : ", ") + deck;
            std::string added = format_time(local_time(old.id / 1000), "%d %b %Y");
            if (added.starts_with('0')) added.erase(0, 1);
            std::string sentence;
            for (const auto& [name, html] : old.fields)
                if (!target.sentence_field.empty() && name == target.sentence_field) sentence = html_to_text(html);

            const std::string word = html_to_text(value);
            std::string question = found.size() == 1
                ? std::format("You already have a card for {}", word)
                : std::format("You already have {} cards for {}. The first is", found.size(), word);
            if (!decks.empty()) question += std::format(" in {}", decks);
            question += std::format(", added on {}", added);
            question += sentence.empty() ? "." : std::format(", with the sentence:\n\n{}", sentence);
            return question + "\n\n" + ADD_TOO;
        }
    } catch (const std::exception&){
        // Asked without the card, then
    }
    if (!value.empty())
        return std::format("You already have a card for {}.\n\n{}", html_to_text(value), ADD_TOO);
    return std::format("Anki already has a card like this one: the first field of its note is the same.\n\n{}",
                       ADD_TOO);
}

// The name of the note type's first field if note has nothing for it, which
// Anki refuses. Empty if it has something. Throws like anki_connect.h.
static std::string empty_first_field(const AnkiNote& note){
    const std::vector<std::string> names = anki_model_field_names(note.model);
    if (names.empty()) return {};
    for (const auto& [name, html] : note.fields){
        if (name != names.front()) continue;
        // A picture counts too, though it has no text
        if (html.find("<img") != std::string::npos || !trimmed_text(html_to_text(html)).empty()) return {};
    }
    return names.front();
}

// Behind all the rest, the size of the window, drawing nothing: it has the
// keyboard focus when no field has it, as when the window opens, and Space
// then plays the audio. In a field Space types a space, since the field
// takes the key first. A click on nothing else takes the focus out of a
// field, so Space plays again.
class Backdrop : public Fl_Widget {
public:
    Backdrop(int x, int y, int w, int h, std::function<void()> space)
        : Fl_Widget(x, y, w, h), space(std::move(space)){}

    void draw() override {}

    int handle(int event) override {
        switch (event){
        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;
        case FL_PUSH:
            take_focus();
            return 1;
        case FL_KEYBOARD:
            if (Fl::event_key() == ' ' && !Fl::event_state(FL_SHIFT | FL_CTRL | FL_ALT | FL_META)){
                space();
                return 1;
            }
            // Tab to the fields, Escape and the shortcuts go to the window
            return 0;
        default:
            return 0;
        }
    }

private:
    std::function<void()> space;
};

// A label on the left, in grey, at the field's first line
static Fl_Box* label(int y, int h, const char* text){
    Fl_Box* box = new Fl_Box(MARGIN, y, LABEL_W, h, text);
    box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    box->labelsize(13);
    box->labelcolor(DIM);
    return box;
}

CardWindow::CardWindow(SettingsStore& settings) : settings(settings){
    // win is the current group here, like in MainWindow
    const int field_x = MARGIN + LABEL_W, field_w = win.w() - field_x - MARGIN;
    const int field_right = field_x + field_w;
    int y = MARGIN;

    // First, so it's behind the rest and only gets the clicks they don't
    // take. Its height is set once the rest is placed.
    backdrop = new Backdrop(0, 0, win.w(), win.h(), [this]{ on_play(play_btn, this); });

    const auto add_field = [&](const char* name, int lines){
        label(y, PILL_H, name);
        auto* input = new ClipboardInput(field_x, y, field_w, lines == 1 ? PILL_H : 8 + lines * 20);
        if (lines > 1) input->type(FL_MULTILINE_INPUT_WRAP);
        y += input->h() + ROW_GAP;
        return input;
    };

    // The word, big and bold, and its reading beside it, like a
    // dictionary's headword
    label(y, WORD_H, "Word");
    word_input = new ClipboardInput(field_x, y, WORD_W, WORD_H);
    word_input->textfont(FL_HELVETICA_BOLD);
    word_input->textsize(WORD_SIZE);
    const int reading_x = field_x + WORD_W + ROW_GAP;
    // Its width is set by open(), which leaves room for the word's audio
    // when there's a source for it
    reading_input = new ClipboardInput(reading_x, y, field_right - reading_x, WORD_H);
    reading_input->textsize(READING_SIZE);
    reading_input->tooltip("The reading");
    // The word's audio is fetched again for what's typed
    for (ClipboardInput* input : {word_input, reading_input}){
        input->when(FL_WHEN_CHANGED);
        input->callback(on_word_edited, this);
    }

    // The word's audio, right of the reading
    const int word_audio_x = field_right - WORD_AUDIO_W, pill_y = y + (WORD_H - PILL_H) / 2;
    word_audio_info = new Fl_Box(word_audio_x, pill_y, WORD_AUDIO_W, PILL_H);
    word_audio_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    word_audio_info->labelsize(13);
    word_audio_info->labelcolor(DIM);
    word_play_btn = new Fl_Button(word_audio_x, pill_y, PLAY_W, PILL_H, PLAY_SYMBOL);
    word_play_btn->box(FL_ROUND_UP_BOX);
    word_play_btn->labelcolor(DENIM);
    word_play_btn->labelsize(12);
    word_play_btn->clear_visible_focus();
    word_play_btn->callback(on_word_play, this);
    word_audio_check = new Fl_Check_Button(word_audio_x + PLAY_W + 8, pill_y, WORD_AUDIO_W - PLAY_W - 8, PILL_H);
    word_audio_check->clear_visible_focus();
    word_audio_check->tooltip("Whether the card gets the word's audio");
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{word_audio_info, word_play_btn, word_audio_check}) w->hide();
    y += WORD_H + ROW_GAP;

    // The reading drawn with where its pitch falls, as the lookups draw it,
    // and the box to tick, like the audio's; or "None" in their place
    pitch_label = label(y, PITCH_H, "Pitch");
    const int pitch_check_x = field_right - CHECK_W;
    pitch_info = new Fl_Box(field_x, y, pitch_check_x - field_x, PITCH_H);
    pitch_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    pitch_info->labelcolor(DIM);
    // Moved down to the middle of the row once it's as tall as its text
    pitch_view = new WrappedText(field_x - PITCH_PAD, y, pitch_check_x - field_x);
    pitch_view->color(win.color());
    pitch_view->tooltip("Where the reading's pitch falls, from Kanjium: a line over the morae said high and under "
                        "the ones said low. The number is the mora the pitch drops after, 0 for none.");
    pitch_check = new Fl_Check_Button(pitch_check_x + 12, y + (PITCH_H - PILL_H) / 2, CHECK_W - 12, PILL_H,
                                      "On the card");
    pitch_check->clear_visible_focus();
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{pitch_view, pitch_check}) w->hide();
    y += PITCH_H + ROW_GAP;

    // How the word is often read in compounds, and the box to tick. Hidden,
    // and in the meaning's place, until a card has one: show_compound()
    // then moves what's under it down.
    compound_label = label(y, PILL_H, "Compounds");
    compound_info = new Fl_Box(field_x, y, pitch_check_x - field_x, PILL_H);
    compound_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    compound_info->tooltip("How the word is often read as the end of a compound, going by those in the dictionary. "
                           "It isn't always: listen to the line.");
    compound_check = new Fl_Check_Button(pitch_check_x + 12, y, CHECK_W - 12, PILL_H, "On the card");
    compound_check->clear_visible_focus();
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{compound_label, compound_info, compound_check}) w->hide();

    meaning_input = add_field("Meaning", 4);
    sentence_input = add_field("Sentence", 2);
    highlight_input = add_field("Highlight", 1);
    highlight_input->tooltip("The part of the sentence to show bigger and in color, as it's written there");

    // The button to hear it, the clip drawn small, how long it is and the
    // box to tick; or "None" in their place
    label(y, PILL_H, "Audio");
    audio_info = new Fl_Box(field_x, y, field_w, PILL_H);
    audio_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    audio_info->labelcolor(DIM);
    play_btn = new Fl_Button(field_x, y, PLAY_W, PILL_H, PLAY_SYMBOL);
    play_btn->box(FL_ROUND_UP_BOX);
    play_btn->labelcolor(DENIM);
    play_btn->labelsize(12);
    play_btn->clear_visible_focus();
    play_btn->tooltip("Hear the audio the card gets (Space)");
    play_btn->callback(on_play, this);
    const int check_x = field_right - CHECK_W, length_x = check_x - LENGTH_W;
    const int wave_x = field_x + PLAY_W + ROW_GAP + 4;
    clip_wave = new ClipWave(wave_x, y + 3, length_x - ROW_GAP - wave_x, PILL_H - 6);
    audio_length = new Fl_Box(length_x, y, LENGTH_W, PILL_H);
    audio_length->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
    audio_length->labelsize(13);
    audio_length->labelcolor(DIM);
    audio_check = new Fl_Check_Button(check_x + 12, y, CHECK_W - 12, PILL_H, "On the card");
    audio_check->clear_visible_focus();
    audio_check->tooltip("Whether the card gets the line selected on the capture window's waveform. "
                         "Select another there and add the card again to change it.");
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{play_btn, clip_wave, audio_length, audio_check}) w->hide();
    y += PILL_H + ROW_GAP;

    label(y, PILL_H, "Picture");
    crop_view = new CropView(field_x, y, field_w, CROP_H);
    // Out of a field once the crop is moved, like a click on nothing
    crop_view->on_change([this]{ backdrop->take_focus(); });
    y += CROP_H + ROW_GAP;

    // Hidden until there's more than one to pick from. What's under it is
    // where it is without it, and moved down when it's shown.
    frame_strip = new FrameStrip(field_x, y, field_w, FrameStrip::HEIGHT);
    frame_strip->tooltip("Screenshots taken every few seconds while the line played. Click one to use it instead.");
    frame_strip->on_pick([this](int index){
        // The next one is cropped the same
        save_crop();
        show_frame(index);
        backdrop->take_focus();
    });
    frame_strip->hide();
    y += MARGIN - ROW_GAP;

    // A white bar, its top edge a line, under all the rest
    auto* footer = new Fl_Box(0, y, win.w(), FOOTER_H);
    footer->box(FL_FLAT_BOX);
    footer->color(SURFACE);
    new BlendBox(0, y, win.w(), 1, LINE, SURFACE, 0.5f);

    const int buttons_y = y + (FOOTER_H - BTN_H) / 2;
    const int add_x = win.w() - MARGIN - ADD_W, cancel_x = add_x - ROW_GAP - BTN_W;
    destination = new Fl_Box(MARGIN, buttons_y, cancel_x - 2 * MARGIN, BTN_H);
    destination->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    destination->labelsize(13);
    destination->labelcolor(DIM);

    auto* cancel_btn = new Fl_Button(cancel_x, buttons_y, BTN_W, BTN_H, "Cancel");
    cancel_btn->box(FL_ROUND_UP_BOX);
    cancel_btn->clear_visible_focus();
    cancel_btn->callback(on_close, this);

    add_btn = new Fl_Button(add_x, buttons_y, ADD_W, BTN_H, "Add card");
    add_btn->box(FL_ROUND_UP_BOX);
    main_button(add_btn);
    add_btn->clear_visible_focus();
    add_btn->tooltip("Add the card to Anki (Ctrl+Enter)");
    add_btn->shortcut(FL_CTRL | FL_Enter);
    add_btn->callback(on_add, this);
    y += FOOTER_H;
    backdrop->size(win.w(), y);

    // No resizable() on purpose: FLTK then keeps the window at a fixed
    // size, which also makes tiling window managers float it
    win.end();
    win.size(win.w(), y);
    win.add_title_bar();
    win.callback(on_close, this);
    remember_place(win, settings, &WindowPlaces::card);

    // E.g. the deck chosen while the card waits, as the window says to
    settings_listener = settings.add_listener([this]{
        if (!win.shown()) return;
        refresh_destination();
        refresh_pitch();
        refresh_compound();
    });
}

CardWindow::~CardWindow(){
    settings.remove_listener(settings_listener);
    Fl::remove_timeout(on_play_tick, this);
    Fl::remove_timeout(on_word_settled, this);
}

void CardWindow::open(CardDraft new_draft, std::function<void(const AddedCard&)> new_on_added){
    // What plays is the card there was
    stop_playing();
    draft = std::move(new_draft);
    // Here rather than when it's added, so Play has it as the card will.
    // The stash keeps the line as it was recorded.
    if (settings.get().anki.even_loudness) normalize_loudness(draft.audio, draft.rate);
    on_added = std::move(new_on_added);
    // Its row goes before the ones above it do, and comes after them
    if (draft.compound.empty()) show_compound(false);
    show_readings(has_card_part(draft.language, CardPart::Reading));
    if (!draft.compound.empty()) show_compound(true);
    word_input->value(draft.word.c_str());
    reading_input->value(draft.reading.c_str());
    // On the card unless it's unticked, like the audio
    pitch_check->value(1);
    refresh_pitch();
    compound_check->value(1);
    refresh_compound();
    meaning_input->value(draft.meaning.c_str());
    meaning_input->tooltip(draft.glossary_html.empty() ? nullptr
        : "Left as it is, the card gets the dictionary's whole entry, with its example sentences.\n"
          "Edit it and the card gets what's typed here instead.");
    sentence_input->value(draft.sentence.c_str());
    highlight_input->value(draft.highlight.c_str());
    fetch_word_audio();

    const std::initializer_list<Fl_Widget*> clip_widgets{play_btn, clip_wave, audio_length, audio_check};
    if (draft.audio.empty()){
        audio_info->copy_label("None");
        audio_info->show();
        for (Fl_Widget* w : clip_widgets) w->hide();
    } else {
        clip_wave->samples(draft.audio);
        audio_length->copy_label(std::format("{:.1f} s", static_cast<double>(draft.audio.size()) / draft.rate).c_str());
        // A card of what was heard has it; one of the screen as the last
        // did, since a game without voices only has music to give
        audio_check->value(draft.source == CardSource::Audio || settings.get().anki.screen_card_audio);
        audio_info->hide();
        for (Fl_Widget* w : clip_widgets) w->show();
    }

    frame_strip->frames(&draft.frames, draft.captured_at, draft.frame);
    show_strip(draft.frames.size() > 1);
    show_frame(draft.frame);
    refresh_destination();

    // Wayland doesn't let an app raise a window that's already shown, but
    // a window that's shown anew comes up in front, with the focus
    if (win.shown()) win.hide();
    win.show();
    // Not a field, so Space plays the audio
    backdrop->take_focus();
}

void CardWindow::refresh_destination(){
    const CardTarget& target = card_target(settings.get(), draft.language);
    if (target.deck.empty() || target.note_type.empty()){
        // Settings > Anki shows the ones of the language being learnt
        const bool other = draft.language != settings.get().general.language;
        destination->copy_label(other
            ? std::format("Switch to {} and choose a deck in Settings > Anki first.", language_info(draft.language).name).c_str()
            : "Choose a deck and note type in Settings > Anki first.");
        destination->labelcolor(ERROR_RED);
        add_btn->deactivate();
    } else if (target.note_type == language_info(draft.language).note_type && target.word_field == kodama_field(CardPart::Word)
               && trimmed_text(word_input->value()).empty()){
        // Said before it's pressed. add() checks it for every note type.
        destination->copy_label("Type the card's word first: Anki needs one.");
        destination->labelcolor(ERROR_RED);
        add_btn->activate();
    } else {
        destination->copy_label(std::format("Goes to {}, as a {} card", label_text(target.deck),
                                            label_text(target.note_type)).c_str());
        destination->labelcolor(DIM);
        add_btn->activate();
    }
    destination->redraw();
}

// What a fetch is found under in word_audio_found: where it looked, and
// for what
static std::string fetch_key(const WordAudioSources& sources, const std::string& word, const std::string& reading,
                             const std::string& other_spelling){
    // Separated by a character none of them has
    return std::format("{}\n{}\n{}\n{}\n{}", sources.url, sources.jpod101, word, reading, other_spelling);
}

// The dictionary's spelling of the word, when what's typed is the same word
// in kana, e.g. 頂戴 when 頂戴 (ちょうだい) was changed to ちょうだい: the
// sources may only have it under that. Empty otherwise.
static std::string dictionary_spelling(const CardDraft& draft, const std::string& word, const std::string& reading){
    const std::string& said = reading.empty() ? word : reading;
    const std::string& draft_said = draft.reading.empty() ? draft.word : draft.reading;
    if (draft.word.empty() || word == draft.word || word != said || said != draft_said) return {};
    return draft.word;
}

// A fetch's result, handed from its thread to on_word_audio_fetched()
struct WordAudioFetched {
    CardWindow* window;
    unsigned fetch;
    std::string key;
    WordAudioResult result;
};

void CardWindow::fetch_word_audio(){
    Fl::remove_timeout(on_word_settled, this);
    const AnkiSettings& anki = settings.get().anki;
    const WordAudioSources sources{.url = anki.word_audio_url, .jpod101 = anki.word_audio_jpod101};
    const std::string word = word_input->value(), reading = reading_input->value();
    if (word_audio && sources == word_audio_sources && word == word_audio_word && reading == word_audio_reading) return;

    if (playing_word) stop_playing();
    word_audio_sources = sources;
    word_audio_word = word;
    word_audio_reading = reading;
    word_audio = nullptr;
    word_samples = {};
    // A newer fetch, or none: what one still running finds isn't shown
    const unsigned fetch = ++word_audio_fetch;

    // With nowhere to look, or no field to put it in, the reading has the
    // room
    const bool wanted = readings_shown && sources.any() && !card_target(settings.get(), draft.language).word_audio_field.empty();
    const int reading_right = wanted ? word_audio_info->x() - ROW_GAP : word_audio_info->x() + WORD_AUDIO_W;
    if (reading_input->x() + reading_input->w() != reading_right){
        reading_input->size(reading_right - reading_input->x(), reading_input->h());
        win.redraw();
    }
    if (!wanted || (word.empty() && reading.empty())){
        for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{word_audio_info, word_play_btn, word_audio_check}) w->hide();
        if (wanted){
            word_audio_info->copy_label("No word");
            word_audio_info->tooltip(nullptr);
            word_audio_info->show();
        }
        return;
    }

    const std::string other_spelling = dictionary_spelling(draft, word, reading);
    std::string key = fetch_key(sources, word, reading, other_spelling);
    if (const auto found = word_audio_found.find(key); found != word_audio_found.end()){
        word_audio = found->second;
        show_word_audio();
        return;
    }
    show_word_audio();
    // Can take seconds, from a server far away, so it's done on a thread
    // that only hands its result back. Nothing waits for it.
    std::thread([this, fetch, key = std::move(key), sources, word, reading, other_spelling]{
        auto* fetched = new WordAudioFetched{this, fetch, key, ::fetch_word_audio(sources, word, reading, other_spelling)};
        Fl::awake(on_word_audio_fetched, fetched);
    }).detach();
}

void CardWindow::on_word_audio_fetched(void* data){
    // unique_ptr so it's deleted when this returns
    std::unique_ptr<WordAudioFetched> fetched(static_cast<WordAudioFetched*>(data));
    CardWindow* self = fetched->window;
    auto result = std::make_shared<const WordAudioResult>(std::move(fetched->result));
    // Kept even if it's no longer wanted, unless a source couldn't be
    // reached, which may only be for now
    if (result->audio || result->error.empty()) self->word_audio_found[fetched->key] = result;
    if (fetched->fetch != self->word_audio_fetch) return;
    self->word_audio = std::move(result);
    self->show_word_audio();
}

void CardWindow::show_word_audio(){
    const std::initializer_list<Fl_Widget*> found{word_play_btn, word_audio_check};
    if (word_audio && word_audio->audio){
        word_audio_info->hide();
        word_play_btn->copy_tooltip(word_audio->found_as.empty()
                                        ? std::format("Hear the word, from {}", word_audio->audio->source).c_str()
                                        : std::format("Hear the word, from {}, where it's under {}", word_audio->audio->source,
                                                      word_audio->found_as).c_str());
        word_audio_check->value(1);
        for (Fl_Widget* w : found) w->show();
    } else {
        for (Fl_Widget* w : found) w->hide();
        if (!word_audio){
            word_audio_info->copy_label("Looking...");
            word_audio_info->labelcolor(DIM);
            word_audio_info->tooltip("Looking for the word's audio");
        } else if (!word_audio->error.empty()){
            word_audio_info->copy_label("Failed");
            word_audio_info->labelcolor(ERROR_RED);
            word_audio_info->copy_tooltip(std::format("Couldn't look for the word's audio:\n{}", word_audio->error).c_str());
        } else {
            word_audio_info->copy_label("No audio");
            word_audio_info->labelcolor(DIM);
            word_audio_info->tooltip("The sources in Settings > Anki have no audio of this word, as it's written "
                                     "here. A word written in kana may be there in kanji.");
        }
        word_audio_info->show();
    }
    word_audio_info->redraw();
}

const WordAudio* CardWindow::word_audio_for_card() const {
    if (!word_audio || !word_audio->audio || !word_audio_check->value()) return nullptr;
    // Found for what was typed before: not this word
    if (word_audio_word != word_input->value() || word_audio_reading != reading_input->value()) return nullptr;
    return &*word_audio->audio;
}

void CardWindow::on_word_edited(Fl_Widget*, void* data){
    // The pitch is drawn on the reading as it's typed, at once: it's quick
    static_cast<CardWindow*>(data)->refresh_pitch();
    static_cast<CardWindow*>(data)->refresh_compound();
    static_cast<CardWindow*>(data)->refresh_destination();
    Fl::remove_timeout(on_word_settled, data);
    Fl::add_timeout(WORD_SETTLE, on_word_settled, data);
}

std::vector<PitchAccent> CardWindow::fitting_pitch_accents() const {
    const std::string word = word_input->value(), reading = reading_input->value();
    const size_t morae = split_morae(reading.empty() ? word : reading).size();
    std::vector<PitchAccent> fitting;
    for (const PitchAccent& accent : draft.pitch_accents)
        if (!pitch_pattern(morae, accent.downstep).empty()) fitting.push_back(accent);
    return fitting;
}

void CardWindow::refresh_pitch(){
    if (!readings_shown) return;
    const std::vector<PitchAccent> accents = fitting_pitch_accents();
    if (accents.empty()){
        pitch_view->hide();
        pitch_check->hide();
        pitch_info->copy_label(draft.pitch_accents.empty() ? "None" : "None for this reading");
        pitch_info->show();
    } else {
        const std::string word = word_input->value(), reading = reading_input->value();
        pitch_info->hide();
        pitch_view->text(format_pitch(reading.empty() ? word : reading, accents));
        // In the middle of the row, now it's as tall as its text
        pitch_view->position(pitch_view->x(), pitch_info->y() + (pitch_info->h() - pitch_view->h()) / 2);
        pitch_view->show();
        pitch_check->show();
        // Nowhere for it to go: shown, but it can't be ticked
        const bool has_field = !card_target(settings.get(), draft.language).pitch_accent_field.empty();
        if (has_field) pitch_check->activate();
        else pitch_check->deactivate();
        pitch_check->copy_tooltip(has_field ? "Whether the card gets the reading drawn with its pitch"
                                            : "Settings > Anki has no field for the pitch accent");
    }
    win.redraw();
}

bool CardWindow::compound_fits() const {
    return draft.word == word_input->value() && draft.reading == reading_input->value();
}

void CardWindow::refresh_compound(){
    if (!compound_shown) return;
    if (!compound_fits()){
        compound_info->copy_label("None for this word");
        compound_info->labelcolor(DIM);
        compound_check->hide();
    } else {
        std::string text = "Often " + draft.compound.reading;
        for (size_t i = 0; i < draft.compound.examples.size(); ++i)
            text += (i > 0 ? ", " : ": ") + draft.compound.examples[i];
        compound_info->copy_label(text.c_str());
        compound_info->labelcolor(INK);
        compound_check->show();
        // As for the pitch
        const bool has_field = !card_target(settings.get(), draft.language).compounds_field.empty();
        if (has_field) compound_check->activate();
        else compound_check->deactivate();
        compound_check->copy_tooltip(has_field ? "Whether the card says how the word is often read in compounds"
                                               : "Settings > Anki has no field for readings in compounds");
    }
    win.redraw();
}

void CardWindow::on_word_settled(void* data){
    static_cast<CardWindow*>(data)->fetch_word_audio();
}

void CardWindow::show_frame(int index){
    // Let go of the one there was before it's replaced
    crop_view->image(nullptr);
    screenshot = {};
    std::string error = draft.screenshot_error.empty() ? "No screenshot was taken" : draft.screenshot_error;
    if (index >= 0 && index < static_cast<int>(draft.frames.size())){
        try {
            screenshot = draft.frames[static_cast<size_t>(index)].picture();
        } catch (const std::exception& e){
            error = e.what();
        }
    }
    crop_view->image(screenshot.empty() ? nullptr : &screenshot);
    if (screenshot.empty()) crop_view->copy_tooltip(error.c_str());
    else crop_view->tooltip("Drag to choose the part of the screenshot to keep.\nHold Shift to keep its shape.");
    restore_crop();
}

void CardWindow::show_strip(bool show){
    if (show) frame_strip->show();
    else frame_strip->hide();
    if (show == strip_shown) return;
    strip_shown = show;
    // The buttons under it move down to make room, or back up
    make_room(frame_strip->y(), (show ? 1 : -1) * (FrameStrip::HEIGHT + ROW_GAP), frame_strip);
}

void CardWindow::show_readings(bool show){
    if (show == readings_shown) return;
    readings_shown = show;

    // Right of the word, which gets the whole row without them
    const int row_right = word_audio_info->x() + WORD_AUDIO_W;
    word_input->size(show ? WORD_W : row_right - word_input->x(), word_input->h());
    if (show) reading_input->show();
    else reading_input->hide();
    // Under it, the pitch. fetch_word_audio() and refresh_pitch() show
    // what else there is.
    if (show) pitch_label->show();
    else for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{pitch_label, pitch_info, pitch_view, pitch_check,
                                                               word_audio_info, word_play_btn, word_audio_check}) w->hide();
    const int under = pitch_label->y() + PITCH_H + ROW_GAP;
    make_room(show ? pitch_label->y() : under, (show ? 1 : -1) * (PITCH_H + ROW_GAP), nullptr);
}

void CardWindow::show_compound(bool show){
    if (show == compound_shown) return;
    compound_shown = show;
    for (Fl_Widget* w : std::initializer_list<Fl_Widget*>{compound_label, compound_info, compound_check}){
        if (show) w->show();
        else w->hide();
    }
    make_room(compound_label->y(), (show ? 1 : -1) * (PILL_H + ROW_GAP), nullptr);
}

void CardWindow::make_room(int from_y, int dy, const Fl_Widget* except){
    const std::initializer_list<const Fl_Widget*> fixed_rows{pitch_label, pitch_info, pitch_view, pitch_check,
                                                             compound_label, compound_info, compound_check};
    for (int i = 0; i < win.children(); ++i){
        Fl_Widget* child = win.child(i);
        // The pitch's and the compounds' rows keep their places while
        // they're hidden
        if (child == except || std::ranges::find(fixed_rows, child) != fixed_rows.end()) continue;
        if (child->y() >= from_y) child->position(child->x(), child->y() + dy);
    }
    // The window doesn't resize, so its size range is set first: a window
    // manager may hold it to the old one
    const int new_h = win.h() + dy;
    win.size_range(win.w(), new_h, win.w(), new_h);
    win.size(win.w(), new_h);
    backdrop->size(backdrop->w(), backdrop->h() + dy);
    win.redraw();
}

void CardWindow::restore_crop(){
    const AnkiSettings& anki = settings.get().anki;
    if (screenshot.empty() || anki.crop_w <= 0) return;
    const double w = screenshot.width, h = screenshot.height;
    crop_view->crop({static_cast<int>(std::lround(anki.crop_x * w)), static_cast<int>(std::lround(anki.crop_y * h)),
                     static_cast<int>(std::lround(anki.crop_w * w)), static_cast<int>(std::lround(anki.crop_h * h))});
}

void CardWindow::save_crop(){
    if (screenshot.empty()) return;
    const Rect r = crop_view->crop();
    const double w = screenshot.width, h = screenshot.height;
    settings.update([&](Settings& s){
        s.anki.crop_x = r.x / w;
        s.anki.crop_y = r.y / h;
        s.anki.crop_w = r.w / w;
        s.anki.crop_h = r.h / h;
    });
}

void CardWindow::on_add(Fl_Widget*, void* data){
    static_cast<CardWindow*>(data)->add();
}

void CardWindow::add(){
    const AnkiSettings& anki = settings.get().anki;
    // Copies: the settings can change while a question below waits
    const CardTarget target = card_target(settings.get(), draft.language);
    const char* const own_note_type = language_info(draft.language).note_type;
    CardContent card{.word = word_input->value(), .reading = reading_input->value(), .pitch_accents = {},
                     .meaning = meaning_input->value(), .glossary_html = {}, .sentence = sentence_input->value(),
                     .highlight = highlight_input->value(), .audio_file = {}, .picture_file = {},
                     .word_audio_file = {}};
    // Left as the dictionary gave it, the card gets the dictionary's whole
    // entry. Edited, it gets what's typed: the entry can't be edited as
    // text.
    if (card.meaning == draft.meaning) card.glossary_html = draft.glossary_html;
    // The pitch as it's drawn, if it's ticked
    if (pitch_check->visible() && pitch_check->active() && pitch_check->value())
        card.pitch_accents = fitting_pitch_accents();
    if (compound_shown && compound_fits() && compound_check->active() && compound_check->value())
        card.compound = draft.compound;

    // Named by the time, so they don't replace another card's in Anki's
    // media folder
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    try {
        // Quick, since Anki is on this machine, but the files take a
        // moment to send
        win.cursor(FL_CURSOR_WAIT);
        Fl::flush();
        // The first card of the app's own note type adds it to Anki
        if (target.note_type == own_note_type) ensure_kodama_note_type(draft.language);

        // Held, since a fetch can replace word_audio while a question
        // below waits
        const std::shared_ptr<const WordAudioResult> held = word_audio;
        const WordAudio* word_audio_file = target.word_audio_field.empty() ? nullptr : word_audio_for_card();
        // The app's own note type, added before there was word audio, pitch
        // accent or readings in compounds, has no field for them until the user says, since
        // adding one means a one-way sync
        std::vector<CardPart> wanted;
        if (word_audio_file && target.word_audio_field == KODAMA_WORD_AUDIO_FIELD) wanted.push_back(CardPart::WordAudio);
        if (!card.pitch_accents.empty() && target.pitch_accent_field == KODAMA_PITCH_ACCENT_FIELD)
            wanted.push_back(CardPart::PitchAccent);
        if (!card.compound.empty() && target.compounds_field == KODAMA_COMPOUNDS_FIELD)
            wanted.push_back(CardPart::Compounds);
        const std::vector<CardPart> missing = target.note_type == KODAMA_NOTE_TYPE && !wanted.empty()
            ? missing_kodama_fields(wanted) : std::vector<CardPart>{};
        if (!missing.empty()){
            const bool several = missing.size() > 1;
            // "the word's audio, pitch accent and reading in compounds"
            std::string what = "the word's ", had;
            for (size_t i = 0; i < missing.size(); ++i){
                const char* between = i == 0 ? "" : i + 1 == missing.size() ? " and " : ", ";
                const auto [one, many] = missing[i] == CardPart::WordAudio ? std::pair{"audio", "word audio"}
                                       : missing[i] == CardPart::PitchAccent ? std::pair{"pitch accent", "pitch accents"}
                                       : std::pair{"reading in compounds", "readings in compounds"};
                what += std::string(between) + one;
                had += std::string(between) + many;
            }
            const std::string question = std::format(
                "The Kodama note type in Anki has no field for {} yet: it was added before Kodama had {}.\n\n"
                "Adding {} changes the note type, so Anki's next sync will be a one-way sync, which replaces "
                "either this collection or the one on AnkiWeb. If another device has reviews this computer "
                "hasn't, sync that one first.\n\n"
                "Add {} now? If not, this card goes without {}. Settings > Anki can leave {} off the cards.",
                what, had, several ? "the fields" : "the field", several ? "them" : "it", what, several ? "them" : "it");
            win.cursor(FL_CURSOR_DEFAULT);
            const int choice = fl_choice("%s", "Not now", several ? "Add the Fields" : "Add the Field", nullptr,
                                         question.c_str());
            win.cursor(FL_CURSOR_WAIT);
            Fl::flush();
            if (choice == 1){
                add_kodama_fields(missing);
            } else {
                for (CardPart part : missing){
                    if (part == CardPart::WordAudio) word_audio_file = nullptr;
                    if (part == CardPart::PitchAccent) card.pitch_accents.clear();
                    if (part == CardPart::Compounds) card.compound = {};
                }
            }
        }

        // Named by what it is, so a word's audio is stored once
        if (word_audio_file) card.word_audio_file = word_audio_filename(*word_audio_file);
        if (!target.audio_field.empty() && !draft.audio.empty() && audio_check->value())
            card.audio_file = std::format("{}_{}.wav", TAG, stamp);
        if (!target.picture_field.empty() && !screenshot.empty()) card.picture_file = std::format("{}_{}.jpg", TAG, stamp);
        const AnkiNote note{.deck = target.deck, .model = target.note_type, .fields = format_card(card, target), .tags = {TAG}};

        // Anki takes no note whose first field is empty, e.g. the Kodama
        // note type's without a word. Said here, with what to do, since
        // Anki only says that the note is empty.
        if (const std::string first = empty_first_field(note); !first.empty()){
            win.cursor(FL_CURSOR_DEFAULT);
            const bool is_word = first == target.word_field;
            fl_alert("%s", label_text(is_word
                ? std::format("Anki needs the card's word: it's the first field of the {} note type, which can't be "
                              "empty.\n\nType it in Word, then add the card again.", target.note_type)
                : std::format("Nothing on this card goes in {}, the first field of the {} note type, and Anki doesn't "
                              "take a card where that's empty.\n\nSettings > Anki says what goes in each field.",
                              first, target.note_type)).c_str());
            if (is_word) word_input->take_focus();
            return;
        }

        // Stored first, so the note can show them. If the note is then
        // refused, they stay in the media folder unused until Anki's Check
        // Media removes them.
        if (!card.word_audio_file.empty()) anki_store_media(card.word_audio_file, word_audio_file->data);
        if (!card.audio_file.empty()) anki_store_media(card.audio_file, encode_wav(draft.audio, draft.rate));
        if (!card.picture_file.empty()){
            const Image picture = shrink_to_height(crop(screenshot, crop_view->crop()), PICTURE_MAX_H);
            anki_store_media(card.picture_file, encode_jpeg(picture, anki.picture_quality));
        }
        try {
            anki_add_note(note);
        } catch (const AnkiDuplicateError&){
            const std::string question = label_text(duplicate_question(note, target));
            win.cursor(FL_CURSOR_DEFAULT);
            // Cancel leaves the window as it is, like an error does
            if (fl_choice("%s", "Cancel", "Add Anyway", nullptr, question.c_str()) != 1) return;
            win.cursor(FL_CURSOR_WAIT);
            Fl::flush();
            anki_add_note(note, true);
        }
        win.cursor(FL_CURSOR_DEFAULT);
    } catch (const std::exception& e){
        win.cursor(FL_CURSOR_DEFAULT);
        // Modal: waits for OK before returning. The window stays, so
        // nothing typed is lost.
        fl_alert("Couldn't add the card. It's still here, as you left it.\n\n%s", label_text(e.what()).c_str());
        return;
    }
    const AddedCard added_card{.word = card.word, .deck = target.deck};

    // The next card of the screen starts the same
    if (draft.source == CardSource::Screen && !draft.audio.empty()){
        const bool with_audio = audio_check->value() != 0;
        settings.update([with_audio](Settings& s){ s.anki.screen_card_audio = with_audio; });
    }

    // Before close() forgets it. A copy: what it calls may open this
    // window again with another card, replacing on_added.
    if (const std::function<void(const AddedCard&)> added = on_added) added(added_card);
    close();
}

void CardWindow::on_close(Fl_Widget*, void* data){
    static_cast<CardWindow*>(data)->close();
}

void CardWindow::on_play(Fl_Widget*, void* data){
    CardWindow* self = static_cast<CardWindow*>(data);
    // Out of a field, so Space plays it again
    self->backdrop->take_focus();
    // Stops the line, or the word to play the line instead
    const bool was_line = self->player && self->player->playing() && !self->playing_word;
    self->stop_playing();
    if (was_line || self->draft.audio.empty()) return;
    try {
        if (!self->player) self->player = std::make_unique<ClipPlayer>();
        self->player->play(self->draft.audio, self->draft.rate);
    } catch (const std::exception& e){
        fl_alert("%s", e.what());
        return;
    }
    self->play_btn->label(STOP_SYMBOL);
    self->play_btn->tooltip("Stop");
    Fl::add_timeout(PLAY_TICK, on_play_tick, self);
}

void CardWindow::on_word_play(Fl_Widget*, void* data){
    CardWindow* self = static_cast<CardWindow*>(data);
    self->backdrop->take_focus();
    const bool was_word = self->player && self->player->playing() && self->playing_word;
    self->stop_playing();
    if (was_word || !self->word_audio || !self->word_audio->audio) return;
    try {
        // Once: it's the same each time
        if (self->word_samples.samples.empty()) self->word_samples = decode_audio(self->word_audio->audio->data);
        if (!self->player) self->player = std::make_unique<ClipPlayer>();
        self->player->play(self->word_samples.samples, self->word_samples.rate);
    } catch (const std::exception& e){
        fl_alert("%s\n\nThe card still gets it as it is.", e.what());
        return;
    }
    self->playing_word = true;
    self->word_play_btn->label(STOP_SYMBOL);
    Fl::add_timeout(PLAY_TICK, on_play_tick, self);
}

void CardWindow::on_play_tick(void* data){
    CardWindow* self = static_cast<CardWindow*>(data);
    if (!self->player->playing()){
        self->stop_playing();
        return;
    }
    if (!self->playing_word)
        self->clip_wave->played(static_cast<double>(self->player->position()) / static_cast<double>(self->draft.audio.size()));
    Fl::repeat_timeout(PLAY_TICK, on_play_tick, data);
}

void CardWindow::stop_playing(){
    Fl::remove_timeout(on_play_tick, this);
    if (player) player->stop();
    playing_word = false;
    play_btn->label(PLAY_SYMBOL);
    play_btn->tooltip("Hear the audio the card gets (Space)");
    word_play_btn->label(PLAY_SYMBOL);
    clip_wave->played(0);
}

void CardWindow::close(){
    stop_playing();
    // What's still being fetched isn't shown, and the next card starts
    // afresh, from what was found if it's the same word
    Fl::remove_timeout(on_word_settled, this);
    ++word_audio_fetch;
    word_audio = nullptr;
    word_samples = {};
    // Kept even when the card isn't added: it was moved to the video
    save_crop();
    win.hide();
    // Not kept any longer than it's needed
    crop_view->image(nullptr);
    frame_strip->frames(nullptr, 0, -1);
    screenshot = {};
    draft = {};
    on_added = {};
}
