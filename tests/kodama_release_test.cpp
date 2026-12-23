// Tests for reading GitHub's latest release and telling whether it's newer.
// No framework: each failed check prints where it was, and the exit code is
// how many failed. Nothing is fetched.
// Run with: ctest --test-dir build

#include <cstdio>
#include <optional>
#include <string>

#include "core/kodama_release.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static void test_newer(){
    CHECK(is_newer_version("0.5.0", "0.4.2"));
    CHECK(is_newer_version("1.0.0", "0.9.9"));
    // By number, not as text
    CHECK(is_newer_version("0.10.0", "0.9.0"));
    CHECK(is_newer_version("0.4.10", "0.4.9"));
    // A build after a release is still that release
    CHECK(is_newer_version("0.5.0", "0.4.2-5-g75bc9bd"));
    CHECK(is_newer_version("0.5.0", "0.4.2-5-g75bc9bd-dirty"));
    CHECK(is_newer_version("0.5.0", "0.4.2-dirty"));
}

static void test_not_newer(){
    CHECK(!is_newer_version("0.5.0", "0.5.0"));
    CHECK(!is_newer_version("0.5.0", "0.5.0-dirty"));
    CHECK(!is_newer_version("0.5.0", "0.5.0-3-gabcdef0"));
    CHECK(!is_newer_version("0.4.2", "0.5.0"));
    CHECK(!is_newer_version("0.9.0", "0.10.0"));
}

static void test_betas(){
    // Someone on a beta hears about the next one and the finished version
    CHECK(is_newer_version("0.6.0-beta.2", "0.6.0-beta.1"));
    CHECK(is_newer_version("0.6.0-beta.10", "0.6.0-beta.9"));
    CHECK(is_newer_version("0.6.0", "0.6.0-beta.2"));
    CHECK(is_newer_version("0.6.1", "0.6.0-beta.2"));
    CHECK(is_newer_version("0.7.0-beta.1", "0.6.0"));
    // A build after a beta is still that beta
    CHECK(is_newer_version("0.6.0-beta.2", "0.6.0-beta.1-3-gabcdef0"));
    CHECK(is_newer_version("0.6.0", "0.6.0-beta.1-3-gabcdef0-dirty"));

    CHECK(!is_newer_version("0.6.0-beta.1", "0.6.0-beta.1"));
    CHECK(!is_newer_version("0.6.0-beta.1", "0.6.0-beta.1-3-gabcdef0"));
    CHECK(!is_newer_version("0.6.0-beta.1", "0.6.0-beta.2"));
    CHECK(!is_newer_version("0.6.0-beta.2", "0.6.0"));
    // The stable version before it
    CHECK(!is_newer_version("0.5.6", "0.6.0-beta.1"));

    CHECK(!is_newer_version("0.6.0-beta", "0.5.0"));
    CHECK(!is_newer_version("0.6.0-beta.", "0.5.0"));
    CHECK(!is_newer_version("0.6.0-beta.1x", "0.5.0"));
    CHECK(!is_newer_version("0.6.0-beta.1.2", "0.5.0"));

    CHECK(is_beta_version("0.6.0-beta.1"));
    CHECK(is_beta_version("0.6.0-beta.1-dirty"));
    CHECK(is_beta_version("0.6.0-beta.1-3-gabcdef0-dirty"));
    CHECK(!is_beta_version("0.6.0"));
    CHECK(!is_beta_version("0.6.0-3-gabcdef0"));
    CHECK(!is_beta_version("unknown"));
    CHECK(!is_beta_version(""));
}

static void test_unreadable(){
    // Built without git
    CHECK(!is_newer_version("0.5.0", "unknown"));
    CHECK(!is_newer_version("0.5.0", ""));
    CHECK(!is_newer_version("0.5.0", "0.4"));
    CHECK(!is_newer_version("0.5.0", "0.4.2x"));
    CHECK(!is_newer_version("", "0.4.2"));
    CHECK(!is_newer_version("0.5", "0.4.2"));
    CHECK(!is_newer_version("0.5.0-rc1", "0.4.2"));
    CHECK(!is_newer_version("0.5.0.1", "0.4.2"));
    CHECK(!is_newer_version("-1.0.0", "0.4.2"));
    CHECK(!is_newer_version("+1.0.0", "0.4.2"));
    CHECK(!is_newer_version("99999999999.0.0", "0.4.2"));
}

static const char* RELEASE = R"({
    "html_url": "https://github.com/babianoo/kodama/releases/tag/v0.5.0",
    "tag_name": "v0.5.0",
    "name": "Kodama 0.5.0 for Windows and Linux",
    "draft": false,
    "prerelease": false,
    "assets": []
})";

