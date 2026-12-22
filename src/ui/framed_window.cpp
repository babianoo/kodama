#include "ui/framed_window.h"

FramedWindow::FramedWindow(int w, int h, const char* label) : Fl_Double_Window(w, h, label){}

void FramedWindow::place(int x, int y){
    position(x, y);
    placed = true;
}

void FramedWindow::hide(){
    // Minimized, e.g. closed from the taskbar, it's nowhere to open again
    if (shown() && visible() && hide_listener) hide_listener(x(), y());
    Fl_Double_Window::hide();
}

#ifndef _WIN32

// On Linux the desktop's title bar stays, and nothing moves
void FramedWindow::add_title_bar(bool){}

int FramedWindow::title_bar_h() const {
    return 0;
}

void FramedWindow::label(const char* text){
    Fl_Double_Window::label(text);
}

void FramedWindow::show(){
    // FLTK only asks the desktop for x() and y() when told to: position()
    // doesn't when they're there already, e.g. reopened where it was
    // hidden. Wayland doesn't let an app place its window: there the
    // desktop does.
    if (placed && !shown()) force_position(1);
    Fl_Double_Window::show();
    placed = true;
}

void FramedWindow::resize(int x, int y, int w, int h){
    Fl_Double_Window::resize(x, y, w, h);
    // On Wayland the desktop answers a resize asked for by the app with
    // the new size, which FLTK passes on to here, already that size, and
    // then draws what's damaged. Nothing is, so nothing new is shown, and
    // Hyprland keeps showing the window halfway there: shrunk, the old
    // size's picture squeezed into the top of the new one.
    if (shown()) redraw();
}

#else

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <utility>

#define WIN32_LEAN_AND_MEAN
// Already defined by MinGW's C++ library, so std::min isn't broken
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_Tooltip.H>
// fl_xid(), the window's HWND
#include <FL/platform.H>

#include "ui/logo.h"
#include "ui/theme.h"

// The logo on the main window's bar's left, as the system's bar has the app icon: its
// size, and how far in from the window's edge. Bigger than the system's
// 16, so the face and its sideways look read.
static constexpr int LOGO = 22;
static constexpr int LOGO_X = 10;
// Each button's width: narrower than the system's 46, so the two glyphs
// sit closer together
static constexpr int BUTTON_W = 36;
// The glyphs on them
static constexpr int GLYPH = 10;
static constexpr int TITLE_SIZE = 14;
// The line along the bar's bottom, edge to edge: how thick, and how much
// of the edge color is in it, mixed into the bar's so it's a little
// see-through
static constexpr int DIVIDER_H = 2;
static constexpr float DIVIDER_OPACITY = 0.6f;

// The window properties, on its HWND, that hold its FramedWindow and the
// window procedure FLTK gave it
static constexpr const wchar_t* PROP_WINDOW = L"Kodama.FramedWindow";
static constexpr const wchar_t* PROP_PROC = L"Kodama.WndProc";

namespace {

enum class Part { None, Minimize, Close };

// A glyph drawn with SVG, so its diagonals are smooth at any scale
enum class Glyph { Minimize, Close };

// glyph in color, made the first time it's asked for and kept for the
// program's life: there are only a few. By the color's RGB, as a palette
// slot's changes with the theme.
Fl_SVG_Image* glyph_image(Glyph glyph, Fl_Color color){
    unsigned char r, g, b;
    Fl::get_color(color, r, g, b);
    static std::map<std::pair<Glyph, Fl_Color>, std::unique_ptr<Fl_SVG_Image>> made;
    std::unique_ptr<Fl_SVG_Image>& image = made[{glyph, fl_rgb_color(r, g, b)}];
    if (!image){
        // Half-pixel coordinates, so a 1-pixel line covers whole pixels
        const char* path = glyph == Glyph::Minimize ? "M0.5 5.5H9.5" : "M0.5 0.5L9.5 9.5M9.5 0.5L0.5 9.5";
        const std::string svg = std::format(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10' fill='none' "
            "stroke='#{:02X}{:02X}{:02X}' stroke-width='1'><path d='{}'/></svg>",
            r, g, b, path);
        image = std::make_unique<Fl_SVG_Image>(nullptr, svg.c_str());
        image->scale(GLYPH, GLYPH);
    }
    return image.get();
}

// The logo in the theme's colors, made the first time it's asked for and
// kept for the program's life. SVG, so it's sharp at any display scale.
Fl_SVG_Image* logo_image(){
    static const auto make = [](const char* svg){
        auto* made = new Fl_SVG_Image(nullptr, svg);
        made->scale(LOGO, LOGO);
        return made;
    };
    static Fl_SVG_Image* const day = make(LOGO_SMALL);
    static Fl_SVG_Image* const night = make(LOGO_SMALL_NIGHT);
    return dark_theme() ? night : day;
}

} // namespace

