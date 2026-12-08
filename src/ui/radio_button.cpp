#include "ui/radio_button.h"

// FLTK
#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include "ui/theme.h"

// The circle's width, as in the dictionary's results
static constexpr int CIRCLE_D = 12;
// Space before the circle, and between it and the label
static constexpr int CIRCLE_PAD = 2, LABEL_GAP = 6;

RadioButton::RadioButton(int x, int y, int w, int h, const char* label)
    : Fl_Round_Button(x, y, w, h, label){
    type(FL_RADIO_BUTTON);
}

void RadioButton::draw(){
    if (box()) draw_box(box(), color());
    const auto shade = [this](Fl_Color color){ return active_r() ? color : fl_inactive(color); };
    const bool picked = value();
    const int left = x() + CIRCLE_PAD, top = y() + (h() - CIRCLE_D) / 2;
    draw_radio_circle(left, top, CIRCLE_D, shade(Fl::pushed() == this ? radio_pressed_color() : SURFACE),
                      shade(picked ? COGNAC : DIM), picked, shade(COGNAC));

    const int label_x = CIRCLE_PAD + CIRCLE_D + LABEL_GAP;
    draw_label(x() + label_x, y(), w() - label_x, h());
    if (Fl::focus() == this) draw_focus();
}
