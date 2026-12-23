#pragma once

#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

// Finding out whether a newer Kodama is out, from the releases on GitHub.
// Nothing is sent but the request itself: no ID, nothing about the user.

//
// A release's tag is vX.Y.Z, or vX.Y.Z-beta.N for a beta: a pre-release on
// GitHub, for trying what isn't finished before X.Y.Z itself is out. Only
// someone running a beta is told about betas.

// A published release of Kodama
struct KodamaRelease {
    // Its number without the v, e.g. "0.5.0" or "0.6.0-beta.1"
    std::string version;
    // Its page on GitHub, which says what's new and has the installers
    std::string url;
};

// Where GitHub says which release is the latest. It leaves out drafts and
// pre-releases itself.
inline constexpr const char* LATEST_RELEASE_URL = "https://api.github.com/repos/babianoo/kodama/releases/latest";

// The last 20 releases, betas too. They come in no promised order.
inline constexpr const char* RECENT_RELEASES_URL = "https://api.github.com/repos/babianoo/kodama/releases?per_page=20";

// Reads GitHub's answer for the latest release. nullopt when it isn't one
// to tell anyone about: not JSON, a draft or pre-release, a tag that isn't
// vX.Y.Z, or a page that isn't on Kodama's own GitHub. Never throws.
std::optional<KodamaRelease> parse_latest_release(std::string_view body);

// Reads GitHub's list of releases and picks the newest by version, beta or
// not. Drafts, and any whose tag or page isn't as above, are passed over.
// nullopt when none is left or it isn't a list. Never throws.
std::optional<KodamaRelease> parse_newest_release(std::string_view body);

// Whether version, as the app was built (KODAMA_VERSION), is a beta or a
// build after one, e.g. "0.6.0-beta.1" or "0.6.0-beta.1-3-g75bc9bd"
bool is_beta_version(std::string_view version);

// Whether release, e.g. "0.5.0", comes after running, the version the app
// was built as (KODAMA_VERSION), e.g. "0.4.2" or "0.4.2-5-g75bc9bd-dirty".
// The betas of a version come before it, by their number: 0.6.0-beta.2,
// 0.6.0-beta.10, 0.6.0. A build after a release counts as that release.
// False when either can't be read, e.g. running is "unknown" when built
// without git.
bool is_newer_version(std::string_view release, std::string_view running);

// Asks GitHub for the latest release to tell someone running this version
// (KODAMA_VERSION) about: for a beta, the newest of the betas and the
// finished releases; otherwise only the finished ones. It may not be newer
// than running: see is_newer_version(). Blocks for up to about 10 seconds,
// so call it off the UI thread. Requesting stop on stop ends it within a
// tenth of a second.
// Throws on any failure, e.g. offline or rate-limited; nullopt as
// parse_latest_release() and parse_newest_release().
std::optional<KodamaRelease> latest_kodama_release(std::string_view running, std::stop_token stop = {});
