#include "core/word_audio.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <format>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"
#include "core/sha1.h"

using json = nlohmann::json;

// JapanesePod101's address for a word's recording, as Yomitan asks it.
// For a word it has, it redirects to the MP3 on its CDN.
static constexpr const char* JPOD101_URL = "https://assets.languagepod101.com/dictionary/japanese/audiomp3.php";
// The recording it sends instead for a word it has none of: its size and
// SHA-1, as it was in December 2026
static constexpr size_t JPOD101_MISSING_SIZE = 52288;
static constexpr const char* JPOD101_MISSING_SHA1 = "3277fb7a67dd256e0d239e747a69d0f45cd8d1c0";
// At most this many of a list's recordings are tried, each taking up to
// http_get's timeout when its server doesn't answer
static constexpr size_t MAX_LIST_TRIES = 3;

static std::span<const std::uint8_t> bytes(std::string_view text){
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

static bool is_web_url(std::string_view url){
    return url.starts_with("http://") || url.starts_with("https://");
}

// "http://localhost:5050/?term=..." -> "http://localhost:5050"
static std::string_view origin(std::string_view url){
    const size_t scheme = url.find("://");
    if (scheme == std::string_view::npos) return {};
    return url.substr(0, url.find_first_of("/?#", scheme + 3));
}

// "http://localhost:5050/?term=..." -> "localhost", to say where audio is from
static std::string host(std::string_view url){
    std::string_view rest = origin(url);
    const size_t scheme = rest.find("://");
    if (scheme != std::string_view::npos) rest.remove_prefix(scheme + 3);
    // Without the user and password a URL may have, and the port
    if (const size_t at = rest.rfind('@'); at != std::string_view::npos) rest.remove_prefix(at + 1);
    if (!rest.starts_with('[')) rest = rest.substr(0, rest.find(':'));
    return std::string(rest.empty() ? url : rest);
}

std::string fill_word_audio_url(std::string_view url_template, const std::string& word, const std::string& reading){
    const std::string term = url_encode(word);
    const std::string kana = url_encode(reading.empty() ? word : reading);
    std::string url;
    for (size_t i = 0; i < url_template.size();){
        const std::string_view rest = url_template.substr(i);
        if (rest.starts_with("{term}")){
            url += term;
            i += std::strlen("{term}");
        } else if (rest.starts_with("{reading}")){
            url += kana;
            i += std::strlen("{reading}");
        } else {
            url += url_template[i++];
        }
    }
    return url;
}

std::string jpod101_url(const std::string& word, const std::string& reading){
    return std::format("{}?kanji={}&kana={}", JPOD101_URL, url_encode(word), url_encode(reading.empty() ? word : reading));
}

bool is_jpod101_missing(std::span<const std::uint8_t> data){
    if (data.size() != JPOD101_MISSING_SIZE) return false;
    Sha1 sha1;
    sha1.update(data.data(), data.size());
    return sha1.hex_digest() == JPOD101_MISSING_SHA1;
}

std::string audio_extension(std::span<const std::uint8_t> data){
    const auto starts = [&](size_t at, std::string_view magic){
        return data.size() >= at + magic.size() && std::equal(magic.begin(), magic.end(), data.begin() + at,
                                                               [](char a, std::uint8_t b){ return static_cast<std::uint8_t>(a) == b; });
    };
    if (starts(0, "ID3")) return "mp3";
    // An MPEG audio frame's sync word: 11 bits set
    if (data.size() >= 2 && data[0] == 0xFF && (data[1] & 0xE0) == 0xE0) return "mp3";
    if (starts(0, "OggS")) return "ogg";
    if (starts(0, "RIFF") && starts(8, "WAVE")) return "wav";
    if (starts(0, "fLaC")) return "flac";
    if (starts(4, "ftyp")) return "m4a";
    return "";
}

std::vector<std::string> audio_source_list(std::string_view body){
    std::vector<std::string> urls;
    try {
        const json list = json::parse(body);
        if (!list.is_object() || list.value("type", "") != "audioSourceList") return {};
        const auto sources = list.find("audioSources");
        if (sources == list.end() || !sources->is_array()) return {};
        for (const json& source : *sources)
            if (source.is_object() && source.contains("url") && source.at("url").is_string())
                urls.push_back(source.at("url").get<std::string>());
    } catch (const json::exception&){
        return {};
    }
    return urls;
}

// What one source had: the audio, nothing, or an error
struct Fetched {
    std::optional<WordAudio> audio;
    std::string error;
};

// Gets url, as audio. Nothing if it's something else, or not there.
// Throws like http_get, but not for a 404.
static std::optional<std::string> get_if_there(const std::string& url){
    try {
        return http_get(url);
    } catch (const HttpError& e){
        if (e.status == 404) return std::nullopt;
        throw;
    }
}

static Fetched from_url(const std::string& url_template, const std::string& word, const std::string& reading){
    const std::string url = fill_word_audio_url(url_template, word, reading);
    try {
        const std::optional<std::string> body = get_if_there(url);
        if (!body) return {};
        if (std::string ext = audio_extension(bytes(*body)); !ext.empty())
            return {WordAudio{{body->begin(), body->end()}, std::move(ext), host(url_template)}, {}};

        // A list of recordings: the first that's there
        std::vector<std::string> list = audio_source_list(*body);
        if (list.size() > MAX_LIST_TRIES) list.resize(MAX_LIST_TRIES);
        for (std::string& source : list){
            // One on the same server may leave it out
            if (source.starts_with('/')) source = std::string(origin(url)) + source;
            if (!is_web_url(source)) continue;
            const std::optional<std::string> audio = get_if_there(source);
            if (!audio) continue;
            if (std::string ext = audio_extension(bytes(*audio)); !ext.empty())
                return {WordAudio{{audio->begin(), audio->end()}, std::move(ext), host(url_template)}, {}};
        }
        return {};
    } catch (const std::exception& e){
        return {std::nullopt, std::format("{}: {}", host(url_template), e.what())};
    }
}

static Fetched from_jpod101(const std::string& word, const std::string& reading){
    try {
        const std::optional<std::string> body = get_if_there(jpod101_url(word, reading));
        if (!body || is_jpod101_missing(bytes(*body))) return {};
        std::string ext = audio_extension(bytes(*body));
        if (ext.empty()) return {};
        return {WordAudio{{body->begin(), body->end()}, std::move(ext), JPOD101_NAME}, {}};
    } catch (const std::exception& e){
        return {std::nullopt, std::format("{}: {}", JPOD101_NAME, e.what())};
    }
}

WordAudioResult fetch_word_audio(const WordAudioSources& sources, const std::string& word, const std::string& reading,
                                 const std::string& other_spelling){
    WordAudioResult result;
    if (word.empty() && reading.empty()) return result;
    // A word written in kana only is its own reading
    const std::string& term = word.empty() ? reading : word;

    const auto take = [&](Fetched fetched){
        if (fetched.audio){
            result.audio = std::move(fetched.audio);
            // An earlier source's error doesn't matter then
            result.error.clear();
        } else if (result.error.empty()){
            result.error = std::move(fetched.error);
        }
        return result.audio.has_value();
    };
    const auto ask = [&](const std::string& spelling){
        if (!sources.url.empty() && take(from_url(sources.url, spelling, reading))) return true;
        return sources.jpod101 && take(from_jpod101(spelling, reading));
    };
    if (ask(term)) return result;
    // The sources tend to have a word under its kanji only, even one
    // that's mostly written in kana, like ちょうだい
    if (!other_spelling.empty() && other_spelling != term && ask(other_spelling)) result.found_as = other_spelling;
    return result;
}

std::string word_audio_filename(const WordAudio& audio){
    Sha1 sha1;
    sha1.update(audio.data.data(), audio.data.size());
    return std::format("kodama_word_{}.{}", sha1.hex_digest(), audio.extension.empty() ? "mp3" : audio.extension);
}
