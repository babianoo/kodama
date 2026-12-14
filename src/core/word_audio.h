#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// A word said on its own, for a card, like Yomitan's word audio. Kodama
// comes with none: it's fetched when a card is made, from where the user
// said in Settings > Anki, and from nowhere until then.
//
// - A URL of the user's own, with {term} and {reading} in it, as Yomitan's
//   "Custom URL" source takes: e.g. the local audio server many Yomitan
//   users run, which answers with a list of recordings (Yomitan's "Custom
//   URL (JSON)"). It may also answer with the audio itself.
// - JapanesePod101, which Yomitan uses by default. The recordings are
//   theirs and come with no licence, so it's off unless the user turns it
//   on, and Kodama never keeps or hands out copies of its own.

// Where to look, in this order. Neither, by default.
struct WordAudioSources {
    // Empty for none
    std::string url;
    bool jpod101 = false;

    bool any() const { return !url.empty() || jpod101; }
    bool operator==(const WordAudioSources&) const = default;
};

// What's shown as where it came from
inline constexpr const char* JPOD101_NAME = "JapanesePod101";

// A recording of a word, as the source sent it
struct WordAudio {
    std::vector<std::uint8_t> data;
    // What kind of file it is, from audio_extension(), e.g. "mp3"
    std::string extension;
    // Where it came from, to show: JPOD101_NAME, or the URL's host
    std::string source;
};

// What fetch_word_audio() found
struct WordAudioResult {
    // None if no source had the word, or none could be asked
    std::optional<WordAudio> audio;
    // Why a source couldn't be asked, e.g. no connection: the first such
    // reason. Empty if each answered, even with nothing.
    std::string error;
    // The other spelling the audio was found under, when it wasn't found
    // under the word as it's written. Empty otherwise.
    std::string found_as;
};

// Asks the sources for word, whose reading is reading (in kana; may be
// empty), until one has it. If none has it, and other_spelling isn't
// empty, asks them again for that: the same word written another way,
// e.g. 頂戴 for ちょうだい. Blocks: each can take seconds, so call it off
// the UI thread.
WordAudioResult fetch_word_audio(const WordAudioSources& sources, const std::string& word, const std::string& reading,
                                 const std::string& other_spelling = {});

// The name a recording gets in Anki's media folder, from its bytes, so a
// word's recording is stored once however many cards have it, and never
// replaces another: e.g. "kodama_word_3f2a...c1.mp3"
std::string word_audio_filename(const WordAudio& audio);

// ---- The parts fetch_word_audio() is made of, for testing ----

// url_template with {term} and {reading} replaced by word and reading,
// percent-encoded. A reading that's empty is the word.
std::string fill_word_audio_url(std::string_view url_template, const std::string& word, const std::string& reading);

// JapanesePod101's address for the word's recording
std::string jpod101_url(const std::string& word, const std::string& reading);

// Whether data is the recording JapanesePod101 sends for a word it has
// none of, which says so in English, instead of an error
bool is_jpod101_missing(std::span<const std::uint8_t> data);

// What kind of audio file data is, from its first bytes: "mp3", "ogg",
// "wav", "flac" or "m4a". Empty when it's none of them, e.g. an error page.
std::string audio_extension(std::span<const std::uint8_t> data);

// The recordings' URLs in body, if it's a list as Yomitan's "Custom URL
// (JSON)" source takes:
//   {"type": "audioSourceList", "audioSources": [{"name": "...", "url": "..."}]}
// Empty if it isn't one.
std::vector<std::string> audio_source_list(std::string_view body);
