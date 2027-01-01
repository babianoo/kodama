#include "ui/audio_pane.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <format>
#include <span>
#include <utility>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Native_File_Chooser.H>

#include "core/clip_player.h"
#include "core/resample.h"
#include "core/settings.h"
#include "core/transcriber.h"
#include "core/whisper_models.h"
#include "ui/key_hint.h"
#include "ui/label_text.h"
#include "ui/lookup_panels.h"
#include "ui/settings_store.h"
#include "ui/shared_transcriber.h"
#include "ui/subtitle_track.h"
#include "ui/theme.h"
#include "ui/waveform.h"

// Space between things
static constexpr int MARGIN = 10;
static constexpr int WAVEFORM_H = 160;
// Play and Transcribe show their keys, so they're wider
static constexpr int PLAY_W = 110, BTN_H = 28;
static constexpr int TRANSCRIBE_W = 180;
static constexpr int ANKI_W = 120;
static constexpr int TRANSLATE_W = 100;
static constexpr int SUBTITLES_W = 100;
// The text and its lookups, under the buttons
static constexpr int PANELS_H = 332;
// The subtitles' part, under the waveform: the track, then a row under it
static constexpr int SUB_GAP = 4;
static constexpr int TRACK_H = 34;
static constexpr int SUB_ROW_H = 24;
static constexpr int WHISPER_W = 130;
static constexpr int SYNC_W = 90;
static constexpr int REMOVE_W = 80;
// How much taller the pane is with them
static constexpr int SUBTITLE_AREA_H = SUB_GAP + TRACK_H + SUB_GAP + SUB_ROW_H;
// How tall the pane is without them
static constexpr int BASE_H = WAVEFORM_H + MARGIN + BTN_H + MARGIN + PANELS_H;
// Seconds a line found in the subtitles can be off the selection before
// they're synced to it anew
static constexpr double RESYNC_SLACK = 2.0;
// Seconds between playhead moves while playing
static constexpr double PLAY_TICK = 1.0 / 30;

// A path from FLTK, which gives them in UTF-8 on every system
static std::filesystem::path utf8_path(const std::string& path){
    const auto* begin = reinterpret_cast<const char8_t*>(path.data());
    return std::filesystem::path(std::u8string(begin, begin + path.size()));
}

