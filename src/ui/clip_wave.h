#pragma once

#include <span>
#include <vector>

// FLTK
#include <FL/Fl_Widget.H>

// A short clip drawn small, as a row of bars as loud as each part of it,
// e.g. the audio a card gets. Only shows it: the clip is selected on the
// capture window's big waveform. While it plays, the part played so far is
// darker.
class ClipWave : public Fl_Widget {
public:
    ClipWave(int x, int y, int w, int h);

    // Shows samples (which aren't kept), with nothing played
    void samples(std::span<const float> samples);
    // How much of it has been played, from 0 to 1; 0 when it isn't playing
    void played(double fraction);

protected:
    void draw() override;

private:
    // Each bar's height, from 0 to 1
    std::vector<float> bars;
    double played_fraction = 0;
};
