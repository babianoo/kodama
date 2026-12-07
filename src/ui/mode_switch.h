#pragma once

#include <array>
#include <string>

// FLTK
#include <FL/Fl_Widget.H>

// Two choices side by side in one box, e.g. Audio | Screen, the chosen one
// filled in denim. Clicking the other one, or pressing F2, switches to it,
// and the callback runs. Either can be turned off, e.g. Audio when there's
// no audio, and either can show a small cognac dot after its name, e.g.
// that it has text waiting.
class ModeSwitch : public Fl_Widget {
public:
    ModeSwitch(int x, int y, int w, int h, const char* first, const char* second);

    // 0 or 1
    int value() const { return chosen; }
    // Chooses index without calling the callback
    void value(int index);
    // Whether index can be chosen. The chosen one stays chosen.
    void enable(int index, bool on);
    bool enabled(int index) const { return on[static_cast<size_t>(index)]; }
    void dot(int index, bool shown);

    int handle(int event) override;

protected:
    void draw() override;

private:
    std::array<std::string, 2> names;
    std::array<bool, 2> on{true, true};
    std::array<bool, 2> dots{false, false};
    int chosen = 0;

    // Chooses index if it can be, and calls the callback
    void choose(int index);
};
