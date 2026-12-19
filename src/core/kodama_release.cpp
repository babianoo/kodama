#include "core/kodama_release.h"

#include <array>
#include <charconv>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"

using json = nlohmann::json;

// A release's page, and nowhere else: the link is opened in the browser
static constexpr std::string_view RELEASES_PAGE = "https://github.com/babianoo/kodama/releases/";

using Version = std::array<unsigned, 3>;

// Reads "X.Y.Z" from the start of text into version, and returns what's
// after it, or nullopt if text doesn't start with one
static std::optional<std::string_view> read_version(std::string_view text, Version& version){
    for (size_t i = 0; i < version.size(); ++i){
        if (i > 0){
            if (text.empty() || text.front() != '.') return std::nullopt;
            text.remove_prefix(1);
        }
        // from_chars takes no sign or space, so only digits get through
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), version[i]);
        if (error != std::errc{}) return std::nullopt;
        text.remove_prefix(static_cast<size_t>(end - text.data()));
    }
    return text;
}

// "0.5.0" alone, as a release's version is
static std::optional<Version> release_version(std::string_view text){
    Version version;
    const std::optional<std::string_view> rest = read_version(text, version);
    if (!rest || !rest->empty()) return std::nullopt;
    return version;
}

// "0.4.2", or the same with what git describe adds after it, e.g.
// "0.4.2-5-g75bc9bd-dirty"
static std::optional<Version> build_version(std::string_view text){
    Version version;
    const std::optional<std::string_view> rest = read_version(text, version);
    if (!rest || (!rest->empty() && rest->front() != '-')) return std::nullopt;
    return version;
}

std::optional<KodamaRelease> parse_latest_release(std::string_view body){
    try {
        const json release = json::parse(body);
        // releases/latest never gives one of these, but the answer is
        // GitHub's to change
        if (release.value("draft", false) || release.value("prerelease", false)) return std::nullopt;

        std::string tag = release.at("tag_name").get<std::string>();
        if (tag.starts_with('v')) tag.erase(0, 1);
        if (!release_version(tag)) return std::nullopt;

        std::string url = release.at("html_url").get<std::string>();
        if (!url.starts_with(RELEASES_PAGE)) return std::nullopt;

        return KodamaRelease{.version = std::move(tag), .url = std::move(url)};
    } catch (const json::exception&){
        // Not JSON, a field missing or of the wrong type
        return std::nullopt;
    }
}

bool is_newer_version(std::string_view release, std::string_view running){
    const std::optional<Version> latest = release_version(release);
    const std::optional<Version> current = build_version(running);
    // Compared number by number, so 0.10.0 comes after 0.9.0
    return latest && current && *latest > *current;
}

std::optional<KodamaRelease> latest_kodama_release(std::stop_token stop){
    return parse_latest_release(http_get(LATEST_RELEASE_URL, std::move(stop)));
}