static std::string utf8_string(const std::filesystem::path& path){
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

AudioPane::AudioPane(int x, int y, int w, SettingsStore& settings, SharedTranscriber& transcriber,
                     TranslationMemory& translations)
    : settings(settings), transcriber(transcriber){
    // Becomes the current group, so what's made next goes in it. Its
    // widgets only move with it: growing it for the subtitles moves them
    // itself.
    group_ = new Fl_Group(x, y, w, BASE_H);
    group_->resizable(nullptr);

    waveform = new Waveform(x, y, w, WAVEFORM_H);
    waveform->sections(&sections);
    waveform->on_selection([this]{
        // What plays is the selection as it was
        stop_playing();
        refresh_selection();
        show_selected_section();
    });
    waveform->on_delete([this]{ return delete_selected_section(); });

    // The subtitles' part, hidden until there are some. The rest is
    // where it is without it, and moved down when it's shown.
    const int track_y = y + WAVEFORM_H + SUB_GAP;
    subtitle_track = new SubtitleTrack(x, track_y, w, TRACK_H);
    subtitle_track->on_sync([this]{ set_sync(*subtitle_track->sync()); });
    subtitle_track->on_pick([this](size_t index){ use_subtitle_line(index); });
    subtitle_track->tooltip("Drag the subtitles, or turn the mouse wheel over them, to sync them. "
                            "Click a line to use it as the text.");
    subtitle_track->hide();

    const int sub_row_y = track_y + TRACK_H + SUB_GAP;
    const int remove_x = x + w - REMOVE_W;
    const int sync_x = remove_x - MARGIN - SYNC_W;
    const int whisper_x = sync_x - MARGIN - WHISPER_W;
    subtitle_info = new Fl_Box(x, sub_row_y, whisper_x - MARGIN - x, SUB_ROW_H);
    subtitle_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    subtitle_info->labelcolor(DIM);
    subtitle_info->labelsize(13);
    subtitle_info->hide();

    whisper_btn = new Fl_Button(whisper_x, sub_row_y, WHISPER_W, SUB_ROW_H);
    whisper_btn->box(FL_ROUND_UP_BOX);
    whisper_btn->labelsize(13);
    whisper_btn->clear_visible_focus();
    whisper_btn->callback([](Fl_Widget*, void* data){
        AudioPane* self = static_cast<AudioPane*>(data);
        // Back and forth between whisper's transcript and the subtitles'
        const bool showing_subtitles = self->panels_->text() == self->subtitle_text;
        if (showing_subtitles) self->show_whisper_text();
        else self->panels_->show_text(self->subtitle_text);
        self->whisper_btn->label(showing_subtitles ? "Use Subtitles'" : "Use Whisper's");
        self->translate_shown();
    }, this);
    whisper_btn->hide();

    sync_time = new Fl_Box(sync_x, sub_row_y, SYNC_W, SUB_ROW_H);
    sync_time->box(FL_THIN_DOWN_BOX);
    sync_time->labelsize(13);
    sync_time->tooltip("The subtitles' sync: where the video was at the capture's end. "
                       "Drag the subtitles to move it.");
    sync_time->hide();
    show_sync_time();

    remove_subtitles_btn = new Fl_Button(remove_x, sub_row_y, REMOVE_W, SUB_ROW_H, "Remove");
    remove_subtitles_btn->box(FL_ROUND_UP_BOX);
    remove_subtitles_btn->labelsize(13);
    remove_subtitles_btn->clear_visible_focus();
    remove_subtitles_btn->tooltip("Stop showing these subtitles");
    remove_subtitles_btn->callback([](Fl_Widget*, void* data){
        static_cast<AudioPane*>(data)->remove_subtitles();
    }, this);
    remove_subtitles_btn->hide();

    const int row_y = y + WAVEFORM_H + MARGIN;
    play_btn = new KeyButton(x, row_y, PLAY_W, BTN_H, "Play", "Space");
    play_btn->clear_visible_focus();
    play_btn->shortcut(' ');
    play_btn->tooltip("Play the selection (Space)");
    play_btn->callback(on_play, this);

    const int subtitles_x = x + PLAY_W + MARGIN;
    subtitles_btn = new Fl_Button(subtitles_x, row_y, SUBTITLES_W, BTN_H, "Subtitles...");
    subtitles_btn->box(FL_ROUND_UP_BOX);
    subtitles_btn->clear_visible_focus();
    subtitles_btn->tooltip("Import the subtitles of what's playing, an .srt or .ass file, to check "
                           "transcripts against");
    subtitles_btn->callback([](Fl_Widget*, void* data){
        static_cast<AudioPane*>(data)->import_subtitles();
    }, this);

    const int transcribe_x = x + w - TRANSCRIBE_W;
    const int anki_x = transcribe_x - MARGIN - ANKI_W;
    const int translate_x = anki_x - MARGIN - TRANSLATE_W;
    const int info_x = subtitles_x + SUBTITLES_W + MARGIN;
    selection_info = new Fl_Box(info_x, row_y, translate_x - MARGIN - info_x, BTN_H);
    selection_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    selection_info->labelcolor(DIM);

    translate_btn = new Fl_Button(translate_x, row_y, TRANSLATE_W, BTN_H, "Translate");
    translate_btn->box(FL_ROUND_UP_BOX);
    translate_btn->clear_visible_focus();
    translate_btn->tooltip("Translate this line (Ctrl+T)");
    translate_btn->shortcut(FL_CTRL | 't');
    translate_btn->callback(on_translate, this);

    transcribe_btn = new KeyButton(transcribe_x, row_y, TRANSCRIBE_W, BTN_H, nullptr, "Enter");
    transcribe_btn->clear_visible_focus();
    transcribe_btn->shortcut(FL_Enter);
    transcribe_btn->tooltip("Turn the selection into text (Enter)");
    transcribe_btn->callback(on_transcribe, this);

    anki_btn = new Fl_Button(anki_x, row_y, ANKI_W, BTN_H, "Add to Anki");
    anki_btn->box(FL_ROUND_UP_BOX);
    main_button(anki_btn);
    anki_btn->clear_visible_focus();
    anki_btn->tooltip("Make a card of the word looked up and this line (Ctrl+N)");
    anki_btn->shortcut(FL_CTRL | 'n');
    anki_btn->callback([](Fl_Widget*, void* data){
        AudioPane* self = static_cast<AudioPane*>(data);
        self->stop_playing();
        if (self->anki_listener) self->anki_listener();
    }, this);

    // The rest: the transcript, and the lookup panel
    const int panel_y = row_y + BTN_H + MARGIN;
    panels_ = std::make_unique<LookupPanels>(x, panel_y, w, PANELS_H, translations);
    panels_->on_change([this]{
        refresh_buttons();
        if (text_listener) text_listener();
    });

    refresh_buttons();
    group_->end();
}

AudioPane::~AudioPane(){
    Fl::remove_timeout(on_play_tick, this);
    // jobs then goes with the members, stopping and joining each thread.
    // Their results are never handled: Fl::run() has returned by now.
}

int AudioPane::height() const {
    return BASE_H + (subtitle_area ? SUBTITLE_AREA_H : 0);
}

void AudioPane::open(std::vector<float> new_audio, int new_rate, int selection_seconds,
                     std::vector<TranscribedSection> new_sections,
                     std::optional<std::pair<size_t, size_t>> selection, double new_captured_at, Language new_language){
    stop_playing();
    // Its text would be of the capture there was
    cancel();
    captured_at = new_captured_at;
    language = new_language;
    panels_->language(language);

    audio = std::move(new_audio);
    rate_ = std::max(new_rate, 1);
    sections = std::move(new_sections);
    shown_section = {};
    waveform->audio(audio, rate_);
    const size_t selected = std::min(audio.size(), static_cast<size_t>(selection_seconds) * static_cast<size_t>(rate_));
    if (selection) waveform->selection(selection->first, selection->second);
    else waveform->selection(audio.size() - selected, audio.size());
    refresh_selection();

    // The subtitles, kept from the capture before, synced by the clock
    subtitle_track->duration(static_cast<double>(audio.size()) / rate_);
    subtitle_track->highlight(0, 0);
    whisper_btn->hide();
    whisper_text = {};
    subtitle_text.clear();
    if (!subtitles.empty()){
        if (video_minus_clock) set_sync(captured_at + *video_minus_clock);
        else {
            subtitle_track->sync(std::nullopt);
            show_sync_time();
        }
        show_subtitles_name();
    }

    if (audio.empty())
        panels_->show_note("No audio: the computer's audio wasn't being recorded. "
                           "Turn recording on in Settings > Recording.");
    else {
        panels_->show_note("Press Enter to turn the selection into text, or Space to hear it first.");
        show_selected_section();
    }
    refresh_buttons();
}

void AudioPane::close(){
    stop_playing();
    cancel();
    // Not kept any longer than it's needed
    waveform->audio({}, rate_);
    audio.clear();
    audio.shrink_to_fit();
    sections.clear();
    shown_section = {};
    panels_->clear();
    whisper_text = {};
    subtitle_text.clear();
}

void AudioPane::shown(){
    if (!audio.empty()) prepare_model();
}

std::vector<float> AudioPane::selection() const {
    const auto [begin, end] = waveform->selection();
    return std::vector<float>(audio.begin() + static_cast<std::ptrdiff_t>(begin),
                              audio.begin() + static_cast<std::ptrdiff_t>(end));
}

std::optional<std::pair<size_t, size_t>> AudioPane::to_reopen() const {
    const std::pair<size_t, size_t> selected = waveform->selection();
    const bool on_shown = shown_section.first < selected.second && selected.first < shown_section.second;
    if (shown_section.first < shown_section.second && (on_shown || selected.first == selected.second)) return shown_section;
    if (selected.first == selected.second) return std::nullopt;
    return selected;
}

double AudioPane::selection_time() const {
    const auto [begin, end] = waveform->selection();
    const double length = static_cast<double>(audio.size()) / rate_;
    const double middle = static_cast<double>(begin + end) / 2 / rate_;
    return captured_at - length + middle;
}

void AudioPane::refresh_selection(){
    const auto [begin, end] = waveform->selection();
    if (audio.empty()){
        selection_info->copy_label("");
        play_btn->deactivate();
    } else if (begin == end){
        selection_info->copy_label("Drag on the waveform to select a line.");
        play_btn->deactivate();
    } else {
        selection_info->copy_label(std::format("{:.1f} s selected", static_cast<double>(end - begin) / rate_).c_str());
        play_btn->activate();
    }
    selection_info->redraw();
    refresh_buttons();
}

void AudioPane::refresh_buttons(){
    const auto [begin, end] = waveform->selection();
    transcribe_btn->label(transcribing ? "Transcribing..." : selected_section() ? "Transcribe Again" : "Transcribe");
    if (transcribing || begin == end) transcribe_btn->deactivate();
    else transcribe_btn->activate();
    // A card needs something to show on its front
    if (panels_->text().empty() || begin == end) anki_btn->deactivate();
    else anki_btn->activate();
    if (panels_->text().empty()) translate_btn->deactivate();
    else translate_btn->activate();
}

void AudioPane::on_play(Fl_Widget*, void* data){
    static_cast<AudioPane*>(data)->toggle_playing();
}

void AudioPane::toggle_playing(){
    if (player && player->playing()) stop_playing();
    else play();
}

void AudioPane::play(){
    const auto [begin, end] = waveform->selection();
    if (begin == end) return;
    try {
        if (!player) player = std::make_unique<ClipPlayer>();
        player->play(std::span(audio).subspan(begin, end - begin), rate_);
    } catch (const std::exception& e){
        fl_alert("%s", e.what());
        return;
    }
    play_btn->label("Stop");
    play_btn->tooltip("Stop playing (Space)");
    Fl::add_timeout(PLAY_TICK, on_play_tick, this);
}

void AudioPane::stop_playing(){
    Fl::remove_timeout(on_play_tick, this);
    if (player) player->stop();
    waveform->hide_playhead();
    play_btn->label("Play");
    play_btn->tooltip("Play the selection (Space)");
}

void AudioPane::on_play_tick(void* data){
    AudioPane* self = static_cast<AudioPane*>(data);
    if (!self->player->playing()){
        self->stop_playing();
        return;
    }
    self->waveform->playhead(self->waveform->selection().first + self->player->position());
    Fl::repeat_timeout(PLAY_TICK, on_play_tick, data);
}

void AudioPane::prepare_model(){
    // A job still running loads it anyway, or already has
    if (!jobs.empty()) return;
    const WhisperModel* model = find_model(settings.get().speech.whisper_model);
    // Said when Enter is pressed: maybe they only want to listen
    if (!model || !is_installed(*model)) return;

    const bool gpu = settings.get().speech.use_gpu;
    const unsigned id = next_job_id++;
    transcriber.hold();
    // model points into WHISPER_MODELS, which lives for the whole program
    jobs.push_back({id, std::jthread([this, id, model, gpu](std::stop_token stop){
        auto* result = new JobResult{.pane = this, .id = id};
        try {
            transcriber.prepare(*model, gpu, stop);
        } catch (const TranscriptionCancelled&){
            result->cancelled = true;
        } catch (const std::exception& e){
            // Said if it's still so when transcribing, which tries again
            result->error = e.what();
        }
        Fl::awake(on_job_done, result);
    })});
}

void AudioPane::on_transcribe(Fl_Widget*, void* data){
    static_cast<AudioPane*>(data)->transcribe();
}

void AudioPane::transcribe(){
    const auto [begin, end] = waveform->selection();
    if (transcribing || begin == end) return;

    const WhisperModel* model = find_model(settings.get().speech.whisper_model);
    if (!model || !is_installed(*model)){
        // Modal: waits for OK before returning
        fl_alert("No whisper model is ready to turn speech into text.\n\n"
                 "Download one in Settings > Speech-to-Text, then press Enter again.");
        return;
    }

    const unsigned id = next_job_id++;
    transcribing = id;
    shown_section = {};
    whisper_text = {};
    subtitle_text.clear();
    panels_->show_note("Transcribing...");
    whisper_btn->hide();
    refresh_buttons();

    // A copy for the thread: a new capture replaces audio
    std::vector<float> clip = selection();
    const bool gpu = settings.get().speech.use_gpu;
    transcriber.hold();
    // Waits its turn if the model is still loading
    jobs.push_back({id, std::jthread([this, id, begin, end, model, gpu, clip = std::move(clip), clip_rate = rate_,
                                  spoken = language_info(language).whisper](std::stop_token stop){
        auto* result = new JobResult{.pane = this, .id = id, .begin = begin, .end = end};
        try {
            const std::vector<float> samples = resample(clip, clip_rate, Transcriber::SAMPLE_RATE);
            result->text = transcriber.transcribe(*model, gpu, samples, spoken, stop);
        } catch (const TranscriptionCancelled&){
            result->cancelled = true;
        } catch (const std::exception& e){
            result->error = e.what();
        }
        Fl::awake(on_job_done, result);
    })});
}

void AudioPane::cancel(){
    if (!transcribing) return;
    // Its result still comes, to join the thread, but isn't shown
    for (Job& job : jobs)
        if (job.id == transcribing) job.thread.request_stop();
    transcribing = 0;
    refresh_buttons();
}

void AudioPane::cancel_and_say(){
    cancel();
    // Another section's, picked while it ran
    if (!panels_->text().empty()) return;
    panels_->show_note("Cancelled. Press Enter to try again.");
    show_selected_section();
}

const TranscribedSection* AudioPane::selected_section() const {
    const auto [begin, end] = waveform->selection();
    if (begin == end) return nullptr;
    return section_with(sections, begin, end, section_slack(rate_));
}

void AudioPane::show_selected_section(){
    if (const TranscribedSection* section = selected_section()){
        show_section({section->begin, section->end}, section->transcript, false);
    } else {
        const auto [begin, end] = waveform->selection();
        const std::optional<Transcript> part = part_of_section(sections, begin, end, section_slack(rate_), rate_);
        // Not inside one, or in one that doesn't know when its words were
        // said: the text there is stays
        if (!part) return;
        if (!part->text.empty()) show_section({begin, end}, *part, true);
        else show_no_text(transcribing ? "Transcribing..."
                                       : "Nothing was heard in this part. Press Enter to transcribe it on its own.");
    }
    refresh_buttons();
}

void AudioPane::show_no_text(const char* note){
    shown_section = {};
    shown_part = false;
    whisper_text = {};
    subtitle_text.clear();
    whisper_btn->hide();
    subtitle_track->highlight(0, 0);
    if (!subtitles.empty()) show_subtitles_name();
    panels_->show_note(note);
}

bool AudioPane::delete_selected_section(){
    const TranscribedSection* const selected = selected_section();
    if (!selected) return false;
    // A copy: it's about to go
    const TranscribedSection section = *selected;
    remove_section(sections, section.begin, section.end, section_slack(rate_));
    waveform->redraw();

    // Otherwise the text is of another, or of this one being transcribed
    // again
    if (shown_section == std::pair(section.begin, section.end))
        show_no_text(transcribing ? "Transcribing..." : "Deleted. Press Enter to turn the selection into text again.");
    refresh_buttons();
    if (deleted_listener) deleted_listener(section);
    return true;
}

void AudioPane::on_job_done(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<JobResult> result(static_cast<JobResult*>(data));
    AudioPane* self = result->pane;

    // Its last act was queueing this, so joining takes no time
    const auto job = std::ranges::find(self->jobs, result->id, &Job::id);
    if (job != self->jobs.end()){
        job->thread.join();
        self->jobs.erase(job);
    }
    self->transcriber.release();

    // Loading the model, or cancelled
    if (result->id != self->transcribing) return;
    self->transcribing = 0;

    if (result->error.empty() && !result->text.text.empty()){
        const TranscribedSection section{result->begin, result->end, std::move(result->text)};
        add_section(self->sections, section, section_slack(self->rate_));
        self->waveform->redraw();
        if (self->transcribed_listener) self->transcribed_listener(section);
        // Unless another section's text was brought back meanwhile
        if (self->shown_section.first == self->shown_section.second)
            self->show_section({section.begin, section.end}, section.transcript, false);
    } else if (self->shown_section.first != self->shown_section.second){
        // The same: what went wrong isn't about the text that's shown
    } else if (!result->error.empty())
        self->panels_->show_note(std::format("Couldn't turn the speech into text. Press Enter to try again.\n\n{}",
                                             result->error));
    else self->panels_->show_note("No speech found in the selection. Select where someone talks, then press Enter.");
    self->refresh_buttons();
}

void AudioPane::on_translate(Fl_Widget*, void* data){
    AudioPane* self = static_cast<AudioPane*>(data);
    self->panels_->translate(self->settings.get());
}

void AudioPane::show_whisper_text(){
    panels_->show_text(whisper_text.text, whisper_text.unsure);
}

void AudioPane::show_section(std::pair<size_t, size_t> edges, const Transcript& transcript, bool part){
    // What's there already keeps the word looked up in it, e.g. when only a
    // pause was cut off
    const bool same = shown_section.first < edges.second && edges.first < shown_section.second
        && whisper_text.text == transcript.text;
    shown_section = edges;
    shown_part = part;
    if (same) return;
    whisper_text = transcript;
    show_transcript();
}

void AudioPane::translate_shown(){
    if (shown_part) panels_->show_known_translation(settings.get());
    else panels_->auto_translate(settings.get());
}

void AudioPane::show_transcript(){
    const std::string& transcript = whisper_text.text;
    subtitle_text.clear();
    whisper_btn->hide();
    subtitle_track->highlight(0, 0);
    const auto show_whisper = [&]{
        show_whisper_text();
        translate_shown();
    };
    const auto [begin, end] = shown_section;
    if (subtitles.empty() || begin == end) return show_whisper();

    // Where what was transcribed is in the capture, in seconds
    const double length = static_cast<double>(audio.size()) / rate_;
    const double sel_from = static_cast<double>(begin) / rate_, sel_to = static_cast<double>(end) / rate_;
    const double sel_middle = (sel_from + sel_to) / 2;
    // And in the video, if the subtitles are synced, to tell apart lines
    // that say the same
    const std::optional<double> sync = subtitle_track->sync();
    std::optional<double> near;
    if (sync) near = *sync - length + sel_from;

    const std::optional<SubtitleMatch> match = match_subtitles(subtitles, transcript, near, 0.5, 3, language);
    if (!match){
        subtitle_info->copy_label(std::format("No line in {} is like the transcript", label_text(subtitles_name)).c_str());
        subtitle_info->redraw();
        return show_whisper();
    }

    // Synced to it when they weren't, or were off: the line's middle at
    // the section's. Left as they are when it's about where they say,
    // since they may have been synced more closely by hand. Not by part of a
    // section: a few words are too easily like another line.
    const double match_middle = (match->start + match->stop) / 2;
    const bool off = !sync || std::fabs(*sync - length + sel_middle - match_middle) > (sel_to - sel_from) / 2 + RESYNC_SLACK;
    if (off && !shown_part) set_sync(match_middle - sel_middle + length);
    subtitle_track->highlight(match->begin, match->end);

    subtitle_text = match->text;
    panels_->show_text(subtitle_text);
    translate_shown();
    if (normalized_for_match(subtitle_text) == normalized_for_match(transcript))
        subtitle_info->copy_label("The subtitles say the same as whisper heard");
    else {
        subtitle_info->copy_label(std::format("From the subtitles: {:.0f}% like what whisper heard",
                                              match->score * 100).c_str());
        whisper_btn->label("Use Whisper's");
        whisper_btn->show();
    }
    subtitle_info->redraw();
}

void AudioPane::use_subtitle_line(size_t index){
    if (index >= subtitles.size()) return;
    // Lines broken for the screen are one sentence, as when matched
    subtitle_text = unbroken_line(subtitles[index].text, language);
    subtitle_track->highlight(index, index + 1);
    panels_->show_text(subtitle_text);
    panels_->auto_translate(settings.get());
    subtitle_info->copy_label("Picked from the subtitles");
    subtitle_info->redraw();
    if (!whisper_text.text.empty() && whisper_text.text != subtitle_text){
        whisper_btn->label("Use Whisper's");
        whisper_btn->show();
    } else whisper_btn->hide();
    refresh_buttons();
}

void AudioPane::show_subtitles_name(){
    subtitle_info->copy_label(std::format("{} · {} lines{}", label_text(subtitles_name), subtitles.size(),
                                          video_minus_clock ? "" : " · Transcribe a line to sync them").c_str());
    subtitle_info->redraw();
}

void AudioPane::import_subtitles(){
    Fl_Native_File_Chooser chooser;
    chooser.title("Import Subtitles");
    chooser.type(Fl_Native_File_Chooser::BROWSE_FILE);
    chooser.filter("Subtitles\t*.{srt,ass,ssa}\nAll Files\t*");
    if (!subtitles_dir.empty()) chooser.directory(subtitles_dir.c_str());
    // 1 if cancelled, -1 if it failed
    if (chooser.show() != 0 || !chooser.filename()) return;

    const std::filesystem::path path = utf8_path(chooser.filename());
    std::vector<SubtitleLine> loaded;
    try {
        loaded = load_subtitles(path, language);
    } catch (const std::exception& e){
        // Modal: waits for OK before returning
        fl_alert("Couldn't import the subtitles from %s:\n\n%s", label_text(utf8_string(path.filename())).c_str(), e.what());
        return;
    }
    subtitles = std::move(loaded);
    subtitles_name = utf8_string(path.filename());
    subtitles_dir = utf8_string(path.parent_path());

    // Other subtitles are of another episode: the sync there was is of
    // the one before
    video_minus_clock.reset();
    subtitle_track->lines(&subtitles);
    subtitle_track->sync(std::nullopt);
    show_sync_time();
    show_subtitles_name();
    show_subtitle_area(true);

    // The transcript shown already is looked for in them
    if (!whisper_text.text.empty()) show_transcript();
}

void AudioPane::remove_subtitles(){
    // Back to what whisper heard, if a line of theirs is shown
    if (!whisper_text.text.empty() && panels_->text() != whisper_text.text){
        show_whisper_text();
        translate_shown();
    }
    subtitle_text.clear();
    subtitles.clear();
    subtitles_name.clear();
    video_minus_clock.reset();
    subtitle_track->lines(nullptr);
    subtitle_track->sync(std::nullopt);
    show_sync_time();
    show_subtitle_area(false);
    refresh_buttons();
}

void AudioPane::show_subtitle_area(bool show){
    if (show == subtitle_area) return;
    subtitle_area = show;

    // Everything under the waveform moves down to make room, or back up
    const int dy = show ? SUBTITLE_AREA_H : -SUBTITLE_AREA_H;
    Fl_Widget* const own[] = {subtitle_track, subtitle_info, whisper_btn, sync_time, remove_subtitles_btn};
    const int below = waveform->y() + WAVEFORM_H;
    for (int i = 0; i < group_->children(); ++i){
        Fl_Widget* child = group_->child(i);
        if (std::ranges::find(own, child) != std::end(own)) continue;
        if (child->y() >= below) child->position(child->x(), child->y() + dy);
    }
    for (Fl_Widget* widget : own){
        if (show && widget != whisper_btn) widget->show();
        else if (!show) widget->hide();
    }
    // Only its size: the widgets in it stay where they were put
    group_->size(group_->w(), height());
    if (resize_listener) resize_listener();
}

void AudioPane::set_sync(double video_at_end){
    subtitle_track->sync(video_at_end);
    show_sync_time();
    // The next capture is this much further into the video as it is later
    // on the clock, unless the video was paused
    video_minus_clock = video_at_end - captured_at;
}

void AudioPane::show_sync_time(){
    const std::optional<double> sync = subtitle_track->sync();
    if (!sync){
        sync_time->copy_label("not synced");
        sync_time->labelcolor(DIM);
    } else {
        sync_time->copy_label(video_time_text(*sync).c_str());
        sync_time->labelcolor(FL_FOREGROUND_COLOR);
    }
    sync_time->redraw();
}
