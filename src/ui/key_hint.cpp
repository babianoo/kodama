#include "ui/key_hint.h"

#include <cmath>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/fl_draw.H>

#include "ui/theme.h"

// A key: its name in small bold type, on white, with a thicker edge at the
// bottom like a keyboard key's
static constexpr int KEY_FONT_SIZE = 11;
static constexpr int KEY_H = 18;
static constexpr int KEY_PAD = 5;
static constexpr int KEY_CORNER = 4;
// Between a label and its key
static constexpr int KEY_GAP = 8;
// Between one hint and the next
static constexpr int HINT_GAP = 18;

int key_width(const char* key){
    fl_font(FL_HELVETICA_BOLD, KEY_FONT_SIZE);
    return static_cast<int>(std::ceil(fl_width(key))) + 2 * KEY_PAD;
}

void draw_key(const char* key, int x, int center_y, bool active){
    const int w = key_width(key);
    const int y = center_y - KEY_H / 2;
    const auto shade = [active](Fl_Color c){ return active ? c : fl_inactive(c); };
    fl_color(shade(LINE));
    fl_rounded_rectf(x, y, w, KEY_H, KEY_CORNER);
    // One pixel in at the top and sides, two at the bottom
    fl_color(shade(SURFACE));
    fl_rounded_rectf(x + 1, y + 1, w - 2, KEY_H - 3, KEY_CORNER - 1);
    fl_font(FL_HELVETICA_BOLD, KEY_FONT_SIZE);
    fl_color(shade(INK));
    fl_draw(key, x, y, w, KEY_H - 1, FL_ALIGN_CENTER);
}

KeyButton::KeyButton(int x, int y, int w, int h, const char* label, std::string key)
    : Fl_Button(x, y, w, h, label), key(std::move(key)){
    box(FL_ROUND_UP_BOX);
}

void KeyButton::draw(){
    // As Fl_Button draws itself, without its label
    const bool down = value() != 0;
    const Fl_Boxtype shown_box = down ? (down_box() ? down_box() : fl_down(box())) : box();
    draw_box(shown_box, down ? selection_color() : color());

    // The label, then its key, centered together
    const char* text = label() ? label() : "";
    fl_font(labelfont(), labelsize());
    const int text_w = static_cast<int>(std::ceil(fl_width(text)));
    const int whole_w = text_w + KEY_GAP + key_width(key.c_str());
    const int left = x() + (w() - whole_w) / 2;
    fl_font(labelfont(), labelsize());
    fl_color(active_r() ? labelcolor() : fl_inactive(labelcolor()));
    fl_draw(text, left, y(), text_w, h(), FL_ALIGN_LEFT);
    draw_key(key.c_str(), left + text_w + KEY_GAP, y() + h() / 2, active_r());
}

// Between a key and what it does
static constexpr int HINT_KEY_GAP = KEY_GAP / 2 + 2;

KeyHints::KeyHints(int x, int y, int w, int h, std::vector<std::pair<std::string, std::string>> hints)
    : Fl_Widget(x, y, w, h), hints_(std::move(hints)){
    box(FL_NO_BOX);
    labelsize(13);
}

void KeyHints::hints(std::vector<std::pair<std::string, std::string>> new_hints){
    hints_ = std::move(new_hints);
    redraw();
}

int KeyHints::natural_w() const {
    int total = 0;
    for (const auto& [key, what] : hints_){
        if (total > 0) total += HINT_GAP;
        total += key_width(key.c_str()) + HINT_KEY_GAP;
        fl_font(FL_HELVETICA, labelsize());
        total += static_cast<int>(std::ceil(fl_width(what.c_str())));
    }
    return total;
}

void KeyHints::draw(){
    // The window's background behind it, since a box would add an edge
    fl_color(parent() ? parent()->color() : FL_BACKGROUND_COLOR);
    fl_rectf(x(), y(), w(), h());
    fl_push_clip(x(), y(), w(), h());
    int at = x();
    for (const auto& [key, what] : hints_){
        draw_key(key.c_str(), at, y() + h() / 2, active_r());
        at += key_width(key.c_str()) + HINT_KEY_GAP;
        fl_font(FL_HELVETICA, labelsize());
        fl_color(DIM);
        const int what_w = static_cast<int>(std::ceil(fl_width(what.c_str())));
        fl_draw(what.c_str(), at, y(), what_w, h(), FL_ALIGN_LEFT);
        at += what_w + HINT_GAP;
    }
    fl_pop_clip();
}
