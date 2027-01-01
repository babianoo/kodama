#include "core/stash.h"

#include <algorithm>
#include <format>
#include <functional>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <system_error>

// JSON
#include <nlohmann/json.hpp>

#include "core/atomic_write.h"
#include "core/local_time.h"
#include "core/media_encoding.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

// Written into stash.json. Bump it when a field is renamed or changes
// meaning.
static constexpr int VERSION = 1;
// The screenshot is encoded again for a card, at the card's quality, so
// it's kept close to how it was
static constexpr int SCREENSHOT_QUALITY = 95;
static constexpr int THUMBNAIL_QUALITY = 80;

static constexpr const char* AUDIO_FILE = "audio.wav";
static constexpr const char* SCREENSHOT_FILE = "screenshot.jpg";
static constexpr const char* THUMBNAIL_FILE = "thumbnail.jpg";
static constexpr const char* INFO_FILE = "stash.json";

static std::string_view as_text(const std::vector<std::uint8_t>& bytes){
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

static std::vector<std::uint8_t> read_file(const fs::path& file){
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error(std::format("Couldn't open {}", file.string()));
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) throw std::runtime_error(std::format("Couldn't read {}", file.string()));
    return bytes;
}

// A folder name that's only a name, not a path elsewhere, e.g. "../x"
static bool plain_name(std::string_view id){
    return !id.empty() && id != "." && id != ".." && id.find_first_of("/\\:") == std::string_view::npos;
}

// What the folder's files take, skipping any that went away meanwhile
static std::uintmax_t folder_bytes(const fs::path& folder){
    std::uintmax_t total = 0;
    std::error_code error;
    for (const fs::directory_entry& file : fs::directory_iterator(folder, error)){
        const std::uintmax_t size = file.file_size(error);
        if (!error) total += size;
    }
    return total;
}

// Words whisper wasn't sure of, as stash.json has them
static json unsure_json(std::span<const UnsureWord> unsure){
    json words = json::array();
    for (const UnsureWord& word : unsure) words.push_back({word.begin, word.end, word.p});
    return words;
}

// When the pieces of a transcript were said, as stash.json has them
static json times_json(std::span<const TimedPiece> times){
    json pieces = json::array();
    for (const TimedPiece& piece : times) pieces.push_back({piece.end, piece.until});
    return pieces;
}

static json line_json(const TranscribedSection& section){
    return {{"begin", section.begin}, {"end", section.end}, {"transcript", section.transcript.text},
            {"unsure", unsure_json(section.transcript.unsure)}, {"times", times_json(section.transcript.times)}};
}

static json translation_json(const SavedTranslation& translation){
    return {{"text", translation.text}, {"api", API_IDS[static_cast<size_t>(translation.service)]},
            {"translation", translation.translation}};
}

// How many samples the edges of two parts can be apart and still be the
// same part: a tenth of a second
static size_t slack(int rate){
    return static_cast<size_t>(rate / 10);
}

