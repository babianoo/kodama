#include "ui/category_button.h"

// FLTK
#include <FL/fl_draw.H>
#include <FL/Fl_Group.H>

#include "ui/theme.h"

// Width of the bar along the selected one's right edge
static constexpr int BAR_W = 3;
// How much cognac is in the selected one's tint. A little more than the
// dictionary's 0.08, which is on white: the sidebar is darker.
static constexpr float SELECTED_TINT = 0.12f;

CategoryButton::CategoryButton(int x, int y, int w, int h, const char* label, int indent)
    : Fl_Button(x, y, w, h, label), indent(indent){
    type(FL_RADIO_BUTTON);
    clear_visible_focus();    // No dotted focus ring after a click
}

void CategoryButton::draw(){
    // The sidebar's color, so it looks like part of it. The selected one is
    // tinted cognac, like the picked entry in the dictionary's results.
    const Fl_Color sidebar = parent()->color();
    draw_box(FL_FLAT_BOX, value() ? fl_color_average(COGNAC, sidebar, SELECTED_TINT) : sidebar);
    fl_font(value() ? FL_HELVETICA_BOLD : FL_HELVETICA, labelsize());
    fl_color(value() ? FL_FOREGROUND_COLOR : DIM);
    fl_draw(label(), x() + indent, y(), w() - indent, h(), FL_ALIGN_LEFT);
    if (value()){
        fl_color(ACCENT);
        fl_rectf(x() + w() - BAR_W, y(), BAR_W, h());
    }
}
