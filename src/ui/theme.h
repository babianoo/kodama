#pragma once

// FLTK
#include <FL/Enumerations.H>

// The app's look, from the product persona in PLAN.md phase 10: a white
// shirt, blue jeans, brown leather shoes.

// Height of pill-shaped widgets like the search bar.
inline constexpr int PILL_H = 30;

// How round buttons and fields are: their corners' radius
inline constexpr int CORNER = 6;

// ---- The palette ----

// The window: warm off-white, like a cotton shirt
inline const Fl_Color SHIRT = fl_rgb_color(247, 244, 238);
// Fields, panels and buttons on it
inline const Fl_Color SURFACE = fl_rgb_color(255, 255, 255);
// Text
inline const Fl_Color INK = fl_rgb_color(30, 38, 51);
// The edge of buttons and fields
inline const Fl_Color LINE = fl_rgb_color(201, 193, 178);
// Main buttons and the selection
inline const Fl_Color DENIM = fl_rgb_color(46, 74, 107);
// The waveform and quiet fills
inline const Fl_Color WASHED_DENIM = fl_rgb_color(124, 153, 190);
// The word picked, a card made
inline const Fl_Color COGNAC = fl_rgb_color(154, 90, 46);
// Jeans' top-stitching: small details only, never text
inline const Fl_Color STITCH_GOLD = fl_rgb_color(217, 164, 65);
// Behind words whisper isn't sure of
inline const Fl_Color UNSURE_TINT = fl_rgb_color(245, 227, 179);
// What went wrong: a brick red, warm like the rest
inline const Fl_Color ERROR_RED = fl_rgb_color(166, 58, 44);

// Grey for text that's less important than what's around it, like a
// reading or a note under a setting
inline const Fl_Color DIM = fl_rgb_color(91, 100, 114);
// For what's selected or in progress
inline const Fl_Color ACCENT = DENIM;
// Behind what's picked or selected in a list on a white surface: the
// dictionary entry a card gets, a stashed line, a search in History. A
// light tint of the picked radio circle's cognac.
inline const Fl_Color PICKED_TINT = fl_color_average(COGNAC, SURFACE, 0.08f);

class Fl_Button;
// Makes a window's main button stand out: denim, with white text, e.g.
// Add to Anki
void main_button(Fl_Button* button);

// Fills a pill in color: a circle when w == h, a rounded bar when it's
// wider. Smooth-edged, unlike fl_pie() and fl_rounded_rectf(), which on
// Windows draw with stair-stepped edges that look cut off at this size.
void fill_pill(int x, int y, int w, int h, Fl_Color color);

// Inside a radio button's circle while the mouse is down on it
inline const Fl_Color RADIO_PRESSED = fl_rgb_color(200, 200, 200);

// A radio button's circle, d pixels wide, at (x, y): filled, outlined in
// edge, and with a dot of dot_color in the middle if it's picked. Like the
// circles that pick a dictionary entry: grey when not picked, cognac with
// a cognac dot when picked. Pass colors already dimmed for an inactive
// widget.
void draw_radio_circle(int x, int y, int d, Fl_Color fill, Fl_Color edge, bool picked, Fl_Color dot_color);

// A window's sidebar: a bit darker than the window, so it stands apart
// from what's beside it. A function, not a constant: the background color
// can still change (e.g. with -bg) before the first window is created.
Fl_Color sidebar_color();

// Sets the colors, the fonts, how buttons and fields are drawn, and the
// tooltips' color. Call once in main(), before any window is created.
void init_theme();

// Sets again what the first window's show(argc, argv) undoes: it reloads
// the scheme, which puts FLTK's own buttons and fields back, and takes the
// system's selection color. Call right after it, before the window is
// drawn.
void reapply_theme();
