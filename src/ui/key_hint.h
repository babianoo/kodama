#pragma once

#include <string>
#include <utility>
#include <vector>

// FLTK
#include <FL/Fl_Button.H>
#include <FL/Fl_Widget.H>

// Shortcuts shown next to what they do, as small keys, e.g. [Space] on the
// Play button: the app shows how it's used instead of hiding it in
// tooltips (PLAN.md phase 10).

// Width of a key with this name on it
int key_width(const char* key);
// Draws a key with this name on it, its left edge at x, centered on
// center_y. Greyed out unless active.
void draw_key(const char* key, int x, int center_y, bool active = true);

// A button with its shortcut's key after its label, e.g. "Play [Space]".
// The key is drawn only; the shortcut is still set with shortcut().
class KeyButton : public Fl_Button {
public:
    KeyButton(int x, int y, int w, int h, const char* label, std::string key);

protected:
    void draw() override;

private:
    std::string key;
};

// A row of keys, each followed by what it does in grey, e.g.
// "[F2] switches  [Space] plays the selected audio"
class KeyHints : public Fl_Widget {
public:
    // Each hint is a key and what it does
    KeyHints(int x, int y, int w, int h, std::vector<std::pair<std::string, std::string>> hints);

    void hints(std::vector<std::pair<std::string, std::string>> new_hints);
    // How wide they all are, side by side, e.g. to center them
    int natural_w() const;

protected:
    void draw() override;

private:
    std::vector<std::pair<std::string, std::string>> hints_;
};
