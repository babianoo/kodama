#include "ui/waveform.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <iterator>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include "core/transcribed_sections.h"
#include "ui/theme.h"

// Height of the time axis under the waveform
static constexpr int AXIS_H = 18;
// How close to an edge of the selection, in pixels, grabs it
static constexpr int GRAB = 6;
// How close to a transcribed section's edge, in pixels, snaps to it
static constexpr int SNAP = 6;
// The solid line under a transcribed section, and between it and the line
// of one inside it. Any deeper than MAX_SECTION_LINES share the top one.
static constexpr int SECTION_LINE_H = 3, SECTION_LINE_GAP = 2, MAX_SECTION_LINES = 5;
// How much gold is behind one, then one inside it, and so on, the last for
// any deeper, and how much more where it's selected
static constexpr float SECTION_TINTS[] = {0.16f, 0.42f, 0.68f};
static constexpr float SELECTED_TINT = 0.1f;
// A drag shorter than this, in seconds, is a click: it keeps the selection
// there was
static constexpr double MIN_SELECTION = 0.05;
// Quieter audio than this is drawn at this size, so silence with a little
// noise doesn't fill the height
static constexpr float MIN_PEAK = 0.05f;
// The bars the audio is drawn as: their width, and from one bar's left
// edge to the next one's. The card window's clip has wider ones
// (clip_wave.cpp); these are thinner, to show more.
static constexpr size_t BAR_W = 2, BAR_PITCH = 3;
// Silence's bar
static constexpr int MIN_BAR_H = 2;
// Fewest pixels between the time axis's labels
static constexpr int MIN_TICK_GAP = 60;

Waveform::Waveform(int x, int y, int w, int h) : Fl_Widget(x, y, w, h){
    // draw() draws the panel the wave is on, with the time axis under it
    box(FL_NO_BOX);
    color(FL_BACKGROUND2_COLOR);
}

void Waveform::audio(std::span<const float> new_samples, int new_rate){
    samples = new_samples;
    rate = new_rate;
    sel_begin = sel_end = 0;
    playhead_at = static_cast<size_t>(-1);
    drag = Drag::None;
    compute_columns();
    redraw();
}

void Waveform::sections(const std::vector<TranscribedSection>* new_sections){
    sections_ = new_sections;
    redraw();
}

void Waveform::selection(size_t begin, size_t end){
    sel_begin = std::min(begin, samples.size());
    sel_end = std::clamp(end, sel_begin, samples.size());
    redraw();
}

void Waveform::playhead(size_t sample){
    if (sample == playhead_at) return;
    playhead_at = sample;
    redraw();
}

void Waveform::resize(int x, int y, int w, int h){
    const bool wider = w != this->w();
    Fl_Widget::resize(x, y, w, h);
    if (wider) compute_columns();
}

int Waveform::wave_h() const {
    return h() - AXIS_H;
}

void Waveform::compute_columns(){
    columns.assign(static_cast<size_t>(std::max(w(), 0)), {0.0f, 0.0f});
    if (samples.empty() || columns.empty()) return;

    float peak = MIN_PEAK;
    for (float s : samples) peak = std::max(peak, std::fabs(s));

    for (size_t c = 0; c < columns.size(); ++c){
        // At least one sample per column, even when zoomed in that far
        const size_t from = c * samples.size() / columns.size();
        const size_t to = std::max(from + 1, (c + 1) * samples.size() / columns.size());
        const auto [lo, hi] = std::minmax_element(samples.begin() + static_cast<std::ptrdiff_t>(from),
                                                  samples.begin() + static_cast<std::ptrdiff_t>(std::min(to, samples.size())));
        columns[c] = {*lo / peak, *hi / peak};
    }
}

int Waveform::x_of(size_t sample) const {
    if (samples.empty()) return x();
    return x() + static_cast<int>(static_cast<double>(sample) * w() / static_cast<double>(samples.size()));
}

size_t Waveform::sample_at(int px) const {
    if (w() <= 0) return 0;
    const double fraction = std::clamp(static_cast<double>(px - x()) / w(), 0.0, 1.0);
    return static_cast<size_t>(fraction * static_cast<double>(samples.size()));
}

size_t Waveform::snapped_at(int px) const {
    const size_t at = sample_at(px);
    if (!sections_ || w() <= 0 || Fl::event_state(FL_CTRL)) return at;
    const size_t reach = SNAP * samples.size() / static_cast<size_t>(w());
    return std::min(snapped(*sections_, at, reach, snap_except), samples.size());
}

Waveform::Drag Waveform::edge_at(int px) const {
    if (sel_begin == sel_end) return Drag::None;
    const int begin_x = x_of(sel_begin), end_x = x_of(sel_end);
    // The nearer one, when the selection is only a few pixels wide
    const int to_begin = std::abs(px - begin_x), to_end = std::abs(px - end_x);
    if (to_end <= GRAB && to_end <= to_begin) return Drag::End;
    if (to_begin <= GRAB) return Drag::Begin;
    return Drag::None;
}

