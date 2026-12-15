#pragma once

#include <functional>
#include <utility>

// FLTK
#include <FL/Fl_Double_Window.H>

class TitleBar;

// A top-level window that, on Windows, can have the app's own title bar
// instead of the system's: the title, and minimize and close buttons drawn
// in the app's look, and on the main window the logo.
//
// Windows still treats the bar as the window's title bar, so dragging it,
// snapping, Alt+Space and right-clicking it for the window menu, the
// taskbar button and its minimize animation, and the shadow (with round
// corners on Windows 11) all stay. There's no maximize button: the app's
// windows are all fixed-size.
//
// On Linux the desktop's own title bar stays: Wayland lets a window without
// one be dragged only through calls FLTK doesn't give the app.
class FramedWindow : public Fl_Double_Window {
public:
    // The bar's height on Windows
    static constexpr int TITLE_BAR_H = 32;

    FramedWindow(int w, int h, const char* label);

    // Puts the app's title bar along the top, in place of the system's.
    // Call once, after the window's widgets are made: it moves them all
    // down by the bar's height and makes the window that much taller, so
    // they keep their room. Code that places a widget after this adds
    // title_bar_h() to its top.
    //
    // The bar is the window's color all the way across, over a sidebar
    // too, with a thin line under it. with_logo puts the logo on its left:
    // the main window's alone has it.
    //
    // Does nothing on Linux.
    void add_title_bar(bool with_logo = false);

    // How far down add_title_bar() moved the widgets: 0 without a bar
    int title_bar_h() const;

    // Also redraws the bar, which shows the label
    using Fl_Double_Window::label;
    void label(const char* text);

    // Opens the window with its top-left corner at (x, y) the next time
    // it's shown, e.g. where it was last closed. Kept on a screen, which
    // may have changed since.
    void place(int x, int y);

    // Also show(argc, argv), which calls this one. Shown anew, the window
    // opens where it was placed or last hidden, or the first time without
    // a place, in the middle of the screen the mouse is on.
    //
    // With a bar on Windows, the window gets the frame the bar needs from
    // the moment it's made, so it never has the system's title bar, even
    // for a moment.
    using Fl_Double_Window::show;
    void show() override;

    // Also calls the listener given to on_hide(), unless the window is
    // minimized: it has no place on the screen then
    void hide() override;

    // listener gets the window's top-left corner each time it's hidden,
    // e.g. to open it there next time the app starts
    void on_hide(std::function<void(int x, int y)> listener){ hide_listener = std::move(listener); }

    // Also position() and size(), which call this one. With a bar on
    // Windows, keeps FLTK from adding the system's frame, which the window
    // hasn't got, to its size and place.
    void resize(int x, int y, int w, int h) override;

    // Whether the window has the keyboard focus. Its bar is dimmed while
    // it hasn't, like the system's.
    bool is_active() const { return active; }

private:
    TitleBar* bar = nullptr;
    bool active = true;
    // Whether x() and y() are where the window opens: set by place(), and
    // by being shown once
    bool placed = false;
    std::function<void(int, int)> hide_listener;
    // While Windows says the window moved or resized
    bool reporting = false;

    // Called by the window's message handling on Windows
    friend struct FramedWindowAccess;
};
