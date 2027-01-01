#include "core/transcriber.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <vector>

// whisper.cpp, and its ggml for the GPU
#include <ggml-backend.h>
#include <whisper.h>

static_assert(Transcriber::SAMPLE_RATE == WHISPER_SAMPLE_RATE);

// whisper.cpp reads the model through these, from the ifstream in
// context. Its own whisper_init_from_file_with_params opens the path as
// UTF-8 only when built with MSVC; with MinGW a non-ASCII character in
// it, e.g. in the user name, would fail. std::ifstream takes the
// std::filesystem::path as it is.
static size_t read_model(void* context, void* output, size_t size){
    auto* in = static_cast<std::ifstream*>(context);
    in->read(static_cast<char*>(output), static_cast<std::streamsize>(size));
    return static_cast<size_t>(in->gcount());
}

static bool model_eof(void* context){
    return static_cast<std::ifstream*>(context)->eof();
}

// The ifstream closes itself when init() returns
static void close_model(void*){}

// whisper.cpp and ggml log through this instead of straight to stderr.
// Only warnings and errors get through: loading a model logs about a
// hundred lines of sizes and settings at INFO.
static void log_warnings(ggml_log_level level, const char* text, void*){
    // A CONT message carries on the one before, so it goes where that went.
    // Per thread, since whichever thread is transcribing logs.
    thread_local bool shown = false;
    if (level != GGML_LOG_LEVEL_CONT) shown = level >= GGML_LOG_LEVEL_WARN;
    if (shown) std::fputs(text, stderr);
}

// How much audio whisper's encoder looks at, in its frames (50 a second):
// the clip plus 5 seconds, and at least 10 seconds. By default it's always
// a 30-second window, however short the clip, and encoding takes most of
// the time, in proportion to the window: a 4-second line took 31-35 s
// with large-v3-turbo-q5_0 on an i7-8565U, and 10-13 s like this, with the
// same text. A window cut any closer to the clip makes it write nonsense
// ("empl but"). It only works with flash attention off: see load().
static int audio_context(whisper_context* ctx, size_t samples){
    constexpr size_t SAMPLES_PER_FRAME = Transcriber::SAMPLE_RATE / 50;
    constexpr int SLACK = 256;      // About 5 seconds
    constexpr int MINIMUM = 512;    // About 10 seconds
    const int clip = static_cast<int>(samples / SAMPLES_PER_FRAME);
    return std::min(whisper_model_n_audio_ctx(ctx), std::max(MINIMUM, clip + SLACK));
}

// The parts of model that follow where in the audio it is, which whisper.cpp
// gets each token's time from. They're known for each model it's trained as,
// quantized or not. None for one that isn't here: its text has no times.
static whisper_alignment_heads_preset timing_heads(const WhisperModel& model){
    if (model.id == "tiny") return WHISPER_AHEADS_TINY;
    if (model.id == "base") return WHISPER_AHEADS_BASE;
    if (model.id == "small") return WHISPER_AHEADS_SMALL;
    if (model.id == "medium") return WHISPER_AHEADS_MEDIUM;
    if (model.id.starts_with("large-v3-turbo")) return WHISPER_AHEADS_LARGE_V3_TURBO;
    return WHISPER_AHEADS_NONE;
}

// samples, made a length whisper.cpp can get the tokens' times from. It hears
// the audio 30 seconds at a time, and with less than 0.16 s in the last of
// them it closes the whole program (an assert in its median filter). A clip
// that's that short gets silence after it. The same much past 30 seconds is
// left out instead, since no word fits in it and whisper makes one up for
// silence. Less than 0.1 s it doesn't listen to at all, so that's left as it is.
static std::vector<float> timeable(std::span<const float> samples){
    constexpr size_t CHUNK = 30 * Transcriber::SAMPLE_RATE;
    constexpr size_t HEARD = Transcriber::SAMPLE_RATE / 10, ENOUGH = Transcriber::SAMPLE_RATE / 5;
    std::vector<float> clip(samples.begin(), samples.end());
    const size_t last = clip.size() % CHUNK;
    if (last >= ENOUGH) return clip;
    if (clip.size() > CHUNK) clip.resize(clip.size() - last);
    else if (clip.size() < CHUNK && last >= HEARD) clip.resize(ENOUGH, 0.0f);
    return clip;
}

// Called while whisper computes, often enough to stop in about half a
// second. Returning true aborts it.
static bool stop_requested(void* data){
    return static_cast<std::stop_token*>(data)->stop_requested();
}

void Transcriber::ContextDeleter::operator()(whisper_context* ctx) const {
    whisper_free(ctx);
}

