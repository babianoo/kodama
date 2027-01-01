#pragma once

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// FLTK
#include <FL/Fl_Widget.H>

// Where a mora of a pitch accent's diagram is said (pitch_accent.h)
enum class Pitch : unsigned char { None, High, Low };

// How a piece of text looks
struct TextStyle {
    Fl_Font font = FL_HELVETICA;    // FL_HELVETICA_BOLD, FL_HELVETICA_ITALIC...
    Fl_Fontsize size = FL_NORMAL_SIZE;
    Fl_Color color = FL_FOREGROUND_COLOR;
    // Filled in behind the text, like a highlighter's, if there's one. A
    // link's circle gets a dot of it in the middle instead.
    std::optional<Fl_Color> background{};
    // Filled in across the widget's whole width behind every line the text
    // is on, e.g. to set a few lines apart from the rest. On the first or
    // last line, it fills the padding above or below it too.
    std::optional<Fl_Color> band{};
    // If not None, the text is a mora of a pitch accent's diagram: a line
    // in PITCH_LINE runs over it if it's High, under it if Low. Spans of
    // these side by side are one diagram, its line joined by an upright
    // stroke where the pitch changes, and kept on one line when wrapping.
    // One span a mora.
    Pitch pitch = Pitch::None;
};

// A piece of text in one style. May contain '\n' and span several lines.
struct TextSpan {
    std::string text;
    TextStyle style{};
    // If not negative, the span is a small round button, like a radio
    // button's, and clicking it calls on_link()'s listener with this
    // number. It's a white circle as wide as the style's size, outlined in
    // its color, with a dot of its background in the middle if it has one.
    // The text isn't drawn; it only makes room for the circle, so make it
    // non-breaking spaces (U+00A0): plain ones would be trimmed or wrapped
    // at.
    int link = -1;
};

// Styled text that wraps to the widget's width and sets its own height to
// fit all of it, so it can sit inside a SmoothScroll.
//
// Lines wrap at spaces, or anywhere for long runs without spaces (like
// Japanese). Wrapped lines keep the line's indent, plus the "1. " of a
// numbered line or the "• " of a bulleted one. Unlike labels, '@' and '&' are drawn as is. A line is as
// tall as its biggest text, with room for a pitch diagram's line if it has
// one, and all its text sits on one baseline.
//
// The text can be selected by dragging over it, like in a text field, or a
// word of it by double-clicking.
// Releasing the mouse copies the selection for middle-click pasting, and
// Ctrl+C copies it to the clipboard. Ctrl+A selects everything.
// Right-clicking opens a menu with Copy and Select All; it leaves the
// selection as it is, so Copy copies what was selected before.
//
// Uses selection_color() behind the selected part. A drag can't start on a
// link's circle, and a link's text isn't copied.
class WrappedText : public Fl_Widget {
public:
    // Starts with no text, so only as tall as its padding
    WrappedText(int x, int y, int w);

    // Replaces the text with the spans, one after another. Re-wraps and
    // resizes. Needs the display to be open (a window shown), because
    // wrapping measures the text.
    void text(const std::vector<TextSpan>& spans);

    // What's selected, as one line however it's wrapped; empty if nothing
    std::string selected_text() const;
    // Where that is in the text, as byte offsets, begin up to end
    std::pair<size_t, size_t> selection() const { return std::minmax(sel_anchor, sel_cursor); }
    // Called when the mouse button is let go after selecting something
    // with it, e.g. to look up what was selected
    void on_select(std::function<void()> listener) { select_listener = std::move(listener); }
    // Selects the text from begin up to end, byte offsets into it, without
    // calling on_select()'s listener
    void select(size_t begin, size_t end);
    // Called when the text is double-clicked, with the byte offset of the
    // character that was. True if it takes care of selecting the word,
    // maybe a little later; otherwise word_at() says what it is.
    void on_double_click(std::function<bool(size_t)> listener) { word_listener = std::move(listener); }
    // Called with a link's number when its button is clicked. It may
    // replace the text.
    void on_link(std::function<void(int)> listener) { link_listener = std::move(listener); }

    // Keeps the text this many pixels further in from the right edge than
    // the padding does, e.g. clear of a SmoothScroll's scrollbar it goes
    // under. Bands still go all the way. Re-wraps.
    void right_margin(int pixels);

    // Re-wraps when the width changes
    void resize(int x, int y, int w, int h) override;

    int handle(int event) override;

protected:
    void draw() override;

private:
    // Styles full_text from where the previous run ended up to end. The
    // last run ends at full_text.size(); there's always at least one.
    struct Run {
        size_t end;
        TextStyle style;
        int link = -1;    // As in TextSpan
    };

    // One line on screen: full_text from start up to end, drawn indent
    // pixels in from the left padding
    struct Line {
        size_t start = 0, end = 0;
        int indent = 0;
        // Top of the line, from below the top padding
        int y = 0;
        int h = 0;
        // From the line's top
        int baseline = 0;
        // The band of the text on it, if any
        std::optional<Fl_Color> band{};
    };

    // All the spans' text, one after another
    std::string full_text;
    std::vector<Run> runs;
    // full_text split into lines that fit the width
    std::vector<Line> lines;
    // As set by right_margin()
    int margin_right = 0;

    // The selection, as byte offsets into full_text: where the drag
    // started and where the mouse is now. Equal when nothing's selected.
    size_t sel_anchor = 0, sel_cursor = 0;

    std::function<void()> select_listener;
    std::function<bool(size_t)> word_listener;
    std::function<void(int)> link_listener;
    // Whether the mouse button is down from a double-click, which doesn't
    // drag, and whether word_listener took it
    enum class WordClick { None, Selected, Taken };
    WordClick word_click = WordClick::None;
    // The link whose button the mouse went down on, while it's down; -1
    // otherwise
    int pressed_link = -1;
    // Whether the mouse pointer is a hand, over a link
    bool hand_cursor = false;

    void rewrap();

    // Index of the run that styles the byte at offset (the last run for
    // the end of the text)
    size_t run_at(size_t offset) const;
    // Pixel width of full_text from from up to to, each part in its style
    double width(size_t from, size_t to) const;
    // End of what fits in max_w pixels, starting at from and stopping by to
    size_t fit(size_t from, size_t to, double max_w) const;
    // Whether a line can't end at offset: it's inside a pitch diagram,
    // between two of its morae
    bool inside_diagram(size_t offset) const;
    // Sets line's height and baseline from the fonts on it
    void measure(Line& line) const;
    // Draws line's text starting at x, in its own colors over its
    // backgrounds, or in colors that are readable on the selection
    // highlight
    void draw_line(const Line& line, int x, int baseline, bool on_selection) const;
    // Draws the line of a pitch diagram's mora: over or under the text
    // from x, w wide, with an upright stroke on its left if previous, the
    // mora before it on the line, was said the other way
    void draw_pitch(const TextStyle& style, Pitch previous, double x, double w, int baseline,
                    bool on_selection) const;

    // Offset in full_text of the character boundary nearest to the point
    size_t offset_at(int mouse_x, int mouse_y);
    // Offset of the character under the point, or full_text.size() if there's
    // none there
    size_t character_at(int mouse_x, int mouse_y) const;
    // Number of the link whose button is under the point, or -1
    int link_at(int mouse_x, int mouse_y) const;
    // Sets the mouse pointer for over a link, or over text
    void set_cursor(bool over_link);

    // Copies the selection: to the middle-click buffer (0) or clipboard (1)
    void copy_selection(int destination) const;

    // Selects all the text and copies it for middle-click pasting
    void select_all();

    // The right-click menu: Copy and Select All
    void show_menu();
};