int Waveform::handle(int event){
    switch (event){
    case FL_ENTER:
    case FL_MOVE:
        if (drag == Drag::None)
            window()->cursor(edge_at(Fl::event_x()) == Drag::None ? FL_CURSOR_DEFAULT : FL_CURSOR_WE);
        return 1;    // Needed to get FL_MOVE and FL_LEAVE
    case FL_LEAVE:
        if (drag == Drag::None) window()->cursor(FL_CURSOR_DEFAULT);
        return 1;

    case FL_PUSH: {
        if (Fl::event_button() != FL_LEFT_MOUSE || samples.empty()) return 0;
        drag_from = selection();
        drag = edge_at(Fl::event_x());
        push_x = Fl::event_x();
        dragged = false;
        snap_except.reset();
        if (drag == Drag::None){
            drag = Drag::New;
            drag_anchor = snapped_at(push_x);
        } else {
            snap_except = drag == Drag::Begin ? sel_begin : sel_end;
        }
        return 1;    // Needed to get FL_DRAG and FL_RELEASE
    }
    case FL_DRAG: {
        // Clear of where it started: that edge can be snapped to again
        if (snap_except && std::abs(Fl::event_x() - x_of(*snap_except)) > SNAP) snap_except.reset();
        const size_t at = snapped_at(Fl::event_x());
        switch (drag){
        case Drag::None: return 1;
        case Drag::New:
            // Only once it's long enough, so a click doesn't lose the
            // selection there was
            if (std::max(at, drag_anchor) - std::min(at, drag_anchor) < MIN_SELECTION * rate) return 1;
            dragged = true;
            sel_begin = std::min(at, drag_anchor);
            sel_end = std::max(at, drag_anchor);
            break;
        case Drag::Begin:
            sel_begin = at;
            break;
        case Drag::End:
            sel_end = at;
            break;
        }
        // An edge dragged past the other one becomes that one
        if (sel_begin > sel_end){
            std::swap(sel_begin, sel_end);
            drag = drag == Drag::Begin ? Drag::End : Drag::Begin;
        }
        redraw();
        return 1;
    }
    case FL_RELEASE: {
        if (drag == Drag::None) return 1;
        // Never long enough to be a selection: a click, which selects the
        // section under it, if there's one
        const bool clicked = drag == Drag::New && !dragged;
        const TranscribedSection* section = clicked && sections_ ? section_at(*sections_, sample_at(push_x)) : nullptr;
        if (section) selection(section->begin, section->end);
        drag = Drag::None;
        window()->cursor(edge_at(Fl::event_x()) == Drag::None ? FL_CURSOR_DEFAULT : FL_CURSOR_WE);
        if (selection_listener && (section || selection() != drag_from)) selection_listener();
        return 1;
    }

    case FL_SHORTCUT:
        // Not in the middle of a drag, when what's selected is changing
        if (Fl::event_key() != FL_Delete || Fl::event_state(FL_SHIFT | FL_CTRL | FL_ALT | FL_META)) break;
        return drag == Drag::None && delete_listener && delete_listener() ? 1 : 0;
    }
    return Fl_Widget::handle(event);
}

void Waveform::draw(){
    const int wh = wave_h();
    const int mid = y() + wh / 2;
    const int half = wh / 2 - 4;

    // The panel: the window's color at its rounded corners, then a field's
    // box in white. What's on it stays inside its edge.
    fl_color(FL_BACKGROUND_COLOR);
    fl_rectf(x(), y(), w(), wh);
    fl_draw_box(FL_DOWN_BOX, x(), y(), w(), wh, color());
    fl_push_clip(x() + 1, y() + 1, w() - 2, wh - 2);

    // Behind the waveform
    const bool selected = sel_begin != sel_end;
    const int begin_x = x_of(sel_begin), end_x = x_of(sel_end);
    if (selected){
        fl_color(fl_color_average(DENIM, color(), 0.14f));
        fl_rectf(begin_x, y(), end_x - begin_x, wh);
    }
    draw_sections();

    // Bars as loud as each bit of it, like the card window's clip
    // (ClipWave) but thinner, for more detail: washed denim, and the
    // selected line in denim. Silence is a short bar, so it still shows.
    const Fl_Color unselected = fl_color_average(WASHED_DENIM, color(), 0.6f);
    for (size_t first = 0; first < columns.size(); first += BAR_PITCH){
        // Loud as the loudest column it stands for, the gap's included
        float loudest = 0;
        for (size_t c = first; c < std::min(first + BAR_PITCH, columns.size()); ++c)
            loudest = std::max({loudest, std::fabs(columns[c].first), std::fabs(columns[c].second)});
        const size_t last = std::min(first + BAR_W, columns.size());
        const int bx = x() + static_cast<int>(first);
        const int bar_h = std::max(MIN_BAR_H, static_cast<int>(std::lround(loudest * 2 * half)));
        const int bar_mid = bx + static_cast<int>(last - first) / 2;
        const bool in = selected && bar_mid >= begin_x && bar_mid < end_x;
        // The quiet denim would be lost on the gold
        const bool on_gold = sections_ && section_at(*sections_, sample_at(bar_mid));
        fl_color(in ? DENIM : on_gold ? WASHED_DENIM : unselected);
        fl_rectf(bx, mid - bar_h / 2, static_cast<int>(last - first), bar_h);
    }

    // The selection's edges, dashed in gold like jeans' stitching
    if (selected){
        fl_color(STITCH_GOLD);
        fl_line_style(FL_DASH, 2);
        fl_yxline(begin_x, y(), y() + wh - 1);
        fl_yxline(end_x - 1, y(), y() + wh - 1);
        fl_line_style(0);
    }

    if (playhead_at < samples.size()){
        fl_color(FL_FOREGROUND_COLOR);
        fl_yxline(x_of(playhead_at), y(), y() + wh - 1);
    }
    fl_pop_clip();

    draw_axis(y() + wh);
}

