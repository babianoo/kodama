#include "core/whisper_models.h"

#include <format>

#include "core/config_dir.h"
#include "core/verified_download.h"

namespace fs = std::filesystem;

// The same files whisper.cpp's download-ggml-model scripts fetch
static constexpr const char* DOWNLOAD_BASE = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main";

// e.g. ggml-small.bin, the name whisper.cpp's scripts give it too
static std::string file_name(const WhisperModel& model){
    return std::format("ggml-{}.bin", model.id);
}

const WhisperModel* find_model(std::string_view id){
    for (const WhisperModel& model : WHISPER_MODELS)
        if (model.id == id) return &model;
    return nullptr;
}

const WhisperModel& recommended_model(std::uint64_t video_memory){
    // large-v3-turbo-q5_0 takes about 1.3 GB, and a desktop's programs 1 to
    // 2 GB. So a 3 GB card is enough, and a little less than that is asked
    // for, as a card can report less than it's sold as.
    constexpr std::uint64_t ENOUGH = 2816ull << 20;
    return *find_model(video_memory >= ENOUGH ? "large-v3-turbo-q5_0" : "small");
}

fs::path models_dir(){
    return data_dir() / "models";
}

fs::path model_path(const WhisperModel& model){
    return models_dir() / file_name(model);
}

fs::path partial_path(const WhisperModel& model){
    return partial_path(model_path(model));
}

std::string model_url(const WhisperModel& model){
    return std::format("{}/{}", DOWNLOAD_BASE, file_name(model));
}

bool is_installed(const WhisperModel& model){
    // A folder with the model's name isn't a model
    std::error_code ec;
    return fs::is_regular_file(model_path(model), ec);
}

void download_model(const WhisperModel& model, const DownloadProgress& on_progress,
                    std::stop_token stop){
    download_verified(model_url(model), model_path(model), model.sha1, on_progress, stop);
}

void remove_model(const WhisperModel& model){
    // Returns false rather than throwing when the file isn't there
    fs::remove(model_path(model));
    fs::remove(partial_path(model));
}
