#include "ui/wrapped_text.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include "core/word_at.h"
#include "ui/clipboard.h"
#include "ui/theme.h"

// Space between the text and the widget's edges
static constexpr int PAD = 6;

// Bytes in the UTF-8 character starting at s[i]. At least 1, so a broken
// byte still moves the loops below forward.
static size_t char_len(std::string_view s, size_t i){
    return std::min<size_t>(std::max(1, fl_utf8len1(s[i])), s.size() - i);
}

static void set_font(const TextStyle& style){
    fl_font(style.font, style.size);
}

// Where a pitch diagram's line goes for text in style, in pixels from the
// baseline: the top of the line over high morae (above the text, so
// negative) and of the one under low ones, and how thick it is. Worked out
// from the size rather than the font's ascent, which leaves room for
// accents kana don't have: kana reach about 0.9 of the size above the
// baseline and 0.12 below it.
namespace {
struct PitchLines {
    int over, under, thickness;
};
}
static PitchLines pitch_lines(const TextStyle& style){
    const int size = style.size;
    const int thickness = std::max(1, (size + 4) / 10), gap = std::max(1, size / 8);
    return {.over = -(size * 23 / 25) - gap - thickness, .under = size * 3 / 20 + gap, .thickness = thickness};
}

WrappedText::WrappedText(int x, int y, int w) : Fl_Widget(x, y, w, 2 * PAD){
    // Draws its own background, since it can be redrawn without its parent
    box(FL_FLAT_BOX);
    color(FL_BACKGROUND2_COLOR);
    selection_color(FL_SELECTION_COLOR);    // Same highlight as text fields
}

void WrappedText::text(const std::vector<TextSpan>& spans){
    full_text.clear();
    runs.clear();
    for (const TextSpan& span : spans){
        if (span.text.empty()) continue;
        full_text += span.text;
        runs.push_back({full_text.size(), span.style, span.link});
    }
    if (runs.empty()) runs.push_back({0, {}});

    // Its offsets were into the old text, and its links may be gone
    sel_anchor = sel_cursor = 0;
    pressed_link = -1;
    rewrap();
    redraw();
}

void WrappedText::right_margin(int pixels){
    if (pixels == margin_right) return;
    margin_right = pixels;
    if (!full_text.empty()) rewrap();
    redraw();
}

void WrappedText::resize(int x, int y, int w, int h){
    // Scrolling moves this widget too, but only a new width changes the wrapping
    const bool width_changed = w != this->w();
    Fl_Widget::resize(x, y, w, h);
    if (width_changed && !full_text.empty()) rewrap();
}

void WrappedText::rewrap(){
    lines.clear();
    const int max_w = w() - 2 * PAD - margin_right;

    size_t para_start = 0;
    while (true){
        const size_t newline = full_text.find('\n', para_start);
        const size_t para_end = newline == std::string::npos ? full_text.size() : newline;

        const size_t start = full_text.find_first_not_of(' ', para_start);
        if (start >= para_end){
            lines.push_back({.start = para_start, .end = para_start});    // Empty line
        } else {
            // Leading spaces become an indent, so a wrap can't break there
            int indent = static_cast<int>(width(para_start, start));

            // Wrapped lines line up after the "1. " of a numbered line, or
            // the "• " of a bulleted one
            static constexpr std::string_view BULLET = "• ";
            size_t hang_end = start;
            while (hang_end < para_end && std::isdigit(static_cast<unsigned char>(full_text[hang_end])))
                ++hang_end;
            if (hang_end > start && full_text.compare(hang_end, 2, ". ") == 0) hang_end += 2;
            else if (full_text.compare(start, BULLET.size(), BULLET) == 0) hang_end = start + BULLET.size();
            else hang_end = start;
            const int hang = static_cast<int>(width(para_start, hang_end));

            size_t pos = start;
            while (pos < para_end){
                const size_t end = fit(pos, para_end, max_w - indent);
                lines.push_back({.start = pos, .end = end, .indent = indent});
                pos = end;
                // The space it broke at doesn't start the next line
                while (pos < para_end && full_text[pos] == ' ') ++pos;
                indent = hang;
            }
        }

        if (newline == std::string::npos) break;
        para_start = newline + 1;
    }

    // No blank space under the last line
    while (!lines.empty() && lines.back().start == lines.back().end) lines.pop_back();

    int text_h = 0;
    for (Line& line : lines){
        measure(line);
        line.y = text_h;
        text_h += line.h;
    }

    // Fl_Widget's resize, so this doesn't call itself
    Fl_Widget::resize(x(), y(), w(), 2 * PAD + text_h);
}