// Gold behind the parts that are transcribed, stronger where they're also
// selected. A line inside a longer one is a deeper gold, and each has a
// solid line of its own along the bottom, over that of the one it's in, so
// all of what can be clicked can be seen.
void Waveform::draw_sections(){
    if (!sections_) return;
    const int wh = wave_h();
    const std::vector<int> levels = section_levels(*sections_);
    const int deepest = levels.empty() ? -1 : std::ranges::max(levels);
    const Fl_Color under_selection = fl_color_average(DENIM, color(), 0.14f);
    // The deeper ones on top
    for (int level = 0; level <= deepest; ++level){
        const float gold = SECTION_TINTS[std::min<size_t>(static_cast<size_t>(level), std::size(SECTION_TINTS) - 1)];
        for (size_t i = 0; i < levels.size(); ++i){
            if (levels[i] != level) continue;
            const TranscribedSection& section = (*sections_)[i];
            // A pixel short on the right, so two in a row stay two
            const int from = x_of(section.begin), to = std::max(from + 1, x_of(section.end) - 1);
            fl_color(fl_color_average(STITCH_GOLD, color(), gold));
            fl_rectf(from, y(), to - from, wh);
            const int both_from = std::max(from, x_of(sel_begin)), both_to = std::min(to, x_of(sel_end));
            if (both_from < both_to){
                fl_color(fl_color_average(STITCH_GOLD, under_selection, gold + SELECTED_TINT));
                fl_rectf(both_from, y(), both_to - both_from, wh);
            }
        }
    }
    // After all of them, so none is covered
    fl_color(STITCH_GOLD);
    for (size_t i = 0; i < levels.size(); ++i){
        const TranscribedSection& section = (*sections_)[i];
        const int from = x_of(section.begin), to = std::max(from + 1, x_of(section.end) - 1);
        const int up = std::min(levels[i], MAX_SECTION_LINES - 1) * (SECTION_LINE_H + SECTION_LINE_GAP);
        fl_rectf(from, y() + wh - 1 - SECTION_LINE_H - up, to - from, SECTION_LINE_H);
    }
}

// Ticks every whole number of seconds, counted back from "now" on the
// right, as far apart as needed to fit their labels
void Waveform::draw_axis(int axis_y){
    fl_color(FL_BACKGROUND_COLOR);
    fl_rectf(x(), axis_y, w(), AXIS_H);
    if (samples.empty()) return;

    const double seconds = static_cast<double>(samples.size()) / rate;
    const double pixels_per_second = w() / seconds;
    int step = 1;
    for (int candidate : {1, 2, 5, 10, 15, 30, 60}){
        step = candidate;
        if (candidate * pixels_per_second >= MIN_TICK_GAP) break;
    }

    fl_font(FL_HELVETICA, 11);
    fl_color(DIM);
    for (int ago = 0; ago <= seconds; ago += step){
        const int tx = x() + w() - 1 - static_cast<int>(ago * pixels_per_second);
        fl_yxline(tx, axis_y, axis_y + 3);
        const std::string label = ago == 0 ? "now" : std::format("-{} s", ago);
        const int label_w = static_cast<int>(fl_width(label.c_str()));
        // "now" ends at the edge; the others are centered on their tick,
        // unless that would cut one off on the left
        const int lx = ago == 0 ? tx - label_w : std::max(x(), tx - label_w / 2);
        fl_draw(label.c_str(), lx, axis_y + AXIS_H - 4);
    }
}