// The app's title bar: the logo on the left if it has one, the window's
// title in the middle, minimize and close on the right, and a thin line
// under it. Windows is told the rest of it is the title bar, so it gets no
// mouse events there.
class TitleBar : public Fl_Widget {
public:
    TitleBar(FramedWindow& win, bool with_logo)
        : Fl_Widget(0, 0, win.w(), FramedWindow::TITLE_BAR_H), with_logo(with_logo){}

    // Whether (x, y), in the window, is part of the bar that drags the
    // window: the bar but its buttons
    bool drags_at(int px, int py) const {
        return py >= y() && py < y() + h() && part_at(px, py) == Part::None;
    }

protected:
    void draw() override {
        // The window's color all the way across, over a sidebar too, which
        // starts under it
        const Fl_Color bg = window()->color();
        fl_rectf(x(), y(), w(), h(), bg);

        // Not dimmed while the window is inactive, like the system's icon.
        // Inside the room the title leaves on the left.
        if (with_logo) logo_image()->draw(x() + LOGO_X, y() + (h() - LOGO) / 2);

        const bool active = static_cast<const FramedWindow*>(window())->is_active();
        if (const char* title = window()->label()){
            fl_font(FL_HELVETICA_BOLD, TITLE_SIZE);
            fl_color(active ? INK : DIM);
            // In the middle of the window, and kept as far from the left
            // edge as the buttons take on the right, so a long title stays
            // centered and clear of them
            const int side = x() + w() - buttons_x();
            fl_draw(title, x() + side, y(), w() - 2 * side, h(), FL_ALIGN_CENTER | FL_ALIGN_CLIP);
        }

        // Sets the bar apart from the window. Under the buttons, which
        // cover it while lit.
        fl_rectf(x(), y() + h() - DIVIDER_H, w(), DIVIDER_H, fl_color_average(LINE, bg, DIVIDER_OPACITY));

        draw_button(Part::Minimize, Glyph::Minimize, active, bg);
        draw_button(Part::Close, Glyph::Close, active, bg);
    }

    int handle(int event) override {
        switch (event){
        case FL_ENTER:
        case FL_MOVE:
            hover(part_at(Fl::event_x(), Fl::event_y()));
            return 1;
        case FL_LEAVE:
            hover(Part::None);
            return 1;
        case FL_PUSH:
            if (Fl::event_button() != FL_LEFT_MOUSE) return 0;
            pressed = part_at(Fl::event_x(), Fl::event_y());
            redraw();
            return pressed != Part::None;
        case FL_DRAG:
            // Like a button: let go off it, and nothing happens
            hover(part_at(Fl::event_x(), Fl::event_y()));
            return 1;
        case FL_RELEASE: {
            const Part released = pressed;
            pressed = Part::None;
            redraw();
            if (released != Part::None && part_at(Fl::event_x(), Fl::event_y()) == released) click(released);
            return 1;
        }
        default:
            return Fl_Widget::handle(event);
        }
    }

private:
    const bool with_logo;
    Part hovered = Part::None, pressed = Part::None;

    int buttons_x() const {
        return x() + w() - 2 * BUTTON_W;
    }

    int part_x(Part part) const {
        return part == Part::Minimize ? buttons_x() : buttons_x() + BUTTON_W;
    }

    Part part_at(int px, int py) const {
        if (py < y() || py >= y() + h() || px < buttons_x() || px >= x() + w()) return Part::None;
        return px < buttons_x() + BUTTON_W ? Part::Minimize : Part::Close;
    }

    void hover(Part part){
        if (part == hovered) return;
        hovered = part;
        // The system's buttons say what they do too
        if (part == Part::None) Fl_Tooltip::enter_area(this, 0, 0, 0, 0, nullptr);
        else Fl_Tooltip::enter_area(this, part_x(part), y(), BUTTON_W, h(), part == Part::Close ? "Close" : "Minimize");
        redraw();
    }

    void draw_button(Part part, Glyph glyph, bool active, Fl_Color bg){
        const int bx = part_x(part);
        // Held down and still on it, or just under the mouse
        const bool down = pressed == part && hovered == part;
        const bool lit = down || (pressed == Part::None && hovered == part);
        Fl_Color glyph_color = active ? INK : DIM;
        if (part == Part::Close && lit){
            // Red, like the system's, in the theme's warm brick
            fl_rectf(bx, y(), BUTTON_W, h(), down ? fl_color_average(ERROR_RED, FL_BLACK, 0.8f) : ERROR_RED);
            glyph_color = FL_WHITE;
        } else if (lit){
            fl_rectf(bx, y(), BUTTON_W, h(), fl_color_average(INK, bg, down ? 0.16f : 0.08f));
        }
        glyph_image(glyph, glyph_color)->draw(bx + (BUTTON_W - GLYPH) / 2, y() + (h() - GLYPH) / 2);
    }

