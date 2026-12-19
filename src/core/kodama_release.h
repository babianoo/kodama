#pragma once

#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

// Finding out whether a newer Kodama is out, from the releases on GitHub.
// Nothing is sent but the request itself: no ID, nothing about the user.

// A published release of Kodama
struct KodamaRelease {
    // Its number without the v, e.g. "0.5.0"
    std::string version;
    // Its page on GitHub, which says what's new and has the installers
    std::string url;
};

// Where GitHub says which release is the latest. It leaves out drafts and
// pre-releases itself.
inline constexpr const char* LATEST_RELEASE_URL = "https://api.github.com/repos/babianoo/kodama/releases/latest";

// Reads GitHub's answer for the latest release. nullopt when it isn't one
// to tell anyone about: not JSON, a draft or pre-release, a tag that isn't
// vX.Y.Z, or a page that isn't on Kodama's own GitHub. Never throws.
std::optional<KodamaRelease> parse_latest_release(std::string_view body);

// Whether release, e.g. "0.5.0", comes after running, the version the app
// was built as (KODAMA_VERSION), e.g. "0.4.2" or "0.4.2-5-g75bc9bd-dirty".
// A build after a release counts as that release. False when either can't
// be read, e.g. running is "unknown" when built without git.
bool is_newer_version(std::string_view release, std::string_view running);

// Asks GitHub for the latest release. Blocks for up to about 10 seconds,
// so call it off the UI thread. Requesting stop on stop ends it within a
// tenth of a second.
// Throws on any failure, e.g. offline or rate-limited; nullopt as
// parse_latest_release().
std::optional<KodamaRelease> latest_kodama_release(std::stop_token stop = {});
