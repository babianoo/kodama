#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "core/frequency_list.h"

// Only a reference to it is stored here
class SettingsStore;

// Gets the frequency list (frequency_list.h) of the language being learnt
// when the user asks for it, or by itself on a switch to a language where it may (gets_frequencies()),
// and deletes it, on a thread of its own, telling the UI how it's going.
// Owned by main(), so it works before the settings window is first opened,
// and a download keeps going while that's closed.
//
// UI thread only, like the widgets: its thread hands everything back
// through Fl::awake(), so what it reports only changes between callbacks.
class FrequencyDownloader {
public:
    enum class Status { Idle, Loading, Downloading, Converting, Failed };

    struct State {
        Status status = Status::Idle;
        // Whose list this is about. It can be the language there was before
        // a switch: what's running is finished first.
        Language language = Language::Japanese;
        // While Downloading: bytes, and total is 0 until the server sends it
        std::uint64_t done = 0;
        std::uint64_t total = 0;
        // Why it failed, while Failed
        std::string error;
    };

    // Follows the language being learnt in settings, which has to outlive
    // it. On a switch to one that has no list yet and gets it by itself, it's
    // downloaded, like its dictionary. Never when the app starts. If that
    // fails, e.g. offline, the next switch tries again.
    explicit FrequencyDownloader(SettingsStore& settings);
    // Cancels a download and waits for it to stop
    ~FrequencyDownloader();

    FrequencyDownloader(const FrequencyDownloader&) = delete;
    FrequencyDownloader& operator=(const FrequencyDownloader&) = delete;

    // Finds out what's installed, if it hasn't yet, for installed()
    void look();
    // Called on the UI thread whenever any of what's below changes. There's
    // one, the settings window; null for none.
    void on_change(std::function<void()> listener){ this->listener = std::move(listener); }
    // Downloads and converts it, because the user asked. Does nothing while
    // busy.
    void download();
    // Stops a download. It stays busy until its thread has stopped.
    void cancel();
    // Deletes the installed list, which then doesn't come back by itself.
    // Does nothing while busy.
    void remove();

    const State& state() const { return state_; }
    bool busy() const { return state_.status != Status::Idle && state_.status != Status::Failed; }
    // What's installed for the language, as of the last time the thread
    // looked. Nothing until it has, after a switch.
    const std::optional<FrequencyInfo>& installed() const { return installed_; }

private:
    struct Update {
        FrequencyDownloader* downloader;
        State state;
        // The language it was started for
        Language language = Language::Japanese;
        bool finished = false;
        bool looked = false;
        std::optional<FrequencyInfo> installed{};
    };

    SettingsStore& settings;
    // From settings.add_listener
    int settings_listener = -1;
    std::function<void()> listener;
    Language language;
    // The language was just switched to, so its list is downloaded if it's
    // found missing
    bool picked = false;
    // Whether installed_ is about language yet
    bool looked = false;
    State state_;
    std::optional<FrequencyInfo> installed_;
    std::jthread thread;

    // Tells how work is going: a status, done and total
    using Post = std::function<void(Status, std::uint64_t, std::uint64_t)>;
    // Runs work for the language on the thread, then looks at what's
    // installed
    void run(Status status, std::function<void(Language, std::stop_token, const Post&)> work);
    void run_download();
    // After a change to the settings
    void follow_language();
    static void on_update(void* data);
};
