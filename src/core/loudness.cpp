#include "core/loudness.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <numbers>
#include <vector>

// Blocks of 400 ms, a new one every 100 ms, as BS.1770 measures
static constexpr double BLOCK_SECONDS = 0.4;
static constexpr double STEP_SECONDS = 0.1;
// Blocks quieter than this are silence, and left out
static constexpr double ABSOLUTE_GATE = -70.0;
// Then so are blocks this much quieter than the rest, e.g. breaths and
// the quiet between words
static constexpr double RELATIVE_GATE = -10.0;

static constexpr double MAX_GAIN_DB = 20.0;
static constexpr double CEILING_DB = -1.0;
// The peak limiter starts turning down this long before a peak, so it's
// never cut off, and turns back up over about this long after one
static constexpr double LOOKAHEAD_SECONDS = 0.005;
static constexpr double RELEASE_SECONDS = 0.1;

// One second-order filter, run over samples in place
struct Biquad {
    double b0, b1, b2, a1, a2;

    void run(std::vector<double>& samples) const {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (double& s : samples){
            const double y = b0 * s + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = s;
            y2 = y1; y1 = y;
            s = y;
        }
    }
};

// BS.1770's K-weighting, for any sample rate: a shelf that makes what's
// over about 1.5 kHz count 4 dB more, as the head does, then a high-pass
// that leaves out the rumble under about 40 Hz. The constants are those
// libebur128 derives the standard's 48 kHz coefficients from.
static std::vector<double> k_weighted(std::span<const float> samples, int rate){
    std::vector<double> out(samples.begin(), samples.end());

    {
        const double f0 = 1681.974450955533, gain_db = 3.999843853973347, q = 0.7071752369554196;
        const double k = std::tan(std::numbers::pi * f0 / rate);
        const double vh = std::pow(10.0, gain_db / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        Biquad{(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
               2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0}.run(out);
    }
    {
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double k = std::tan(std::numbers::pi * f0 / rate);
        const double a0 = 1.0 + k / q + k * k;
        Biquad{1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0}.run(out);
    }
    return out;
}

static double to_lufs(double mean_square){
    return -0.691 + 10.0 * std::log10(mean_square);
}

std::optional<double> loudness(std::span<const float> samples, int rate){
    if (samples.empty() || rate <= 0) return std::nullopt;
    const std::vector<double> weighted = k_weighted(samples, rate);

    // Running sums of the squares, so each block's mean is two lookups
    std::vector<double> sums(weighted.size() + 1, 0.0);
    for (size_t i = 0; i < weighted.size(); ++i) sums[i + 1] = sums[i] + weighted[i] * weighted[i];

    // A line shorter than a block is one block
    const size_t block = std::min(weighted.size(), static_cast<size_t>(std::lround(BLOCK_SECONDS * rate)));
    const size_t step = std::max<size_t>(1, static_cast<size_t>(std::lround(STEP_SECONDS * rate)));
    std::vector<double> blocks;
    for (size_t start = 0; start + block <= weighted.size(); start += step){
        const double mean = (sums[start + block] - sums[start]) / static_cast<double>(block);
        if (mean > 0 && to_lufs(mean) > ABSOLUTE_GATE) blocks.push_back(mean);
    }
    if (blocks.empty()) return std::nullopt;

    const auto average = [](const std::vector<double>& means, double gate){
        double total = 0;
        size_t count = 0;
        for (double mean : means)
            if (to_lufs(mean) > gate){
                total += mean;
                ++count;
            }
        return count ? total / static_cast<double>(count) : 0.0;
    };
    const double relative_gate = to_lufs(average(blocks, ABSOLUTE_GATE)) + RELATIVE_GATE;
    const double mean = average(blocks, relative_gate);
    if (mean <= 0) return std::nullopt;
    return to_lufs(mean);
}

// Brings down what's over ceiling, by a gain that falls smoothly ahead of
// each peak and comes back up slowly after it, so it isn't heard as
// distortion the way clipping is
static void limit_peaks(std::span<float> samples, int rate, float ceiling){
    const size_t n = samples.size();
    if (std::ranges::none_of(samples, [ceiling](float s){ return std::fabs(s) > ceiling; })) return;

    // What each sample needs on its own
    std::vector<double> needed(n);
    for (size_t i = 0; i < n; ++i){
        const double level = std::fabs(samples[i]);
        needed[i] = level > ceiling ? ceiling / level : 1.0;
    }

    // The least needed by any sample in the next window: once averaged over
    // a window below, the gain at each peak is never above what it needs
    const size_t window = std::max<size_t>(1, static_cast<size_t>(std::lround(LOOKAHEAD_SECONDS * rate)));
    std::vector<double> ahead(n);
    std::deque<size_t> lowest;    // Indices, their needed[] rising
    for (size_t i = n; i-- > 0;){
        while (!lowest.empty() && needed[lowest.back()] >= needed[i]) lowest.pop_back();
        lowest.push_back(i);
        while (lowest.front() >= i + window) lowest.pop_front();
        ahead[i] = needed[lowest.front()];
    }

    // Down at once, back up slowly
    const double release = 1.0 - std::exp(-1.0 / (RELEASE_SECONDS * rate));
    double held = 1.0;
    for (double& gain : ahead){
        held = std::min(gain, held + (1.0 - held) * release);
        gain = held;
    }

    // Averaged over the window, so the gain doesn't jump. Before the
    // first sample counts as the first, which is no more than any sample
    // in the first window needs.
    double total = ahead[0] * static_cast<double>(window);
    for (size_t i = 0; i < n; ++i){
        total += ahead[i] - (i >= window ? ahead[i - window] : ahead[0]);
        samples[i] = static_cast<float>(samples[i] * std::min(1.0, total / static_cast<double>(window)));
    }
}

void normalize_loudness(std::span<float> samples, int rate, double target){
    const std::optional<double> measured = loudness(samples, rate);
    if (!measured) return;
    const double gain_db = std::min(target - *measured, MAX_GAIN_DB);
    const float gain = static_cast<float>(std::pow(10.0, gain_db / 20.0));
    for (float& s : samples) s *= gain;
    limit_peaks(samples, rate, static_cast<float>(std::pow(10.0, CEILING_DB / 20.0)));
}