    // Asks Windows, as its own buttons do. Posted, so it happens after
    // this event: closing may delete the window, and this bar with it.
    void click(Part part){
        const HWND hwnd = fl_xid(window());
        if (!hwnd) return;
        PostMessageW(hwnd, WM_SYSCOMMAND, part == Part::Close ? SC_CLOSE : SC_MINIMIZE, 0);
    }
};

// What the window procedure needs from a FramedWindow
struct FramedWindowAccess {
    static bool drags_at(FramedWindow& win, int x, int y){
        return win.bar && win.bar->drags_at(x, y);
    }
    static bool reporting(const FramedWindow& win){
        return win.reporting;
    }
    static void set_reporting(FramedWindow& win, bool reporting){
        win.reporting = reporting;
    }
    static void set_active(FramedWindow& win, bool active){
        if (win.active == active) return;
        win.active = active;
        if (win.bar) win.bar->redraw();
    }
};

// Handles the messages that make the system's title bar go, and the app's
// act like one. The rest go on to FLTK's window procedure.
static LRESULT CALLBACK framed_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam){
    const auto fltk_proc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, PROP_PROC));
    auto* win = static_cast<FramedWindow*>(GetPropW(hwnd, PROP_WINDOW));

    switch (message){
    case WM_NCCALCSIZE:
        // The whole window is FLTK's to draw in: no title bar and no
        // border. FLTK made it borderless, so it expects that size.
        return 0;

    case WM_NCHITTEST: {
        if (!win) break;
        // Screen pixels to the window's own coordinates, which FLTK
        // scales with the display
        POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        ScreenToClient(hwnd, &point);
        const float scale = Fl::screen_scale(win->screen_num());
        const int x = static_cast<int>(point.x / scale), y = static_cast<int>(point.y / scale);
        return FramedWindowAccess::drags_at(*win, x, y) ? HTCAPTION : HTCLIENT;
    }

    // FLTK works out the system's frame from the window's style, which has
    // the caption the shadow needs, and adds it to the window's size range,
    // as it does to where and how big it asks for the window to be (put
    // right by resize()). There's no frame, so Windows would hold the
    // window that much bigger than its widgets.
    case WM_GETMINMAXINFO: {
        int min_w, min_h, max_w = 0, max_h = 0;
        if (!win || !win->get_size_range(&min_w, &min_h, &max_w, &max_h)) break;
        const float scale = Fl::screen_scale(win->screen_num());
        auto* minmax = reinterpret_cast<MINMAXINFO*>(lparam);
        minmax->ptMinTrackSize = {static_cast<LONG>(min_w * scale), static_cast<LONG>(min_h * scale)};
        if (max_w) minmax->ptMaxTrackSize.x = minmax->ptMaxSize.x = static_cast<LONG>(max_w * scale);
        if (max_h) minmax->ptMaxTrackSize.y = minmax->ptMaxSize.y = static_cast<LONG>(max_h * scale);
        return 0;
    }

    // Windows saying the window moved or resized, which FLTK passes on to
    // resize(): nothing to put right there
    case WM_WINDOWPOSCHANGED:
    case WM_MOVE:
    case WM_SIZE: {
        if (!win) break;
        const bool was_reporting = FramedWindowAccess::reporting(*win);
        FramedWindowAccess::set_reporting(*win, true);
        const LRESULT result = fltk_proc ? CallWindowProcW(fltk_proc, hwnd, message, wparam, lparam)
                                         : DefWindowProcW(hwnd, message, wparam, lparam);
        FramedWindowAccess::set_reporting(*win, was_reporting);
        return result;
    }

    case WM_NCACTIVATE:
        // -1: the system's title bar isn't drawn, which would show over the
        // window for a moment
        if (win) FramedWindowAccess::set_active(*win, wparam != FALSE);
        return DefWindowProcW(hwnd, message, wparam, -1);

    case WM_NCDESTROY:
        // FLTK destroys the HWND when the window is hidden. A new one gets
        // all this again when it's shown.
        RemovePropW(hwnd, PROP_WINDOW);
        RemovePropW(hwnd, PROP_PROC);
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(fltk_proc));
        break;
    }
    return fltk_proc ? CallWindowProcW(fltk_proc, hwnd, message, wparam, lparam)
                     : DefWindowProcW(hwnd, message, wparam, lparam);
}

// The window being shown by FramedWindow::show(), whose HWND is about to be
// made
static FramedWindow* showing = nullptr;

