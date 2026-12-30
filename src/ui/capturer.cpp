#include "ui/capturer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <initializer_list>
#include <iostream>
#include <numbers>
#include <utility>
#include <vector>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include "core/audio_buffer.h"
#include "core/clip_player.h"
#include "core/controller_combo.h"
#include "core/frame_recorder.h"
#include "core/local_time.h"
#include "core/screen_frames.h"
#include "core/screenshot.h"
#include "core/settings.h"
#include "core/stash.h"
#include "ui/audio_pane.h"
#include "ui/capture_window.h"
#include "ui/controller_listener.h"
#include "ui/settings_store.h"
#include "ui/stash_store.h"
#include "ui/stash_transcriber.h"

// Seconds between checks for a new default output. Enumerating the
// devices takes a few milliseconds.
static constexpr double FOLLOW_TICK = 3;

// The chime's sample rate, and how long it plays at most, in seconds
static constexpr int CHIME_RATE = 48000;
static constexpr double CHIME_SECONDS = 0.4;

// The clock, in seconds since 1970 (UTC)
static double clock_now(){
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Tones one after another, each a frequency (Hz) for seconds, faded in
// and out so they don't click. Quiet: it plays over the video, and ends up
// in the buffer too.
static std::vector<float> tones(std::initializer_list<std::pair<double, double>> notes){
    constexpr double VOLUME = 0.12, FADE = 0.008;
    std::vector<float> out;
    for (const auto& [frequency, seconds] : notes){
        const size_t n = static_cast<size_t>(seconds * CHIME_RATE);
        for (size_t i = 0; i < n; ++i){
            const double t = static_cast<double>(i) / CHIME_RATE;
            const double fade = std::min({1.0, t / FADE, (seconds - t) / FADE});
            out.push_back(static_cast<float>(VOLUME * fade * std::sin(2 * std::numbers::pi * frequency * t)));
        }
    }
    return out;
}

Capturer::Capturer(SettingsStore& settings, SharedTranscriber& transcriber, StashStore& stash)
    : settings(settings), transcriber(transcriber), stash(stash),
      frame_recorder(std::make_unique<FrameRecorder>()),
      stash_transcriber(std::make_unique<StashTranscriber>(settings, transcriber, stash)){
    apply_settings();
    settings_listener = settings.add_listener([this]{
        apply_settings();
        apply_shortcuts();
    });
    Fl::add_timeout(FOLLOW_TICK, on_follow_tick, this);

    try {
        hotkey = std::make_unique<GlobalHotkey>([this](HotkeyAction action){ press(action); });
    } catch (const std::exception& e){
        // Shown on the Shortcuts settings page too
        std::cerr << std::format("No capture shortcuts: {}\n", e.what());
        hotkey_errors.fill(e.what());
    }
    try {
        controller_listener = std::make_unique<ControllerListener>([this](HotkeyAction action){ press(action); });
    } catch (const std::exception& e){
        // Shown on the Shortcuts page, under the controller's
        controller_error_ = e.what();
    }
    apply_shortcuts();
}

void Capturer::press(HotkeyAction action){
    switch (action){
    case HotkeyAction::Capture: capture(); break;
    case HotkeyAction::Stash: stash_now(); break;
    }
}

Capturer::~Capturer(){
    Fl::remove_timeout(on_follow_tick, this);
    Fl::remove_timeout(on_chime_done, this);
    settings.remove_listener(settings_listener);
}

bool Capturer::recording() const {
    return buffer && buffer->running();
}

void Capturer::apply_settings(){
    const BufferSettings& wanted = settings.get().buffer;
    // On Windows the first is taken a few seconds from now, once the main
    // window has made the app DPI-aware, so it's of the whole monitor
    frame_recorder->configure(wanted.enabled && wanted.screenshots, wanted.screenshot_seconds, wanted.seconds);
    if (!wanted.enabled){
        // Forgets what was recorded too
        if (buffer) buffer->stop();
        heard.clear();
        error_.clear();
        return;
    }
    // Every change to any setting comes here. Only a change to the buffer's
    // own, or a failure to retry, is worth touching the device for.
    if (recording() && buffer->seconds() == wanted.seconds) return;

    try {
        if (!buffer) buffer = std::make_unique<AudioBuffer>(wanted.seconds);
        buffer->set_seconds(wanted.seconds);
        buffer->start();
        error_.clear();
    } catch (const std::exception& e){
        // Not in a dialog: it would pop up at every start, and on every
        // setting changed. The Buffer settings page shows it.
        if (error_ != e.what()) std::cerr << std::format("Not recording what the computer plays: {}\n", e.what());
        error_ = e.what();
    }
}

void Capturer::apply_shortcuts(){
    if (controller_listener){
        // Setting one that hasn't changed costs nothing. The settings have
        // them written so they can be read.
        const ControllerSettings& combos = settings.get().controller;
        for (HotkeyAction action : HOTKEY_ACTIONS){
            const std::string& combo = action == HotkeyAction::Capture ? combos.capture : combos.stash;
            controller_listener->set_combo(action, parse_controller_combo(combo).value_or(0));
        }
    }

    if (!hotkey || hotkey_paused) return;
    for (HotkeyAction action : HOTKEY_ACTIONS){
        // Every change to any setting comes here, and a shortcut that
        // failed is only tried again once it's changed
        const std::string& wanted = wanted_shortcut(action);
        std::string& applied = applied_shortcuts[index(action)];
        if (wanted == applied) continue;
        applied = wanted;

        std::string& error = hotkey_errors[index(action)];
        try {
            hotkey->set_shortcut(action, wanted);
            error.clear();
        } catch (const std::exception& e){
            // Shown on the settings page, next to the shortcut
            std::cerr << std::format("No shortcut {}: {}\n", wanted, e.what());
            error = e.what();
        }
    }
}

const std::string& Capturer::wanted_shortcut(HotkeyAction action) const {
    switch (action){
    case HotkeyAction::Capture: return settings.get().buffer.shortcut;
    case HotkeyAction::Stash: return settings.get().buffer.stash_shortcut;
    }
    return settings.get().buffer.shortcut;
}

void Capturer::pause_hotkey(bool paused){
    if (!hotkey || paused == hotkey_paused) return;
    hotkey_paused = paused;
    if (paused){
        // Taking them away can't fail
        for (HotkeyAction action : HOTKEY_ACTIONS){
            hotkey->set_shortcut(action, "");
            applied_shortcuts[index(action)].clear();
        }
    } else {
        apply_shortcuts();
    }
}

void Capturer::on_follow_tick(void* data){
    Capturer* self = static_cast<Capturer*>(data);
    if (self->recording()){
        const std::uint64_t kept = static_cast<std::uint64_t>(self->buffer->seconds()) * AudioBuffer::SAMPLE_RATE;
        const std::uint64_t now = self->buffer->position();
        self->heard.forget_before(now > kept ? now - kept : 0);
        try {
            self->buffer->follow_default_output();
        } catch (const std::exception& e){
            // E.g. the new output went away again. The next tick retries
            // through apply_settings(), since it's no longer recording.
            self->error_ = e.what();
        }
    } else if (self->settings.get().buffer.enabled){
        // E.g. the audio server wasn't up yet when the app started
        self->apply_settings();
    }
    Fl::repeat_timeout(FOLLOW_TICK, on_follow_tick, data);
}

Capture Capturer::take(){
    // The audio first, since the screenshot takes a tenth of a second.
    // All of it before the window opens and covers anything.
    Capture capture;
    const double now = clock_now();
    capture.captured_at = now;
    capture.language = settings.get().general.language;
    capture.selection_seconds = settings.get().buffer.selection_seconds;
    capture.stash = stasher();
    double seconds = settings.get().buffer.seconds;
    if (recording()){
        std::uint64_t start = 0;
        capture.audio = buffer->snapshot(&start);
        // Transcribed in an earlier capture, e.g. a few seconds ago
        capture.sections = heard.within(start, capture.audio.size(), capture.language);
        capture.keeper.transcribed = [this, start, language = capture.language](const TranscribedSection& section){
            // It may have been turned off since, which forgets it all
            if (recording()) heard.add(section, start, language, AudioPane::section_slack(AudioBuffer::SAMPLE_RATE));
        };
        capture.keeper.deleted = [this, start, language = capture.language](const TranscribedSection& section){
            heard.remove(section, start, language, AudioPane::section_slack(AudioBuffer::SAMPLE_RATE));
        };
        capture.rate = AudioBuffer::SAMPLE_RATE;
        seconds = static_cast<double>(capture.audio.size()) / AudioBuffer::SAMPLE_RATE;
    }
    // Those kept while the audio was playing
    capture.frames = frame_recorder->frames(now - seconds, now);
    // Which game it is, for the part of the screen kept for it. Before the
    // screenshot, which may show the portal's dialog.
    capture.app = focused_app();
    try {
        // Then the one taken now
        capture.frames.push_back(keep_frame(take_screenshot(), now));
    } catch (const std::exception& e){
        // Said where a screenshot is needed: reading it, or a card
        capture.screenshot_error = e.what();
    }
    return capture;
}

void Capturer::capture(){
    Capture capture = take();
    if (capture.audio.empty() && capture.frames.empty()){
        const std::string no_audio = !settings.get().buffer.enabled
            ? "Recording is off: turn it on in Settings > Recording to catch what the computer plays."
            : std::format("The computer's audio couldn't be recorded. {}", error_);
        // Modal: waits for OK before returning
        fl_alert("Nothing to catch: no audio, and no screenshot.\n\n%s\n\nThe screenshot couldn't be taken. %s",
                 no_audio.c_str(), capture.screenshot_error.c_str());
        return;
    }
    // A half with nothing, e.g. Audio with the buffer off, opens the
    // other, without changing which the next capture opens on
    const CaptureMode mode = settings.get().buffer.capture_half == BufferSettings::CAPTURE_SCREEN
                           ? CaptureMode::Screen : CaptureMode::Audio;
    if (!capture_win) capture_win = std::make_unique<CaptureWindow>(settings, transcriber, translations);
    capture_win->open(std::move(capture), mode);
}

void Capturer::stash_now(){
    // No dialog: the user is watching something, maybe fullscreen
    if (!recording()){
        stash.set_last_error(settings.get().buffer.enabled
                             ? std::format("The computer's audio couldn't be recorded. {}", error_)
                             : "Recording is off. Turn it on in Settings > Recording.");
        std::cerr << std::format("Couldn't stash: {}\n", stash.last_error());
        chime(false);
        return;
    }
    // Like capture(): the audio first. Which app it is before the
    // screenshot, which may show the portal's dialog.
    const double now = clock_now();
    std::uint64_t start = 0;
    const std::vector<float> audio = buffer->snapshot(&start);
    // Those kept while the audio was playing; the one taken now is the
    // stash's screenshot
    const std::vector<ScreenFrame> frames = frame_recorder->frames(
        now - static_cast<double>(audio.size()) / AudioBuffer::SAMPLE_RATE, now);
    StashCapture capture{.audio = audio, .rate = AudioBuffer::SAMPLE_RATE,
                         .selection_seconds = settings.get().buffer.selection_seconds, .screenshot = nullptr,
                         .screenshot_error = "", .app = focused_app(),
                         .time = static_cast<std::int64_t>(std::floor(now)), .frames = frames, .precise_time = now,
                         .language = settings.get().general.language};
    // What was transcribed of it in a capture, and translated
    capture.lines = heard.within(start, audio.size(), capture.language);
    for (const TranscribedSection& line : capture.lines)
        for (SavedTranslation& translation : translations.all_of(line.transcript.text, capture.language))
            add_translation(capture.translations, std::move(translation));
    Image screenshot;
    try {
        screenshot = take_screenshot();
        capture.screenshot = &screenshot;
    } catch (const std::exception& e){
        // Only needed for a card, which says so
        capture.screenshot_error = e.what();
    }

    StashEntry entry;
    try {
        entry = stash.add(capture);
    } catch (const std::exception& e){
        std::cerr << std::format("Couldn't stash: {}\n", e.what());
        chime(false);
        return;
    }
    chime(true);

    // The selection the capture window would start with, unless it's known
    // what it says
    if (settings.get().buffer.stash_transcribe && opening_text(entry).empty()){
        const size_t selected = std::min(audio.size(), static_cast<size_t>(entry.selection_seconds) * AudioBuffer::SAMPLE_RATE);
        stash_transcriber->transcribe(entry.id, std::vector<float>(audio.end() - static_cast<std::ptrdiff_t>(selected), audio.end()),
                                      AudioBuffer::SAMPLE_RATE, entry.language);
    }
}

LineKeeper Capturer::keeper_of(const std::string& id){
    return {
        // Called when a card is added, unless Keep it stashed is ticked. The
        // line may be gone already, e.g. deleted in the stash window
        // meanwhile; removing it again does nothing.
        .unstash = [this, id]{
            try {
                stash.remove(id);
            } catch (const std::exception& e){
                std::cerr << std::format("Couldn't remove the stashed line {}: {}\n", id, e.what());
            }
        },
        // Saved beside it, unless it's gone meanwhile
        .transcribed = [this, id](const TranscribedSection& section){ stash.add_line(id, section); },
        .deleted = [this, id](const TranscribedSection& section){ stash.remove_line(id, section); },
        .translated = [this, id](const SavedTranslation& translation){ stash.add_translation(id, translation); },
    };
}

std::function<LineKeeper(const StashCapture&)> Capturer::stasher(){
    return [this](const StashCapture& line){ return keeper_of(stash.add(line).id); };
}

void Capturer::open_stashed(const StashEntry& entry){
    StashedLine line;
    try {
        line = load_stashed(stash.dir(), entry);
    } catch (const std::exception& e){
        // Modal: waits for OK before returning
        fl_alert("Couldn't open the stashed line:\n\n%s", e.what());
        return;
    }
    Capture capture{.audio = std::move(line.audio), .rate = line.rate, .selection_seconds = entry.selection_seconds,
                    .frames = std::move(line.frames), .screenshot_error = std::move(line.screenshot_error),
                    .app = entry.app, .captured_at = static_cast<double>(entry.time), .language = entry.language,
                    .title = std::format("Stashed line, {}", format_time(local_time(entry.time), "%a %H:%M")),
                    .keeper = keeper_of(entry.id), .stash = stasher(),
                    .sections = std::move(line.sections), .selection = line.selection};
    // Known from now on, so its text shows with its translation
    for (const SavedTranslation& translation : entry.translations) translations.add(translation, entry.language);
    if (!line.screenshot.empty())
        capture.frames.push_back(keep_frame(std::move(line.screenshot), static_cast<double>(entry.time)));
    if (!capture_win) capture_win = std::make_unique<CaptureWindow>(settings, transcriber, translations);
    capture_win->open(std::move(capture), CaptureMode::Audio);
}

void Capturer::chime(bool worked){
    if (!settings.get().buffer.stash_chime) return;
    // Two notes going up if it worked, one low one if not
    static const std::vector<float> ok = tones({{880, 0.07}, {1320, 0.11}});
    static const std::vector<float> failed = tones({{330, 0.22}});
    try {
        if (!chime_player) chime_player = std::make_unique<ClipPlayer>();
        chime_player->play(worked ? ok : failed, CHIME_RATE);
    } catch (const std::exception& e){
        std::cerr << std::format("Couldn't play the stash chime: {}\n", e.what());
        return;
    }
    Fl::remove_timeout(on_chime_done, this);
    Fl::add_timeout(CHIME_SECONDS, on_chime_done, this);
}

void Capturer::on_chime_done(void* data){
    Capturer* self = static_cast<Capturer*>(data);
    if (self->chime_player) self->chime_player->stop();
}
