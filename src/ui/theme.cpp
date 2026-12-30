#include "ui/theme.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_Window.H>
#include <FL/fl_config.h>
#include <FL/fl_draw.H>
#include <FL/Fl_Tooltip.H>

#ifdef _WIN32
// Already defined by MinGW's C++ library, so std::min isn't broken
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifdef HAVE_FONTCONFIG
#include <fontconfig/fontconfig.h>
#include "core/config_dir.h"
#endif

// ---- Fonts ----

// IBM Plex Sans JP (SIL Open Font License, resources/fonts/OFL.txt): one
// family for Latin and Japanese, so a transcript and its translation
// look alike. Regular and Bold; it has no italic.
static constexpr const char* FONT_FAMILY = "IBM Plex Sans JP";

#ifdef _WIN32
// Adds a font built into the .exe (resources/kodama.rc) to this process's
// fonts. Windows keeps its own copy.
static bool add_font_resource(const wchar_t* name){
    HMODULE exe = GetModuleHandleW(nullptr);
    // RT_RCDATA, as a wide string: windows.h makes it a narrow one here
    HRSRC resource = FindResourceW(exe, name, MAKEINTRESOURCEW(10));
    if (!resource) return false;
    HGLOBAL loaded = LoadResource(exe, resource);
    const DWORD size = SizeofResource(exe, resource);
    void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes || size == 0) return false;
    DWORD count = 0;
    return AddFontMemResourceEx(bytes, size, nullptr, &count) && count > 0;
}
#endif

// Makes the app's fonts available to it. False if they couldn't be, and
// the app then keeps FLTK's.
static bool load_fonts(){
#ifdef _WIN32
    return add_font_resource(L"FONT_REGULAR") && add_font_resource(L"FONT_BOLD");
#elif defined(HAVE_FONTCONFIG)
    // Next to the program, as the build leaves them, or installed the
    // Unix way with the program in bin, in share/kodama beside that
    namespace fs = std::filesystem;
    const fs::path program = program_dir();
    std::error_code error;
    fs::path folder = program / "fonts";
    if (!fs::exists(folder, error)) folder = program.parent_path() / "share" / "kodama" / "fonts";
    for (const char* file : {"IBMPlexSansJP-Regular.ttf", "IBMPlexSansJP-Bold.ttf"}){
        const std::string path = (folder / file).string();
        if (!FcConfigAppFontAddFile(nullptr, reinterpret_cast<const FcChar8*>(path.c_str()))) return false;
    }
    return true;
#else
    return false;
#endif
}

// Puts the app's fonts in place of FLTK's Helvetica, the font every
// widget uses unless told otherwise, so all text gets them, including
// what's drawn with FL_HELVETICA by name. What was italic is plain.
static void use_fonts(){
#if defined(FLTK_USE_PANGO) || defined(FLTK_USE_WAYLAND)
    // Pango takes the style in the name. FLTK's headers don't say when it
    // uses Pango, but one built for Wayland always does, on X11 too. Given
    // the 'B' below, it would look for a font called "BIBM Plex Sans JP",
    // and bold text would be in whatever font the system has instead.
    static const std::string regular = FONT_FAMILY, bold = std::string(FONT_FAMILY) + " Bold";
#else
    // Elsewhere the name's first character is its style: ' ' plain, 'B'
    // bold
    static const std::string regular = std::string(" ") + FONT_FAMILY, bold = std::string("B") + FONT_FAMILY;
#endif
    Fl::set_font(FL_HELVETICA, regular.c_str());
    Fl::set_font(FL_HELVETICA_BOLD, bold.c_str());
    Fl::set_font(FL_HELVETICA_ITALIC, regular.c_str());
    Fl::set_font(FL_HELVETICA_BOLD_ITALIC, bold.c_str());
}

// ---- Buttons and fields ----

// A radio button's circle, which FLTK draws as a small square
// FL_ROUND_DOWN_BOX
static bool is_radio_circle(int w, int h){
    return w == h && w <= 20;
}

