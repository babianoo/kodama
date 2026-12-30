#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/language.h"
#include "core/subtitles.h"
#include "core/transcript.h"

// Only pointers and references to these are stored here, so the full
// headers are included in audio_pane.cpp instead.
class ClipPlayer;
class LookupPanels;
class SettingsStore;
class SharedTranscriber;
class SubtitleTrack;
class TranslationMemory;
class Waveform;
class Fl_Box;
class Fl_Button;
class Fl_Group;
class Fl_Widget;

// The capture window's audio half: the waveform of the last seconds of
// what the computer played, with the end already selected. The selection
// can be changed by dragging, and played back with Space or the Play
// button. Enter (or the Transcribe button) turns it into text with
// whisper, shown under the waveform; Escape then cancels. The words whisper
// wasn't sure it heard right are highlighted, to check by ear. Selecting part
// of the text with the mouse looks it up, in a panel beside it; Translate
// (Ctrl+T) shows the whole line's translation there, which it starts
// with if the settings say to translate by itself.
//
// Subtitles (an .srt or .ass file) can be imported with the Subtitles
// button. They're then shown under the waveform, and kept for the next
// captures until removed; without them there's no room made for them.
// Each transcript is looked for in them, and when a line is like it
// enough, that line is shown in its place, since the subtitles have it
// right where whisper may have heard a word wrong, and the subtitles are
// synced to it. The sync can also be moved by dragging the subtitles, and
// is carried over to the next captures by the clock, which holds while the
// video isn't paused. Clicking a line shows that one.
//
// Not a widget: it adds a group of its own to the window being built, and
// the window deletes it. UI thread only, like its widgets.
class AudioPane {
public:
    // Adds its group to the current group, at x, y, w wide. settings,
    // transcriber and translations have to outlive it.
    AudioPane(int x, int y, int w, SettingsStore& settings, SharedTranscriber& transcriber,
              TranslationMemory& translations);
    // Defined in audio_pane.cpp, where the classes in unique_ptrs are
    // complete. Stops the threads still running and waits for them.
    ~AudioPane();

    // Its threads and callbacks hold a pointer to it
    AudioPane(const AudioPane&) = delete;
    AudioPane& operator=(const AudioPane&) = delete;

    Fl_Group* group(){ return group_; }
    // How tall it is: taller with subtitles
    int height() const;
    // Called when height() changes
    void on_resize(std::function<void()> listener){ resize_listener = std::move(listener); }
    // Called when Add to Anki is pressed (or Ctrl+N)
    void on_add_to_anki(std::function<void()> listener){ anki_listener = std::move(listener); }
    // Called when text() changes
    void on_text_change(std::function<void()> listener){ text_listener = std::move(listener); }

    // Shows audio, rate a second, in place of what there was, with the last
    // selection_seconds of it selected. Cancels a transcription of what
    // there was. transcript, if it isn't empty, is what the selection says
    // already, e.g. transcribed when it was stashed: it's shown at once,
    // with the words whisper wasn't sure of highlighted. captured_at is when
    // the audio ends, in seconds since 1970 (UTC), to carry the subtitles'
    // sync over from capture to capture. language is what's spoken in it.
    void open(std::vector<float> audio, int rate, int selection_seconds, Transcript transcript, double captured_at,
              Language language);
    // Forgets the audio and the text, and stops playing and transcribing
    void close();
    // Called when it's shown: starts loading the whisper model, so it's
    // mostly ready by the time the selection is
    void shown();
    // Plays the selection, or stops it if it's playing: what Play and
    // Space do. Also works while it's hidden, for Space in the screen half.
    void toggle_playing();
    // Stops playing, e.g. when the window closes
    void stop_playing();

    // Whether a transcription is running, and stopping it, which says so
    bool busy() const { return transcribing != 0; }
    void cancel();

    // The text shown and its lookups
    LookupPanels& panels(){ return *panels_; }
    // Whether there's audio at all
    bool has_audio() const { return !audio.empty(); }
    // The selected audio, empty if none, at rate()
    std::vector<float> selection() const;
    int rate() const { return rate_; }
    // When the middle of the selection was played, in seconds since 1970
    double selection_time() const;

private:
    // A thread that loads the model or transcribes. Each one hands its
    // result back through Fl::awake(), even when stopped, so it can be
    // joined then.
    struct Job {
        unsigned id;
        std::jthread thread;
    };
    // What a job hands back to the UI thread
    struct JobResult {
        AudioPane* pane;
        unsigned id;
        Transcript text{};
        std::string error{};    // Non-empty if it failed
        bool cancelled = false;
    };

