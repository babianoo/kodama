// Tests for pitch_accent.h: reading accents.txt's notation, morae, the
// pattern a downstep gives, and a file made from a small accents.txt. No
// framework, like sample_ring_test.cpp.

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/pitch_accent.h"

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

using Accents = std::vector<PitchAccent>;
using Morae = std::vector<std::string>;
using Pattern = std::vector<bool>;
static constexpr bool L = false, H = true;

static void write_file(const fs::path& file, const std::string& contents){
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

static void test_parse(){
    CHECK(parse_pitch_accents("2") == (Accents{{2, {}}}));
    CHECK(parse_pitch_accents("0") == (Accents{{0, {}}}));
    CHECK(parse_pitch_accents("4,0") == (Accents{{4, {}}, {0, {}}}));
    CHECK(parse_pitch_accents("12") == (Accents{{12, {}}}));
    CHECK(parse_pitch_accents("(副)1,(形動)0") == (Accents{{1, {"副"}}, {0, {"形動"}}}));
    // A part of speech goes on to the accents after it
    CHECK(parse_pitch_accents("(名)2,(代)2,0") == (Accents{{2, {"名"}}, {2, {"代"}}, {0, {"代"}}}));
    CHECK(parse_pitch_accents("(名;形動)0,(副)1") == (Accents{{0, {"名", "形動"}}, {1, {"副"}}}));
    // Untagged first, then tagged
    CHECK(parse_pitch_accents("1,(副)0") == (Accents{{1, {}}, {0, {"副"}}}));

    CHECK(!parse_pitch_accents(""));
    CHECK(!parse_pitch_accents("a"));
    CHECK(!parse_pitch_accents("(名)"));
    CHECK(!parse_pitch_accents("(名2"));
    CHECK(!parse_pitch_accents("()1"));
    CHECK(!parse_pitch_accents("(名;)1"));
    CHECK(!parse_pitch_accents("1,"));
    CHECK(!parse_pitch_accents(",1"));
    CHECK(!parse_pitch_accents("1 "));
    CHECK(!parse_pitch_accents("-1"));
    CHECK(!parse_pitch_accents("100"));
}

static void test_morae(){
    CHECK(split_morae("なやむ") == (Morae{"な", "や", "む"}));
    CHECK(split_morae("しゅっちょう") == (Morae{"しゅ", "っ", "ちょ", "う"}));
    CHECK(split_morae("ディー") == (Morae{"ディ", "ー"}));
    CHECK(split_morae("ラーメン") == (Morae{"ラ", "ー", "メ", "ン"}));
    CHECK(split_morae("さんディー") == (Morae{"さ", "ん", "ディ", "ー"}));
    CHECK(split_morae("ふぁいる") == (Morae{"ふぁ", "い", "る"}));
    CHECK(split_morae("クォーツ") == (Morae{"クォ", "ー", "ツ"}));
    // ゎ is small; ゕ and ヶ are said as か and け, morae of their own
    CHECK(split_morae("くゎ") == (Morae{"くゎ"}));
    CHECK(split_morae("いっヶ") == (Morae{"い", "っ", "ヶ"}));
    // A small kana with nothing before it
    CHECK(split_morae("ゃあ") == (Morae{"ゃ", "あ"}));
    // Not kana: a code point each
    CHECK(split_morae("ＡＢ") == (Morae{"Ａ", "Ｂ"}));
    CHECK(split_morae("").empty());
}

static void test_pattern(){
    // さかな [0]: heiban, the particle high
    CHECK(pitch_pattern(3, 0) == (Pattern{L, H, H, H}));
    // atamadaka
    CHECK(pitch_pattern(3, 1) == (Pattern{H, L, L, L}));
    // nakadaka
    CHECK(pitch_pattern(3, 2) == (Pattern{L, H, L, L}));
    // odaka: the word sounds like heiban, the particle doesn't
    CHECK(pitch_pattern(3, 3) == (Pattern{L, H, H, L}));
    CHECK(pitch_pattern(5, 3) == (Pattern{L, H, H, L, L, L}));
    // One mora
    CHECK(pitch_pattern(1, 0) == (Pattern{L, H}));
    CHECK(pitch_pattern(1, 1) == (Pattern{H, L}));

    CHECK(pitch_pattern(3, 4).empty());
    CHECK(pitch_pattern(3, -1).empty());
    CHECK(pitch_pattern(0, 0).empty());
}

static void test_merge(){
    // The same downstep once, parts of speech together
    CHECK(merge_pitch_accents({{2, {"名"}}, {2, {"代"}}, {0, {"代"}}}) == (Accents{{2, {"名", "代"}}, {0, {"代"}}}));
    CHECK(merge_pitch_accents({{1, {"副"}}, {0, {"形動"}}}) == (Accents{{1, {"副"}}, {0, {"形動"}}}));
    CHECK(merge_pitch_accents({{0, {"名", "形動"}}, {0, {"形動"}}}) == (Accents{{0, {"名", "形動"}}}));
    // None is for any, so it stays any
    CHECK(merge_pitch_accents({{2, {}}, {2, {"副"}}}) == (Accents{{2, {}}}));
    CHECK(merge_pitch_accents({{2, {"副"}}, {2, {}}}) == (Accents{{2, {}}}));
    // In the order each first comes
    CHECK(merge_pitch_accents({{4, {}}, {0, {}}, {4, {}}}) == (Accents{{4, {}}, {0, {}}}));
    CHECK(merge_pitch_accents({}).empty());
}

static void test_marked(){
    CHECK(marked_reading("なやむ", 2) == "なや＼む");
    CHECK(marked_reading("はし", 1) == "は＼し");
    // Odaka: after the last mora
    CHECK(marked_reading("はし", 2) == "はし＼");
    // Heiban: nowhere
    CHECK(marked_reading("はし", 0) == "はし");
    // After the whole mora, small kana and all
    CHECK(marked_reading("きょうだい", 1) == "きょ＼うだい");
    CHECK(marked_reading("ディーゼル", 1) == "ディ＼ーゼル");
    CHECK(marked_reading("しゅっちょう", 2) == "しゅっ＼ちょう");
    // Past the end, or below 0: as it is
    CHECK(marked_reading("はし", 3) == "はし");
    CHECK(marked_reading("はし", -1) == "はし");
    CHECK(marked_reading("", 1).empty());
}

static void test_file(const fs::path& folder){
    const fs::path txt = folder / "accents.txt", file = folder / "pitch.kpitch";
    // With a BOM and Windows line ends, out of order, as accents.txt's
    // lines could be
    write_file(txt, "\xEF\xBB\xBF"
                    "悩む\tなやむ\t2\r\n"
                    "かさかさ\t\t(副)1,(形動)0\r\n"
                    "一人\tひとり\t2\r\n"
                    "一人\tいちにん\t2\r\n"
                    "３Ｄ\tさんディー\t3\r\n"
                    "ケチャップ\t\t2,1\r\n"
                    // Not word, reading and accents
                    "悪い行\tわるい\r\n"
                    "悪い\tわるい\tx\r\n"
                    // Past the last mora, dropped, and the row with them
                    "目\tめ\t2\r\n"
                    // One of the two past the end
                    "木\tき\t1,3\r\n"
                    "\r\n"
                    "愛\tあい\t1\r\n");
    const PitchInfo source{.title = "Kanjium", .revision = "abc123", .url = "https://example.com",
                           .attribution = "Thanks"};
    const PitchImport result = import_pitch_accents(txt, file, source);
    CHECK(result.rows == 8);
    CHECK(result.bad_lines == 2);
    CHECK(result.dropped_accents == 2);

    const PitchAccents accents(file);
    CHECK(accents.size() == 8);
    CHECK(accents.info().title == "Kanjium");
    CHECK(accents.info().revision == "abc123");
    CHECK(accents.info().url == "https://example.com");
    CHECK(accents.info().attribution == "Thanks");
    CHECK(accents.info().converted > 0);

    CHECK(accents.find("悩む", "なやむ") == (Accents{{2, {}}}));
    CHECK(accents.find("悩む", "なよむ").empty());
    CHECK(accents.find("悩", "なやむ").empty());
    CHECK(accents.find("愛", "あい") == (Accents{{1, {}}}));
    CHECK(accents.find("木", "き") == (Accents{{1, {}}}));
    CHECK(accents.find("目", "め").empty());
    CHECK(accents.find("悪い", "わるい").empty());
    // A kana word is its own reading, given or not
    CHECK(accents.find("かさかさ", "") == (Accents{{1, {"副"}}, {0, {"形動"}}}));
    CHECK(accents.find("かさかさ", "かさかさ") == (Accents{{1, {"副"}}, {0, {"形動"}}}));
    CHECK(accents.find("ケチャップ", "") == (Accents{{2, {}}, {1, {}}}));
    // Each reading of a word has its own accents
    CHECK(accents.find("一人", "ひとり") == (Accents{{2, {}}}));
    CHECK(accents.find("一人", "いちにん") == (Accents{{2, {}}}));
    // Katakana and hiragana alike
    CHECK(accents.find("３Ｄ", "さんでぃー") == (Accents{{3, {}}}));
    CHECK(accents.find("３Ｄ", "サンディー") == (Accents{{3, {}}}));
    CHECK(accents.find("ケチャップ", "けちゃっぷ") == (Accents{{2, {}}, {1, {}}}));
    // The first and last terms
    CHECK(accents.find("", "").empty());
    CHECK(accents.find("\xEF\xBF\xBF", "").empty());

    // Not one, and damaged
    write_file(folder / "not.kpitch", "hello, this isn't a pitch file");
    bool threw = false;
    try { PitchAccents not_one(folder / "not.kpitch"); } catch (const std::runtime_error&){ threw = true; }
    CHECK(threw);
    {
        std::ifstream in(file, std::ios::binary);
        std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        bytes.resize(bytes.size() - 10);
        write_file(folder / "cut.kpitch", bytes);
    }
    threw = false;
    try { PitchAccents cut(folder / "cut.kpitch"); } catch (const std::runtime_error&){ threw = true; }
    CHECK(threw);

    // Nothing in it
    write_file(folder / "empty.txt", "\n");
    threw = false;
    try { import_pitch_accents(folder / "empty.txt", folder / "empty.kpitch", source); }
    catch (const std::runtime_error&){ threw = true; }
    CHECK(threw);
}

int main(){
    test_parse();
    test_morae();
    test_pattern();
    test_merge();
    test_marked();

    const fs::path folder = fs::temp_directory_path() / std::format("kodama_pitch_accent_test_{}",
        std::chrono::steady_clock::now().time_since_epoch().count());
    fs::create_directories(folder);
    try {
        test_file(folder);
    } catch (const std::exception& e){
        std::fprintf(stderr, "Threw: %s\n", e.what());
        ++failures;
    }
    fs::remove_all(folder);

    if (failures == 0) std::puts("All pitch_accent tests passed");
    return failures;
}