// A rounded rectangle with a 1 px edge, or a circle. Small boxes, like a
// checkbox's, get smaller corners, so they stay square.
static void draw_rounded(int x, int y, int w, int h, Fl_Color fill, Fl_Color edge, bool circle = false){
    const int r = circle ? w / 2 : std::min(CORNER, std::min(w, h) / 4);
    if (!Fl::draw_box_active()){
        fill = fl_inactive(fill);
        edge = fl_inactive(edge);
    }
    fl_color(edge);
    fl_rounded_rectf(x, y, w, h, r);
    fl_color(fill);
    fl_rounded_rectf(x + 1, y + 1, w - 2, h - 2, std::max(r - 1, 0));
}

// How bright color looks, from 0 to 255
static int brightness(Fl_Color color){
    uchar r, g, b;
    Fl::get_color(color, r, g, b);
    return (r * 299 + g * 587 + b * 114) / 1000;
}

// Colored fills (a main button, the red recording one) are their own
// edge, and so are ones far darker or lighter than the fields. Greys
// near them, like the fields themselves, get LINE.
static Fl_Color edge_for(Fl_Color fill){
    uchar r, g, b;
    Fl::get_color(fill, r, g, b);
    const int chroma = std::max({r, g, b}) - std::min({r, g, b});
    const bool own_edge = chroma >= 48 || std::abs(brightness(fill) - brightness(SURFACE)) >= 128;
    return own_edge ? fill : LINE;
}

// A button at rest. One in the window's color is drawn white, so it
// stands out from the window like a panel.
static void up_box(int x, int y, int w, int h, Fl_Color c){
    const Fl_Color fill = c == FL_BACKGROUND_COLOR ? FL_BACKGROUND2_COLOR : c;
    draw_rounded(x, y, w, h, fill, edge_for(fill));
}

// A field, or a plain button held down: flat, in its own color
static void down_box(int x, int y, int w, int h, Fl_Color c){
    draw_rounded(x, y, w, h, c, edge_for(c));
}

// A round button held down: a little darker than its color. A radio
// button's circle (also this box) isn't.
static void round_down_box(int x, int y, int w, int h, Fl_Color c){
    const bool circle = is_radio_circle(w, h);
    const Fl_Color fill = circle ? c : fl_color_average(c, FL_BLACK, 0.92f);
    draw_rounded(x, y, w, h, fill, edge_for(fill), circle);
}

// Redraws FLTK's raised, sunken and round boxes flat, with rounded
// corners: every button and field in the app. After Fl::scheme(), which
// sets them too.
static void use_boxes(){
    Fl::set_boxtype(FL_UP_BOX, up_box, 2, 2, 4, 4);
    Fl::set_boxtype(FL_THIN_UP_BOX, up_box, 2, 2, 4, 4);
    Fl::set_boxtype(FL_ROUND_UP_BOX, up_box, 2, 2, 4, 4);
    Fl::set_boxtype(FL_DOWN_BOX, down_box, 2, 2, 4, 4);
    Fl::set_boxtype(FL_THIN_DOWN_BOX, down_box, 2, 2, 4, 4);
    Fl::set_boxtype(FL_ROUND_DOWN_BOX, round_down_box, 2, 2, 4, 4);
}

// ---- The palette ----

