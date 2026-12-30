#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/image.h"
#include "core/language.h"
#include "core/screen_frames.h"

// Only pointers and references to these are stored here, so the full
// headers are included in screen_pane.cpp instead.
class CropView;
class FrameStrip;
class LookupPanels;
class SettingsStore;
class TextReader;
class TranslationMemory;
class Fl_Box;
class Fl_Button;
class Fl_Group;
class Fl_Widget;

// The capture window's screen half, for games and visual novels: a
// screenshot, whose text is read (OCR) and shown under it, to look up,
// translate and add to Anki as with a transcript. It's translated by
// itself too, if the settings say so, once it's shown.
//
// The screenshots are the capture's: those kept every few seconds while
// the audio played, and the one taken when the shortcut was pressed, which
// is shown first. With more than one, a row of them under it picks which
// is read, e.g. the line that was on the screen a few seconds before.
// Each one's text is kept, so going back to one doesn't read it again.
//
// What's read is the part of the screenshot in the rectangle on it: all
// of it at first. Dragging a new one, e.g. around the text box, reads
// that, and it's kept for the game (the program that had the focus), so
// the next capture there reads only it too. "Whole screen" goes back to
// all of it. Enter reads again.
//
// The models that read it are downloaded the first time, about 30 MB.
//
// Not a widget: it adds a group of its own to the window being built, and
// the window deletes it. UI thread only, like its widgets.
class ScreenPane {
public:
    // Seconds without reading before the models' memory is freed, like
    // whisper's (SharedTranscriber). Loading them again takes a tenth of a
    // second.
    static constexpr double UNLOAD_AFTER = 5 * 60;

    // Adds its group to the current group, at x, y, w wide. settings and
    // translations have to outlive it.
    ScreenPane(int x, int y, int w, SettingsStore& settings, TranslationMemory& translations);
    // Defined in screen_pane.cpp, where the classes in unique_ptrs are
    // complete. Stops the reading still running and waits for it.
    ~ScreenPane();

    // Its threads and callbacks hold a pointer to it
    ScreenPane(const ScreenPane&) = delete;
    ScreenPane& operator=(const ScreenPane&) = delete;

    Fl_Group* group(){ return group_; }
    int height() const;
    // Called when Add to Anki is pressed (or Ctrl+N)
    void on_add_to_anki(std::function<void()> listener){ anki_listener = std::move(listener); }
    // Called when text() changes
    void on_text_change(std::function<void()> listener){ text_listener = std::move(listener); }

    // Shows frames, the capture's screenshots, oldest first, in place of
    // those there were, the last one picked. Only borrows them: they have
    // to live until the next open() or close(). Nothing is read yet: see
    // shown() and read_ahead(). captured_at is when the shortcut was
    // pressed, which the frames' times are told from. app is the program
    // that had the focus (focused_app()), for the part of the screen kept
    // for it. If there are no frames, screenshot_error says why. language is
    // the text's.
    void open(const std::vector<ScreenFrame>* frames, double captured_at, std::string app,
              std::string screenshot_error, Language language);
    // Forgets the screenshots and the text, and stops reading
    void close();
    // Called when it's shown: reads the picked screenshot if it hasn't
    // been, and translates its text if the settings say so and it wasn't
    void shown();
    // Called when it's hidden
    void hidden(){ visible = false; }
    // Reads the picked screenshot while it's hidden, so its text is there
    // when it's shown, if the models are downloaded already: a capture of
    // the audio doesn't download them unasked
    void read_ahead();

    // Whether a reading is running, and stopping it, which says so
    bool busy() const { return reading != 0; }
    void cancel();

    // The text shown and its lookups
    LookupPanels& panels(){ return *panels_; }
    // Which of the frames is picked, -1 for none
    int frame() const { return picked; }
    // What was read in each frame, with the rectangle as it is now; none
    // for one that wasn't
    const std::vector<std::optional<std::string>>& read_texts() const { return texts; }

private:
    // A reading, on a thread of its own. Each one hands its result back
    // through Fl::awake(), even when stopped, so it can be joined then.
    struct Job {
        unsigned id;
        std::jthread thread;
    };
    // What a reading hands back to the UI thread
    struct ReadResult {
        ScreenPane* pane;
        unsigned id;
        // The frame it read
        int frame = -1;
        std::string text{};
        std::string error{};    // Non-empty if it failed
    };

    SettingsStore& settings;
    std::function<void()> anki_listener;
    std::function<void()> text_listener;

    // Created with new in the constructor and added to the window, which
    // deletes them when it dies
    Fl_Group* group_ = nullptr;
    CropView* crop_view = nullptr;
    // Under crop_view, shown only with more than one screenshot
    FrameStrip* frame_strip = nullptr;
    Fl_Button* whole_btn = nullptr;
    // What's read, and for which game it's kept
    Fl_Box* area_info = nullptr;
    Fl_Button* translate_btn = nullptr;
    Fl_Button* anki_btn = nullptr;
    Fl_Button* read_btn = nullptr;
    // The text read and its lookups. Its widgets are the group's.
    std::unique_ptr<LookupPanels> panels_;

    // From open()
    const std::vector<ScreenFrame>* frames = nullptr;
    std::string app;
    std::string screenshot_error;
    Language language = Language::Japanese;
    int picked = -1;
    // The picked one, decoded, which crop_view shows and only borrows.
    // Empty if there's none.
    Image picture;
    // What was read in each frame, with the rectangle as it is now. None
    // for one not read yet.
    std::vector<std::optional<std::string>> texts;
    // Whether it's shown, and whether the text shown was read while it
    // wasn't, so it's translated once it is
    bool visible = false;
    bool translate_pending = false;

    // Loaded by the first reading, and kept until UNLOAD_AFTER seconds
    // after the last. Only used while reader_mutex is held: readings take
    // turns, and the models are downloaded under it too. Before jobs, so it
    // outlives their threads.
    std::mutex reader_mutex;
    std::unique_ptr<TextReader> reader;

    // Running, or done and not joined yet. Usually one.
    std::vector<Job> jobs;
    unsigned next_job_id = 1;
    // The reading whose text is awaited, or 0 if none
    unsigned reading = 0;

    // Static because FLTK callbacks are plain functions; the ScreenPane
    // comes in through data.
    static void on_whole(Fl_Widget* w, void* data);
    static void on_read(Fl_Widget* w, void* data);
    static void on_translate(Fl_Widget* w, void* data);
    // Runs on the UI thread, called by Fl::awake() from a reading
    static void on_read_done(void* data);
    // Frees reader
    static void on_unload_timeout(void* data);

    // Shows frame index, and its text if it was read already
    void pick(int index);
    // Puts the rectangle where it's kept for app, or around all of it
    void restore_area();
    // Reads the text in the rectangle
    void read();
    // Shows text as what was read, translating it if it's shown
    void show_read_text(const std::string& text);
    // Keeps the rectangle for app, or forgets it when it's all of it
    void save_area();
    // Says what's read, and for which game it's kept
    void refresh_area_info();
    // Shows the buttons as they should be now
    void refresh_buttons();
};
