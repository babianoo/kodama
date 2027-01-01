#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/image.h"
#include "core/language.h"
#include "core/screen_frames.h"
#include "core/transcribed_sections.h"
#include "core/transcript.h"
#include "core/translation_memory.h"

// Lines stashed to look up later: captures that are saved instead of
// opened, for learners who don't want to stop the show (PLAN.md, phase 9).
// Each is a folder in the stash folder, named after when it was taken:
//
//   stash/20261111-210433/
//     audio.wav        the whole buffer, 16-bit mono
//     screenshot.jpg   if there was one
//     thumbnail.jpg    a small copy of it, for the list
//     frame-01.jpg...  the screenshots kept every few seconds before it,
//                      if there were any
//     stash.json       {"time": 1793012345, "app": "mpv", "language": "ja",
//                       "rate": 48000,
//                       "selection_seconds": 8, "screenshot_error": "",
//                       "transcript": "...", "transcript_error": "",
//                       "transcript_unsure": [[0, 6, 0.31], ...],
//                       "transcript_times": [[3, 0.84], [9, 1.2], ...],
//                       "lines": [{"begin": 912000, "end": 1104000,
//                                  "transcript": "...", "unsure": [...],
//                                  "times": [...]}, ...],
//                       "selection_begin": 912000, "selection_end": 1104000,
//                       "translations": [{"text": "...", "api": "deepl",
//                                         "translation": "..."}, ...],
//                       "frames": [{"file": "frame-01.jpg",
//                                   "seconds_before": 12.5}, ...],
//                       "version": 1}
//
// A frame's seconds_before is how long before the stash it was taken.
// transcript_unsure has the words whisper wasn't sure of (UnsureWord): the
// byte offsets of each in the transcript, and its probability. It may be
// missing, as it is from lines stashed before it was added. So may
// transcript_times, which has when each piece of it was said (TimedPiece):
// the byte offset where the piece ends, and the seconds into the part when it
// had been said. Without them, a selection inside the part can't be told its
// own text. A line's "unsure" and "times" are the same for what it says.
//
// language is the one being learnt when it was stashed: the line is
// transcribed and looked up in it whatever the app is set to by then. It's
// Japanese in a line stashed before there were others.
//
// The transcript is of the end the capture window selects at first, and
// is only there if the settings say to transcribe stashed lines right
// away: it's added once whisper is done, after the rest is saved.
//
// lines has the parts of the audio that were transcribed in the capture
// window, before it was stashed or since, in the order they were: the
// samples each goes from and to, and what it says. The line opens with
// selection_begin up to selection_end selected, the part transcribed last;
// without them, with the last selection_seconds, which transcript is of.
// translations has what the line's text, heard or read on the screen, was
// translated to, so it isn't sent again. All of these may be missing.
//
// stash.json is written last, so a folder without it was cut off while
// saving and is ignored. Only the user can read the files (mode 0600 on
// Linux), since they're recordings of what they watched.

// How tall the thumbnail is, in pixels
inline constexpr int STASH_THUMBNAIL_HEIGHT = 90;

// A capture to stash
struct StashCapture {
    // The whole buffer, rate a second
    std::span<const float> audio;
    int rate = 0;
    // How much of its end the capture window selects at first
    int selection_seconds = 0;
    // Empty if it couldn't be taken; screenshot_error then says why
    const Image* screenshot = nullptr;
    std::string screenshot_error;
    // The program that had the focus (focused_app()), "" if unknown
    std::string app;
    // When, as Unix time
    std::int64_t time = 0;
    // The screenshots kept every few seconds before it, oldest first, and
    // when it was stashed to the fraction of a second, which their times
    // are told from. Empty if there were none.
    std::span<const ScreenFrame> frames = {};
    double precise_time = 0;
    Language language = Language::Japanese;
    // The parts of audio that are transcribed already, and what's been
    // translated of them
    std::vector<TranscribedSection> lines = {};
    std::vector<SavedTranslation> translations = {};
    // What it opens with selected, in samples, begin up to end; none for
    // the last selection_seconds
    std::optional<std::pair<size_t, size_t>> selection = {};
};