    SettingsStore& settings;
    SharedTranscriber& transcriber;
    std::function<void()> resize_listener;
    std::function<void()> anki_listener;
    std::function<void()> text_listener;

    // Created with new in the constructor and added to the window, which
    // deletes them when it dies
    Fl_Group* group_ = nullptr;
    Waveform* waveform = nullptr;
    Fl_Button* play_btn = nullptr;
    // How long the selection is
    Fl_Box* selection_info = nullptr;
    Fl_Button* transcribe_btn = nullptr;
    Fl_Button* anki_btn = nullptr;
    Fl_Button* translate_btn = nullptr;
    Fl_Button* subtitles_btn = nullptr;
    // Under the waveform, shown only with subtitles: the subtitles, and a
    // row under them with what was found in them, a button back to
    // whisper's transcript, the sync's time, and one to remove them
    SubtitleTrack* subtitle_track = nullptr;
    Fl_Box* subtitle_info = nullptr;
    Fl_Button* whisper_btn = nullptr;
    Fl_Box* sync_time = nullptr;
    Fl_Button* remove_subtitles_btn = nullptr;
    // The transcript and its lookups. Its widgets are the group's.
    std::unique_ptr<LookupPanels> panels_;

    // Imported, or empty. Kept from capture to capture.
    std::vector<SubtitleLine> subtitles;
    // The file's name, and the folder to start in when choosing the next
    std::string subtitles_name;
    std::string subtitles_dir;
    // The time in the video minus the time on the clock, from the last
    // sync, to sync the next capture by. None until there's been one.
    std::optional<double> video_minus_clock;
    // From open(), never 0
    double captured_at = 0;
    Language language = Language::Japanese;
    // Whisper's transcript of the selection (or the stashed one), and the
    // subtitles' line shown in its place, if any. whisper_btn goes back
    // and forth between them.
    Transcript whisper_text;
    std::string subtitle_text;
    // Whether the subtitles' widgets are shown and the pane grown for them
    bool subtitle_area = false;

    // What waveform shows; it only borrows it
    std::vector<float> audio;
    int rate_ = 1;
    // Created on the first play, so a machine without audio output only
    // finds out then
    std::unique_ptr<ClipPlayer> player;

    // Running, or done and not joined yet. Usually one or two.
    std::vector<Job> jobs;
    unsigned next_job_id = 1;
    // The job whose transcript is awaited, or 0 if none
    unsigned transcribing = 0;

    // Static because FLTK callbacks are plain functions; the AudioPane
    // comes in through data.
    static void on_play(Fl_Widget* w, void* data);
    static void on_transcribe(Fl_Widget* w, void* data);
    static void on_translate(Fl_Widget* w, void* data);
    // Many times a second while playing: moves the playhead, and notices
    // the end
    static void on_play_tick(void* data);
    // Runs on the UI thread, called by Fl::awake() from a job
    static void on_job_done(void* data);

    void play();
    // Shows the selection's length, and whether there's one to act on
    void refresh_selection();
    // Starts loading the chosen model, if there's one ready to load
    void prepare_model();
    void transcribe();
    // Shows the Transcribe, Add to Anki and Translate buttons as they
    // should be now
    void refresh_buttons();

    // Shows a transcript, or the subtitles' line most like it
    void show_transcript(const Transcript& transcript);
    // Shows whisper_text, with the words it wasn't sure of highlighted
    void show_whisper_text();
    // Asks for a subtitle file and imports it
    void import_subtitles();
    void remove_subtitles();
    // Shows or hides the subtitles' widgets, growing or shrinking the
    // pane for them
    void show_subtitle_area(bool show);
    // Sets the subtitles' sync, the time in the video at the capture's
    // end, and keeps it for the next captures
    void set_sync(double video_at_end);
    // Shows the track's sync in sync_time, as "12:34.5", or that there's none
    void show_sync_time();
    // Shows subtitle line index as the text, picked on the track
    void use_subtitle_line(size_t index);
};
