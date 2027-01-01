// Tests for core/stash.h, in a folder of its own under the system's temp
// folder. No framework, like sample_ring_test.cpp.

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/stash.h"

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static Image gradient(int width, int height){
    Image image{.width = width, .height = height, .rgb = {}};
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x){
            image.rgb.push_back(static_cast<std::uint8_t>(x * 255 / width));
            image.rgb.push_back(static_cast<std::uint8_t>(y * 255 / height));
            image.rgb.push_back(128);
        }
    return image;
}

int main(){
    const fs::path dir = fs::temp_directory_path() / "kodama-stash-test" / "stash";
    fs::remove_all(dir.parent_path());

    // Nothing there yet
    CHECK(list_stash(dir).empty());

    std::vector<float> audio(4800);
    for (size_t i = 0; i < audio.size(); ++i) audio[i] = 0.5f * std::sin(static_cast<float>(i) * 0.05f);
    const Image screenshot = gradient(320, 180);

    StashCapture capture{.audio = audio, .rate = 48000, .selection_seconds = 8, .screenshot = &screenshot,
                         .screenshot_error = "", .app = "mpv", .time = 1793012345};
    const StashEntry first = stash_line(dir, capture);
    CHECK(!first.id.empty());
    CHECK(std::abs(first.seconds - 0.1) < 1e-9);
    CHECK(first.bytes > 0);
    CHECK(fs::exists(dir / first.id / "stash.json"));

    // Same second, no screenshot: a folder of its own
    capture.screenshot = nullptr;
    capture.screenshot_error = "The portal said no";
    capture.app = "";
    const StashEntry second = stash_line(dir, capture);
    CHECK(second.id == first.id + "-2");

    // A later one, which lists first
    capture.time += 60;
    const StashEntry third = stash_line(dir, capture);

    // A folder cut off while saving, and a broken one, are skipped
    fs::create_directories(dir / "half-written");
    std::ofstream(dir / "half-written" / "audio.wav") << "RIFF";
    fs::create_directories(dir / "broken");
    std::ofstream(dir / "broken" / "stash.json") << "{not json";

    // Saved in the language it was stashed in, and Japanese without one, as
    // it was before there were others. One from a newer version, in a
    // language this one doesn't know, is left alone.
    {
        const fs::path other = dir.parent_path() / "languages";
        StashCapture spanish = capture;
        spanish.language = Language::Spanish;
        const std::string id = stash_line(other, spanish).id;
        CHECK(list_stash(other).size() == 1 && list_stash(other)[0].language == Language::Spanish);
        set_stash_transcript(other, id, "¿Qué?", "");
        CHECK(list_stash(other)[0].language == Language::Spanish && list_stash(other)[0].transcript == "¿Qué?");
        const std::string before = R"({"time": 1793012345, "app": "mpv", "rate": 48000, "selection_seconds": 8, "version": 1)";
        std::ofstream(other / id / "stash.json") << before << "}";
        CHECK(list_stash(other).size() == 1 && list_stash(other)[0].language == Language::Japanese);
        std::ofstream(other / id / "stash.json") << before << R"(, "language": "xx"})";
        CHECK(list_stash(other).empty() && fs::exists(other / id / "stash.json"));
    }

    const std::vector<StashEntry> entries = list_stash(dir);
    CHECK(entries.size() == 3);
    if (entries.size() == 3){
        CHECK(entries[0].id == third.id);
        CHECK(entries[1].id == second.id);
        CHECK(entries[2].id == first.id);
        CHECK(entries[2].app == "mpv");
        CHECK(entries[2].rate == 48000);
        CHECK(entries[2].selection_seconds == 8);
        CHECK(std::abs(entries[2].seconds - 0.1) < 1e-9);
        CHECK(entries[1].screenshot_error == "The portal said no");
    }

    // The audio comes back as it was saved, to 16 bits
    const StashedLine line = load_stashed(dir, first);
    CHECK(line.rate == 48000);
    CHECK(line.audio.size() == audio.size());
    bool close = line.audio.size() == audio.size();
    for (size_t i = 0; close && i < audio.size(); ++i) close = std::abs(line.audio[i] - audio[i]) < 1.0f / 30000;
    CHECK(close);
    CHECK((line.selection == std::pair<size_t, size_t>{0, audio.size()}) && line.sections.empty());
    CHECK(line.screenshot.width == 320 && line.screenshot.height == 180);
    CHECK(line.screenshot_error.empty());

    const Image thumbnail = load_stash_thumbnail(dir, first);
    CHECK(thumbnail.height == STASH_THUMBNAIL_HEIGHT);
    CHECK(thumbnail.width == 160);

    const StashedLine without = load_stashed(dir, second);
    CHECK(without.screenshot.empty());
    CHECK(without.screenshot_error == "The portal said no");
    CHECK(load_stash_thumbnail(dir, second).empty());
    CHECK(line.frames.empty());

    // With screenshots kept every few seconds before it: a compressed one,
    // and one kept as it was, which is compressed when saved
    {
        const std::vector<ScreenFrame> frames{compress_frame(gradient(1920, 1080), 1793012400.25),
                                              keep_frame(gradient(320, 180), 1793012403.25)};
        CHECK(frames[0].thumbnail.height == FRAME_THUMBNAIL_HEIGHT);
        CHECK(frames[0].picture().height == 1080);
        StashCapture with = capture;
        with.screenshot = &screenshot;
        with.screenshot_error = "";
        with.time = 1793012405;
        with.precise_time = 1793012405.75;
        with.frames = frames;
        const StashEntry framed = stash_line(dir, with);
        CHECK(fs::exists(dir / framed.id / "frame-01.jpg"));
        CHECK(fs::exists(dir / framed.id / "frame-02.jpg"));

        const StashedLine loaded = load_stashed(dir, framed);
        CHECK(loaded.frames.size() == 2);
        if (loaded.frames.size() == 2){
            // Told from the whole second it was stashed in, as the capture
            // window is
            CHECK(std::abs(loaded.frames[0].time - (1793012405 - 5.5)) < 1e-6);
            CHECK(std::abs(loaded.frames[1].time - (1793012405 - 2.5)) < 1e-6);
            CHECK(loaded.frames[0].picture().width == 1920);
            CHECK(loaded.frames[1].picture().width == 320);
            CHECK(loaded.frames[1].thumbnail.height == FRAME_THUMBNAIL_HEIGHT);
        }
        delete_stashed(dir, framed.id);
    }

    // The nearest, the later on a tie
    {
        const std::vector<ScreenFrame> none;
        CHECK(nearest_frame(none, 5) == -1);
        std::vector<ScreenFrame> frames(3);
        frames[0].time = 10;
        frames[1].time = 13;
        frames[2].time = 16;
        CHECK(nearest_frame(frames, 0) == 0);
        CHECK(nearest_frame(frames, 12) == 1);
        CHECK(nearest_frame(frames, 14.5) == 2);
        CHECK(nearest_frame(frames, 99) == 2);
    }

    // A transcript added later, which a line starts without
    CHECK(first.transcript.empty() && first.transcript_error.empty());
    // With the words whisper wasn't sure of: 猫, and one that isn't in the
    // text, which is left out
    const std::vector<UnsureWord> unsure{{0, 3, 0.25f}, {6, 99, 0.1f}};
    set_stash_transcript(dir, first.id, "猫が好き", "", unsure);
    set_stash_transcript(dir, second.id, "", "No whisper model");
    {
        const std::vector<StashEntry> again = list_stash(dir);
        CHECK(again.size() == 3);
        if (again.size() == 3){
            CHECK(again[2].transcript == "猫が好き");
            CHECK(again[2].transcript_error.empty());
            CHECK((again[2].transcript_unsure == std::vector<UnsureWord>{{0, 3, 0.25f}}));
            CHECK(again[1].transcript.empty());
            CHECK(again[1].transcript_error == "No whisper model");
            CHECK(again[1].transcript_unsure.empty());
            const StashedLine loaded = load_stashed(dir, again[2]);
            CHECK(loaded.sections.size() == 1);
            CHECK(loaded.sections[0].transcript.text == "猫が好き" && loaded.sections[0].transcript.unsure.size() == 1);
            CHECK(loaded.sections[0].begin == 0 && loaded.sections[0].end == audio.size());
        }
    }

    // Parts transcribed in the capture window, before it was stashed and
    // since, and translations. At 1 kHz, so parts within 100 samples of each
    // other are the same.
    {
        StashCapture with = capture;
        with.rate = 1000;
        with.selection_seconds = 2;
        with.time = 1793012500;
        with.lines = {{100, 1100, {"前の", {{0, 3, 0.2f}}}}};
        with.translations = {{"前の", Api::DeepL, "The one before"}};
        const StashEntry added = stash_line(dir, with);
        const auto read = [&]{
            for (const StashEntry& e : list_stash(dir)) if (e.id == added.id) return e;
            return StashEntry{};
        };
        StashEntry e = read();
        CHECK(e.lines.size() == 1 && e.lines[0].transcript.unsure.size() == 1);
        CHECK(e.translations == with.translations);
        // It still opens on its end, which isn't that part
        CHECK((opening_selection(e) == std::pair<size_t, size_t>{2800, 4800}) && opening_text(e).empty());

        set_stash_transcript(dir, added.id, "最後", "");
        e = read();
        CHECK(opening_text(e) == "最後" && transcribed_sections(e).size() == 2);

        // The part transcribed last is what it opens with
        add_stash_line(dir, added.id, {1500, 2500, {"中", {}}});
        add_stash_translation(dir, added.id, {"中", Api::MyMemory, "Middle"});
        e = read();
        CHECK((opening_selection(e) == std::pair<size_t, size_t>{1500, 2500}) && opening_text(e) == "中");
        CHECK(e.translations.size() == 2 && e.translations[1].service == Api::MyMemory);
        CHECK(e.transcript == "最後" && load_stashed(dir, e).sections.size() == 3);

        // The end transcribed again is in place of what it was at first
        add_stash_line(dir, added.id, {2810, 4800, {"最後だ", {}}});
        e = read();
        CHECK(opening_text(e) == "最後だ" && transcribed_sections(e).size() == 3);

        // Deleted: neither it nor what it was at first is there, the others
        // are, and it still opens there
        std::vector<TranscribedSection> rest = transcribed_sections(e);
        CHECK(remove_section(rest, 2810, 4800, 100));
        set_stash_lines(dir, added.id, rest);
        e = read();
        CHECK(opening_text(e).empty() && transcribed_sections(e).size() == 2 && e.transcript.empty());
        CHECK((opening_selection(e) == std::pair<size_t, size_t>{2810, 4800}));
        CHECK(e.lines.size() == 2 && e.lines[0].transcript.unsure.size() == 1 && e.lines[1].transcript.text == "中");
        CHECK(e.translations.size() == 2);

        // Stashed from the capture window, it opens as it was there
        with.time = 1793012600;
        with.selection = {100, 1100};
        const StashEntry left = stash_line(dir, with);
        CHECK(opening_text(left) == "前の");
        for (const StashEntry& read_back : list_stash(dir))
            if (read_back.id == left.id) CHECK(read_back.selection == with.selection && opening_text(read_back) == "前の");
        delete_stashed(dir, left.id);

        // What can't be is left out, and the rest stays
        std::ofstream(dir / added.id / "stash.json") <<
            R"({"time": 1793012500, "rate": 1000, "selection_seconds": 2, "version": 1, "selection_begin": "x",
                "lines": [{"begin": 5, "end": 5, "transcript": "a"}, {"begin": 0, "end": 99999, "transcript": "a"}, 3,
                          {"begin": 0, "end": 9, "transcript": "ok"}],
                "translations": [{"text": "ok", "api": "babelfish", "translation": "?"}, {"text": "ok"},
                                 {"text": "ok", "api": "deepl", "translation": "OK"}]})";
        e = read();
        CHECK(e.lines.size() == 1 && e.lines[0].transcript.text == "ok" && !e.selection);
        CHECK(e.translations.size() == 1 && e.translations[0].translation == "OK");
        delete_stashed(dir, added.id);
    }

    // When each piece was said, of the part it opened with at first and of
    // another. A line left on part of one opens with what that part says.
    {
        StashCapture with = capture;
        with.rate = 1000;
        with.selection_seconds = 2;
        with.time = 1793012700;
        const std::vector<TimedPiece> times{{3, 0.5}, {6, 1.25}};
        with.lines = {{100, 1600, {"猫犬", {}, times}}};
        with.selection = {700, 1500};
        const std::string id = stash_line(dir, with).id;
        set_stash_transcript(dir, id, "終り", "", {}, times);
        const auto read = [&]{
            for (const StashEntry& e : list_stash(dir)) if (e.id == id) return e;
            return StashEntry{};
        };
        const StashEntry e = read();
        CHECK(e.lines.size() == 1 && e.lines[0].transcript.times == times && e.transcript_times == times);
        CHECK(opening_text(e) == "犬");
        for (const TranscribedSection& section : transcribed_sections(e)) CHECK(section.transcript.times == times);

        // Any that can't be right, and none are used. The text still is.
        for (const char* broken : {"[[3, 0.5]]", "[[3, 0.5], [9, 1]]", "[[3, 0.5], [6, 0.1]]", "[[3, 1], [6]]", "7"}){
            std::ofstream(dir / id / "stash.json") <<
                R"({"time": 1793012700, "rate": 1000, "selection_seconds": 2, "version": 1,
                    "lines": [{"begin": 0, "end": 900, "transcript": "猫犬", "times": )" << broken << "}]}";
            const StashEntry again = read();
            CHECK(again.lines.size() == 1 && again.lines[0].transcript.text == "猫犬" && again.lines[0].transcript.times.empty());
        }
        delete_stashed(dir, id);
    }

    // Never outside the stash
    delete_stashed(dir, "..");
    delete_stashed(dir, "../stash");
    CHECK(fs::exists(dir));

    delete_stashed(dir, second.id);
    CHECK(list_stash(dir).size() == 2);
    CHECK(!fs::exists(dir / second.id));
    bool threw = false;
    try {
        load_stashed(dir, second);
    } catch (const std::exception&){
        threw = true;
    }
    CHECK(threw);
    // Nor is a transcript saved for it, which would make its folder again
    threw = false;
    try {
        set_stash_transcript(dir, second.id, "late", "");
    } catch (const std::exception&){
        threw = true;
    }
    CHECK(threw);
    CHECK(!fs::exists(dir / second.id));

    clear_stash(dir);
    CHECK(list_stash(dir).empty());
    CHECK(fs::is_empty(dir));

    // Nothing recorded yet
    threw = false;
    try {
        stash_line(dir, StashCapture{.audio = {}, .rate = 48000, .selection_seconds = 8, .screenshot = nullptr,
                                     .screenshot_error = "", .app = "", .time = 0});
    } catch (const std::exception&){
        threw = true;
    }
    CHECK(threw);

    fs::remove_all(dir.parent_path());
    if (failures == 0) std::puts("All stash tests passed");
    return failures;
}
