#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/language.h"
#include "core/screen_frames.h"
#include "core/transcribed_sections.h"
#include "core/translation_memory.h"
#include "ui/framed_window.h"

// Only pointers and references to these are stored here, so the full
// headers are included in capture_window.cpp instead.
class AudioPane;
class CardWindow;
struct AddedCard;
class KeyHints;
class ModeSwitch;
class ScreenPane;
class SettingsStore;
class SharedTranscriber;
struct StashCapture;
class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Widget;

// What keeps a capture's line past the window it's open in. Each can be
// null, to do nothing.
struct LineKeeper {
    // For a stashed line: takes it out of the stash
    std::function<void()> unstash;
    // Called with each part once it's transcribed
    std::function<void(const TranscribedSection&)> transcribed;
    // Called with a transcribed part the user deleted
    std::function<void(const TranscribedSection&)> deleted;
    // Called with each translation of its text, heard or read
    std::function<void(const SavedTranslation&)> translated;
};

// What a capture holds: the last seconds of what the computer played and
// the screenshots taken while it played, whichever shortcut took it
struct Capture {
    // At rate a second. Empty when the buffer wasn't recording.
    std::vector<float> audio;
    int rate = 1;
    // How much of its end is selected at first
    int selection_seconds = 8;
    // The screenshots taken while the audio played, oldest first; the last
    // is usually the one taken with the capture. If there are none,
    // screenshot_error says why.
    std::vector<ScreenFrame> frames;
    std::string screenshot_error;
    // The program that had the focus (focused_app()), for the part of the
    // screen kept for it
    std::string app;
    // When the audio ends, in seconds since 1970 (UTC), to carry the
    // subtitles' sync over from capture to capture; 0 for now
    double captured_at = 0;
    // The one it's transcribed, read, looked up and translated in, and whose
    // cards it makes, even if the app is switched to another while it's open
    Language language = Language::Japanese;
    // The window's
    std::string title = "Capture";
    // A stashed line has an unstash: the top row then has Keep it stashed on
    // the right, ticked at first if the settings say to; unticked, adding a
    // card from it calls that. Any other has the Stash button there.
    LineKeeper keeper;
    // Puts it in the stash, and returns what keeps it from then on. Throws
    // like StashStore::add().
    std::function<LineKeeper(const StashCapture&)> stash;
    // The parts of the audio that are transcribed already, the last one
    // last. If what's selected at first is one, its text is shown at once,
    // without pressing Enter.
    std::vector<TranscribedSection> sections;
    // What's selected at first instead of the end, in samples, begin up to
    // end: a stashed line opens as it was left
    std::optional<std::pair<size_t, size_t>> selection;
};

// Which half of the capture window is shown
enum class CaptureMode { Audio, Screen };

// The window a capture opens in, with two halves to switch between at the
// top (or with F2), each with its own text and lookups:
// - Audio (AudioPane): the waveform of the last seconds of what the
//   computer played, to select a line, hear it and turn it into text with
//   whisper.
// - Screen (ScreenPane): the screenshots, to read the text on them, for
//   games and visual novels.
// Add to Anki (Ctrl+N) in either opens a card with that half's text and
// word, the audio selected on the waveform (which the card window can
// leave out), and the screenshots to pick the picture from. Once it's
// added, the top row says so. Space plays
// the audio selected on the waveform, or stops it, in either half, and
// switching halves doesn't stop it.
//
// The capture shortcut opens it on the half last switched to here
// (buffer.capture_half in the settings), and the other half is there too:
// a visual novel's line can be read on
// the screen and its voice selected on the waveform for the same card. The
// screen is read as soon as it opens, in Screen, or in the background in
// Audio once the models that read it are downloaded; a dot on the
// other half says it has text. Whisper only runs when asked, with Enter.
//
// Closing it (or Escape) hides it, stops playing, transcribing and
// reading, and forgets the audio and the screenshots.
class CaptureWindow {
public:
    // settings, transcriber and translations have to outlive the window
    CaptureWindow(SettingsStore& settings, SharedTranscriber& transcriber, TranslationMemory& translations);
    // Defined in capture_window.cpp, where the classes in unique_ptrs are
    // complete. Stops the threads still running and waits for them.
    ~CaptureWindow();

    // One capture window per app: copying makes no sense
    CaptureWindow(const CaptureWindow&) = delete;
    CaptureWindow& operator=(const CaptureWindow&) = delete;

    // Shows capture in place of the one there was, in mode, and brings the
    // window to the front. A window that's already open is refreshed where
    // it is. A half the capture has nothing for (no audio, or no
    // screenshot) can't be switched to, and the other is shown.
    void open(Capture capture, CaptureMode mode);

private:
    SettingsStore& settings;

    // Owned by CaptureWindow as a member, so no new/delete anywhere
    FramedWindow win{900, 600, "Capture"};

    // Created with new in the constructor and added to win, which deletes
    // them when it dies
    ModeSwitch* mode_switch = nullptr;
    KeyHints* mode_hint = nullptr;
    // After the hints: which card was just added, or that it was stashed,
    // until another capture
    Fl_Box* added_note = nullptr;
    // What it says: the card's word, if any, and its deck. No deck while
    // no card has been added from this capture.
    std::string added_word, added_deck;
    // Whether it says the line was stashed, which came after any card
    bool just_stashed = false;
    // At the right of that row, one or the other. For a stashed line,
    // whether adding a card leaves it in the stash; for any other, also one
    // that's been taken out, the button that stashes it (or Ctrl+S).
    Fl_Check_Button* keep_check = nullptr;
    Fl_Button* stash_btn = nullptr;
    // How many captures have been opened, so a card added from one that's
    // been replaced since doesn't go by the box of the one shown now
    int opened = 0;

    // From open(). The screen half borrows its frames.
    Capture capture;
    // The capture's, shared with the translations still running, so one
    // that's done after the line is stashed is saved with it
    std::shared_ptr<LineKeeper> keeper;
    TranslationMemory& translations;
    // Each adds a group of its own to win. After win, so they go first,
    // stopping their threads while their widgets are still there.
    std::unique_ptr<AudioPane> audio;
    std::unique_ptr<ScreenPane> screen;
    // Created the first time a card is added. Not a plain member: a window
    // created in this one's constructor would end up inside it.
    std::unique_ptr<CardWindow> card_win;

    // The window's close button and Escape
    static void on_close(Fl_Widget* w, void* data);

    CaptureMode mode() const;
    // Shows the half mode_switch says, and sizes the window for it
    void show_mode();
    // Sizes the window for the half shown, keeping it on the screen
    void fit_to_mode();
    // Shows the dot on the half not shown if it has text
    void refresh_dots();
    // Opens the card window with what the half shown has
    void add_to_anki();
    // Says card is in Anki now, after the key hints
    void show_added(const AddedCard& card);
    // Puts what's open in the stash, as it is now
    void stash_line();
    // Shows Keep it stashed or the Stash button, whichever it needs
    void refresh_stash();
    // Fits the note about the card to the room those leave it, and
    // words it to fit there
    void fit_added_note();
};