// Called just after an HWND is made on this thread, before its first
// message. Gives the one show() is waiting for the frame the bar needs.
static LRESULT CALLBACK on_cbt(int code, WPARAM wparam, LPARAM lparam){
    if (code == HCBT_CREATEWND && showing){
        const HWND hwnd = reinterpret_cast<HWND>(wparam);
        const CREATESTRUCTW* create = reinterpret_cast<CBT_CREATEWNDW*>(lparam)->lpcs;
        // A child window isn't the one: FLTK makes the top-level one first
        if (!(create->style & WS_CHILD)){
            SetPropW(hwnd, PROP_WINDOW, showing);
            SetPropW(hwnd, PROP_PROC, reinterpret_cast<HANDLE>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)));
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(framed_proc));

            // FLTK made it a borderless tool window, which has no taskbar
            // button, isn't in Alt+Tab, and gets no shadow. A caption, the
            // window menu and minimizing give all that back; framed_proc
            // keeps the caption from being drawn.
            const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX);
            const LONG_PTR ex_style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, (ex_style & ~WS_EX_TOOLWINDOW) | WS_EX_APPWINDOW);
            showing = nullptr;
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

void FramedWindow::add_title_bar(bool with_logo){
    if (bar) return;
    for (int i = 0; i < children(); ++i){
        Fl_Widget* child = this->child(i);
        child->position(child->x(), child->y() + TITLE_BAR_H);
    }
    // Only taller: a window that isn't resizable doesn't move or resize
    // its children with it
    size(w(), h() + TITLE_BAR_H);

    // Not into whatever group is being built now
    Fl_Group* current = Fl_Group::current();
    Fl_Group::current(nullptr);
    bar = new TitleBar(*this, with_logo);
    Fl_Group::current(current);
    // First, so it's drawn first: nothing is over it anyway
    insert(*bar, 0);

    // So FLTK's own sizes leave out the system's title bar and border
    border(0);
}

int FramedWindow::title_bar_h() const {
    return bar ? TITLE_BAR_H : 0;
}

void FramedWindow::label(const char* text){
    Fl_Double_Window::label(text);
    if (bar) bar->redraw();
}

void FramedWindow::resize(int x, int y, int w, int h){
    Fl_Double_Window::resize(x, y, w, h);
    // Asked for by the app, not Windows saying where the window is now:
    // FLTK placed it with the frame added, so it's placed again without.
    // Windows then says so, which comes back here.
    if (!bar || reporting || !shown()) return;
    const HWND hwnd = fl_xid(this);
    if (!hwnd) return;
    const float scale = Fl::screen_scale(screen_num());
    SetWindowPos(hwnd, nullptr, static_cast<int>(x * scale), static_cast<int>(y * scale), static_cast<int>(w * scale),
                 static_cast<int>(h * scale), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void FramedWindow::show(){
    if (!bar || shown()){
        Fl_Double_Window::show();
        return;
    }
    // Placed by the app, or where it was last hidden: inside the work area
    // of the screen most of it is on, so its bar isn't under the taskbar or
    // off the screen. Off every screen, e.g. one unplugged since, or not
    // placed, in the middle of the screen the mouse is on: Windows would
    // put a borderless window in the primary screen's corner, under a
    // taskbar along the top.
    int screen = -1, sx = 0, sy = 0, sw = 0, sh = 0;
    if (placed){
        screen = Fl::screen_num(x(), y(), w(), h());
        Fl::screen_work_area(sx, sy, sw, sh, screen);
        const bool on_it = x() < sx + sw && x() + w() > sx && y() < sy + sh && y() + h() > sy;
        if (on_it) position(std::clamp(x(), sx, std::max(sx, sx + sw - w())), std::clamp(y(), sy, std::max(sy, sy + sh - h())));
        else screen = -1;
    }
    if (screen < 0){
        int mouse_x, mouse_y;
        Fl::get_mouse(mouse_x, mouse_y);
        screen = Fl::screen_num(mouse_x, mouse_y);
        Fl::screen_work_area(sx, sy, sw, sh, screen);
        position(sx + std::max(0, (sw - w()) / 2), sy + std::max(0, (sh - h()) / 2));
    }
    // With more than one screen, FLTK would put the app's first window with
    // its corner at the mouse, kept on the screen but not off the taskbar.
    // Told the screen, it keeps the place above.
    screen_num(screen);
    // Without it FLTK lets Windows choose, which puts it in the corner.
    // position() only sets it when the place changes, so not when the
    // window opens where it was hidden.
    force_position(1);

    // Only for the HWND show() makes
    showing = this;
    const HHOOK hook = SetWindowsHookExW(WH_CBT, on_cbt, nullptr, GetCurrentThreadId());
    Fl_Double_Window::show();
    if (hook) UnhookWindowsHookEx(hook);
    showing = nullptr;
    placed = true;

    // The shadow: Windows draws it for a window whose frame reaches into
    // what it draws itself, here by a pixel along the top
    if (const HWND hwnd = fl_xid(this)){
        const MARGINS margins{0, 0, 1, 0};
        DwmExtendFrameIntoClientArea(hwnd, &margins);
    }
}

#endif
