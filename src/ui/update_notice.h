#pragma once

#include <functional>
#include <optional>
#include <string>
#include <thread>

// FLTK
#include <FL/Fl_Group.H>

#include "core/kodama_release.h"

class Fl_Box;
class Fl_Button;

// A small pill in the main window saying a newer Kodama is out, e.g.
// "Kodama 0.5.0 is out. See what's new ×", whose link opens the release's
// page in the browser. Hidden until check() finds one, and again once it's
// closed. Nothing is downloaded or installed: the page has the installers.
class UpdateNotice : public Fl_Group {
public:
    // Its height. Its width follows its text.
    static constexpr int H = 26;

    // Its top at y and its middle at center_x: it sizes itself to its text
    // once there's something to say
    UpdateNotice(int center_x, int y);

    // Asks GitHub for the latest release, on a thread of its own, and shows
    // the notice if it's newer than running (KODAMA_VERSION). Betas count
    // only when running is one. Only once: calling it again does nothing. Says nothing when it fails, e.g.
    // offline: it's not worth a word unasked. still_wanted is asked on the
    // UI thread before showing, e.g. in case the setting was turned off
    // meanwhile.
    void check(std::string running, std::function<bool()> still_wanted);

    // Hides it for the rest of the run, as its close button does
    void dismiss();

    // Called when it's shown or hidden, e.g. so the window makes room
    void on_visibility_change(std::function<void()> listener){ visibility_listener = std::move(listener); }

protected:
    void draw() override;

private:
    // What the thread hands back to the UI thread
    struct Found {
        UpdateNotice* notice;
        KodamaRelease release;
    };

    // Children: the text, the link, the close button. Owned by the group.
    Fl_Box* text = nullptr;
    Fl_Button* link = nullptr;
    Fl_Button* close = nullptr;
    int center_x;
    // The release shown, to open its page
    std::optional<KodamaRelease> release;
    std::function<bool()> still_wanted;
    std::function<void()> visibility_listener;
    bool checked = false;
    // Last, so it's stopped and joined before the rest goes: a check
    // still running when the app quits ends within a tenth of a second
    std::jthread thread;

    static void on_found(void* data);
    static void on_link(Fl_Widget* w, void* data);
    static void on_close(Fl_Widget* w, void* data);
    // Puts the text in, sizes the pill to it and shows it
    void show_release(KodamaRelease found);
};