static void test_parse(){
    const std::optional<KodamaRelease> release = parse_latest_release(RELEASE);
    CHECK(release && release->version == "0.5.0");
    CHECK(release && release->url == "https://github.com/babianoo/kodama/releases/tag/v0.5.0");

    // Without the v too
    const std::optional<KodamaRelease> plain = parse_latest_release(
        R"({"tag_name": "0.6.1", "html_url": "https://github.com/babianoo/kodama/releases/tag/0.6.1"})");
    CHECK(plain && plain->version == "0.6.1");
}

static void test_parse_rejects(){
    // What GitHub answers when rate-limited or the repository is gone,
    // were it ever passed on
    CHECK(!parse_latest_release(R"({"message": "API rate limit exceeded for 1.2.3.4."})"));
    CHECK(!parse_latest_release(R"({"message": "Not Found"})"));
    CHECK(!parse_latest_release(""));
    CHECK(!parse_latest_release("<html>"));
    CHECK(!parse_latest_release("[]"));
    CHECK(!parse_latest_release("null"));
    CHECK(!parse_latest_release(R"({"tag_name": 5, "html_url": "https://github.com/babianoo/kodama/releases/tag/v5"})"));
    CHECK(!parse_latest_release(
        R"({"tag_name": "v0.5.0", "html_url": "https://github.com/babianoo/kodama/releases/tag/v0.5.0", "draft": true})"));
    CHECK(!parse_latest_release(
        R"({"tag_name": "v0.5.0", "html_url": "https://github.com/babianoo/kodama/releases/tag/v0.5.0", "prerelease": true})"));
    CHECK(!parse_latest_release(
        R"({"tag_name": "v0.5.0-beta", "html_url": "https://github.com/babianoo/kodama/releases/tag/v0.5.0-beta"})"));
    // Nobody on a finished version is told about a beta, even one published
    // without ticking pre-release
    CHECK(!parse_latest_release(
        R"({"tag_name": "v0.6.0-beta.1", "html_url": "https://github.com/babianoo/kodama/releases/tag/v0.6.0-beta.1"})"));
    // Only a release page of Kodama's own is opened
    CHECK(!parse_latest_release(R"({"tag_name": "v0.5.0", "html_url": "https://example.com/kodama"})"));
    CHECK(!parse_latest_release(R"({"tag_name": "v0.5.0", "html_url": "file:///C:/Windows/System32/calc.exe"})"));
    CHECK(!parse_latest_release(
        R"({"tag_name": "v0.5.0", "html_url": "https://github.com/babianoo/kodama/releases.evil.com/"})"));
}

// An entry of GitHub's list of releases
static std::string entry(const std::string& tag, bool prerelease, bool draft = false){
    return R"({"tag_name": ")" + tag + R"(", "html_url": "https://github.com/babianoo/kodama/releases/tag/)" + tag
         + R"(", "prerelease": )" + (prerelease ? "true" : "false")
         + R"(, "draft": )" + (draft ? "true" : "false") + "}";
}

static void test_parse_newest(){
    // The newest by version, wherever it is in the list
    const std::optional<KodamaRelease> beta = parse_newest_release(
        "[" + entry("v0.5.7", false) + "," + entry("v0.6.0-beta.10", true) + "," + entry("v0.6.0-beta.9", true) + "]");
    CHECK(beta && beta->version == "0.6.0-beta.10");
    CHECK(beta && beta->url == "https://github.com/babianoo/kodama/releases/tag/v0.6.0-beta.10");

    const std::optional<KodamaRelease> finished = parse_newest_release(
        "[" + entry("v0.6.0-beta.2", true) + "," + entry("v0.6.0", false) + "," + entry("v0.5.6", false) + "]");
    CHECK(finished && finished->version == "0.6.0");

    // Those that can't be told about don't hide the rest
    const std::optional<KodamaRelease> rest = parse_newest_release(
        "[" + entry("v0.9.0", false, true) + "," + entry("nightly", true) + R"(, 5, {"tag_name": 5}, {"tag_name": "v0.8.0"},)"
        + R"({"tag_name": "v0.7.0", "html_url": "https://example.com/kodama"},)" + entry("v0.6.0-beta.1", true) + "]");
    CHECK(rest && rest->version == "0.6.0-beta.1");

    CHECK(!parse_newest_release("[]"));
    CHECK(!parse_newest_release("[" + entry("nightly", true) + "]"));
    CHECK(!parse_newest_release(""));
    CHECK(!parse_newest_release("<html>"));
    CHECK(!parse_newest_release("null"));
    CHECK(!parse_newest_release(R"({"message": "Not Found"})"));
}

int main(){
    test_newer();
    test_not_newer();
    test_betas();
    test_unreadable();
    test_parse();
    test_parse_rejects();
    test_parse_newest();
    if (failures == 0) std::puts("All kodama_release tests passed");
    return failures;
}