StashEntry stash_line(const fs::path& dir, const StashCapture& capture){
    if (capture.audio.empty() || capture.rate <= 0) throw std::runtime_error("There's nothing to stash yet.");

    fs::create_directories(dir);
#ifndef _WIN32
    // Recordings of what the user watched: theirs alone, like the files
    fs::permissions(dir, fs::perms::owner_all, fs::perm_options::replace);
#endif

    // A second stash in the same second gets "-2", and so on
    const std::string base = format_time(local_time(capture.time), "%Y%m%d-%H%M%S");
    std::string id = base;
    for (int n = 2; fs::exists(dir / id); ++n) id = std::format("{}-{}", base, n);
    const fs::path folder = dir / id;
    fs::create_directory(folder);

    StashEntry entry{.id = id, .time = capture.time, .app = capture.app, .language = capture.language,
                     .rate = capture.rate,
                     .selection_seconds = capture.selection_seconds,
                     .screenshot_error = capture.screenshot_error, .transcript = {}, .transcript_error = {},
                     .transcript_unsure = {}, .transcript_times = {}, .lines = capture.lines, .selection = capture.selection, .translations = capture.translations,
                     .seconds = static_cast<double>(capture.audio.size()) / capture.rate,
                     .samples = capture.audio.size(), .bytes = 0};
    try {
        write_file_atomically(folder / AUDIO_FILE, as_text(encode_wav(capture.audio, capture.rate)));
        if (capture.screenshot && !capture.screenshot->empty()){
            write_file_atomically(folder / SCREENSHOT_FILE, as_text(encode_jpeg(*capture.screenshot, SCREENSHOT_QUALITY)));
            const Image thumbnail = shrink_to_height(*capture.screenshot, STASH_THUMBNAIL_HEIGHT);
            write_file_atomically(folder / THUMBNAIL_FILE, as_text(encode_jpeg(thumbnail, THUMBNAIL_QUALITY)));
        } else if (entry.screenshot_error.empty()){
            entry.screenshot_error = "No screenshot was taken";
        }
        // As they were kept: they're compressed already
        json frames = json::array();
        for (size_t i = 0; i < capture.frames.size(); ++i){
            const ScreenFrame& frame = capture.frames[i];
            const std::string file = std::format("frame-{:02}.jpg", i + 1);
            write_file_atomically(folder / file, as_text(frame.jpeg_bytes(SCREENSHOT_QUALITY)));
            frames.push_back({{"file", file}, {"seconds_before", std::max(0.0, capture.precise_time - frame.time)}});
        }
        json lines = json::array(), translations = json::array();
        for (const TranscribedSection& section : entry.lines) lines.push_back(line_json(section));
        for (const SavedTranslation& translation : entry.translations) translations.push_back(translation_json(translation));
        json info = {{"time", entry.time}, {"app", entry.app},
                           {"language", language_info(entry.language).id}, {"rate", entry.rate},
                           {"selection_seconds", entry.selection_seconds},
                           {"screenshot_error", entry.screenshot_error}, {"transcript", ""},
                           {"transcript_error", ""}, {"frames", frames}, {"lines", lines},
                           {"translations", translations}, {"version", VERSION}};
        if (entry.selection){
            info["selection_begin"] = entry.selection->first;
            info["selection_end"] = entry.selection->second;
        }
        write_file_atomically(folder / INFO_FILE, info.dump(2));
    } catch (...){
        std::error_code ignored;
        fs::remove_all(folder, ignored);
        throw;
    }
    entry.bytes = folder_bytes(folder);
    return entry;
}

// The words info has under key, leaving out any that aren't words of
// transcript, e.g. from a file changed by hand
static std::vector<UnsureWord> read_unsure(const json& info, const char* key, std::string_view transcript){
    std::vector<UnsureWord> unsure;
    if (!info.contains(key) || !info.at(key).is_array()) return unsure;
    for (const json& item : info.at(key)){
        try {
            const UnsureWord word{.begin = item.at(0).get<size_t>(), .end = item.at(1).get<size_t>(),
                                  .p = item.at(2).get<float>()};
            const size_t after = unsure.empty() ? 0 : unsure.back().end;
            if (word.begin >= after && word.begin < word.end && word.end <= transcript.size()) unsure.push_back(word);
        } catch (const json::exception&){
            // Not three numbers
        }
    }
    return unsure;
}

// The times info has under key for the pieces of transcript. All or none: with
// one that can't be right, e.g. because the text was changed by hand, a part
// of the line would get another part's words.
static std::vector<TimedPiece> read_times(const json& info, const char* key, std::string_view transcript){
    std::vector<TimedPiece> times;
    if (!info.contains(key) || !info.at(key).is_array()) return times;
    for (const json& item : info.at(key)){
        try {
            const TimedPiece piece{.end = item.at(0).get<size_t>(), .until = item.at(1).get<double>()};
            const TimedPiece before = times.empty() ? TimedPiece{} : times.back();
            if (piece.end <= before.end || piece.end > transcript.size() || !(piece.until >= before.until)) return {};
            times.push_back(piece);
        } catch (const json::exception&){
            return {};
        }
    }
    if (!times.empty() && times.back().end != transcript.size()) return {};
    return times;
}

// Fills in what was transcribed and translated in the capture window,
// leaving out what can't be: the rest of the line is still good
static void read_lines(const json& info, StashEntry& entry){
    const auto inside = [&](size_t begin, size_t end){ return begin < end && end <= entry.samples; };
    if (info.contains("lines") && info.at("lines").is_array())
        for (const json& item : info.at("lines")){
            try {
                TranscribedSection section{item.at("begin").get<size_t>(), item.at("end").get<size_t>(),
                                           {item.at("transcript").get<std::string>(), {}}};
                section.transcript.unsure = read_unsure(item, "unsure", section.transcript.text);
                section.transcript.times = read_times(item, "times", section.transcript.text);
                if (inside(section.begin, section.end) && !section.transcript.text.empty())
                    entry.lines.push_back(std::move(section));
            } catch (const json::exception&){
            }
        }
    if (info.contains("translations") && info.at("translations").is_array())
        for (const json& item : info.at("translations")){
            try {
                const std::string api = item.at("api").get<std::string>();
                const auto found = std::ranges::find(API_IDS, api);
                // By a service this version doesn't know
                if (found == std::end(API_IDS)) continue;
                entry.translations.push_back({item.at("text").get<std::string>(),
                                              static_cast<Api>(found - std::begin(API_IDS)),
                                              item.at("translation").get<std::string>()});
            } catch (const json::exception&){
            }
        }
    try {
        const size_t begin = info.value("selection_begin", size_t{0}), end = info.value("selection_end", size_t{0});
        if (inside(begin, end)) entry.selection = {begin, end};
    } catch (const json::exception&){
        // Not numbers: it opens on its end
    }
}