namespace {

struct Rgb {
    uchar r, g, b;
};

// The colors of a theme, in the order of the slots in theme.h
struct Palette {
    Rgb shirt, surface, ink, line, denim, washed_denim, cognac, stitch_gold, unsure_tint, error_red, dim, denim_tint,
        icon;
    // How much of the cognac is in PICKED_TINT: more on a dark surface,
    // where a little doesn't show
    float picked_weight;
};

constexpr Palette LIGHT{
    .shirt = {247, 244, 238},
    .surface = {255, 255, 255},
    .ink = {30, 38, 51},
    .line = {201, 193, 178},
    .denim = {46, 74, 107},
    .washed_denim = {124, 153, 190},
    .cognac = {154, 90, 46},
    .stitch_gold = {217, 164, 65},
    .unsure_tint = {245, 227, 179},
    .error_red = {166, 58, 44},
    .dim = {91, 100, 114},
    .denim_tint = {220, 228, 238},
    .icon = {46, 74, 107},
    .picked_weight = 0.08f,
};

// The same clothes at night: a dark blue-grey room, the shirt's white for
// the text, and the denim, cognac and red a little lighter, so they still
// stand out from it. The waveform's quiet denim is darker instead, so the
// selected part stays the brighter one.
constexpr Palette DARK{
    .shirt = {31, 35, 42},
    .surface = {42, 47, 56},
    .ink = {232, 228, 220},
    .line = {74, 80, 91},
    .denim = {79, 121, 168},
    .washed_denim = {88, 110, 138},
    .cognac = {184, 116, 68},
    .stitch_gold = {217, 164, 65},
    .unsure_tint = {88, 72, 38},
    .error_red = {214, 96, 80},
    .dim = {150, 157, 168},
    .denim_tint = {48, 64, 86},
    .icon = {143, 174, 212},
    .picked_weight = 0.16f,
};

bool dark = false;

void set_slot(Fl_Color slot, Rgb rgb){
    Fl::set_color(slot, rgb.r, rgb.g, rgb.b);
}

// Puts color's red, green and blue in slot, color being a slot itself or
// RGB
void set_slot(Fl_Color slot, Fl_Color color){
    uchar r, g, b;
    Fl::get_color(color, r, g, b);
    Fl::set_color(slot, r, g, b);
}

// Fills the palette's slots and FLTK's own colors with palette's
void use_palette(const Palette& palette){
    set_slot(SHIRT, palette.shirt);
    set_slot(SURFACE, palette.surface);
    set_slot(INK, palette.ink);
    set_slot(LINE, palette.line);
    set_slot(DENIM, palette.denim);
    set_slot(WASHED_DENIM, palette.washed_denim);
    set_slot(COGNAC, palette.cognac);
    set_slot(STITCH_GOLD, palette.stitch_gold);
    set_slot(UNSURE_TINT, palette.unsure_tint);
    set_slot(ERROR_RED, palette.error_red);
    set_slot(DIM, palette.dim);
    set_slot(DENIM_TINT, palette.denim_tint);
    set_slot(ICON, palette.icon);
    set_slot(PICKED_TINT, fl_color_average(COGNAC, SURFACE, palette.picked_weight));
    set_slot(DENIM_PRESSED, fl_color_average(DENIM, FL_BLACK, 0.8f));

    Fl::background(palette.shirt.r, palette.shirt.g, palette.shirt.b);
    Fl::background2(palette.surface.r, palette.surface.g, palette.surface.b);
    Fl::foreground(palette.ink.r, palette.ink.g, palette.ink.b);
}

} // namespace

void init_theme(){
    Fl::scheme("gtk+");
    use_palette(LIGHT);
    // The fields' color rather than FLTK's default yellow
    Fl_Tooltip::color(SURFACE);
    Fl_Tooltip::textcolor(INK);
    if (load_fonts()) use_fonts();
    else std::cerr << "Couldn't load the app's fonts: using FLTK's\n";
    reapply_theme();
}

void reapply_theme(){
    use_boxes();
    set_slot(FL_SELECTION_COLOR, DENIM);
    // Darker than the window in both themes: in the dark one by more, as
    // a little doesn't show there
    set_slot(SIDEBAR, fl_color_average(FL_BACKGROUND_COLOR, FL_BLACK, dark ? 0.8f : 0.92f));
}

bool dark_theme(){
    return dark;
}

void set_dark_theme(bool on){
    if (on == dark) return;
    dark = on;
    use_palette(dark ? DARK : LIGHT);
    reapply_theme();
    for (Fl_Window* window = Fl::first_window(); window; window = Fl::next_window(window)) window->redraw();
}

void main_button(Fl_Button* button){
    button->color(DENIM);
    button->selection_color(DENIM_PRESSED);
    button->labelcolor(FL_WHITE);
}

