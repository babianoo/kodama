#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/audio_decode.h"
#include "core/image.h"
#include "core/language.h"
#include "core/pitch_accent.h"
#include "core/word_entry.h"
#include "core/screen_frames.h"
#include "core/word_audio.h"
#include "ui/framed_window.h"

// Only pointers and references to these are stored here, so the full
// headers are included in card_window.cpp instead.
class Backdrop;
class ClipPlayer;
class ClipWave;
class ClipboardInput;
class CropView;
class FrameStrip;
class SettingsStore;
class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Widget;
class WrappedText;

// Where a card's text came from: what was heard, or what was read on the
// screen
enum class CardSource { Audio, Screen };

// What a card starts with, from a capture
struct CardDraft {
    CardSource source = CardSource::Audio;
    // The word's: which deck and note type it goes to, and which parts it has
    Language language = Language::Japanese;
    std::string word;
    std::string reading;
    // Where the reading's pitch falls, as the pitch accents have it. Empty
    // if they don't have the word.
    std::vector<PitchAccent> pitch_accents;
    // How the word is often read in compounds, when it was looked up where
    // it may be the end of one. Empty otherwise.
    CompoundReading compound{};
    std::string meaning;
    // The dictionary's own entry for the word, as the HTML the card gets
    // if meaning is left as it is: it has what plain text can't, like
    // example sentences. Empty when the dictionary gave none.
    std::string glossary_html;
    std::string sentence;
    // The part of sentence that was looked up, as it's written there
    std::string highlight;
    // The selection on the capture window's waveform. Empty if there's
    // none. The card window can leave it out: it starts in a card of what
    // was heard, and in one of the screen if the last such card had it.
    std::vector<float> audio;
    int rate = 0;
    // The screenshots to pick the picture from, oldest first: those kept
    // every few seconds while the audio played, and the one taken when the
    // shortcut was pressed. Empty if none could be taken, and
    // screenshot_error then says why.
    std::vector<ScreenFrame> frames;
    std::string screenshot_error;
    // The one picked at first, -1 for none
    int frame = -1;
    // When the shortcut was pressed, which the frames' times are told
    // from, in seconds since 1970
    double captured_at = 0;
};

// A card that was just added, as it went in
struct AddedCard {
    std::string word;
    std::string deck;
};

// The window "Add to Anki" opens: the card's text in fields that can be
// edited (the word big, with its reading beside it, and when Settings >
// Anki has a source for it, the word's audio to hear and whether the card
// gets it, fetched as the window opens and when the word or reading is
// edited), the reading drawn with where its pitch falls and whether the
// card gets that, formatted like the
// user's Yomitan cards when added (see format_card()), whether it gets the
// audio (drawn small, and played to check it), and the screenshot with a
// rectangle to crop it to, which starts where the last card's crop was.
// With more than one screenshot, a row of them under it picks which. The
// card is only added when Add card is pressed, to the deck and note type
// chosen in Settings > Anki, each part in the field chosen there. Where it
// goes and the buttons are in a white bar at the bottom.
class CardWindow {
public:
    // settings has to outlive the window
    explicit CardWindow(SettingsStore& settings);
    // Defined in card_window.cpp, where ClipPlayer is complete
    ~CardWindow();

    // One card window per app: copying makes no sense
    CardWindow(const CardWindow&) = delete;
    CardWindow& operator=(const CardWindow&) = delete;

    // Shows draft in place of the card there was, and brings the window to
    // the front. on_added, if there's one, is called once the card is in
    // Anki.
    void open(CardDraft draft, std::function<void(const AddedCard&)> on_added = {});

private:
    SettingsStore& settings;
    // From settings.add_listener
    int settings_listener = -1;

    // Owned by CardWindow as a member, so no new/delete anywhere. Closing
    // it (or Escape) hides it.
    FramedWindow win{720, 686, "Add to Anki"};