// Throws for a stash.json that's missing, broken or from a newer version
static StashEntry read_entry(const fs::path& folder){
    std::ifstream in(folder / INFO_FILE);
    if (!in) throw std::runtime_error("no stash.json");
    const json info = json::parse(in);
    if (info.value("version", 0) > VERSION) throw std::runtime_error("saved by a newer version");

    StashEntry entry;
    entry.id = folder.filename().string();
    info.at("time").get_to(entry.time);
    info.at("rate").get_to(entry.rate);
    info.at("selection_seconds").get_to(entry.selection_seconds);
    entry.app = info.value("app", "");
    const std::string language_id = info.value("language", language_info(Language::Japanese).id);
    const std::optional<Language> language = find_language(language_id);
    if (!language) throw std::runtime_error(std::format("in a language this version doesn't know, \"{}\"", language_id));
    entry.language = *language;
    entry.screenshot_error = info.value("screenshot_error", "");
    entry.transcript = info.value("transcript", "");
    entry.transcript_error = info.value("transcript_error", "");
    entry.transcript_unsure = read_unsure(info, "transcript_unsure", entry.transcript);
    entry.transcript_times = read_times(info, "transcript_times", entry.transcript);
    if (entry.rate <= 0) throw std::runtime_error("no sample rate");

    // The WAV header is 44 bytes, then 2 bytes a sample
    const std::uintmax_t audio_bytes = fs::file_size(folder / AUDIO_FILE);
    entry.samples = audio_bytes > 44 ? static_cast<size_t>((audio_bytes - 44) / 2) : 0;
    entry.seconds = static_cast<double>(entry.samples) / entry.rate;
    read_lines(info, entry);
    entry.bytes = folder_bytes(folder);
    return entry;
}

std::vector<StashEntry> list_stash(const fs::path& dir){
    std::vector<StashEntry> entries;
    std::error_code error;
    for (const fs::directory_entry& item : fs::directory_iterator(dir, error)){
        if (!item.is_directory(error)) continue;
        // Being written right now, or cut off by a crash: Clear removes it
        if (!fs::exists(item.path() / INFO_FILE, error)) continue;
        try {
            entries.push_back(read_entry(item.path()));
        } catch (const std::exception& e){
            std::cerr << std::format("Skipping the stashed line {}: {}\n", item.path().string(), e.what());
        }
    }
    // Newest first; the name breaks ties, so "-2" comes before the first
    std::ranges::sort(entries, [](const StashEntry& a, const StashEntry& b){
        return a.time != b.time ? a.time > b.time : a.id > b.id;
    });
    return entries;
}

std::pair<size_t, size_t> opening_selection(const StashEntry& entry){
    if (entry.selection) return *entry.selection;
    const size_t selected = static_cast<size_t>(std::max(entry.selection_seconds, 0)) * static_cast<size_t>(entry.rate);
    return {entry.samples - std::min(entry.samples, selected), entry.samples};
}

std::vector<TranscribedSection> transcribed_sections(const StashEntry& entry){
    std::vector<TranscribedSection> sections;
    if (!entry.transcript.empty()){
        // Of what it opened with at first, whatever it does now
        StashEntry at_first = entry;
        at_first.selection.reset();
        const auto [begin, end] = opening_selection(at_first);
        if (begin < end)
            sections.push_back({begin, end, {entry.transcript, entry.transcript_unsure, entry.transcript_times}});
    }
    for (const TranscribedSection& line : entry.lines) add_section(sections, line, slack(entry.rate));
    return sections;
}

std::string opening_text(const StashEntry& entry){
    const std::vector<TranscribedSection> sections = transcribed_sections(entry);
    const auto [begin, end] = opening_selection(entry);
    const TranscribedSection* const section = section_with(sections, begin, end, slack(entry.rate));
    if (section) return section->transcript.text;
    const std::optional<Transcript> part = part_of_section(sections, begin, end, slack(entry.rate), entry.rate);
    return part ? part->text : "";
}