size_t WrappedText::run_at(size_t offset) const {
    const auto it = std::upper_bound(runs.begin(), runs.end(), offset,
                                     [](size_t o, const Run& run){ return o < run.end; });
    return it == runs.end() ? runs.size() - 1 : static_cast<size_t>(it - runs.begin());
}

double WrappedText::width(size_t from, size_t to) const {
    double total = 0;
    for (size_t r = run_at(from); from < to; ++r){
        const size_t piece_end = std::min(to, runs[r].end);
        set_font(runs[r].style);
        total += fl_width(full_text.data() + from, static_cast<int>(piece_end - from));
        from = piece_end;
    }
    return total;
}

// Up to the last space that fits, or as many characters as fit if there's
// no such space. Always at least one character, so even a very narrow
// widget makes progress.
size_t WrappedText::fit(size_t from, size_t to, double max_w) const {
    if (width(from, to) <= max_w) return to;

    // Measures from where the current run starts, plus the finished runs
    // before it, instead of from `from` each time, which would cost a
    // font switch per run per character
    size_t end = from, last_space = from;
    size_t r = run_at(from), run_start = from;
    double runs_before_w = 0;
    set_font(runs[r].style);
    while (end < to){
        while (end >= runs[r].end && r + 1 < runs.size()){
            runs_before_w += fl_width(full_text.data() + run_start, static_cast<int>(end - run_start));
            run_start = end;
            set_font(runs[++r].style);
        }
        const size_t next = end + char_len(full_text, end);
        if (runs_before_w + fl_width(full_text.data() + run_start, static_cast<int>(next - run_start)) > max_w)
            break;
        if (full_text[end] == ' ') last_space = end;
        end = next;
    }

    if (last_space > from) return last_space;
    const size_t broken = end > from ? end : from + char_len(full_text, from);
    // Not in the middle of a pitch diagram: before it, unless it's wider
    // than the line by itself
    size_t before = broken;
    while (before > from && inside_diagram(before)) --before;
    return before > from ? before : broken;
}

bool WrappedText::inside_diagram(size_t offset) const {
    if (offset == 0 || offset >= full_text.size()) return false;
    return runs[run_at(offset - 1)].style.pitch != Pitch::None && runs[run_at(offset)].style.pitch != Pitch::None;
}

void WrappedText::measure(Line& line) const {
    int ascent = 0, descent = 0;
    // At least as tall as a link's circle on it
    int circle_h = 0;
    line.band.reset();
    // An empty line is as tall as the text it would have
    const size_t last = line.end > line.start ? run_at(line.end - 1) : run_at(line.start);
    for (size_t r = run_at(line.start); r <= last; ++r){
        set_font(runs[r].style);
        ascent = std::max(ascent, fl_height() - fl_descent());
        descent = std::max(descent, fl_descent());
        // Room for a pitch diagram's line over and under it
        if (runs[r].style.pitch != Pitch::None){
            const PitchLines pitch = pitch_lines(runs[r].style);
            ascent = std::max(ascent, -pitch.over);
            descent = std::max(descent, pitch.under + pitch.thickness);
        }
        if (runs[r].link >= 0) circle_h = std::max(circle_h, static_cast<int>(runs[r].style.size));
        if (runs[r].style.band && !line.band) line.band = runs[r].style.band;
    }
    // The extra height split above and below the text
    const int extra = std::max(0, circle_h - (ascent + descent));
    line.h = ascent + descent + extra;
    line.baseline = ascent + extra / 2;
}

