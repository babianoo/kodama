#pragma once

#include <cstdint>
#include <span>
#include <vector>

// Audio decoded to play, e.g. with ClipPlayer
struct DecodedAudio {
    // Mono: the channels are mixed down
    std::vector<float> samples;
    // Samples a second, as the file has them
    int rate = 0;
};

// The samples in an MP3, WAV or FLAC file's bytes, e.g. a word's audio
// (word_audio.h). Throws std::runtime_error for anything else, such as Ogg,
// or a damaged file.
DecodedAudio decode_audio(std::span<const std::uint8_t> data);
