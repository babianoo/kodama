// Tests for how text goes to MyMemory and its answers are read. Nothing is
// sent. No framework, like sample_ring_test.cpp.

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/mymemory.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

// What parse_mymemory() says went wrong. Empty if nothing did.
static std::string error_for(const char* body){
    try {
        parse_mymemory(body);
    } catch (const std::runtime_error& e){
        return e.what();
    }
    return "";
}

static std::string repeated(const std::string& text, int times){
    std::string out;
    for (int i = 0; i < times; ++i) out += text;
    return out;
}

static void test_pieces(){
    CHECK(mymemory_pieces("").empty());
    CHECK(mymemory_pieces("食べる") == std::vector<std::string>{"食べる"});

    // 30 bytes a sentence: 16 of them fit, and the 17th starts the next
    const std::string sentence = "今日はいい天気だ。" "あ";
    const std::string text = repeated(sentence, 40);
    std::string joined;
    for (const std::string& piece : mymemory_pieces(text)){
        CHECK(piece.size() <= 500);
        joined += piece;
        if (joined.size() < text.size()) CHECK(piece.ends_with("。"));
    }
    CHECK(joined == text);

    // A line break rather than a sentence's end after it
    const auto lines = mymemory_pieces(repeated("あ", 100) + "\n" + repeated("い。", 50));
    CHECK(lines.size() == 2);
    CHECK(lines.front() == repeated("あ", 100) + "\n");

    // Nowhere to cut: between characters
    const auto solid = mymemory_pieces(repeated("あ", 200));
    CHECK(solid.size() == 2);
    CHECK(solid.front() == repeated("あ", 166));
    CHECK(solid.back() == repeated("あ", 34));
}

static void test_answers(){
    CHECK(parse_mymemory(R"({"responseData":{"translatedText":"The weather is nice","match":0.85},)"
                         R"("quotaFinished":false,"responseDetails":"","responseStatus":200,"matches":[]})")
          == "The weather is nice");
    // The status as text, and HTML's escapes
    CHECK(parse_mymemory(R"({"responseData":{"translatedText":"I&#39;m &quot;fine&quot; &amp; you &#x"},"responseStatus":"200"})")
          == "I'm \"fine\" & you &#x");
    // Only a close match
    CHECK(parse_mymemory(R"({"responseData":{"translatedText":null},"responseStatus":200,"matches":[{"translation":"Hi"}]})")
          == "Hi");

    CHECK(error_for(R"({"responseData":{"translatedText":"MYMEMORY WARNING: YOU USED ALL AVAILABLE FREE TRANSLATIONS FOR TODAY."},)"
                    R"("responseStatus":429})").contains("used up"));
    CHECK(error_for(R"({"responseData":{"translatedText":"QUERY LENGTH LIMIT EXCEEDED"},"responseStatus":"403"})")
          .contains("QUERY LENGTH LIMIT EXCEEDED"));
    CHECK(error_for(R"({"responseData":{"translatedText":""},"responseStatus":200,"matches":[]})").contains("no translation"));
    CHECK(!error_for("<html>").empty());
    CHECK(!error_for("{}").empty());
}

static void test_email(){
    const std::string plain = mymemory_url("猫", Language::Japanese);
    CHECK(!plain.contains("&de="));
    CHECK(mymemory_url("猫", Language::Japanese, "me+anki@example.com") == plain + "&de=me%2Banki%40example.com");
    // Half typed, or not one: MyMemory would refuse to translate
    for (const char* bad : {"", "me", "me@", "me@example", "me@example.", "me@.com", "@example.com", "a b@example.com",
                            "a@b@example.com"})
        CHECK(mymemory_url("猫", Language::Japanese, bad) == plain);
}

int main(){
    test_pieces();
    test_email();
    test_answers();
    if (failures == 0) std::puts("All mymemory tests passed");
    return failures;
}
