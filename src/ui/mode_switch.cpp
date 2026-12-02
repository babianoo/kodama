#include "ui/mode_switch.h"

// FLTK
#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include "ui/theme.h"

// The green of a dot, like the dictionary's "common word"
static const Fl_Color DOT = fl_rgb_color(46, 158, 68);
static constexpr int DOT_D = 7;
static constexpr int DOT_GAP = 6;

ModeSwitch::ModeSwitch(int x, int y, int w, int h, const char* first, const char* second)
    : Fl_Widget(x, y, w, h), names{first, second}{
    box(FL_ROUND_UP_BOX);
    labelsize(14);
    clear_visible_focus();
}

void ModeSwitch::value(int index){
    if (index == chosen || index < 0 || index > 1) return;
    chosen = index;
    redraw();
}

void ModeSwitch::enable(int index, bool enabled){
    on[static_cast<size_t>(index)] = enabled;
    redraw();
}

void ModeSwitch::dot(int index, bool shown){
    if (dots[static_cast<size_t>(index)] == shown) return;
    dots[static_cast<size_t>(index)] = shown;
    redraw();
}

void ModeSwitch::choose(int index){
    if (index == chosen || !on[static_cast<size_t>(index)]) return;
    chosen = index;
    redraw();
    do_callback();
}

void ModeSwitch::draw(){
    // The pill, like a button's, and the chosen half as a blue pill in it
    draw_box(box(), x(), y(), w(), h(), FL_BACKGROUND_COLOR);
    const int half = w() / 2;
    const int chosen_x = x() + chosen * half;
    fl_draw_box(FL_ROUND_UP_BOX, chosen_x, y(), chosen == 0 ? half : w() - half, h(), ACCENT);

    for (int i = 0; i < 2; ++i){
        const auto index = static_cast<size_t>(i);
        const int seg_x = x() + i * half;
        const int seg_w = i == 0 ? half : w() - half;
        const bool is_chosen = i == chosen;
        fl_font(is_chosen ? FL_HELVETICA_BOLD : FL_HELVETICA, labelsize());
        Fl_Color color = is_chosen ? FL_WHITE : FL_FOREGROUND_COLOR;
        if (!on[index]) color = fl_inactive(color);

        // The name centred, with the dot after it if there's one
        const int text_w = static_cast<int>(fl_width(names[index].c_str()));
        const int whole_w = text_w + (dots[index] ? DOT_GAP + DOT_D : 0);
        const int text_x = seg_x + (seg_w - whole_w) / 2;
        fl_color(color);
        fl_draw(names[index].c_str(), text_x, y(), text_w + 1, h(), FL_ALIGN_LEFT);
        if (dots[index]){
            fl_color(is_chosen ? FL_WHITE : DOT);
            fl_pie(text_x + text_w + DOT_GAP, y() + (h() - DOT_D) / 2, DOT_D, DOT_D, 0, 360);
        }
    }
}

int ModeSwitch::handle(int event){
    switch (event){
    case FL_ENTER:
    case FL_MOVE:
        // For the tooltip
        return 1;
    case FL_PUSH:
        if (Fl::event_button() == FL_LEFT_MOUSE) choose(Fl::event_x() < x() + w() / 2 ? 0 : 1);
        return 1;
    case FL_SHORTCUT:
        if (Fl::event_key() == FL_F + 2 && !Fl::event_state(FL_SHIFT | FL_CTRL | FL_ALT | FL_META)){
            choose(1 - chosen);
            return 1;
        }
        return 0;
    default:
        return Fl_Widget::handle(event);
    }
}
