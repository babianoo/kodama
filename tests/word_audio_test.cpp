// Tests for word_audio.h and audio_decode.h, without a connection. No
// framework, like sample_ring_test.cpp.
//
// Given files, it decodes each instead and says how long it is, to try
// recordings by hand: word_audio_test 読む.mp3. With --online, it asks
// JapanesePod101 (try_online()).

#include <cmath>
#include <cstdio>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/audio_decode.h"
#include "core/http.h"
#include "core/media_encoding.h"
#include "core/word_audio.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

// A literal's bytes, zeros in it included, without the one ending it
template <size_t N>
static std::vector<std::uint8_t> bytes(const char (&text)[N]){
    return {text, text + N - 1};
}

static void test_urls(){
    CHECK(fill_word_audio_url("http://localhost:5050/?term={term}&reading={reading}", "読む", "よむ")
          == "http://localhost:5050/?term=%E8%AA%AD%E3%82%80&reading=%E3%82%88%E3%82%80");
    // A word in kana only is its own reading
    CHECK(fill_word_audio_url("https://x/{reading}.mp3", "これ", "") == "https://x/%E3%81%93%E3%82%8C.mp3");
    // Each time it's there, and braces that aren't one are kept
    CHECK(fill_word_audio_url("{term}/{term}/{other}", "a b", "c") == "a%20b/a%20b/{other}");

    CHECK(jpod101_url("読む", "よむ") == "https://assets.languagepod101.com/dictionary/japanese/audiomp3.php"
                                        "?kanji=%E8%AA%AD%E3%82%80&kana=%E3%82%88%E3%82%80");
}

static void test_extension(){
    CHECK(audio_extension(bytes("ID3\x04")) == "mp3");
    CHECK(audio_extension(std::vector<std::uint8_t>{0xFF, 0xF3, 0x84, 0xC4}) == "mp3");
    CHECK(audio_extension(bytes("OggS\0\x02")) == "ogg");
    CHECK(audio_extension(bytes("RIFF\x24\0\0\0WAVEfmt ")) == "wav");
    CHECK(audio_extension(bytes("fLaC")) == "flac");
    CHECK(audio_extension(bytes("\0\0\0\x20" "ftypM4A ")) == "m4a");
    // An error page, or a list of recordings, isn't audio
    CHECK(audio_extension(bytes("<!DOCTYPE html>")).empty());
    CHECK(audio_extension(bytes("{\"type\": \"audioSourceList\"}")).empty());
    CHECK(audio_extension({}).empty());
    // A RIFF file that isn't sound
    CHECK(audio_extension(bytes("RIFF\x24\0\0\0AVI ")).empty());
}

static void test_source_list(){
    const auto urls = audio_source_list(R"({"type": "audioSourceList", "audioSources": [
        {"name": "jpod", "url": "http://localhost:5050/localaudio/jpod/a.mp3"},
        {"name": "no url"},
        {"name": "nhk16", "url": "http://localhost:5050/localaudio/nhk16/b.opus"}]})");
    CHECK(urls.size() == 2);
    CHECK(!urls.empty() && urls[0] == "http://localhost:5050/localaudio/jpod/a.mp3");
    CHECK(audio_source_list(R"({"type": "audioSourceList", "audioSources": []})").empty());
    CHECK(audio_source_list(R"({"type": "other", "audioSources": [{"url": "x"}]})").empty());
    CHECK(audio_source_list("not json").empty());
    CHECK(audio_source_list("[1, 2]").empty());
}

static void test_missing_and_names(){
    // Only its exact recording: the same size isn't enough
    CHECK(!is_jpod101_missing(std::vector<std::uint8_t>(52288, 0)));
    CHECK(!is_jpod101_missing(bytes("ID3")));

    const WordAudio a{bytes("ID3 one"), "mp3", "x"}, b{bytes("ID3 two"), "mp3", "x"};
    // The same bytes, the same name; others, another
    CHECK(word_audio_filename(a) == word_audio_filename(WordAudio{bytes("ID3 one"), "mp3", "y"}));
    CHECK(word_audio_filename(a) != word_audio_filename(b));
    CHECK(word_audio_filename(a).starts_with("kodama_word_"));
    CHECK(word_audio_filename(a).ends_with(".mp3"));

    // Nowhere to look, nothing found and nothing went wrong
    const WordAudioResult none = fetch_word_audio({}, "読む", "よむ");
    CHECK(!none.audio);
    CHECK(none.error.empty());
    CHECK(!WordAudioSources{}.any());
    CHECK((WordAudioSources{.url = "", .jpod101 = true}).any());
}

static void test_decode(){
    std::vector<float> tone(8000);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * static_cast<float>(std::sin(i * 0.1));
    const DecodedAudio decoded = decode_audio(encode_wav(tone, 16000));
    CHECK(decoded.rate == 16000);
    CHECK(decoded.samples.size() == tone.size());
    CHECK(!decoded.samples.empty() && std::abs(decoded.samples[100] - tone[100]) < 0.001f);

    bool threw = false;
    try {
        decode_audio(bytes("<!DOCTYPE html><p>Not found</p>"));
    } catch (const std::runtime_error&){
        threw = true;
    }
    CHECK(threw);
}

// Asks JapanesePod101 for a word it has and one it hasn't, to check it
// still answers as fetch_word_audio() expects. Only with --online.
static int try_online(){
    http_global_init();
    const WordAudioSources jpod{.url = "", .jpod101 = true};
    const WordAudioResult found = fetch_word_audio(jpod, "読む", "よむ");
    std::printf("読む: %s%s\n", found.audio ? std::format("{} bytes of {} from {}", found.audio->data.size(),
                found.audio->extension, found.audio->source).c_str() : "nothing", found.error.c_str());
    const WordAudioResult missing = fetch_word_audio(jpod, "無い語だ", "ほげふが");
    std::printf("無い語だ: %s%s\n", missing.audio ? "found, which is wrong" : "nothing, as it should", missing.error.c_str());
    // Under its kanji only
    const WordAudioResult kana = fetch_word_audio(jpod, "ちょうだい", "ちょうだい", "頂戴");
    std::printf("ちょうだい: %s%s\n", kana.audio ? std::format("found, under {}", kana.found_as.empty() ? "itself" : kana.found_as).c_str()
                                                  : "nothing", kana.error.c_str());
    return found.audio && !missing.audio && kana.audio ? 0 : 1;
}

int main(int argc, char** argv){
    if (argc == 2 && std::string(argv[1]) == "--online") return try_online();
    for (int i = 1; i < argc; ++i){
        std::ifstream in(argv[i], std::ios::binary);
        const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in), {}};
        try {
            const DecodedAudio audio = decode_audio(data);
            std::printf("%s: %s, %.2f s at %d Hz%s\n", argv[i], audio_extension(data).c_str(),
                        static_cast<double>(audio.samples.size()) / audio.rate, audio.rate,
                        is_jpod101_missing(data) ? " (JapanesePod101's \"not available\")" : "");
        } catch (const std::exception& e){
            std::printf("%s: %s\n", argv[i], e.what());
        }
    }
    if (argc > 1) return 0;

    test_urls();
    test_extension();
    test_source_list();
    test_missing_and_names();
    test_decode();
    if (failures == 0) std::puts("All word_audio tests passed");
    return failures;
}
