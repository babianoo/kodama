#include "core/kodama_release.h"

#include <array>
#include <charconv>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"

using json = nlohmann::json;

// A release's page, and nowhere else: the link is opened in the browser
static constexpr std::string_view RELEASES_PAGE = "https://github.com/babianoo/kodama/releases/";

// What comes after X.Y.Z in a beta's version, before its number
static constexpr std::string_view BETA = "-beta.";

struct Version {
    std::array<unsigned, 3> numbers{};
    // The N of -beta.N, or nullopt for the finished version
    std::optional<unsigned> beta;
};

// Whether a comes after b. Compared number by number, so 0.10.0 comes
// after 0.9.0, and beta.10 after beta.9.
static bool comes_after(const Version& a, const Version& b){
    if (a.numbers != b.numbers) return a.numbers > b.numbers;
    // The finished version comes after all of its betas
    if (!a.beta || !b.beta) return !a.beta && b.beta;
    return *a.beta > *b.beta;
}

// Takes a number off the start of text into number. False if there's none.
static bool take_number(std::string_view& text, unsigned& number){
    // from_chars takes no sign or space, so only digits get through
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{}) return false;
    text.remove_prefix(static_cast<size_t>(end - text.data()));
    return true;
}

// Reads "X.Y.Z" or "X.Y.Z-beta.N" from the start of text into version, and
// returns what's after it, or nullopt if text doesn't start with one
static std::optional<std::string_view> read_version(std::string_view text, Version& version){
    for (size_t i = 0; i < version.numbers.size(); ++i){
        if (i > 0){
            if (text.empty() || text.front() != '.') return std::nullopt;
            text.remove_prefix(1);
        }
        if (!take_number(text, version.numbers[i])) return std::nullopt;
    }
    if (text.starts_with(BETA)){
        text.remove_prefix(BETA.size());
        unsigned beta = 0;
        if (!take_number(text, beta)) return std::nullopt;
        version.beta = beta;
    }
    return text;
}

// "0.5.0" or "0.6.0-beta.1" alone, as a release's version is
static std::optional<Version> release_version(std::string_view text){
    Version version;
    const std::optional<std::string_view> rest = read_version(text, version);
    if (!rest || !rest->empty()) return std::nullopt;
    return version;
}

// "0.4.2" or "0.6.0-beta.1", or the same with what git describe adds after
// it, e.g. "0.4.2-5-g75bc9bd-dirty"
static std::optional<Version> build_version(std::string_view text){
    Version version;
    const std::optional<std::string_view> rest = read_version(text, version);
    if (!rest || (!rest->empty() && rest->front() != '-')) return std::nullopt;
    return version;
}

// One release as GitHub describes it, or nullopt if it's a draft, or its tag
// or page isn't one of Kodama's. Throws json::exception when a field is
// missing or of the wrong type.
static std::optional<KodamaRelease> read_release(const json& release){
    if (release.value("draft", false)) return std::nullopt;

    std::string tag = release.at("tag_name").get<std::string>();
    if (tag.starts_with('v')) tag.erase(0, 1);
    if (!release_version(tag)) return std::nullopt;

    std::string url = release.at("html_url").get<std::string>();
    if (!url.starts_with(RELEASES_PAGE)) return std::nullopt;

    return KodamaRelease{.version = std::move(tag), .url = std::move(url)};
}

std::optional<KodamaRelease> parse_latest_release(std::string_view body){
    try {
        const json answer = json::parse(body);
        // releases/latest never gives a pre-release, but the answer is
        // GitHub's to change
        if (answer.value("prerelease", false)) return std::nullopt;
        std::optional<KodamaRelease> release = read_release(answer);
        // A beta published without ticking pre-release is still a beta
        if (release && is_beta_version(release->version)) return std::nullopt;
        return release;
    } catch (const json::exception&){
        // Not JSON, a field missing or of the wrong type
        return std::nullopt;
    }
}

std::optional<KodamaRelease> parse_newest_release(std::string_view body){
    // Without exceptions: what isn't JSON comes back as no array
    const json answer = json::parse(body, nullptr, false);
    if (!answer.is_array()) return std::nullopt;

    std::optional<KodamaRelease> newest;
    for (const json& entry : answer){
        try {
            std::optional<KodamaRelease> release = read_release(entry);
            if (release && (!newest || is_newer_version(release->version, newest->version))) newest = std::move(release);
        } catch (const json::exception&){
            // One that can't be read doesn't hide the others
        }
    }
    return newest;
}

bool is_beta_version(std::string_view version){
    const std::optional<Version> read = build_version(version);
    return read && read->beta;
}

bool is_newer_version(std::string_view release, std::string_view running){
    const std::optional<Version> latest = release_version(release);
    const std::optional<Version> current = build_version(running);
    return latest && current && comes_after(*latest, *current);
}

std::optional<KodamaRelease> latest_kodama_release(std::string_view running, std::stop_token stop){
    // releases/latest leaves betas out, so a beta asks for the whole list
    if (is_beta_version(running)) return parse_newest_release(http_get(RECENT_RELEASES_URL, std::move(stop)));
    return parse_latest_release(http_get(LATEST_RELEASE_URL, std::move(stop)));
}