Transcriber::Transcriber(){
    // For the whole program, so once is enough
    static std::once_flag quiet;
    std::call_once(quiet, []{ whisper_log_set(log_warnings, nullptr); });
}

Transcriber::~Transcriber() = default;

void Transcriber::unload(){
    ctx.reset();
    model = nullptr;
}

// The GPU whisper.cpp picks when it's asked for one: the first that ggml
// has a backend for, here Vulkan. nullptr if there's none. Found once,
// which starts Vulkan and takes a moment.
static ggml_backend_dev_t find_gpu(){
    static const ggml_backend_dev_t gpu = []() -> ggml_backend_dev_t {
        for (size_t i = 0; i < ggml_backend_dev_count(); ++i){
            ggml_backend_dev_t dev = ggml_backend_dev_get(i);
            const enum ggml_backend_dev_type type = ggml_backend_dev_type(dev);
            if (type == GGML_BACKEND_DEVICE_TYPE_GPU || type == GGML_BACKEND_DEVICE_TYPE_IGPU) return dev;
        }
        return nullptr;
    }();
    return gpu;
}

std::string Transcriber::gpu_name(){
    ggml_backend_dev_t gpu = find_gpu();
    return gpu ? ggml_backend_dev_description(gpu) : "";
}

std::uint64_t Transcriber::video_memory(){
    ggml_backend_dev_t gpu = find_gpu();
    if (!gpu || ggml_backend_dev_type(gpu) != GGML_BACKEND_DEVICE_TYPE_GPU) return 0;
    size_t free = 0, total = 0;
    ggml_backend_dev_memory(gpu, &free, &total);
    return total;
}

// About how much video memory a model of size bytes takes in all: its
// weights take about its file size, then Vulkan's own memory, about 450
// MiB, and whisper's caches and the memory it computes in, which grow
// with the model. Measured on a GTX 1050 Ti, beyond the file size: 540
// MiB with tiny, 672 with small, 676 with large-v3-turbo-q5_0, 691 with
// large-v3-turbo and 932 with medium.
static uintmax_t gpu_memory_needed(uintmax_t size){
    return size + (600ull << 20) + size / 4;
}

// Whether the model at path should fit in what's free of gpu's memory.
// It has to be checked first: when the weights don't fit, whisper.cpp
// ignores the failed allocation and crashes loading them. Its caches and
// working memory, allocated after, fail cleanly.
static bool fits(ggml_backend_dev_t gpu, const std::filesystem::path& path, const WhisperModel& model){
    std::error_code error;
    const uintmax_t size = std::filesystem::file_size(path, error);
    if (error) return false;
    size_t free = 0, total = 0;
    ggml_backend_dev_memory(gpu, &free, &total);
    const uintmax_t needed = gpu_memory_needed(size);
    if (needed <= free) return true;
    std::fprintf(stderr, "The %s model needs about %ju MiB of video memory, and %ju MiB is free: "
                 "transcribing on the CPU\n", std::string(model.id).c_str(), needed >> 20,
                 static_cast<uintmax_t>(free) >> 20);
    return false;
}

// The model at path in a new context, on the GPU or the CPU. nullptr if
// whisper.cpp couldn't load it.
static whisper_context* init(const std::filesystem::path& path, const WhisperModel& model, bool gpu){
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error(std::format("Couldn't open the {} model", model.id));

    whisper_model_loader loader{&in, read_model, model_eof, close_model};
    whisper_context_params params = whisper_context_default_params();
    // On by default. The CPU is used anyway when there's no GPU.
    params.use_gpu = gpu;
    // Flash attention is on by default, and breaks audio_context()'s
    // shorter window. With it, whisper.cpp keeps the encoder's output in
    // blocks of 256 frames, and the decoder reads the whole last block,
    // past the end of the window: frames this transcription didn't write,
    // still holding the last one's. A clip over 5.12 s whose window ended
    // inside a block could then come out as nonsense in several languages,
    // depending on what was transcribed before it. Without flash attention
    // the decoder reads exactly the window. On the CPU it's no slower, and
    // on the GPU only a little.
    params.flash_attn = false;
    // When each token was said, which also needs flash attention off. It's one
    // more pass over the text once it's written: 0.2 s more for 30 s of audio
    // that took 21 s on an i3-12100F, and the same text.
    params.dtw_aheads_preset = timing_heads(model);
    params.dtw_token_timestamps = params.dtw_aheads_preset != WHISPER_AHEADS_NONE;
    return whisper_init_with_params(&loader, params);
}

