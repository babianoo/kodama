// Tests for loudness() and normalize_loudness(). No framework, like
// sample_ring_test.cpp.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

#include "core/loudness.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static std::vector<float> sine(double hz, double amplitude, int rate, double seconds){
    std::vector<float> out(static_cast<size_t>(rate * seconds));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<float>(amplitude * std::sin(2 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    return out;
}

static float peak(const std::vector<float>& samples){
    float most = 0;
    for (float s : samples) most = std::max(most, std::fabs(s));
    return most;
}

static bool near(std::optional<double> value, double expected, double within){
    return value && std::abs(*value - expected) < within;
}

int main(){
    // BS.1770's own check: a 1 kHz sine at -20 dBFS (peak) in one channel
    // is -23.0 LUFS, 3 dB under its level since a sine's mean square is
    // half its peak's
    const double minus_20 = std::pow(10.0, -20.0 / 20.0);
    CHECK(near(loudness(sine(1000, minus_20, 48000, 5), 48000), -23.0, 0.1));
    // The same at another rate
    CHECK(near(loudness(sine(1000, minus_20, 44100, 5), 44100), -23.0, 0.1));
    // Twice the amplitude is 6 dB louder
    CHECK(near(loudness(sine(1000, 2 * minus_20, 48000, 5), 48000), -23.0 + 6.02, 0.1));
    // Under the high-pass's corner counts for much less
    CHECK(*loudness(sine(20, minus_20, 48000, 5), 48000) < -30.0);

    // Silence, or nothing at all, has none
    CHECK(!loudness(std::vector<float>(48000, 0.0f), 48000));
    CHECK(!loudness({}, 48000));
    // Shorter than a block is measured as one
    CHECK(near(loudness(sine(1000, minus_20, 48000, 0.2), 48000), -23.0, 0.3));

    // Silence between words is left out: four seconds of tone and four of
    // silence measure as the tone alone, but for the few blocks that are
    // only partly tone
    {
        std::vector<float> line = sine(1000, minus_20, 48000, 4);
        line.resize(8 * 48000, 0.0f);
        CHECK(near(loudness(line, 48000), -23.0, 0.5));
    }

    // A quiet line is raised to the target, a loud one lowered
    {
        std::vector<float> quiet = sine(1000, 0.05, 48000, 3);
        normalize_loudness(quiet, 48000);
        CHECK(near(loudness(quiet, 48000), CARD_LOUDNESS, 0.1));

        std::vector<float> loud = sine(1000, 0.9, 48000, 3);
        normalize_loudness(loud, 48000, -20.0);
        CHECK(near(loudness(loud, 48000), -20.0, 0.1));
    }

    // Raised by 20 dB at most
    {
        std::vector<float> faint = sine(1000, 0.001, 48000, 3);
        const double before = *loudness(faint, 48000);
        normalize_loudness(faint, 48000);
        CHECK(near(loudness(faint, 48000), before + 20.0, 0.1));
    }

    // A peak that raising would push over -1 dBFS is held under it, and
    // only around the peak
    {
        std::vector<float> line = sine(1000, 0.05, 48000, 3);
        line[48000] = 0.5f;
        normalize_loudness(line, 48000);
        CHECK(peak(line) <= std::pow(10.0f, -1.0f / 20.0f) + 1e-4f);
        // Half a second after it, the tone is as loud as the target says
        const std::vector<float> after(line.begin() + 48000 + 24000, line.begin() + 48000 + 24000 + 48000);
        CHECK(near(loudness(after, 48000), CARD_LOUDNESS, 0.3));
    }

    // Silence stays silence
    {
        std::vector<float> silence(48000, 0.0f);
        normalize_loudness(silence, 48000);
        CHECK(peak(silence) == 0.0f);
    }

    if (failures == 0) std::puts("All loudness tests passed");
    return failures;
}
