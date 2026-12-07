#include "ui/clip_wave.h"

#include <algorithm>
#include <cmath>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/fl_draw.H>

#include "ui/theme.h"

static constexpr int BAR_W = 3, BAR_GAP = 2;
// How tall silence's bar is, so the row still shows where the clip is
static constexpr int MIN_BAR_H = 2;
// Quieter than this, a clip isn't made louder to fill the height
static constexpr float MIN_PEAK = 0.05f;

ClipWave::ClipWave(int x, int y, int w, int h) : Fl_Widget(x, y, w, h){
    box(FL_NO_BOX);
}

void ClipWave::samples(std::span<const float> samples){
    const int count = std::max(1, (w() + BAR_GAP) / (BAR_W + BAR_GAP));
    bars.assign(static_cast<size_t>(count), 0.0f);
    played_fraction = 0;
    if (!samples.empty()){
        float peak = MIN_PEAK;
        for (float s : samples) peak = std::max(peak, std::fabs(s));
        for (size_t b = 0; b < bars.size(); ++b){
            const size_t from = b * samples.size() / bars.size();
            const size_t to = std::max(from + 1, (b + 1) * samples.size() / bars.size());
            float loudest = 0;
            for (size_t i = from; i < to && i < samples.size(); ++i) loudest = std::max(loudest, std::fabs(samples[i]));
            bars[b] = loudest / peak;
        }
    }
    redraw();
}

void ClipWave::played(double fraction){
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (fraction == played_fraction) return;
    played_fraction = fraction;
    redraw();
}

void ClipWave::draw(){
    // What's behind it, since it has no box of its own
    fl_color(parent() ? parent()->color() : FL_BACKGROUND_COLOR);
    fl_rectf(x(), y(), w(), h());
    const int middle = y() + h() / 2;
    const auto played_bars = static_cast<size_t>(std::lround(played_fraction * static_cast<double>(bars.size())));
    for (size_t b = 0; b < bars.size(); ++b){
        const int bar_h = std::max(MIN_BAR_H, static_cast<int>(std::lround(bars[b] * h())));
        const Fl_Color color = b < played_bars ? DENIM : WASHED_DENIM;
        fl_color(active_r() ? color : fl_inactive(color));
        fl_rectf(x() + static_cast<int>(b) * (BAR_W + BAR_GAP), middle - bar_h / 2, BAR_W, bar_h);
    }
}