// One stashed line, as the list shows it. Its audio and screenshot are
// only read by load_stashed.
struct StashEntry {
    // Its folder's name
    std::string id;
    std::int64_t time = 0;
    std::string app;
    Language language = Language::Japanese;
    int rate = 0;
    int selection_seconds = 0;
    std::string screenshot_error;
    // What whisper made of the selection, if it was transcribed when
    // stashed. Empty if it wasn't (yet), or found no speech;
    // transcript_error then says why it couldn't be, if it couldn't.
    std::string transcript;
    std::string transcript_error;
    // The words in transcript whisper wasn't sure of
    std::vector<UnsureWord> transcript_unsure;
    // When each piece of it was said, empty if that isn't known
    std::vector<TimedPiece> transcript_times;
    // The parts transcribed in the capture window, the last one last, and
    // the selection it opens with, begin up to end; none for the end of it
    std::vector<TranscribedSection> lines;
    std::optional<std::pair<size_t, size_t>> selection;
    std::vector<SavedTranslation> translations;
    // How long the audio is
    double seconds = 0;
    // The same in samples
    size_t samples = 0;
    // What its files take on disk
    std::uintmax_t bytes = 0;
};

// A stashed line in full, to open in the capture window
struct StashedLine {
    std::vector<float> audio;
    int rate = 0;
    // Empty if there was none; screenshot_error then says why
    Image screenshot;
    std::string screenshot_error;
    // What it opens with selected, in samples, begin up to end
    std::pair<size_t, size_t> selection;
    // Every part that's transcribed: what was when it was stashed, then
    // the others, the last one last
    std::vector<TranscribedSection> sections;
    // The screenshots kept every few seconds before it, oldest first, with
    // times as seconds since 1970 counted back from the entry's time.
    // Ones that can't be read are left out.
    std::vector<ScreenFrame> frames;
};

// The selection entry opens with, in samples, begin up to end
std::pair<size_t, size_t> opening_selection(const StashEntry& entry);

// Every part of entry that's transcribed, as StashedLine::sections
std::vector<TranscribedSection> transcribed_sections(const StashEntry& entry);

// What the part entry opens with says, for the list, also if that's only some
// of a longer part. Empty if it isn't transcribed.
std::string opening_text(const StashEntry& entry);

// Saves capture in a new folder in dir, creating dir if needed, and
// returns it as the list will show it. Throws std::runtime_error or
// std::filesystem::filesystem_error; a folder it started is removed then.
StashEntry stash_line(const std::filesystem::path& dir, const StashCapture& capture);

// The lines in dir, newest first. Never throws: without dir there are
// none, and a line that can't be read is skipped and printed.
std::vector<StashEntry> list_stash(const std::filesystem::path& dir);

// The audio and screenshot of entry, from dir. Throws std::runtime_error
// if they can't be read, e.g. deleted meanwhile. A broken screenshot only
// fills screenshot_error, since the audio is what matters.
StashedLine load_stashed(const std::filesystem::path& dir, const StashEntry& entry);

// Saves the transcript of the line with id, with the words in it whisper
// wasn't sure of and when it was said, or why there's none. Throws std::runtime_error if the
// line is gone, e.g. deleted while it was being transcribed, or
// std::filesystem::filesystem_error.
void set_stash_transcript(const std::filesystem::path& dir, std::string_view id, std::string_view transcript,
                          std::string_view error, std::span<const UnsureWord> unsure = {},
                          std::span<const TimedPiece> times = {});

// Adds a part of the line with id that was transcribed, which it then opens
// with, or a translation of its text. Throw like set_stash_transcript().
void add_stash_line(const std::filesystem::path& dir, std::string_view id, const TranscribedSection& section);
void add_stash_translation(const std::filesystem::path& dir, std::string_view id, const SavedTranslation& translation);

// Saves lines as all that's transcribed of the line with id, in place of
// its lines and its transcript, e.g. transcribed_sections() without one that
// was deleted. What it opens with selected stays. Throws like
// set_stash_transcript().
void set_stash_lines(const std::filesystem::path& dir, std::string_view id, std::span<const TranscribedSection> lines);

// entry's thumbnail, or an empty Image if it has none or it can't be read
Image load_stash_thumbnail(const std::filesystem::path& dir, const StashEntry& entry);

// Deletes the line with id, if there's one. Throws
// std::filesystem::filesystem_error if it can't be.
void delete_stashed(const std::filesystem::path& dir, std::string_view id);

// Deletes every line, and anything half-written. Throws
// std::filesystem::filesystem_error if it can't.
void clear_stash(const std::filesystem::path& dir);
