#include "ui/frequency_downloader.h"

#include <chrono>
#include <exception>
#include <memory>

// FLTK
#include <FL/Fl.H>

#include "core/settings.h"
#include "ui/settings_store.h"

// The least time between two progress updates, like DictionaryUpdater's
static constexpr auto UPDATE_INTERVAL = std::chrono::milliseconds(100);

using State = FrequencyDownloader::State;
using Status = FrequencyDownloader::Status;

FrequencyDownloader::FrequencyDownloader(SettingsStore& settings)
    : settings(settings), language(settings.get().general.language){
    settings_listener = settings.add_listener([this]{ follow_language(); });
}

FrequencyDownloader::~FrequencyDownloader(){
    settings.remove_listener(settings_listener);
}

void FrequencyDownloader::look(){
    if (looked) return;
    run(Status::Loading, [](Language, std::stop_token, const Post&){});
}

void FrequencyDownloader::follow_language(){
    const Language wanted = settings.get().general.language;
    if (wanted == language) return;
    language = wanted;
    looked = false;
    picked = true;
    installed_.reset();
    // Otherwise on_update() does it once what's running is done
    if (!busy()) look();
    else if (listener) listener();
}

void FrequencyDownloader::download(){
    if (busy()) return;
    if (!gets_frequencies(settings.get(), language))
        settings.update([this](Settings& s){ set_gets_frequencies(s, language, true); });
    run_download();
}

void FrequencyDownloader::run_download(){
    run(Status::Downloading, [](Language language, std::stop_token stop, const Post& post){
        auto last_update = std::chrono::steady_clock::now();
        const auto progress = [&](std::uint64_t done, std::uint64_t total){
            // The SHA-1 is checked and the list converted right after the
            // last bytes, which takes a few seconds with nothing to show
            if (total && done == total) return post(Status::Converting, 0, 0);
            const auto now = std::chrono::steady_clock::now();
            if (now - last_update < UPDATE_INTERVAL) return;
            last_update = now;
            post(Status::Downloading, done, total);
        };
        download_frequencies(language, progress, stop);
    });
}

void FrequencyDownloader::cancel(){
    thread.request_stop();
}

void FrequencyDownloader::remove(){
    if (busy()) return;
    settings.update([this](Settings& s){ set_gets_frequencies(s, language, false); });
    run(Status::Loading, [](Language language, std::stop_token, const Post&){ delete_frequencies(language); });
}

void FrequencyDownloader::run(Status status, std::function<void(Language, std::stop_token, const Post&)> work){
    if (busy()) return;
    if (thread.joinable()) thread.join();
    state_ = {status, language, 0, 0, {}};
    if (listener) listener();

    thread = std::jthread([this, language = language, work = std::move(work)](std::stop_token stop){
        const auto post = [](Update update){ Fl::awake(on_update, new Update(std::move(update))); };
        State end{Status::Idle, language, 0, 0, {}};
        try {
            work(language, stop, [&](Status now, std::uint64_t done, std::uint64_t total){
                post({.downloader = this, .state = {now, language, done, total, {}}, .language = language});
            });
        } catch (const DownloadCancelled&){
        } catch (const std::exception& e){
            end = {Status::Failed, language, 0, 0, e.what()};
        }
        Update last{.downloader = this, .state = std::move(end), .language = language, .finished = true, .looked = true};
        if (const auto list = current_frequencies(language)) last.installed = list->info();
        post(std::move(last));
    });
}

void FrequencyDownloader::on_update(void* data){
    std::unique_ptr<Update> update(static_cast<Update*>(data));
    FrequencyDownloader* self = update->downloader;
    if (update->finished && self->thread.joinable()) self->thread.join();
    self->state_ = std::move(update->state);
    if (update->looked && update->language == self->language){
        self->looked = true;
        self->installed_ = std::move(update->installed);
    }
    // Switched meanwhile: on to the language there is now
    if (update->finished && !self->looked) return self->look();
    if (self->listener) self->listener();
    // Just switched to, with none there, and it may come by itself
    if (update->finished && std::exchange(self->picked, false) && !self->installed_
        && gets_frequencies(self->settings.get(), self->language))
        self->run_download();
}