size_t WrappedText::offset_at(int mouse_x, int mouse_y){
    if (lines.empty()) return 0;

    // Above the text is its start, below it is its end
    const int text_y = mouse_y - (y() + PAD);
    if (text_y < 0) return lines.front().start;
    const auto it = std::find_if(lines.begin(), lines.end(),
                                 [&](const Line& line){ return text_y < line.y + line.h; });
    if (it == lines.end()) return lines.back().end;

    // The first character whose middle is right of the mouse. Left of the
    // text is the line's start, right of it the line's end.
    const Line& line = *it;
    const double mouse = mouse_x - (x() + PAD + line.indent);
    size_t end = line.start;
    double left = 0;
    while (end < line.end){
        const size_t next = end + char_len(full_text, end);
        const double right = width(line.start, next);
        if (mouse < (left + right) / 2) break;
        end = next;
        left = right;
    }
    return end;
}

size_t WrappedText::character_at(int mouse_x, int mouse_y) const {
    const int text_y = mouse_y - (y() + PAD);
    const auto it = std::find_if(lines.begin(), lines.end(), [&](const Line& line){
        return text_y >= line.y && text_y < line.y + line.h;
    });
    if (it == lines.end()) return full_text.size();
    const double mouse = mouse_x - (x() + PAD + it->indent);
    if (mouse < 0) return full_text.size();
    for (size_t at = it->start; at < it->end;){
        const size_t next = at + char_len(full_text, at);
        if (mouse < width(it->start, next)) return at;
        at = next;
    }
    return full_text.size();
}

void WrappedText::select(size_t begin, size_t end){
    sel_anchor = std::min(begin, full_text.size());
    sel_cursor = std::min(end, full_text.size());
    copy_selection(0);
    redraw();
}

int WrappedText::link_at(int mouse_x, int mouse_y) const {
    const int text_y = mouse_y - (y() + PAD);
    const auto it = std::find_if(lines.begin(), lines.end(), [&](const Line& line){
        return text_y >= line.y && text_y < line.y + line.h;
    });
    if (it == lines.end()) return -1;

    // Each piece of the line, as draw_line() places them
    const Line& line = *it;
    double piece_x = x() + PAD + line.indent;
    size_t from = line.start;
    for (size_t r = run_at(from); from < line.end; ++r){
        const size_t piece_end = std::min(line.end, runs[r].end);
        set_font(runs[r].style);
        const double piece_w = fl_width(full_text.data() + from, static_cast<int>(piece_end - from));
        if (runs[r].link >= 0 && mouse_x >= piece_x && mouse_x < piece_x + piece_w) return runs[r].link;
        piece_x += piece_w;
        from = piece_end;
    }
    return -1;
}

void WrappedText::set_cursor(bool over_link){
    if (over_link == hand_cursor) return;
    hand_cursor = over_link;
    window()->cursor(over_link ? FL_CURSOR_HAND : FL_CURSOR_INSERT);
}

std::string WrappedText::selected_text() const {
    const size_t sel_lo = std::min(sel_anchor, sel_cursor), sel_hi = std::max(sel_anchor, sel_cursor);
    // Straight from full_text, so wrapped lines come out as the one line
    // they are, but without the links' buttons
    std::string selected;
    for (size_t from = sel_lo, r = run_at(sel_lo); from < sel_hi; ++r){
        const size_t piece_end = std::min(sel_hi, runs[r].end);
        if (runs[r].link < 0) selected.append(full_text, from, piece_end - from);
        from = piece_end;
    }
    return selected;
}

void WrappedText::copy_selection(int destination) const {
    const std::string selected = selected_text();
    if (selected.empty()) return;
    if (destination == 1) clipboard_copy(selected);
    else Fl::copy(selected.data(), static_cast<int>(selected.size()), 0);
}

void WrappedText::select_all(){
    sel_anchor = 0;
    sel_cursor = full_text.size();
    copy_selection(0);
    redraw();
}

void WrappedText::show_menu(){
    // The last item stays empty: it ends the menu
    Fl_Menu_Item menu[3]{};
    menu[0].label(Fl_Input::copy_menu_text);    // Same label as text fields
    menu[1].label("Select All");
    if (sel_anchor == sel_cursor) menu[0].deactivate();
    if (full_text.empty()) menu[1].deactivate();

    fl_cursor(FL_CURSOR_DEFAULT);
    const Fl_Menu_Item* chosen = menu->popup(Fl::event_x(), Fl::event_y());
    if (chosen == &menu[0]) copy_selection(1);
    else if (chosen == &menu[1]) select_all();
}