void Transcriber::load(const WhisperModel& new_model, bool gpu){
    // Freed first, so two models are never in memory at once
    unload();

    if (!is_installed(new_model))
        throw std::runtime_error(std::format("The {} model isn't downloaded. Download it in Settings > Speech-to-Text.", new_model.id));
    const std::filesystem::path path = model_path(new_model);

    ggml_backend_dev_t device = gpu ? find_gpu() : nullptr;
    if (device && fits(device, path, new_model)){
        ctx.reset(init(path, new_model, true));
        // Most likely its caches didn't fit after all, e.g. a game took
        // memory meanwhile. whisper.cpp has logged why.
        if (!ctx) std::fprintf(stderr, "Couldn't load the %s model on the GPU: transcribing on the CPU\n",
                               std::string(new_model.id).c_str());
    }
    gpu_used = ctx != nullptr;
    if (!ctx) ctx.reset(init(path, new_model, false));
    // It was checked against its SHA-1 when downloaded, so it's most
    // likely run out of memory, or the file was changed since
    if (!ctx) throw std::runtime_error(std::format("Couldn't load the {} model. Downloading it again in Settings > Speech-to-Text may help.", new_model.id));
    model = &new_model;
    gpu_wanted = gpu;
}

void Transcriber::prepare(const WhisperModel& wanted, bool gpu){
    if (model != &wanted || gpu_wanted != gpu) load(wanted, gpu);
}

Transcript Transcriber::transcribe(const WhisperModel& wanted, bool gpu, std::span<const float> samples,
                                   const std::string& language, std::stop_token stop){
    if (stop.stop_requested()) throw TranscriptionCancelled();
    prepare(wanted, gpu);
    // Loading has no way to stop partway, so it's checked again after
    if (stop.stop_requested()) throw TranscriptionCancelled();
    if (samples.empty()) return {};
    const std::vector<float> clip = timeable(samples);
    const double seconds = static_cast<double>(samples.size()) / SAMPLE_RATE;

    // Greedy: the best token each step. Beam search is a little more
    // accurate on long audio and several times slower.
    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.language = language.c_str();
    // Its own console output, which the app doesn't want
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;
    params.print_special = false;   // e.g. [BLANK_AUDIO]
    // Each recording is separate: text from the last one would only
    // mislead it
    params.no_context = true;
    // The ones it writes in the text, a segment at a time, aren't used. Each
    // token's own time comes from elsewhere: see init().
    params.no_timestamps = true;
    params.suppress_blank = true;
    // Tokens that aren't speech, like (音楽) ("music"), which it otherwise
    // gives for a recording of room noise
    params.suppress_nst = true;
    params.abort_callback = stop_requested;
    params.abort_callback_user_data = &stop;

    // What it hears when it looks at that much audio (audio_context())
    const auto heard = [&](int window){
        params.audio_ctx = window;
        if (whisper_full(ctx.get(), params, clip.data(), static_cast<int>(clip.size())) != 0){
            // An abort fails it like an error does, and logs "failed to encode"
            if (stop.stop_requested()) throw TranscriptionCancelled();
            throw std::runtime_error("Whisper couldn't transcribe the audio.");
        }
        // It may have finished just as the stop came: the text is kept anyway,
        // since it's done

        // Token by token, with how sure it was of each. Together they're the
        // segments' text: it's made of the same tokens.
        std::vector<TranscriptToken> tokens;
        const whisper_token eot = whisper_token_eot(ctx.get());
        const int segments = whisper_full_n_segments(ctx.get());
        for (int i = 0; i < segments; ++i){
            const int count = whisper_full_n_tokens(ctx.get(), i);
            for (int j = 0; j < count; ++j){
                // Special tokens, like [_BEG_], which the segments' text leaves
                // out too
                if (whisper_full_get_token_id(ctx.get(), i, j) >= eot) continue;
                const whisper_token_data data = whisper_full_get_token_data(ctx.get(), i, j);
                // In hundredths of a second, -1 if it has none. whisper.cpp
                // calls it the token's time without saying which: it's when
                // the token is over, which its neighbours' times bear out.
                const double until = data.t_dtw < 0 ? -1 : std::min(static_cast<double>(data.t_dtw) / 100, seconds);
                tokens.push_back({whisper_full_get_token_text(ctx.get(), i, j), data.p, until});
            }
        }
        return make_transcript(tokens);
    };

    const int window = audio_context(ctx.get(), clip.size());
    const int full = whisper_model_n_audio_ctx(ctx.get());
    Transcript transcript = heard(window);
    // With the shorter window it now and then writes a line that was said
    // once two or more times over. With the full one it doesn't, or less, but
    // that takes 2 to 3 times as long, so only such a line is heard again.
    // Not one that really was said twice: the full window often leaves out
    // the second time.
    if (window < full && has_invented_repeat(transcript.text, seconds)) transcript = heard(full);
    return transcript;
}
