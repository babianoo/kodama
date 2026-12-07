#pragma once

// FLTK
#include <FL/Fl_Round_Button.H>

// A radio button drawn like the circles that pick a dictionary entry: a
// white circle outlined in grey, or in cognac with a cognac dot when it's
// picked, then its label. Selecting one deselects the others in its group.
class RadioButton : public Fl_Round_Button {
public:
    RadioButton(int x, int y, int w, int h, const char* label = nullptr);

    void draw() override;
};