int WrappedText::handle(int event){
    switch (event){
    case FL_ENTER:
        // The I-beam, like over a text field, then the hand if it's over a link
        hand_cursor = false;
        window()->cursor(FL_CURSOR_INSERT);
        [[fallthrough]];
    case FL_MOVE:
        set_cursor(link_at(Fl::event_x(), Fl::event_y()) >= 0);
        return 1;    // Needed to get FL_LEAVE too
    case FL_LEAVE:
        window()->cursor(FL_CURSOR_DEFAULT);
        return 1;

    case FL_PUSH:
        if (Fl::event_button() == FL_RIGHT_MOUSE){
            take_focus();
            show_menu();
            return 1;
        }
        if (Fl::event_button() != FL_LEFT_MOUSE) return 0;
        // A link's button is pressed, like a button: it acts when the
        // mouse is let go over it
        pressed_link = link_at(Fl::event_x(), Fl::event_y());
        if (pressed_link >= 0){
            redraw();
            return 1;
        }
        take_focus();    // So Ctrl+C comes here
        sel_anchor = sel_cursor = offset_at(Fl::event_x(), Fl::event_y());
        word_click = WordClick::None;
        if (Fl::event_clicks() > 0){
            const size_t at = character_at(Fl::event_x(), Fl::event_y());
            if (at < full_text.size() && word_listener && word_listener(at)) word_click = WordClick::Taken;
            else {
                // What's selected is told about when the button is let go
                word_click = WordClick::Selected;
                const auto [begin, end] = word_at(full_text, at);
                if (begin != end){
                    sel_anchor = begin;
                    sel_cursor = end;
                }
            }
        }
        redraw();
        return 1;    // Needed to get FL_DRAG and FL_RELEASE too
    case FL_DRAG: {
        // A word is selected whole, though the mouse moves a little
        if (pressed_link >= 0 || word_click != WordClick::None) return 1;
        const size_t cursor = offset_at(Fl::event_x(), Fl::event_y());
        if (cursor != sel_cursor){
            sel_cursor = cursor;
            redraw();
        }
        return 1;
    }
    case FL_RELEASE:
        if (pressed_link >= 0){
            const int link = pressed_link;
            pressed_link = -1;
            redraw();
            // The listener may replace the text, so it's called last
            if (Fl::event_button() == FL_LEFT_MOUSE && link_at(Fl::event_x(), Fl::event_y()) == link
                && link_listener)
                link_listener(link);
            return 1;
        }
        if (std::exchange(word_click, WordClick::None) == WordClick::Taken) return 1;
        copy_selection(0);
        if (select_listener && Fl::event_button() == FL_LEFT_MOUSE && sel_anchor != sel_cursor) select_listener();
        return 1;

    case FL_FOCUS:
    case FL_UNFOCUS:
        return 1;    // Accepts keyboard focus
    case FL_KEYBOARD:
        if (!Fl::event_state(FL_COMMAND)) return 0;
        if (Fl::event_key() == 'c'){
            copy_selection(1);
            return 1;
        }
        if (Fl::event_key() == 'a'){
            select_all();
            return 1;
        }
        return 0;
    }
    return Fl_Widget::handle(event);
}

void WrappedText::draw_pitch(const TextStyle& style, Pitch previous, double x, double w, int baseline,
                             bool on_selection) const {
    const PitchLines lines = pitch_lines(style);
    Fl_Color color = PITCH_LINE;
    if (!active_r()) color = fl_inactive(color);
    if (on_selection) color = fl_contrast(color, selection_color());
    fl_color(color);
    // Rounded out, so morae side by side make one line
    const int left = static_cast<int>(x), right = static_cast<int>(x + w + 0.5);
    const int t = lines.thickness;
    fl_rectf(left, baseline + (style.pitch == Pitch::High ? lines.over : lines.under), right - left, t);
    if (previous != Pitch::None && previous != style.pitch){
        // From the top of the line over to the bottom of the one under,
        // centred on where the morae meet
        const int top = baseline + lines.over, bottom = baseline + lines.under + t;
        fl_rectf(left - t / 2, top, t, bottom - top);
    }
}

