#pragma once

#include <string>
#include <vector>

#include "ui/framed_window.h"

// Only pointers and references to these are stored here, so the full
// headers are included in info_window.cpp instead.
class SettingsStore;
class SmoothScroll;
class WrappedText;
class Fl_Button;
class Fl_Widget;

// The window the "i" button opens: how to use Kodama, laid out like the
// settings. A sidebar of topics on the left (getting started, capturing a
// line, reading the screen, making cards, the stash, searching, the
// shortcuts, tips), and on the right the selected one's text, which
// scrolls.
//
// The text says the shortcuts as they're set, and the seconds the
// settings have, so it follows them as they change, open or not. On Linux,
// where the desktop owns the keys, it says the commands to bind instead.
class InfoWindow {
public:
    // settings has to outlive the window
    explicit InfoWindow(SettingsStore& settings);
    // Stops listening to settings
    ~InfoWindow();

    // One info window per app: copying makes no sense
    InfoWindow(const InfoWindow&) = delete;
    InfoWindow& operator=(const InfoWindow&) = delete;

    // Opens the window, or raises it if it's already open. It opens on the
    // topic that was selected last.
    void show();

private:
    SettingsStore& settings;
    // From settings.add_listener
    int settings_listener = -1;

    // Owned by InfoWindow as a member, so no new/delete anywhere. Closing
    // the window only hides it.
    FramedWindow win{680, 566, "Info"};

    // Created with new in the constructor and added to win, which deletes
    // them when it dies. In sidebar order.
    std::vector<Fl_Button*> topics;
    // The selected topic's text. text is scroll's only child.
    SmoothScroll* scroll = nullptr;
    WrappedText* text = nullptr;
    size_t selected = 0;
    // What the text was last made from, the topic and the settings it
    // says, so it's only made again, and scrolled back to the top, when
    // that changes
    std::string shown_for;

    // Static because FLTK callbacks are plain functions; the InfoWindow
    // comes in through data.
    static void on_topic(Fl_Widget* w, void* data);

    void select(size_t i);
    // Fills in the selected topic's text, if the window is shown: laying
    // out text needs it on screen
    void refresh();
};