    // Created with new in the constructor and added to win, which deletes
    // them when it dies
    // Behind the rest: has the keyboard focus when no field has it, and
    // Space there plays the audio
    Backdrop* backdrop = nullptr;
    ClipboardInput* word_input = nullptr;
    ClipboardInput* reading_input = nullptr;
    // Right of the reading, hidden when there's no source for word audio:
    // a button to hear it and whether the card gets it, or in their place
    // that it's being looked for, or isn't there
    Fl_Button* word_play_btn = nullptr;
    Fl_Check_Button* word_audio_check = nullptr;
    Fl_Box* word_audio_info = nullptr;
    // The reading drawn with where its pitch falls, as lookups draw it,
    // and whether the card gets it; or "None" in their place when the
    // pitch accents don't have the word, or none of theirs fits the
    // reading as it's typed
    Fl_Box* pitch_label = nullptr;
    WrappedText* pitch_view = nullptr;
    Fl_Check_Button* pitch_check = nullptr;
    Fl_Box* pitch_info = nullptr;
    // How the word is often read in compounds, and whether the card gets
    // it. The row is only there when the draft has that; compound_info says
    // "None for this word" once another word or reading is typed.
    Fl_Box* compound_label = nullptr;
    Fl_Box* compound_info = nullptr;
    Fl_Check_Button* compound_check = nullptr;
    ClipboardInput* meaning_input = nullptr;
    ClipboardInput* sentence_input = nullptr;
    ClipboardInput* highlight_input = nullptr;
    // "None" when there's no audio. Otherwise a button to hear it, the
    // clip drawn small, how long it is, and whether the card gets it.
    Fl_Box* audio_info = nullptr;
    Fl_Button* play_btn = nullptr;
    ClipWave* clip_wave = nullptr;
    Fl_Box* audio_length = nullptr;
    Fl_Check_Button* audio_check = nullptr;
    CropView* crop_view = nullptr;
    // Under crop_view, shown only with more than one screenshot
    FrameStrip* frame_strip = nullptr;
    // Where the card goes, or what's missing in the settings
    Fl_Box* destination = nullptr;
    Fl_Button* add_btn = nullptr;

    // What frame_strip shows; it only borrows it
    CardDraft draft;
    std::function<void(const AddedCard&)> on_added;
    // The picked screenshot, decoded, which crop_view shows and only
    // borrows. Empty if there's none.
    Image screenshot;
    // Whether frame_strip is shown and the window grown for it
    bool strip_shown = false;
    // Whether the reading, its pitch and the word's audio are there, which
    // only Japanese words have. Without them the word has the whole row.
    bool readings_shown = true;
    // Whether the compounds' row is shown and the window grown for it
    bool compound_shown = false;
    // Created on the first play, so a machine without audio output only
    // finds out then
    std::unique_ptr<ClipPlayer> player;
    // Whether what player plays is the word's audio rather than the line
    bool playing_word = false;

    // The word's audio: what it was last asked for, and what was found.
    // word_audio is null while it's being fetched, and when there's no
    // source to ask.
    std::string word_audio_word, word_audio_reading;
    WordAudioSources word_audio_sources;
    std::shared_ptr<const WordAudioResult> word_audio;
    // Decoded on its first play. Empty until then.
    DecodedAudio word_samples;
    // Counts the fetches, so only the latest one's result is shown
    unsigned word_audio_fetch = 0;
    // What each fetch found, by fetch_key(), for as long as the app runs, so
    // a word that comes up again isn't asked for again. Not when a source
    // couldn't be reached: that one is asked again.
    std::map<std::string, std::shared_ptr<const WordAudioResult>> word_audio_found;

    // Static because FLTK callbacks are plain functions; the CardWindow
    // comes in through data.
    static void on_add(Fl_Widget* w, void* data);
    static void on_close(Fl_Widget* w, void* data);
    static void on_play(Fl_Widget* w, void* data);
    // A few times a second while playing: notices the end
    static void on_play_tick(void* data);
    static void on_word_play(Fl_Widget* w, void* data);
    // The word or reading typed in: fetches its audio once typing stops
    static void on_word_edited(Fl_Widget* w, void* data);
    static void on_word_settled(void* data);
    // Runs on the UI thread, called by Fl::awake() from a fetch
    static void on_word_audio_fetched(void* data);

    void add();
    void stop_playing();
    // Hides the window, and forgets the card
    void close();
    // Shows draft's frame index in crop_view, cropped like the last one
    void show_frame(int index);
    // Shows or hides frame_strip, growing or shrinking the window for it
    void show_strip(bool show);
    // The same for the reading, its pitch and the word's audio
    void show_readings(bool show);
    // The same for the row with how the word is read in compounds
    void show_compound(bool show);
    // Moves everything from from_y down but except by dy, and grows the
    // window as much
    void make_room(int from_y, int dy, const Fl_Widget* except);
    // Puts the crop where the last card's was, if it fits this screenshot
    void restore_crop();
    // Remembers the crop for the next card
    void save_crop();
    // Shows where the card will go, as the settings are now, or what's
    // missing for it
    void refresh_destination();
    // The draft's accents that fit the reading as it's typed now (a word
    // in kana is its own reading): those an edited reading still has the
    // morae for
    std::vector<PitchAccent> fitting_pitch_accents() const;
    // Draws them in pitch_view, or shows "None"
    void refresh_pitch();
    // Whether the word and reading are still the draft's, which is what its
    // compound reading is of
    bool compound_fits() const;
    // Says it in compound_info, or that there's none for what's typed
    void refresh_compound();
    // Fetches the audio of the word and reading as they're typed now, from
    // the sources the settings have now, unless it's been fetched already
    void fetch_word_audio();
    // Shows word_audio: being looked for, found, or not
    void show_word_audio();
    // The word's audio if the card is to get it: found for the word and
    // reading as they are, and ticked. Null if not.
    const WordAudio* word_audio_for_card() const;
};
