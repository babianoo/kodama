#pragma once

#include <optional>
#include <span>

// How loud a line sounds, the way EBU R 128 measures it (ITU-R BS.1770):
// weighted for how loud each frequency sounds to the ear, with silence and
// quiet stretches between words left out. In LUFS, where higher is louder.
//
// A card's audio is recorded from what the computer plays, so it's as
// loud as the player's volume was. Brought to one loudness, cards sound
// alike, and like clips cut from the video file itself.

// The loudness cards' audio is brought to: what tools that cut clips from
// the video file give dialogue, and Yomitan's word audio a little under it
constexpr double CARD_LOUDNESS = -16.0;

// The loudness of samples, which are rate a second and mono, in LUFS.
// std::nullopt for silence, or nearly: nothing above -70 LUFS.
std::optional<double> loudness(std::span<const float> samples, int rate);

// Changes samples' volume so their loudness() is target, or as near as
// can be: it's raised by at most 20 dB, so a line that was barely there
// doesn't become loud hiss. Peaks that would then go over -1 dBFS are
// brought down smoothly instead of clipped. Silence is left as it is.
void normalize_loudness(std::span<float> samples, int rate, double target = CARD_LOUDNESS);