void WrappedText::draw_line(const Line& line, int x, int baseline, bool on_selection) const {
    double piece_x = x;
    size_t from = line.start;
    // How the mora before was said, for where a diagram's line changes
    Pitch previous = Pitch::None;
    for (size_t r = run_at(from); from < line.end; ++r){
        const size_t piece_end = std::min(line.end, runs[r].end);
        const char* piece = full_text.data() + from;
        const int len = static_cast<int>(piece_end - from);

        set_font(runs[r].style);
        const double piece_w = fl_width(piece, len);
        const std::optional<Fl_Color>& background = runs[r].style.background;
        if (runs[r].link >= 0){
            // The circle in the middle of the room its text makes, in the
            // text's place, and on top of the selection's highlight too
            const int d = runs[r].style.size;
            const int left = static_cast<int>(piece_x + (piece_w - d) / 2 + 0.5);
            const int top = baseline - line.baseline + (line.h - d) / 2;
            const auto shade = [this](Fl_Color color){ return active_r() ? color : fl_inactive(color); };
            draw_radio_circle(left, top, d, shade(runs[r].link == pressed_link ? radio_pressed_color() : SURFACE),
                              shade(runs[r].style.color), background.has_value(),
                              shade(background.value_or(SURFACE)));

            piece_x += piece_w;
            from = piece_end;
            previous = Pitch::None;
            continue;
        }
        if (background && !on_selection){
            // The selection's highlight takes its place
            fl_color(active_r() ? *background : fl_inactive(*background));
            // Rounded out, so pieces side by side leave no gap between them
            const int left = static_cast<int>(piece_x), right = static_cast<int>(piece_x + piece_w + 0.5);
            // As tall as its own text, so a small tag on a line of big
            // text gets a box its own size
            fl_rectf(left, baseline - (fl_height() - fl_descent()), right - left, fl_height());
        }

        Fl_Color color = runs[r].style.color;
        if (!active_r()) color = fl_inactive(color);
        // Readable on the highlight, e.g. white on dark blue
        if (on_selection) color = fl_contrast(color, selection_color());
        fl_color(color);
        // This fl_draw() draws the text as is: no '@' symbols, no '&' underlines
        fl_draw(piece, len, static_cast<int>(piece_x), baseline);
        if (runs[r].style.pitch != Pitch::None)
            draw_pitch(runs[r].style, previous, piece_x, piece_w, baseline, on_selection);
        previous = runs[r].style.pitch;

        piece_x += piece_w;
        from = piece_end;
    }
}

void WrappedText::draw(){
    draw_box();

    const size_t sel_lo = std::min(sel_anchor, sel_cursor), sel_hi = std::max(sel_anchor, sel_cursor);

    for (const Line& line : lines){
        const int line_y = y() + PAD + line.y;
        // Most lines are scrolled out of view; skip those. The padding
        // above the first and below the last is drawn with them.
        const bool first = &line == &lines.front(), last = &line == &lines.back();
        const int area_top = first ? y() : line_y;
        const int area_bottom = last ? y() + h() : line_y + line.h;
        if (!fl_not_clipped(x(), area_top, w(), area_bottom - area_top)) continue;

        if (line.band){
            fl_color(active_r() ? *line.band : fl_inactive(*line.band));
            fl_rectf(x(), area_top, w(), area_bottom - area_top);
        }
        const int text_x = x() + PAD + line.indent, baseline = line_y + line.baseline;
        draw_line(line, text_x, baseline, false);

        // The selected part of this line, if any
        if (sel_lo == sel_hi || sel_lo > line.end || sel_hi <= line.start) continue;
        const size_t from = std::max(sel_lo, line.start), to = std::min(sel_hi, line.end);
        const int from_x = static_cast<int>(width(line.start, from));
        const int sel_x = text_x + from_x;
        int sel_w = static_cast<int>(width(line.start, to)) - from_x;
        // A space's worth more when the selection goes on to the next line,
        // so a selected empty line shows up too
        if (sel_hi > line.end){
            set_font(runs[run_at(line.end)].style);
            sel_w += static_cast<int>(fl_width(' '));
        }

        // Highlight, then the text again on top of it, but only inside it
        fl_color(selection_color());
        fl_rectf(sel_x, line_y, sel_w, line.h);
        fl_push_clip(sel_x, line_y, sel_w, line.h);
        draw_line(line, text_x, baseline, true);
        fl_pop_clip();
    }
}