StashedLine load_stashed(const fs::path& dir, const StashEntry& entry){
    if (!plain_name(entry.id)) throw std::runtime_error("That isn't a stashed line");
    const fs::path folder = dir / entry.id;

    StashedLine line;
    try {
        DecodedWav wav = decode_wav(read_file(folder / AUDIO_FILE));
        line.audio = std::move(wav.samples);
        line.rate = wav.rate;
    } catch (const std::exception& e){
        throw std::runtime_error(std::format("Couldn't read the stashed audio: {}", e.what()));
    }
    line.selection = opening_selection(entry);
    line.screenshot_error = entry.screenshot_error;
    line.sections = transcribed_sections(entry);
    if (line.screenshot_error.empty()){
        try {
            line.screenshot = decode_jpeg(read_file(folder / SCREENSHOT_FILE));
        } catch (const std::exception& e){
            line.screenshot_error = e.what();
        }
    }

    // Only the audio matters: a frame that can't be read is left out
    try {
        std::ifstream in(folder / INFO_FILE);
        const json info = json::parse(in);
        if (info.contains("frames"))
            for (const json& item : info.at("frames")){
                try {
                    const std::string file = item.at("file").get<std::string>();
                    if (!plain_name(file)) continue;
                    const double before = item.at("seconds_before").get<double>();
                    line.frames.push_back(jpeg_frame(read_file(folder / file), static_cast<double>(entry.time) - before));
                } catch (const std::exception& e){
                    std::cerr << std::format("Skipping a screenshot of the stashed line {}: {}\n", entry.id, e.what());
                }
            }
    } catch (const std::exception& e){
        std::cerr << std::format("Couldn't read the screenshots of the stashed line {}: {}\n", entry.id, e.what());
    }
    return line;
}

// Runs change on the stash.json of the line with id, and saves it
static void change_info(const fs::path& dir, std::string_view id, const std::function<void(json&)>& change){
    if (!plain_name(id)) throw std::runtime_error("That isn't a stashed line");
    const fs::path file = dir / id / INFO_FILE;
    // Not written if it's gone: write_file_atomically would make the
    // folder again, with nothing else in it
    std::ifstream in(file);
    if (!in) throw std::runtime_error("The stashed line is gone");
    json info = json::parse(in);
    in.close();
    change(info);
    write_file_atomically(file, info.dump(2));
}

void set_stash_transcript(const fs::path& dir, std::string_view id, std::string_view transcript,
                          std::string_view error, std::span<const UnsureWord> unsure,
                          std::span<const TimedPiece> times){
    change_info(dir, id, [&](json& info){
        info["transcript"] = transcript;
        info["transcript_error"] = error;
        info["transcript_unsure"] = unsure_json(unsure);
        info["transcript_times"] = times_json(times);
    });
}

void add_stash_line(const fs::path& dir, std::string_view id, const TranscribedSection& section){
    change_info(dir, id, [&](json& info){
        if (!info["lines"].is_array()) info["lines"] = json::array();
        info["lines"].push_back(line_json(section));
        info["selection_begin"] = section.begin;
        info["selection_end"] = section.end;
    });
}

void add_stash_translation(const fs::path& dir, std::string_view id, const SavedTranslation& translation){
    change_info(dir, id, [&](json& info){
        if (!info["translations"].is_array()) info["translations"] = json::array();
        info["translations"].push_back(translation_json(translation));
    });
}

void set_stash_lines(const fs::path& dir, std::string_view id, std::span<const TranscribedSection> lines){
    change_info(dir, id, [&](json& info){
        json saved = json::array();
        for (const TranscribedSection& section : lines) saved.push_back(line_json(section));
        info["lines"] = std::move(saved);
        info["transcript"] = "";
        info["transcript_unsure"] = json::array();
        info["transcript_times"] = json::array();
    });
}

Image load_stash_thumbnail(const fs::path& dir, const StashEntry& entry){
    if (!plain_name(entry.id) || !entry.screenshot_error.empty()) return {};
    try {
        return decode_jpeg(read_file(dir / entry.id / THUMBNAIL_FILE));
    } catch (const std::exception&){
        return {};
    }
}

void delete_stashed(const fs::path& dir, std::string_view id){
    // Never anything outside the stash
    if (!plain_name(id)) return;
    fs::remove_all(dir / id);
}

void clear_stash(const fs::path& dir){
    std::error_code error;
    for (const fs::directory_entry& item : fs::directory_iterator(dir, error))
        fs::remove_all(item.path());
}
