#include "core/audio_decode.h"

#include <iterator>
#include <stdexcept>

// miniaudio, with the MA_NO_* definitions CMake gives it
#include <miniaudio.h>

DecodedAudio decode_audio(std::span<const std::uint8_t> data){
    // f32 mono, at the file's own rate (0)
    const ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 1, 0);
    ma_decoder decoder;
    if (ma_decoder_init_memory(data.data(), data.size(), &config, &decoder) != MA_SUCCESS)
        throw std::runtime_error("The audio can't be played here: it isn't MP3, WAV or FLAC.");

    DecodedAudio decoded;
    decoded.rate = static_cast<int>(decoder.outputSampleRate);
    float chunk[4096];
    for (;;){
        ma_uint64 read = 0;
        const ma_result result = ma_decoder_read_pcm_frames(&decoder, chunk, std::size(chunk), &read);
        decoded.samples.insert(decoded.samples.end(), chunk, chunk + read);
        if (result != MA_SUCCESS || read == 0) break;
    }
    ma_decoder_uninit(&decoder);

    if (decoded.samples.empty() || decoded.rate <= 0) throw std::runtime_error("The audio is empty, or damaged.");
    return decoded;
}
