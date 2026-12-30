#pragma once

// FLTK
#include <FL/Enumerations.H>
#include <FL/Fl_Box.H>

// The app's look, from the product persona in PLAN.md phase 10: a white
// shirt, blue jeans, brown leather shoes.

// Height of pill-shaped widgets like the search bar.
inline constexpr int PILL_H = 30;

// How round buttons and fields are: their corners' radius
inline constexpr int CORNER = 6;

// ---- The palette ----

// Each color is one of FLTK's free color slots rather than an RGB value,
// so switching between the light and the dark theme changes it everywhere
// at once, also in widgets that were given it before. The comments say
// what each is in the light theme; the dark one keeps the roles, as the
// same clothes at night. set_dark_theme() fills them in.

// The window: warm off-white, like a cotton shirt
inline constexpr Fl_Color SHIRT = FL_FREE_COLOR + 0;
// Fields, panels and buttons on it
inline constexpr Fl_Color SURFACE = FL_FREE_COLOR + 1;
// Text
inline constexpr Fl_Color INK = FL_FREE_COLOR + 2;
// The edge of buttons and fields
inline constexpr Fl_Color LINE = FL_FREE_COLOR + 3;
// Main buttons and the selection
inline constexpr Fl_Color DENIM = FL_FREE_COLOR + 4;
// The waveform and quiet fills
inline constexpr Fl_Color WASHED_DENIM = FL_FREE_COLOR + 5;
// The word picked, a card made
inline constexpr Fl_Color COGNAC = FL_FREE_COLOR + 6;
// Jeans' top-stitching: small details only, never text. Mixed into what's
// behind them, the parts of the waveform that are transcribed.
inline constexpr Fl_Color STITCH_GOLD = FL_FREE_COLOR + 7;
// Behind words whisper isn't sure of
inline constexpr Fl_Color UNSURE_TINT = FL_FREE_COLOR + 8;
// What went wrong: a brick red, warm like the rest
inline constexpr Fl_Color ERROR_RED = FL_FREE_COLOR + 9;

// Grey for text that's less important than what's around it, like a
// reading or a note under a setting
inline constexpr Fl_Color DIM = FL_FREE_COLOR + 10;
// For what's selected or in progress
inline constexpr Fl_Color ACCENT = DENIM;
// Behind what's picked or selected in a list on a white surface: the
// dictionary entry a card gets, a stashed line, a search in History. A
// light tint of the picked radio circle's cognac.
inline constexpr Fl_Color PICKED_TINT = FL_FREE_COLOR + 11;
// A main button held down: a darker denim
inline constexpr Fl_Color DENIM_PRESSED = FL_FREE_COLOR + 12;
// Behind a small denim tag, like a dictionary entry's "common"
inline constexpr Fl_Color DENIM_TINT = FL_FREE_COLOR + 13;
// The icons' lines (icons.h): denim, a lighter one in the dark theme
inline constexpr Fl_Color ICON = FL_FREE_COLOR + 14;
// A window's sidebar: see sidebar_color()
inline constexpr Fl_Color SIDEBAR = FL_FREE_COLOR + 15;
static_assert(SIDEBAR < FL_FREE_COLOR + FL_NUM_FREE_COLOR, "FLTK has no more free color slots");
// The line of a pitch accent's diagram, over the high morae and under the
// low ones: the brick red, as there's no free slot for a color of its own
inline constexpr Fl_Color PITCH_LINE = ERROR_RED;

// Whether the dark theme is in use
bool dark_theme();

// Switches to the dark theme or back, and redraws the windows that are
// open. Nothing happens if it's already in use.
void set_dark_theme(bool dark);

class Fl_Image;
// An icon from icons.h, size pixels square, with its lines in color, which
// is worked out each time it's drawn, so it follows the theme. Made once
// per icon, size and color, and kept for the program's life: a widget can
// borrow it and never free it.
Fl_Image* icon_image(const char* svg, int size, Fl_Color color = ICON);

class Fl_Button;
// Makes a window's main button stand out: denim, with white text, e.g.
// Add to Anki
void main_button(Fl_Button* button);

// Fills a pill in color: a circle when w == h, a rounded bar when it's
// wider. Smooth-edged, unlike fl_pie() and fl_rounded_rectf(), which on
// Windows draw with stair-stepped edges that look cut off at this size.
void fill_pill(int x, int y, int w, int h, Fl_Color color);

// Inside a radio button's circle while the mouse is down on it
Fl_Color radio_pressed_color();

// A radio button's circle, d pixels wide, at (x, y): filled, outlined in
// edge, and with a dot of dot_color in the middle if it's picked. Like the
// circles that pick a dictionary entry: grey when not picked, cognac with
// a cognac dot when picked. Pass colors already dimmed for an inactive
// widget.
void draw_radio_circle(int x, int y, int d, Fl_Color fill, Fl_Color edge, bool picked, Fl_Color dot_color);

// A window's sidebar: a bit darker than the window, so it stands apart
// from what's beside it. SIDEBAR, worked out again by reapply_theme(),
// since the background color can still change (e.g. with -bg) when the
// first window is shown.
Fl_Color sidebar_color();

// A box filled with a blend of two colors, worked out each time it's
// drawn, so it follows the theme: e.g. a thin line between the edge's
// color and the surface's. weight is how much of a there is, from 0 to 1.
class BlendBox : public Fl_Box {
public:
    BlendBox(int x, int y, int w, int h, Fl_Color a, Fl_Color b, float weight);

protected:
    void draw() override;

private:
    Fl_Color a, b;
    float weight;
};

// Sets the colors, the fonts, how buttons and fields are drawn, and the
// tooltips' color. Call once in main(), before any window is created.
void init_theme();

// Sets again what the first window's show(argc, argv) undoes: it reloads
// the scheme, which puts FLTK's own buttons and fields back, and takes the
// system's selection color. Call right after it, before the window is
// drawn.
void reapply_theme();