void fill_pill(int x, int y, int w, int h, Fl_Color color){
    if (w <= 0 || h <= 0) return;
    // FLTK's own fills aren't anti-aliased on Windows, but its SVG images
    // are, so the pill is an SVG. One per size and color, made on first use
    // and kept: there are only a handful. By the color's RGB, as a palette
    // slot's changes with the theme.
    unsigned char r, g, b;
    Fl::get_color(color, r, g, b);
    static std::map<std::tuple<int, int, Fl_Color>, std::unique_ptr<Fl_SVG_Image>> pills;
    auto& pill = pills[{w, h, fl_rgb_color(r, g, b)}];
    if (!pill){
        char svg[256];
        std::snprintf(svg, sizeof svg,
            "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' viewBox='0 0 %d %d'>"
            "<rect width='%d' height='%d' rx='%g' fill='#%02x%02x%02x'/></svg>",
            w, h, w, h, w, h, std::min(w, h) / 2.0, r, g, b);
        pill = std::make_unique<Fl_SVG_Image>(nullptr, svg);
        pill->scale(w, h);
    }
    pill->draw(x, y);
}

void draw_radio_circle(int x, int y, int d, Fl_Color fill, Fl_Color edge, bool picked, Fl_Color dot_color){
    fill_pill(x, y, d, d, fill);
    if (picked){
        const int dot = d / 2;
        fill_pill(x + (d - dot) / 2, y + (d - dot) / 2, dot, dot, dot_color);
    }
    fl_color(edge);
    fl_arc(x, y, d, d, 0, 360);
}

Fl_Color radio_pressed_color(){
    return fl_color_average(INK, SURFACE, 0.25f);
}

Fl_Color sidebar_color(){
    return SIDEBAR;
}

BlendBox::BlendBox(int x, int y, int w, int h, Fl_Color a, Fl_Color b, float weight)
    : Fl_Box(x, y, w, h), a(a), b(b), weight(weight){
    box(FL_FLAT_BOX);
}

void BlendBox::draw(){
    draw_box(box(), fl_color_average(a, b, weight));
}

// ---- Icons ----

namespace {

// The color icons.h draws its lines in, which icon_image() replaces
constexpr std::string_view ICON_STROKE = "#2E4A6B";

// An icon drawn in its color's RGB at the time, from an SVG made for
// each RGB the first time it's needed
class ThemedIcon : public Fl_Image {
public:
    ThemedIcon(const char* svg, int size, Fl_Color color) : Fl_Image(size, size, 4), svg(svg), color(color){}

    Fl_Image* copy(int w, int h) const override {
        return new ThemedIcon(svg, std::max(w, h), color);
    }

    void draw(int x, int y, int w, int h, int cx, int cy) override {
        current().draw(x, y, w, h, cx, cy);
    }

    // Drawn as they are, inactive too: there's no copy of the pixels to
    // change
    void color_average(Fl_Color, float) override {}
    void desaturate() override {}

private:
    const char* const svg;
    const Fl_Color color;
    std::map<Fl_Color, std::unique_ptr<Fl_SVG_Image>> made;

    Fl_SVG_Image& current(){
        uchar r, g, b;
        Fl::get_color(color, r, g, b);
        std::unique_ptr<Fl_SVG_Image>& image = made[fl_rgb_color(r, g, b)];
        if (!image){
            std::string text = svg;
            char hex[8];
            std::snprintf(hex, sizeof hex, "#%02X%02X%02X", r, g, b);
            // Searching on after each replacement: the light theme's color
            // is ICON_STROKE itself, so from the start it would never end
            const std::string_view with = hex;
            for (size_t at = 0; (at = text.find(ICON_STROKE, at)) != std::string::npos; at += with.size())
                text.replace(at, ICON_STROKE.size(), with);
            image = std::make_unique<Fl_SVG_Image>(nullptr, text.c_str());
            image->scale(w(), h());
        }
        return *image;
    }
};

} // namespace

Fl_Image* icon_image(const char* svg, int size, Fl_Color color){
    static std::map<std::tuple<const char*, int, Fl_Color>, std::unique_ptr<ThemedIcon>> icons;
    std::unique_ptr<ThemedIcon>& icon = icons[{svg, size, color}];
    if (!icon) icon = std::make_unique<ThemedIcon>(svg, size, color);
    return icon.get();
}
