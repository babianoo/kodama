// Tests for ZipArchive, import_dictionary(), Dictionary, look_up_in(), english_phrases(),
// dictionary_age_days(), Spanish in all of those, the frequency list, pitch accents and compound
// readings on entries,
// on small made-up dictionaries in Yomitan's format. No framework, like
// sample_ring_test.cpp.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// JSON
#include <nlohmann/json.hpp>
// zlib
#include <zlib.h>

#include "core/compound_reading.h"
#include "core/dictionary.h"
#include "core/dictionary_files.h"
#include "core/dictionary_import.h"
#include "core/english_index.h"
#include "core/frequency_list.h"
#include "core/pitch_accent.h"
#include "core/plain_senses.h"
#include "core/word_lookup.h"
#include "core/zip_archive.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

// Whether statement throws a std::runtime_error
#define THROWS(statement) [&]{ try { statement; } catch (const std::runtime_error&){ return true; } return false; }()

// ---- A zip to read ----

static void put(std::string& to, std::uint32_t n, int bytes){
    for (int i = 0; i < bytes; ++i) to += static_cast<char>(n >> (8 * i) & 0xFF);
}

// A zip of files, each deflated if it's given as true and stored as it is
// otherwise
static std::string make_zip(const std::vector<std::tuple<std::string, std::string, bool>>& files){
    std::string zip, list;
    for (const auto& [name, contents, deflate] : files){
        std::string stored = contents;
        if (deflate){
            z_stream stream{};
            deflateInit2(&stream, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
            stored.assign(deflateBound(&stream, static_cast<uLong>(contents.size())), '\0');
            stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(contents.data()));
            stream.avail_in = static_cast<uInt>(contents.size());
            stream.next_out = reinterpret_cast<Bytef*>(stored.data());
            stream.avail_out = static_cast<uInt>(stored.size());
            ::deflate(&stream, Z_FINISH);
            stored.resize(stream.total_out);
            deflateEnd(&stream);
        }
        const auto crc = static_cast<std::uint32_t>(
            crc32(0, reinterpret_cast<const Bytef*>(contents.data()), static_cast<uInt>(contents.size())));
        const auto offset = static_cast<std::uint32_t>(zip.size());

        // What a file's header and its line in the list share
        std::string common;
        put(common, 20, 2);     // Version needed
        put(common, 0, 2);      // Flags
        put(common, deflate ? 8 : 0, 2);
        put(common, 0, 4);      // Time and date
        put(common, crc, 4);
        put(common, static_cast<std::uint32_t>(stored.size()), 4);
        put(common, static_cast<std::uint32_t>(contents.size()), 4);
        put(common, static_cast<std::uint32_t>(name.size()), 2);
        put(common, 0, 2);      // Extra field

        put(zip, 0x04034b50, 4);
        zip += common + name + stored;

        put(list, 0x02014b50, 4);
        put(list, 20, 2);       // Version made by
        list += common;
        put(list, 0, 2);        // Comment
        put(list, 0, 2);        // Disk
        put(list, 0, 2);        // Attributes
        put(list, 0, 4);
        put(list, offset, 4);
        list += name;
    }
    const auto list_offset = static_cast<std::uint32_t>(zip.size());
    zip += list;
    put(zip, 0x06054b50, 4);
    put(zip, 0, 4);             // Disks
    put(zip, static_cast<std::uint32_t>(files.size()), 2);
    put(zip, static_cast<std::uint32_t>(files.size()), 2);
    put(zip, static_cast<std::uint32_t>(list.size()), 4);
    put(zip, list_offset, 4);
    put(zip, 0, 2);             // Comment
    return zip;
}

static void write_file(const fs::path& file, const std::string& bytes){
    std::ofstream(file, std::ios::binary) << bytes;
}

static std::string read_file(const fs::path& file){
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// ---- The dictionary ----

// An entry laid out the way Jitendex lays one out
static json entry(const std::vector<std::string>& parts_of_speech, const std::vector<std::vector<std::string>>& senses){
    json group = json::array();
    for (const std::string& part : parts_of_speech)
        group.push_back({{"tag", "span"}, {"data", {{"content", "part-of-speech-info"}, {"class", "tag"}}}, {"content", part}});
    json list = json::array();
    for (const auto& glosses : senses){
        json items = json::array();
        for (const std::string& gloss : glosses) items.push_back({{"tag", "li"}, {"content", gloss}});
        list.push_back({{"tag", "li"}, {"data", {{"content", "sense"}}}, {"content", json::array({
            {{"tag", "ul"}, {"data", {{"content", "glossary"}}}, {"content", items}},
            // Not a gloss: an example, with a reading over its kanji
            {{"tag", "div"}, {"data", {{"content", "extra-info"}}}, {"content", json::array({
                {{"tag", "ruby"}, {"content", json::array({"例", {{"tag", "rt"}, {"content", "れい"}}})}},
                {{"tag", "a"}, {"href", "https://example.com/1"}, {"content", "source"}},
            })}},
        })}});
    }
    group.push_back({{"tag", "ol"}, {"content", list}});
    return json::array({{{"type", "structured-content"}, {"content", {
        {"tag", "ul"}, {"data", {{"content", "sense-groups"}}},
        {"content", {{"tag", "li"}, {"data", {{"content", "sense-group"}}}, {"content", group}}},
    }}}});
}

static json row(const char* term, const char* reading, const char* tags, const char* rules, int score,
                const json& definitions, int sequence){
    return json::array({term, reading, tags, rules, score, definitions, sequence, ""});
}

static fs::path make_dictionary_zip(const fs::path& folder){
    const json kami = entry({"noun"}, {{"paper"}, {"sheet", "leaf"}});
    json first = json::array({
        row("紙", "かみ", "★", "", 200, kami, 1),
        row("髪", "かみ", "★", "", 190, entry({"noun"}, {{"hair"}}), 2),
        row("神", "かみ", "", "", 150, entry({"noun"}, {{"god"}}), 3),
        row("食べる", "たべる", "★", "v1", 200, entry({"1-dan", "transitive"}, {{"to eat"}}), 4),
        // Two spellings of one word, the second the rarer
        row("悩む", "なやむ", "★", "v5", 180, entry({"5-dan"}, {{"to be worried", "to be troubled"}}), 5),
        row("惱む", "", "old kanji form", "", -100,
            json::array({{{"type", "structured-content"}, {"content", "see 悩む"}}, json::array({"悩む", json::array({"redirected"})})}), -5),
        row("高い", "たかい", "★", "adj-i", 200, entry({"adjective"}, {{"high", "tall"}, {"expensive"}}), 6),
        // In kana only
        row("イチジク", "", "", "", 5, entry({"noun"}, {{"fig"}}), 7),
        row("無花果", "いちじく", "", "", 4, entry({"noun"}, {{"fig"}}), 7),
        // Not a verb, though it ends like the past of one
        row("した", "", "", "", 10, entry({"noun"}, {{"under"}}), 8),
        row("する", "", "★", "vs", 200, entry({"suru"}, {{"to do"}}), 9),
        // A word that's also an adjective's stem: たか, of たかい
        row("鷹", "たか", "", "", 50, entry({"noun"}, {{"hawk"}}), 10),
        // Words of their own read the same way; the second also has a
        // rarer spelling
        row("貯める", "ためる", "", "v1", 10, entry({"1-dan", "transitive"}, {{"to save up (money)"}}), 1001),
        row("溜める", "ためる", "★", "v1", 30, entry({"1-dan", "transitive"}, {{"to amass", "to accumulate"}, {"to store"}}), 1002),
        row("瀦める", "ためる", "", "v1", 1, entry({"1-dan", "transitive"}, {{"to amass", "to accumulate"}, {"to store"}}), 1002),
        row("矯める", "ためる", "", "v1", 5, entry({"1-dan", "transitive"}, {{"to straighten"}}), 1003),
        // More words read one way than a lookup lists
        row("工", "こう", "", "", 10, entry({"noun"}, {{"craft"}}), 2001),
        row("甲", "こう", "", "", 70, entry({"noun"}, {{"shell"}}), 2002),
        row("功", "こう", "", "", 60, entry({"noun"}, {{"merit"}}), 2003),
        row("効", "こう", "", "", 50, entry({"noun"}, {{"effect"}}), 2004),
        row("孝", "こう", "", "", 40, entry({"noun"}, {{"filial piety"}}), 2005),
        row("幸", "こう", "", "", 30, entry({"noun"}, {{"happiness"}}), 2006),
        row("港", "こう", "", "", 20, entry({"noun"}, {{"harbour"}}), 2007),
    });
    // Enough rows, each with definitions of its own, to fill several
    // blocks, and a last one after them
    json second = json::array();
    for (int i = 0; i < 400; ++i){
        const std::string filler(500, static_cast<char>('a' + i % 26));
        second.push_back(row(std::format("語{}", i).c_str(), std::format("ご{}", i).c_str(), "", "", 0,
                             json::array({std::format("word {} {}", i, filler)}), 100 + i));
    }
    second.push_back(row("筆", "ふで", "", "", 100, json::array({"brush", "pen"}), 600));

    const json index = {{"title", "Test [2026-10-03]"}, {"revision", "2026.10.03.0"}, {"format", 3},
                        {"author", "Nobody"}, {"url", "https://example.com"}, {"attribution", "Made up"},
                        {"isUpdatable", true}, {"indexUrl", "https://example.com/index.json"},
                        {"downloadUrl", "https://example.com/dictionary.zip"}};
    const fs::path zip = folder / "dictionary.zip";
    write_file(zip, make_zip({
        // Out of order, and one bank a number that sorts wrongly as text
        {"term_bank_10.json", second.dump(), true},
        {"index.json", index.dump(), false},
        {"styles.css", "li { color: red; }", true},
        {"term_bank_2.json", first.dump(), true},
        {"pictures/a.png", "not a picture", false},
    }));
    return zip;
}

static void test_zip(const fs::path& folder){
    const std::string text(5000, 'x');
    const fs::path file = folder / "a.zip";
    write_file(file, make_zip({{"stored.txt", "as it is", false}, {"folder/deflated.txt", text, true}, {"empty", "", false}}));

    const ZipArchive zip(file);
    CHECK(zip.entries().size() == 3);
    CHECK(zip.entries()[1].name == "folder/deflated.txt" && zip.entries()[1].size == 5000);
    CHECK(zip.find("stored.txt") && zip.read(*zip.find("stored.txt")) == "as it is");
    CHECK(zip.read(*zip.find("folder/deflated.txt")) == text);
    CHECK(zip.read(*zip.find("empty")).empty());
    CHECK(zip.find("missing") == nullptr);

    // A byte of a file changed: its checksum says so
    std::string bytes = read_file(file);
    bytes[bytes.find("as it is")] = 'A';
    write_file(folder / "damaged.zip", bytes);
    const ZipArchive damaged(folder / "damaged.zip");
    CHECK(THROWS(damaged.read(*damaged.find("stored.txt"))));
    CHECK(damaged.read(*damaged.find("folder/deflated.txt")) == text);

    // Cut off, as a download that stopped is; or not a zip at all
    write_file(folder / "cut.zip", bytes.substr(0, bytes.size() / 2));
    CHECK(THROWS(ZipArchive(folder / "cut.zip")));
    write_file(folder / "text.zip", "hello");
    CHECK(THROWS(ZipArchive(folder / "text.zip")));
    CHECK(THROWS(ZipArchive(folder / "none.zip")));
}

// The words of entries, and which are listed as read the same way, e.g.
// "貯める 溜める* 矯める*"
static std::string described(const WordLookup& found){
    std::string text;
    for (const WordEntry& entry : found.entries){
        if (!text.empty()) text += ' ';
        text += entry.forms.empty() ? "?" : entry.forms[0].word.empty() ? entry.forms[0].reading : entry.forms[0].word;
        if (entry.same_reading) text += '*';
    }
    return text;
}

static void test_import(const fs::path& folder){
    const fs::path zip = make_dictionary_zip(folder);
    const fs::path file = folder / "made" / "test.kdict";
    size_t calls = 0, last_done = 0, last_total = 0;
    const DictionaryInfo info = import_dictionary(zip, file, Language::Japanese, [&](size_t done, size_t total){
        ++calls;
        last_done = done;
        last_total = total;
    });
    CHECK(info.title == "Test [2026-10-03]" && info.revision == "2026.10.03.0");
    CHECK(calls == 3 && last_done == 2 && last_total == 2);
    CHECK(fs::exists(file) && !fs::exists(folder / "made" / "test.kdict.part"));
    // 400 rows of 500 letters each, compressed
    CHECK(fs::file_size(file) < 60000);

    const Dictionary dictionary(file);
    CHECK(dictionary.info().title == info.title && dictionary.info().revision == info.revision);
    CHECK(dictionary.info().author == "Nobody" && dictionary.info().attribution == "Made up");
    CHECK(dictionary.info().index_url == "https://example.com/index.json");
    CHECK(dictionary.info().download_url == "https://example.com/dictionary.zip");
    CHECK(dictionary.info().styles == "li { color: red; }");
    CHECK(dictionary.info().converted > 1700000000);
    CHECK(dictionary.row_count() == 23 + 401);

    // By how it's written, and by how it's read; in the dictionary's
    // order, bank 2 before bank 10
    const auto kami = dictionary.find("紙");
    CHECK(kami.size() == 1 && kami[0].term == "紙" && kami[0].reading == "かみ" && kami[0].tags == "★");
    CHECK(kami.size() == 1 && kami[0].score == 200 && kami[0].sequence == 1 && kami[0].index == 0);
    const auto by_reading = dictionary.find("かみ");
    CHECK(by_reading.size() == 3 && by_reading[0].term == "紙" && by_reading[1].term == "髪" && by_reading[2].term == "神");
    CHECK(dictionary.find("食べる").size() == 1 && dictionary.find("食べる")[0].rules == "v1");
    CHECK(dictionary.find("イチジク").size() == 1 && dictionary.find("イチジク")[0].reading.empty());
    CHECK(dictionary.find("かみさま").empty() && dictionary.find("").empty() && dictionary.find("か").empty());

    // The definitions come back as they went in, from the first block and
    // from the last
    const json paper = dictionary.definitions(kami[0]);
    CHECK(paper == entry({"noun"}, {{"paper"}, {"sheet", "leaf"}}));
    const auto fude = dictionary.find("筆");
    CHECK(fude.size() == 1 && dictionary.definitions(fude[0]) == json::array({"brush", "pen"}));
    for (int i : {0, 199, 399}){
        const auto word = dictionary.find(std::format("ご{}", i));
        CHECK(word.size() == 1 && dictionary.definitions(word[0])[0].get<std::string>().starts_with(std::format("word {} ", i)));
    }

    // A spelling the word is only listed under another for
    const auto old = dictionary.find("惱む");
    CHECK(old.size() == 1 && old[0].redirect == "悩む" && old[0].sequence == -5);
    CHECK(old.size() == 1 && dictionary.definitions(old[0]).empty());

    // Replaces a file that's there, and leaves it alone when it fails
    import_dictionary(zip, file, Language::Japanese);
    write_file(folder / "empty.zip", make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 3})", false}}));
    CHECK(THROWS(import_dictionary(folder / "empty.zip", file, Language::Japanese)));
    write_file(folder / "old.zip", make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 1})", false},
                                             {"term_bank_1.json", "[]", false}}));
    CHECK(THROWS(import_dictionary(folder / "old.zip", file, Language::Japanese)));
    write_file(folder / "bad.zip", make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 3})", false},
                                             {"term_bank_1.json", R"([["紙", "かみ"]])", false}}));
    CHECK(THROWS(import_dictionary(folder / "bad.zip", file, Language::Japanese)));
    CHECK(!fs::exists(folder / "made" / "test.kdict.part"));
    CHECK(Dictionary(file).row_count() == 424);

    // Stopped before it starts
    std::stop_source stop;
    stop.request_stop();
    CHECK(THROWS(import_dictionary(zip, folder / "stopped.kdict", Language::Japanese, {}, stop.get_token())));
    CHECK(!fs::exists(folder / "stopped.kdict"));

    // Not a dictionary file, or half of one
    CHECK(THROWS(Dictionary{zip}));
    const std::string bytes = read_file(file);
    write_file(folder / "half.kdict", bytes.substr(0, bytes.size() / 2));
    CHECK(THROWS(Dictionary(folder / "half.kdict")));
    CHECK(THROWS(Dictionary(folder / "none.kdict")));

    // Japanese has jisho.org for English, and a file that's shipped
    CHECK(!dictionary.has_english() && dictionary.find_english("paper").empty());
    CHECK(!lacks_english(Language::Japanese, dictionary) && lacks_english(Language::Spanish, dictionary));
}

// A file laid out as before the English sections: room for 8 sections in its
// header, and shorter than a header is now
static void test_old_layout(const fs::path& folder){
    const auto numbers = [](const std::vector<std::uint32_t>& list){
        std::string bytes;
        for (std::uint32_t n : list) put(bytes, n, 4);
        return bytes;
    };
    const std::string definitions = R"(["hello"])";
    std::string packed(compressBound(static_cast<uLong>(definitions.size())), '\0');
    uLongf size = static_cast<uLongf>(packed.size());
    compress(reinterpret_cast<Bytef*>(packed.data()), &size, reinterpret_cast<const Bytef*>(definitions.data()),
             static_cast<uLong>(definitions.size()));
    packed.resize(size);

    static constexpr std::uint32_t HEADER = 8 + 8 + 8 * 32;
    const std::vector<std::string> sections = {
        R"({"title":"Old"})", "hola", numbers({4}), numbers({0, 1}), numbers({0}),
        numbers({0, 0xFFFFFFFF, 0, 0, 0, 0, 0, 0, 0, static_cast<std::uint32_t>(definitions.size())}), std::string(1, '\0'),
        numbers({HEADER, 0, static_cast<std::uint32_t>(packed.size()), static_cast<std::uint32_t>(definitions.size())}),
    };
    std::string header("KDICT\0\0\0", 8), rest = packed;
    put(header, 1, 4);
    put(header, 8, 4);
    for (size_t i = 0; i < sections.size(); ++i){
        const auto length = static_cast<std::uint32_t>(sections[i].size());
        // Its id, stored as it is, where, and how long
        header += numbers({static_cast<std::uint32_t>(i + 1), 0, HEADER + static_cast<std::uint32_t>(rest.size()), 0, length, 0,
                           length, 0});
        rest += sections[i];
    }
    CHECK(header.size() == HEADER && header.size() + rest.size() < 8 + 8 + 16 * 32);
    write_file(folder / "old_layout.kdict", header + rest);

    const Dictionary old(folder / "old_layout.kdict");
    CHECK(old.info().title == "Old" && old.row_count() == 1 && !old.has_english());
    CHECK(old.find("hola").size() == 1 && old.definitions(old.find("hola")[0]) == json::array({"hello"}));
    CHECK(old.find_english("hello").empty());
    CHECK(lacks_english(Language::Spanish, old) && !lacks_english(Language::Japanese, old));
    // It works as it did, and a search that finds nothing says why English
    // doesn't either
    const auto find = [&](const char* text, bool from_start){ return look_up_in(old, text, from_start, Language::Spanish); };
    CHECK(described(find("hola", false)) == "hola" && !find("hola", false).english_unknown);
    CHECK(find("hello", false).entries.empty() && find("hello", false).english_unknown);
    CHECK(!find("hello", true).english_unknown);
    // Cut off in its list of sections
    write_file(folder / "short.kdict", header.substr(0, 100));
    CHECK(THROWS(Dictionary(folder / "short.kdict")));
}

// Other words read the same way as the best match, after the matches
static void test_same_reading(const Dictionary& dictionary){
    // 貯める is mostly written 溜める, a word of its own
    // The word of a sentence a click is on, with its ending, whichever of its
    // characters that is, and up to the next word
    const auto clicked = [&](std::string_view text, std::string_view at){
        const auto [begin, end] = word_in_sentence(dictionary, text, text.find(at));
        return std::string(text.substr(begin, end - begin));
    };
    const std::string_view sentence = "神、高い紙を食べなかったイチジクした";
    CHECK(clicked(sentence, "高") == "高い" && clicked(sentence, "い紙") == "高い" && clicked(sentence, "紙") == "紙");
    CHECK(clicked(sentence, "食") == "食べなかった" && clicked(sentence, "った") == "食べなかった");
    CHECK(clicked(sentence, "ジク") == "イチジク" && clicked(sentence, "した") == "した");
    // What's in no word is on its own, and a name in katakana is one
    CHECK(clicked(sentence, "を") == "を" && clicked("髪のパンダコパンダ", "ダコ") == "パンダコパンダ");
    CHECK(clicked(sentence, "、").empty() && clicked("abc", "b").empty());

    WordLookup found = look_up_in(dictionary, "貯める", false);
    CHECK(described(found) == "貯める 溜める* 矯める*");
    CHECK(found.matched == "貯める");
    // From an inflection, and at the start of a selection
    CHECK(described(look_up_in(dictionary, "貯めてる", false)) == "貯める 溜める* 矯める*");
    found = look_up_in(dictionary, "貯める派", true);
    CHECK(found.matched == "貯める" && described(found) == "貯める 溜める* 矯める*");
    // A lookup by reading already lists them all
    CHECK(described(look_up_in(dictionary, "ためる", false)) == "溜める 貯める 矯める");
    // Nothing else is read ふで or たべる
    CHECK(described(look_up_in(dictionary, "筆", false)) == "筆");
    CHECK(described(look_up_in(dictionary, "食べる", false)) == "食べる");
    // 瀦める is another spelling of 溜める, not another word
    CHECK(described(look_up_in(dictionary, "溜める", false)) == "溜める 貯める* 矯める*");
    found = look_up_in(dictionary, "貯める", false);
    if (found.entries.size() == 3){
        const std::vector<WordForm>& forms = found.entries[1].forms;
        CHECK(forms.size() == 2 && forms[0].word == "溜める" && forms[1].word == "瀦める");
    }
    // At most 5, the best-known: not 港
    CHECK(described(look_up_in(dictionary, "工", false)) == "工 甲* 功* 効* 孝* 幸*");
}

static void test_lookup(const fs::path& folder){
    const Dictionary dictionary(folder / "made" / "test.kdict");

    // As written; then 髪 and 神, read the same way
    WordLookup found = look_up_in(dictionary, "紙", false);
    CHECK(found.matched == "紙" && found.entries.size() == 3 && !found.entries[0].same_reading);
    CHECK(found.entries.size() == 3 && found.entries[1].forms[0].word == "髪" && found.entries[1].same_reading);
    CHECK(found.entries.size() == 3 && found.entries[2].forms[0].word == "神" && found.entries[2].same_reading);
    if (!found.entries.empty()){
        const WordEntry& kami = found.entries[0];
        CHECK(kami.forms.size() == 1 && kami.forms[0].word == "紙" && kami.forms[0].reading == "かみ");
        CHECK(kami.is_common && kami.source == "Test [2026-10-03]");
        // The senses plainly: no example, no reading over its kanji
        CHECK(kami.senses.size() == 2 && kami.senses[0].definitions == std::vector<std::string>({"paper"}));
        CHECK(kami.senses.size() == 2 && kami.senses[1].definitions == std::vector<std::string>({"sheet", "leaf"}));
        CHECK(kami.senses.size() == 2 && kami.senses[0].parts_of_speech == std::vector<std::string>({"noun"}));
        // And as a card gets them, with the dictionary's stylesheet scoped to it
        CHECK(kami.glossary_html.starts_with("<div style=\"text-align: left;\" class=\"yomitan-glossary\">"
                                             "<ol><li data-dictionary=\"Test [2026-10-03]\"><span><ul data-sc-content=\"sense-groups\">"));
        CHECK(kami.glossary_html.find("<a href=\"https://example.com/1\">source</a>") != std::string::npos);
        CHECK(kami.glossary_html.ends_with("</span></li></ol><style>.yomitan-glossary [data-dictionary=\"Test [2026-10-03]\"] "
                                           "li { color: red; }\n</style></div>"));
    }

    // By reading: the best known first
    found = look_up_in(dictionary, "かみ", false);
    CHECK(found.entries.size() == 3 && found.entries[0].forms[0].word == "紙" && found.entries[2].forms[0].word == "神");
    CHECK(found.entries.size() == 3 && !found.entries[2].is_common);

    // From an inflection, only of a word that inflects that way
    found = look_up_in(dictionary, "食べなかった", false);
    CHECK(found.matched == "食べなかった" && found.entries.size() == 1 && found.entries[0].forms[0].word == "食べる");
    CHECK(found.entries.size() == 1 && found.entries[0].senses[0].parts_of_speech == std::vector<std::string>({"1-dan", "transitive"}));
    found = look_up_in(dictionary, "悩んでた", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word == "悩む");
    found = look_up_in(dictionary, "高くなかった", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word == "高い");
    // 紙 isn't a verb: 紙た is nothing
    CHECK(look_up_in(dictionary, "紙た", false).entries.empty());
    // The word as written comes before the word it could be a form of
    found = look_up_in(dictionary, "した", false);
    CHECK(found.entries.size() == 2 && found.entries[0].senses[0].definitions[0] == "under");
    CHECK(found.entries.size() == 2 && found.entries[1].forms[0].reading == "する");
    // An adjective's stem alone gives the adjective, after the word it
    // also is
    found = look_up_in(dictionary, "たか", false);
    CHECK(found.entries.size() == 2 && found.entries[0].forms[0].word == "鷹" && found.entries[1].forms[0].word == "高い");
    found = look_up_in(dictionary, "高", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word == "高い");
    // and the start of a selection can be one
    found = look_up_in(dictionary, "高の", true);
    CHECK(found.matched == "高" && found.entries.size() == 1 && found.entries[0].forms[0].word == "高い");

    // A selection that starts with a word, and one that doesn't
    found = look_up_in(dictionary, "紙と筆を", true);
    CHECK(found.matched == "紙" && found.entries.size() == 3 && found.entries[0].forms[0].word == "紙");
    found = look_up_in(dictionary, "悩んでたかも", true);
    CHECK(found.matched == "悩んでた" && found.entries.size() == 1 && found.entries[0].forms[0].word == "悩む");
    CHECK(look_up_in(dictionary, "紙と筆を", false).entries.empty());
    CHECK(look_up_in(dictionary, "んん", true).entries.empty() && look_up_in(dictionary, "んん", true).matched.empty());
    CHECK(look_up_in(dictionary, "", true).entries.empty());

    // An old spelling gives the word it's listed under
    found = look_up_in(dictionary, "惱む", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word == "悩む");
    found = look_up_in(dictionary, "惱んだ", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word == "悩む");

    // Spellings of one word are one entry; in kana, a word has no reading
    // apart from itself
    found = look_up_in(dictionary, "いちじく", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms.size() == 1 && found.entries[0].forms[0].word == "無花果");
    found = look_up_in(dictionary, "イチジク", false);
    CHECK(found.entries.size() == 1 && found.entries[0].forms[0].word.empty() && found.entries[0].forms[0].reading == "イチジク");

    // Plain definitions are one sense
    found = look_up_in(dictionary, "筆", false);
    CHECK(found.entries.size() == 1 && found.entries[0].senses.size() == 1);
    CHECK(found.entries.size() == 1 && found.entries[0].senses[0].definitions == std::vector<std::string>({"brush", "pen"}));
    CHECK(found.entries.size() == 1 && found.entries[0].glossary_html.find("<ul><li>brush</li><li>pen</li></ul>") != std::string::npos);

    test_same_reading(dictionary);

    // Structured content that isn't laid out like Jitendex's: its text
    const auto senses = plain_senses(json::parse(R"([{"type": "structured-content", "content":
        {"tag": "div", "content": ["a  kind\nof ", {"tag": "span", "content": "tree"}]}}])"));
    CHECK(senses.size() == 1 && senses[0].definitions == std::vector<std::string>({"a kind of tree"}));
}

static void test_age(){
    using namespace std::chrono;
    const auto on = [](int y, unsigned m, unsigned d){ return system_clock::time_point(sys_days(year(y) / month(m) / day(d))); };
    DictionaryInfo info;
    info.revision = "2026.10.03.0";
    CHECK(dictionary_age_days(info, on(2026, 10, 3)) == 0);
    CHECK(dictionary_age_days(info, on(2026, 11, 11)) == 39);
    CHECK(dictionary_age_days(info, on(2027, 10, 3)) == 365);
    // One from the future isn't old
    CHECK(dictionary_age_days(info, on(2026, 1, 1)) == 0);
    // Without a date in the revision, since the file was made
    info.revision = "v7";
    info.converted = duration_cast<seconds>(on(2026, 11, 1).time_since_epoch()).count();
    CHECK(dictionary_age_days(info, on(2026, 11, 11)) == 10);
    info.revision = "2026.13.40.0";
    CHECK(dictionary_age_days(info, on(2026, 11, 11)) == 10);

    DictionaryInfo installed;
    installed.revision = "2026.10.03.0";
    CHECK(is_newer({.title = "", .revision = "2026.11.01.0", .download_url = ""}, &installed));
    CHECK(!is_newer({.title = "", .revision = "2026.10.03.0", .download_url = ""}, &installed));
    CHECK(!is_newer({.title = "", .revision = "2026.09.01.0", .download_url = ""}, &installed));
    CHECK(is_newer({.title = "", .revision = "2026.09.01.0", .download_url = ""}, nullptr));
}

// ---- Spanish ----

// A gloss as wty lays one out: the tags only it has, short and in full, the
// gloss, then its examples
static json wty_gloss(const char* tag, const std::string& gloss, const std::vector<std::pair<std::string, std::string>>& tags = {},
                      const char* example = nullptr){
    json content = json::array();
    if (!tags.empty()){
        json spans = json::array();
        for (const auto& [name, title] : tags)
            spans.push_back({{"tag", "span"}, {"title", title}, {"data", {{"content", "tag"}, {"category", "partOfSpeech"}}}, {"content", name}});
        content.push_back({{"tag", "div"}, {"data", {{"content", "tags"}}}, {"content", spans}});
    }
    content.push_back(gloss);
    if (example)
        content.push_back({{"tag", "details"}, {"data", {{"content", "details-entry-examples"}}}, {"content", json::array({
            {{"tag", "summary"}, {"data", {{"content", "summary-entry"}}}, {"content", "1 example"}},
            {{"tag", "div"}, {"data", {{"content", "extra-info"}}}, {"content", example}},
        })}});
    return {{"tag", tag}, {"content", content}};
}

// An entry as wty lays one out: notes on its grammar and origin, the
// glosses, and where it's from
static json wty_entry(const std::vector<json>& glosses){
    json items = json::array();
    for (const json& gloss : glosses)
        items.push_back({{"tag", "li"}, {"content", gloss.is_array() ? gloss : json::array({gloss})}});
    const json notes = {{"tag", "div"}, {"content", json::array({{{"tag", "div"}, {"data", {{"content", "preamble"}}},
        {"content", json::array({{{"tag", "details"}, {"data", {{"content", "details-entry-Etymology"}}}, {"content", json::array({
            {{"tag", "summary"}, {"data", {{"content", "summary-entry"}}}, {"content", "Etymology"}},
            {{"tag", "div"}, {"data", {{"content", "Etymology-content"}}}, {"content", "Inherited from Latin."}}})}}})}}})}};
    const json source = {{"tag", "div"}, {"data", {{"content", "backlink"}}}, {"content", json::array({
        {{"tag", "a"}, {"href", "https://en.wiktionary.org/wiki/x#Spanish"}, {"content", "Wiktionary"}}})}};
    return json::array({{{"type", "structured-content"}, {"content", json::array({
        notes, {{"tag", "ol"}, {"data", {{"content", "glosses"}}}, {"lang", "en"}, {"content", items}}, source})}}});
}

static json wty_word(const char* term, const char* tags, const char* rules, const std::string& gloss){
    return row(term, "", tags, rules, 0, wty_entry({wty_gloss("div", gloss)}), 0);
}

// A row that only points at the word term is a form of
static json wty_form(const char* term, const char* rules, const char* of, const char* what){
    return row(term, "", "non-lemma", rules, 0, json::array({json::array({of, json::array({what})})}), 0);
}

static void test_spanish(const fs::path& folder){
    // Rows as wty has them, in its order
    const json bank = json::array({
        row("vivir", "", "v", "v", 0, wty_entry({
            wty_gloss("div", "to live; to be alive", {{"vi", "intransitive verb"}}),
            wty_gloss("div", "to experience, to live through", {{"vt", "transitive verb"}}, "Vive de migas.")}), 0),
        wty_word("hola", "intj", "", "hello, hi, hey"),
        wty_word("casa", "n fem", "n", "house"),
        wty_word("H", "char", "", "The eighth letter of the Spanish alphabet"),
        wty_word("d", "char", "", "The fourth letter of the Spanish alphabet"),
        wty_word("k", "conj net", "", "abbreviation of que"),
        wty_word("e", "n fem", "n", "The name of the Latin script letter E/e."),
        wty_word("e", "conj", "", "and"),
        wty_word("como", "conj", "", "as, since"),
        wty_word("Como", "name", "", "Como (a city in Lombardy)"),
        wty_word("España", "name fem", "", "Spain"),
        wty_word("ONU", "name abbv", "", "UN"),
        wty_word("Sr.", "n abbv", "n", "Mr."),
        wty_word("sin embargo", "adv", "", "however"),
        wty_word("embargo", "n masc", "n", "seizure"),
        wty_word("ayúdame", "v sg", "v", "second-person singular imperative of ayudar combined with me"),
        wty_word("ayudar", "v vt", "v", "to help"),
        wty_word("dime", "v sg", "v", "second-person singular imperative of decir combined with me"),
        wty_word("dile", "v sg", "v", "second-person singular imperative of decir combined with le"),
        wty_word("decir", "v", "v", "to say, to tell"),
        wty_word("dar", "v", "v", "to give"),
        wty_word("contar", "v", "v", "to count; to tell"),
        wty_word("tráeme", "v sg", "v", "second-person singular imperative of traer combined with me"),
        wty_word("traer", "v", "v", "to bring"),
        wty_word("cagarla", "v", "v", "to screw up combined with mess up"),
        wty_word("ir", "v", "v", "to go"),
        wty_word("ser", "v", "v", "to be"),
        wty_word("haber", "v", "v", "to have; forms the perfect aspect"),
        wty_word("haber", "n masc", "n", "asset"),
        wty_word("hacer", "v", "v", "to do"),
        wty_word("cacahuete", "n masc", "n", "peanut"),
        wty_word("comer", "v", "v", "to eat"),
        wty_form("vivieron", "v", "vivir", "third-person plural indicative preterite"),
        wty_form("fue", "v", "ir", "third-person singular indicative preterite"),
        wty_form("fue", "v", "ser", "third-person singular indicative preterite"),
        wty_form("es", "np", "e", "plural"),
        wty_form("es", "v", "ser", "third-person singular present indicative"),
        wty_form("como", "v", "comer", "first-person singular present indicative"),
        wty_form("her", "v", "hacer", "obsolete"),
        wty_form("han", "v", "her", "third-person plural present subjunctive"),
        wty_form("han", "v", "haber", "third-person plural present indicative"),
        wty_form("cacahuate", "n", "cacahuete", "alt-of"),
        wty_form("cacahuates", "np", "cacahuate", "plural"),
        wty_form("ayúdame", "v", "ayudar", "imperative"),
        wty_form("dámelo", "v", "dar", "second-person singular imperative"),
        wty_form("dímelo", "v", "decir combined with indirect object me and direct object lo", "second-person singular imperative"),
        wty_form("díselo", "v", "decir combined with indirect object le/les and direct object lo", "second-person singular imperative"),
        wty_form("contártelo", "v", "contar combined with indirect object te and direct object lo", "infinitive"),
        // Pointing at each other, and at nothing
        wty_form("uno", "", "dos", "alt-of"),
        wty_form("dos", "", "uno", "alt-of"),
        wty_form("wa", "v", "voy a", "contraction"),
    });
    const json index = {{"title", "wty-es-en"}, {"revision", "2026.12.13"}, {"format", 3}};
    const json tags = json::parse(R"([["v", "partOfSpeech", -2, "verb", 2], ["n", "partOfSpeech", -2, "noun", 2],
        ["fem", "gender-feminine", 0, "feminine", 0], ["vi", "partOfSpeech", -2, "intransitive verb", 2], ["bad"]])");
    const fs::path zip = folder / "wty.zip", file = folder / "Kodama" / "dictionary" / "wty-es-en.kdict";
    write_file(zip, make_zip({{"index.json", index.dump(), false}, {"tag_bank_1.json", tags.dump(), true},
                              {"tag_bank_2.json", "not JSON", false}, {"term_bank_1.json", bank.dump(), true}}));
    import_dictionary(zip, file, Language::Spanish);
    const Dictionary dictionary(file);
    CHECK(dictionary.info().tag_names.size() == 4 && dictionary.info().tag_names.at("fem") == "feminine");
    CHECK(dictionary_age_days(dictionary.info(), std::chrono::sys_days(std::chrono::year(2026) / 12 / 23)) == 10);

    const auto find = [&](const char* text, bool from_start = true){ return look_up_in(dictionary, text, from_start, Language::Spanish); };
    const auto words = [&](const char* text){ return described(find(text)); };
    const auto matched = [&](const char* text){ return find(text).matched; };

    // The meanings, not the notes on its origin and the examples, with their
    // parts of speech in full
    WordLookup found = find("vivir");
    CHECK(found.entries.size() == 1);
    if (found.entries.size() == 1){
        const WordEntry& entry = found.entries[0];
        CHECK(entry.source == "Wiktionary, wty-es-en 2026.12.13" && entry.forms[0].word == "vivir" && entry.forms[0].reading.empty());
        CHECK(entry.senses.size() == 2 && entry.senses[0].definitions == std::vector<std::string>({"to live; to be alive"}));
        CHECK(entry.senses.size() == 2 && entry.senses[0].parts_of_speech == std::vector<std::string>({"intransitive verb"}));
        CHECK(find("casa").entries[0].senses[0].parts_of_speech == std::vector<std::string>({"noun", "feminine"}));
        CHECK(entry.senses.size() == 2 && entry.senses[1].definitions == std::vector<std::string>({"to experience, to live through"}));
        // The card still has all of it
        CHECK(entry.glossary_html.find("Vive de migas.") != std::string::npos);
        CHECK(entry.glossary_html.find("https://en.wiktionary.org/wiki/x#Spanish") != std::string::npos);
    }
    // One without a name for a tag shows the tag
    CHECK(find("embargo").entries[0].senses[0].parts_of_speech == std::vector<std::string>({"noun", "masc"}));
    // Narrower meanings, after the one they're under
    const auto nested = plain_senses(wty_entry({json::array({wty_gloss("div", "to make:"),
        {{"tag", "ul"}, {"content", json::array({wty_gloss("li", "to create", {{"fig", "figurative"}}), wty_gloss("li", "to produce")})}}})}));
    CHECK(nested.size() == 1 && nested[0].definitions == std::vector<std::string>({"to make:", "to create", "to produce"}));

    // A capital doesn't matter, and doesn't cut a word down to its first
    // letter: Hola isn't H
    CHECK(words("Hola") == "hola" && matched("Hola") == "Hola");
    CHECK(words("HOLA") == "hola" && words("Vivieron") == "vivir" && words("Casa") == "casa");
    // A name that's also a word comes after it; one that isn't is found from
    // small letters too
    CHECK(words("Como") == "como comer Como" && words("como") == "como comer Como");
    CHECK(words("España") == "España" && words("españa") == "España" && words("ONU") == "ONU");

    // Whole words only: never the start of one
    CHECK(words("km").empty() && matched("km").empty());
    CHECK(words("casarse").empty() && words("desayuno").empty() && words("holas").empty());
    CHECK(words("casa, vale") == "casa" && matched("casa, vale") == "casa");
    // A few words that are one entry
    CHECK(words("sin embargo no") == "sin embargo" && matched("Sin embargo no") == "Sin embargo");
    CHECK(matched("sin\nembargo") == "sin\nembargo");
    // All of what's typed in the search bar
    CHECK(find("casa vale", false).entries.empty() && find("Casa", false).entries.size() == 1);

    // English there, when it isn't Spanish: a word that means it
    const auto english = [&](const char* text){
        const WordLookup found = find(text, false);
        CHECK(std::ranges::all_of(found.entries, &WordEntry::by_meaning) && !found.english_unknown);
        CHECK(found.matched == (found.entries.empty() ? "" : text));
        return described(found);
    };
    CHECK(english("hello") == "hola" && english("Hello") == "hola" && english("hey") == "hola");
    CHECK(english("to live") == "vivir" && english("Live") == "vivir" && english("be alive") == "vivir");
    CHECK(english("however") == "sin embargo");
    CHECK(english("goodbye").empty() && english("hel").empty() && english("hello, house").empty());
    // Never in a selection, which is Spanish
    CHECK(find("hello").entries.empty() && !find("hello").english_unknown);
    // "Como" is also what Como means, but it's listed already
    found = find("como", false);
    CHECK(described(found) == "como comer Como" && std::ranges::none_of(found.entries, &WordEntry::by_meaning));
    // Not the rows that only say which form of a verb they are
    CHECK(dictionary.find_english("second-person singular imperative of decir combined with me").empty());

    // An abbreviation without the dot a selection loses
    CHECK(words("Sr") == "Sr." && matched("Sr") == "Sr" && words("sr. López") == "Sr.");

    // The forms it lists, and both words one is a form of
    CHECK(words("vivieron") == "vivir" && words("fue") == "ir ser");
    // Through another spelling
    CHECK(words("cacahuates") == "cacahuete" && matched("cacahuates") == "cacahuates");
    // The one found straight away first, and only as the kind of word the
    // form is: not haber the noun
    CHECK(words("han") == "haber hacer" && find("han").entries[0].senses[0].definitions[0].starts_with("to have"));
    // The letter's name last
    CHECK(words("es") == "ser e" && words("e") == "e e");
    CHECK(find("e").entries[0].senses[0].definitions[0] == "and");
    CHECK(words("uno").empty() && words("wa").empty());

    // With pronouns on its end, the verb comes before the entry that only
    // says which form it is
    CHECK(words("ayúdame") == "ayudar ayúdame" && words("Ayúdame") == "ayudar ayúdame");
    CHECK(words("dime") == "decir dime" && words("dámelo") == "dar" && words("contártelo") == "contar");
    // Not d, and not diésel
    CHECK(words("dímelo") == "decir" && words("díselo") == "decir");
    // One that says more than that is a word of its own
    CHECK(words("cagarla") == "cagarla");
    // Not listed: without its pronouns
    CHECK(words("tráemelo") == "traer tráeme" && matched("tráemelo") == "tráemelo");
    CHECK(words("dándoselo").empty());

#ifndef _WIN32
    // The language's own dictionary, and nothing from jisho.org, which would
    // answer with Japanese words. It can't be reached here: asking it would
    // throw.
    setenv("XDG_DATA_HOME", folder.c_str(), 1);
    setenv("https_proxy", "http://127.0.0.1:1", 1);
    CHECK(updated_dictionary_path(Language::Spanish) == file);
    CHECK(updated_dictionary_path(Language::Japanese) == folder / "Kodama" / "dictionary" / "jitendex.kdict");
    CHECK(described(look_up_word("Hola", true, Language::Spanish)) == "hola");
    CHECK(look_up_word("perro", true, Language::Spanish).entries.empty());
    CHECK(THROWS(look_up_word("猫", true, Language::Japanese)));
    // One in the other's place isn't opened for it, and each gets its own
    // after a switch
    fs::copy_file(folder / "made" / "test.kdict", updated_dictionary_path(Language::Japanese));
    reload_dictionary();
    CHECK(current_dictionary(Language::Japanese)->info().title == "Test [2026-10-03]");
    CHECK(current_dictionary(Language::Spanish)->info().title == "wty-es-en");
    CHECK(described(look_up_word("紙", true, Language::Japanese)).starts_with("紙"));
    // Without it there's nothing to look in, and it says so
    fs::remove(file);
    reload_dictionary();
    CHECK(!current_dictionary(Language::Spanish));
    CHECK(THROWS(look_up_word("hola", true, Language::Spanish)));
#endif
}

// The English meanings of words: what counts as one, and which word comes
// first
static void test_english(const fs::path& folder){
    using Phrases = std::vector<std::string>;
    CHECK(english_phrases("to live; to be alive (not dead)") == Phrases({"live", "be alive"}));
    CHECK(english_phrases("The house, A home/an abode: Dwelling") == Phrases({"house", "home", "abode", "dwelling"}));
    CHECK(english_phrases("(Spain (and Peru)) hello! [with a] ") == Phrases({"hello"}));
    CHECK(english_phrases("caf\u00e9; \u201cdon\u2019t\u201d\u2026; e-mail") == Phrases({"caf\u00e9", "don't", "e-mail"}));
    CHECK(english_phrases("").empty() && english_phrases("(obsolete); ,").empty());
    // Nothing to leave out of these
    CHECK(english_phrases("to; a; the") == Phrases({"to", "a", "the"}));
    CHECK(english_phrase("  To   Live ") == "live" && english_phrase("live, die").empty() && english_phrase("").empty());

    const auto one = [](const char* gloss){ return wty_gloss("div", gloss); };
    json bank = json::array({
        // Tagged as slang, or for some countries only
        wty_word("can", "n masc col", "n", "dog"),
        wty_word("firulais", "n masc \U0001F1F2\U0001F1FD", "n", "dog"),
        wty_word("perro", "n masc", "n", "dog"),
        // The meaning further down, in its entry or its gloss
        row("dar", "", "v", "v", 0, wty_entry({one("to give"), one("to hand over"), one("to hit, to strike")}), 0),
        wty_word("pegar", "v", "v", "to stick, to hit"),
        wty_word("golpear", "v", "v", "to hit"),
        // The one with more meanings, then the one in more expressions
        wty_word("lecho", "n masc", "n", "bed"),
        row("cama", "", "n fem", "n", 0, wty_entry({one("bed"), one("lair"), one("litter")}), 0),
        wty_word("ave", "intj", "", "hail"),
        row("ave", "", "n fem", "n", 0, wty_entry({one("bird"), one("fowl")}), 0),
        wty_word("salve", "intj", "", "hail"),
        wty_word("granizo", "n masc", "n", "hail"),
        wty_word("ave de paso", "n fem", "n", "bird of passage"),
        wty_word("ave de rapi\u00f1a", "n fem", "n", "bird of prey"),
        wty_word("caer granizo", "v", "v", "to fall as hail stones do in a storm"),
        // Two entries of one word stay together
        wty_word("trabajo", "n masc", "n", "work"),
        wty_word("obra", "n fem", "n", "work"),
        wty_word("trabajo", "n masc", "n", "a piece, work"),
        // The same phrase twice in one entry
        row("grande", "", "adj", "adj", 0, wty_entry({one("big, large"), one("large; big")}), 0),
    });
    bank.push_back(wty_word("red", "n fem", "n", "net, red"));
    for (const char* word : {"rojo", "colorado", "rubro", "grana", "encarnado", "bermejo"})
        bank.push_back(wty_word(word, "adj", "adj", "red"));
    bank.push_back(wty_form("redes", "np", "red", "plural"));
    bank.push_back(wty_word("malla", "n fem", "n", "redes"));
    for (int i = 0; i < 12; ++i) bank.push_back(wty_word(std::format("cosa{}", i).c_str(), "n fem", "n", "thing"));
    const fs::path zip = folder / "english.zip", file = folder / "english.kdict";
    write_file(zip, make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 3})", false},
                              {"term_bank_1.json", bank.dump(), true}}));
    import_dictionary(zip, file, Language::Spanish);
    const Dictionary dictionary(file);
    CHECK(dictionary.has_english() && !lacks_english(Language::Spanish, dictionary));

    const auto find = [&](const char* text){ return look_up_in(dictionary, text, false, Language::Spanish); };
    const auto words = [&](const char* text){ return described(find(text)); };
    CHECK(words("dog") == "perro can firulais");
    CHECK(words("hit") == "golpear pegar dar");
    CHECK(words("bed") == "cama lecho");
    // The expressions with ave are about the bird: they don't put it before
    // the word for what falls in one
    CHECK(words("hail") == "granizo ave salve");
    CHECK(words("work") == "trabajo trabajo obra");
    CHECK(words("large") == "grande" && dictionary.find_english("big").size() == 1);
    // Where in its entry each is, and whether that's its word's biggest
    const auto places = [&](const char* phrase){
        std::string text;
        for (const EnglishMatch& match : dictionary.find_english(phrase))
            text += std::format("{}{}{} ", match.row.term, match.position, match.main_entry ? "*" : "");
        return text;
    };
    CHECK(places("hit") == "golpear0* pegar1* dar2* " && places("large") == "grande1* ");
    CHECK(places("hail") == "granizo0* ave0 salve0* " && places("bird") == "ave0* ");
    // Whole phrases only, and none that's an explanation
    CHECK(words("bird") == "ave" && words("bird of prey") == "ave de rapi\u00f1a" && words("prey").empty());
    CHECK(dictionary.find_english("fall as hail stones do in a storm").empty());
    // At most 10 words
    CHECK(find("thing").entries.size() == 10 && words("thing").starts_with("cosa0 cosa1 "));

    // One that's also Spanish: that first, then at most 5 that mean it,
    // marked, and none twice. "red" means red here too.
    WordLookup both = find("Red");
    CHECK(described(both) == "red rojo colorado rubro grana encarnado" && both.matched == "Red");
    for (size_t i = 0; i < both.entries.size(); ++i) CHECK(both.entries[i].by_meaning == (i > 0));
    // From a form of a Spanish word too: redes and nets are both that
    CHECK(words("redes") == "red malla" && find("redes").entries[1].by_meaning);
    // Not in a selection
    both = look_up_in(dictionary, "red", true, Language::Spanish);
    CHECK(described(both) == "red" && !both.entries[0].by_meaning);

    // Cut short in a list, as a damaged file could be
    const std::string bytes = read_file(file);
    write_file(folder / "english_half.kdict", bytes.substr(0, bytes.size() - 5));
    CHECK(THROWS(Dictionary(folder / "english_half.kdict")));
    // A dictionary with nothing to list still says it has been looked for
    write_file(zip, make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 3})", false}, {"term_bank_1.json", "[]", false}}));
    import_dictionary(zip, file, Language::Spanish);
    CHECK(Dictionary(file).has_english() && Dictionary(file).find_english("dog").empty());
}

// A frequency dictionary shaped like JPDBv2㋕, in two banks, with a pitch
// accent row among them that isn't a frequency
static void test_frequencies(const fs::path& folder){
    const json index = {{"title", "JPDBv2㋕"}, {"revision", "JPDB v2.2 Frequency Kana 2024-10-13"}, {"format", 3},
                        {"author", "jpdb, Kuuube, Gecko"}, {"frequencyMode", "rank-based"}};
    const json bank1 = json::parse(R"([
        ["の", "freq", {"value": 1, "displayValue": "1㋕"}],
        ["読む", "freq", {"reading": "よむ", "frequency": {"value": 312, "displayValue": "312"}}],
        ["仮名", "freq", {"reading": "かな", "frequency": {"value": 24501, "displayValue": "24501㋕"}}],
        ["読む", "freq", {"reading": "よむ", "frequency": {"value": 19896, "displayValue": "19896㋕"}}],
        ["読む", "pitch", {"reading": "よむ", "pitches": [{"position": 1}]}]
    ])");
    const json bank2 = json::parse(R"([
        ["よむ", "freq", {"value": 19896, "displayValue": "19896㋕"}],
        ["仮名", "freq", {"reading": "かな", "frequency": {"value": 34143, "displayValue": "34143"}}],
        ["仮名", "freq", {"reading": "かめい", "frequency": 82902}],
        ["猫", "freq", 1500],
        ["犬", "freq", "very common"]
    ])");
    const fs::path zip = folder / "frequencies.zip";
    write_file(zip, make_zip({{"index.json", index.dump(), false}, {"term_meta_bank_2.json", bank2.dump(), true},
                              {"term_meta_bank_1.json", bank1.dump(), true}}));
    const fs::path file = folder / "made" / "test.kfreq";
    const FrequencyInfo info = import_frequencies(zip, file);
    CHECK(info.title == "JPDBv2㋕" && info.revision == "JPDB v2.2 Frequency Kana 2024-10-13");
    CHECK(!fs::exists(file.string() + ".part"));

    const FrequencyList list(file);
    CHECK(list.info().title == "JPDBv2㋕" && list.info().author == "jpdb, Kuuube, Gecko");
    CHECK(list.size() == 9);
    // As Yomitan shows them, in the dictionary's order
    using Shown = std::vector<std::string>;
    CHECK(list.find("読む", "よむ") == Shown({"312", "19896㋕"}));
    CHECK(list.find("よむ", "よむ") == Shown({"19896㋕"}));
    CHECK(list.find("よむ", "") == Shown({"19896㋕"}));
    CHECK(list.find("仮名", "かな") == Shown({"24501㋕", "34143"}));
    CHECK(list.find("仮名", "かめい") == Shown({"82902"}));
    CHECK(list.find("猫", "ねこ") == Shown({"1500"}));
    CHECK(list.find("犬", "いぬ") == Shown({"very common"}));
    CHECK(list.find("読む", "どく").empty());
    CHECK(list.find("書く", "かく").empty());
    CHECK(list.find("", "").empty());

    // On entries, for each one's first form
    std::vector<WordEntry> entries(3);
    entries[0].forms = {{"読む", "よむ"}, {"讀む", "よむ"}};
    entries[1].forms = {{"", "の"}};
    entries[2].forms = {{"書く", "かく"}};
    add_frequencies(list, entries);
    CHECK(entries[0].frequency_source == "JPDBv2㋕" && entries[0].frequencies == Shown({"312", "19896㋕"}));
    CHECK(entries[1].frequencies == Shown({"1㋕"}));
    CHECK(entries[2].frequencies.empty() && entries[2].frequency_source.empty());

    // Not one, or damaged
    write_file(folder / "no_freq.zip", make_zip({{"index.json", index.dump(), false}}));
    CHECK(THROWS(import_frequencies(folder / "no_freq.zip", folder / "made" / "none.kfreq")));
    CHECK(THROWS(import_frequencies(make_dictionary_zip(folder), folder / "made" / "none.kfreq")));
    std::string bytes = read_file(file);
    write_file(folder / "cut.kfreq", bytes.substr(0, bytes.size() - 10));
    CHECK(THROWS(FrequencyList(folder / "cut.kfreq")));
    CHECK(THROWS(FrequencyList(folder / "made" / "test.kdict")));
    CHECK(THROWS(FrequencyList(folder / "missing.kfreq")));
}

// The Spanish frequency list: its CSV, each language's own list, and what it
// does to the order of words found by an English one
static void test_spanish_frequencies(const fs::path& folder){
    const fs::path csv = folder / "frequency.csv", file = folder / "made" / "es.kfreq";
    FrequencyInfo source;
    source.title = "Subtitles";
    const auto import = [&](const std::string& text){
        write_file(csv, text);
        return import_frequency_csv(csv, file, source);
    };
    const FrequencyInfo info = import("count,spanish,pos,flags,usage\n"
                                      "90,de,prep,,90:de\n"
                                      "80,poder,v,,\n"
                                      "70,\"a, \"\"b\"\"\",none,NOUSAGE,\"70:a|\n1:b\"\r\n"
                                      "60,poder,n,DUPLICATE,60:poder\n"
                                      "50,,none,NOUSAGE,\n"
                                      "40,EE. UU.,prop,,40:ee.uu.\n"
                                      "30,perro,n,,30:perro");
    CHECK(info.title == "Subtitles" && info.converted > 1700000000 && !fs::exists(file.string() + ".part"));
    {
        using Shown = std::vector<std::string>;
        const FrequencyList list(file);
        CHECK(list.size() == 5 && list.find("de", "") == Shown({"1"}));
        // Its first place, and the ones after keep theirs
        CHECK(list.find("poder", "") == Shown({"2"}) && list.rank("poder") == 2);
        CHECK(list.rank("a, \"b\"") == 3 && list.rank("EE. UU.") == 6 && list.rank("perro") == 7);
        CHECK(!list.rank("gato") && !list.rank(""));
        std::vector<WordEntry> entries(2);
        entries[0].forms = {{"perro", ""}};
        entries[1].forms = {{"gato", ""}};
        add_frequencies(list, entries);
        CHECK(entries[0].frequency_source == "Subtitles" && entries[0].frequencies == Shown({"7"}));
        CHECK(entries[1].frequencies.empty() && entries[1].frequency_source.empty());
    }
    // With a mark for Windows programs, as Excel saves one
    import("\xEF\xBB\xBFspanish,count\nhola,3\n");
    CHECK(FrequencyList(file).rank("hola") == 1);
    // Not such a list, or a damaged one. The one there was stays.
    CHECK(THROWS(import("")));
    CHECK(THROWS(import("404: Not Found")));
    CHECK(THROWS(import("count,word\n3,hola\n")));
    CHECK(THROWS(import("count,spanish\n")));
    CHECK(THROWS(import("count,spanish\n3,hola\n2\n")));
    CHECK(THROWS(import("count,spanish\n3,hola\n2,\"per")));
    CHECK(THROWS(import_frequency_csv(folder / "none.csv", file, source)));
    write_file(csv, "count,spanish\n3,hola\n");
    std::stop_source stop;
    stop.request_stop();
    CHECK(THROWS(import_frequency_csv(csv, file, source, stop.get_token())));
    CHECK(FrequencyList(file).rank("hola") == 1);

    // The order of words found by an English one, without the list and with it
    const json bank = json::array({
        wty_word("s\u00ed", "adv", "", "yes, indeed, truly"),
        row("s\u00ed", "", "intj", "", 0, wty_entry({wty_gloss("div", "hello")}), 0),
        wty_word("jelo", "intj", "", "hello"),
        wty_word("hola", "intj", "", "hello"),
        wty_word("quiubo", "intj col", "", "hello"),
        row("s\u00ed", "", "n", "n", 0, wty_entry({wty_gloss("div", "yes"), wty_gloss("div", "consent"), wty_gloss("div", "aye")}), 0),
        wty_word("empero", "conj", "", "however"),
        wty_word("sin embargo", "adv", "", "however"),
        wty_word("house", "n masc", "n", "house music"),
        wty_word("morada", "n fem", "n", "house"),
        wty_word("casa", "n fem", "n", "house"),
    });
    const fs::path zip = folder / "ranked.zip", dictionary_file = folder / "ranked.kdict";
    write_file(zip, make_zip({{"index.json", R"({"title": "T", "revision": "1", "format": 3})", false},
                              {"term_bank_1.json", bank.dump(), true}}));
    import_dictionary(zip, dictionary_file, Language::Spanish);
    const Dictionary dictionary(dictionary_file);
    // s\u00ed is the commonest, but hello isn't what it mostly means; quiubo is
    // slang; and empero is there, but further down than any expression is
    // taken to be
    std::string words = "spanish\ns\u00ed\nquiubo\nhola\ncasa\n";
    for (int i = 0; i < 12000; ++i) words += std::format("palabra{}\n", i);
    import(words + "empero\nmorada\njelo\n");
    const FrequencyList list(file);
    const auto find = [&](const char* text, const FrequencyList* frequencies){
        return described(look_up_in(dictionary, text, false, Language::Spanish, frequencies));
    };
    CHECK(find("hello", nullptr) == "s\u00ed jelo hola quiubo");
    CHECK(find("hello", &list) == "hola s\u00ed quiubo jelo");
    CHECK(find("however", nullptr) == "empero sin embargo" && find("however", &list) == "sin embargo empero");
    CHECK(find("house", nullptr) == "house morada casa" && find("house", &list) == "house casa morada");
    // It doesn't touch what's found as Spanish
    CHECK(find("s\u00ed", nullptr) == find("s\u00ed", &list));

    // Each language's own, in the app's folder: this test's, not the user's
#ifdef _WIN32
    _putenv_s("LOCALAPPDATA", folder.string().c_str());
#else
    setenv("XDG_DATA_HOME", folder.c_str(), 1);
#endif
    const fs::path japanese = frequency_path(Language::Japanese), spanish = frequency_path(Language::Spanish);
    CHECK(japanese == folder / "Kodama" / "dictionary" / "frequencies.kfreq");
    CHECK(spanish == folder / "Kodama" / "dictionary" / "frequencies-es.kfreq");
    if (japanese.parent_path().parent_path().parent_path() != folder) return;
    fs::create_directories(japanese.parent_path());
    fs::copy_file(folder / "made" / "test.kfreq", japanese, fs::copy_options::overwrite_existing);
    reload_frequencies();
    CHECK(current_frequencies(Language::Japanese) && !current_frequencies(Language::Spanish));
    fs::copy_file(file, spanish, fs::copy_options::overwrite_existing);
    reload_frequencies();
    CHECK(current_frequencies(Language::Japanese)->info().title == "JPDBv2\u32d5");
    CHECK(current_frequencies(Language::Spanish)->info().title == "Subtitles");
    CHECK(current_frequencies(Language::Japanese)->find("猫", "ねこ") == std::vector<std::string>({"1500"}));

    // On a lookup, for the words found either way
    fs::copy_file(dictionary_file, updated_dictionary_path(Language::Spanish), fs::copy_options::overwrite_existing);
    reload_dictionary();
    const WordLookup found = look_up_word("house", false, Language::Spanish);
    CHECK(described(found) == "house casa morada" && found.entries[0].frequencies.empty());
    CHECK(found.entries.size() == 3 && found.entries[1].frequency_source == "Subtitles"
          && found.entries[1].frequencies == std::vector<std::string>({"4"}));

    // Deleting one leaves the other
    delete_frequencies(Language::Spanish);
    CHECK(!fs::exists(spanish) && !current_frequencies(Language::Spanish) && current_frequencies(Language::Japanese));
    CHECK(described(look_up_word("house", false, Language::Spanish)) == "house morada casa");
}

// Pitch accents on entries, from a small accents.txt like Kanjium's
static void test_pitch_accents(const fs::path& folder){
    write_file(folder / "accents.txt", "悩む\tなやむ\t2\n"
                                       "かさかさ\t\t(副)1,(形動)0\n"
                                       "舐める\tなめる\t2\n"
                                       "乙\tきのと\t0\n"
                                       "何\tなに\t(名)1,(代)1,0\n");
    const fs::path file = folder / "made" / "test.kpitch";
    PitchInfo source;
    source.title = "Kanjium";
    import_pitch_accents(folder / "accents.txt", file, source);
    const PitchAccents list(file);

    using Accents = std::vector<PitchAccent>;
    std::vector<WordEntry> entries(6);
    entries[0].forms = {{"悩む", "なやむ"}};
    entries[1].forms = {{"", "かさかさ"}};
    // The list knows it by its second spelling
    entries[2].forms = {{"嘗める", "なめる"}, {"舐める", "なめる"}};
    // But not by another reading
    entries[3].forms = {{"乙", "おつ"}, {"乙", "きのと"}};
    entries[4].forms = {{"書く", "かく"}};
    // Merged
    entries[5].forms = {{"何", "なに"}};
    add_pitch_accents(list, entries);
    CHECK(entries[0].pitch_source == "Kanjium" && entries[0].pitch_accents == Accents({{2, {}}}));
    CHECK(entries[1].pitch_accents == Accents({{1, {"副"}}, {0, {"形動"}}}));
    CHECK(entries[2].pitch_accents == Accents({{2, {}}}));
    CHECK(entries[3].pitch_accents.empty() && entries[3].pitch_source.empty());
    CHECK(entries[4].pitch_accents.empty() && entries[4].pitch_source.empty());
    CHECK(entries[5].pitch_accents == Accents({{1, {"名", "代"}}, {0, {"代"}}}));
}

// How 癖 is read in compounds, from ones like Jitendex's
static void test_compound_readings(const fs::path& folder){
    const json noun = entry({"noun"}, {{"something"}});
    const json rows = json::array({
        row("癖", "くせ", "★", "", 200, noun, 1),
        row("癖", "へき", "★", "", 99, noun, 1),
        // Read another way, or a phrase: neither says anything of くせ
        row("潔癖", "けっぺき", "★", "", 200, noun, 2),
        row("その癖", "そのくせ", "", "", 0, noun, 3),
        row("悪い癖", "わるいくせ", "", "", 0, noun, 4),
        row("爪を噛む癖", "つめをかむくせ", "", "", 0, noun, 5),
        row("一癖", "ひとくせ", "", "", 0, noun, 6),
        // Read both ways, so no example of either
        row("手癖", "てくせ", "★", "", 300, noun, 7),
        row("手癖", "てぐせ", "★", "", 300, noun, 7),
        row("寝癖", "ねぐせ", "★", "", 100, noun, 8),
        row("口癖", "くちぐせ", "★", "", 200, noun, 9),
        row("怠け癖", "なまけぐせ", "", "", 0, noun, 10),
        // Two spellings of one word: one example
        row("サボり癖", "サボりぐせ", "", "", 5, noun, 11),
        row("さぼり癖", "さぼりぐせ", "", "", 4, noun, 11),
        // Voiced in only two, and in fewer than half
        row("風", "かぜ", "★", "", 200, noun, 20),
        row("甲風", "こうがぜ", "", "", 0, noun, 21),
        row("乙風", "おつがぜ", "", "", 0, noun, 22),
        row("手", "て", "★", "", 200, noun, 30),
        row("甲手", "こうで", "", "", 0, noun, 31), row("乙手", "おつで", "", "", 0, noun, 32),
        row("丙手", "へいで", "", "", 0, noun, 33), row("丁手", "ていて", "", "", 0, noun, 34),
        row("戊手", "ぼて", "", "", 0, noun, 35), row("己手", "きて", "", "", 0, noun, 36),
        row("庚手", "こうて", "", "", 0, noun, 37),
        // What can come before it
        row("ビビる", "", "", "v5", 0, entry({"5-dan"}, {{"to be scared"}}), 40),
        row("食べる", "たべる", "★", "v1", 200, entry({"1-dan"}, {{"to eat"}}), 41),
        row("悪い", "わるい", "★", "adj-i", 200, entry({"adjective"}, {{"bad"}}), 42),
        row("俺", "おれ", "★", "", 200, entry({"pronoun"}, {{"I"}}), 43),
        row("今日", "きょう", "★", "", 200, entry({"noun", "adverb"}, {{"today"}}), 44),
        row("一", "いち", "★", "", 200, entry({"numeric"}, {{"one"}}), 45),
        row("の", "", "★", "", 200, entry({"particle"}, {{"of"}}), 46),
        row("は", "", "★", "", 200, entry({"particle"}, {{"topic"}}), 47),
        row("余り", "あまり", "★", "", 200, entry({"noun", "adverb"}, {{"not very"}}), 48),
        row("余る", "あまる", "★", "v5", 200, entry({"5-dan"}, {{"to be left over"}}), 49),
        row("嘘", "うそ", "★", "", 200, noun, 50),
        row("口", "くち", "★", "", 200, noun, 51),
    });
    const json index = {{"title", "Compounds"}, {"revision", "1"}, {"format", 3}};
    const fs::path zip = folder / "compounds.zip", file = folder / "compounds.kdict";
    write_file(zip, make_zip({{"index.json", index.dump(), false}, {"term_bank_1.json", rows.dump(), true}}));
    import_dictionary(zip, file, Language::Japanese);
    const Dictionary dictionary(file);

    CHECK(dictionary.find_ending("い癖").size() == 1 && dictionary.find_ending("い癖")[0].term == "悪い癖");
    // Not the word itself, nor what's only read that way
    CHECK(dictionary.find_ending("寝癖").empty() && dictionary.find_ending("くせ").empty());
    CHECK(dictionary.find_ending("").empty());

    // The best known first
    const CompoundReading kuse{.reading = "ぐせ", .examples = {"口癖", "寝癖", "サボり癖"}};
    CHECK(compound_reading(dictionary, "癖", "くせ") == kuse);
    // Can't be voiced, or is from another language
    CHECK(compound_reading(dictionary, "癖", "あせ").empty() && compound_reading(dictionary, "癖", "クセ").empty());
    CHECK(compound_reading(dictionary, "風", "かぜ").empty() && compound_reading(dictionary, "手", "て").empty());

    // A noun or a verb's stem before it, and nothing else
    for (const char* before : {"俺はビビり", "食べ", "嘘"}) CHECK(can_start_compound(dictionary, before));
    for (const char* before : {"", "悪い", "俺", "俺の", "今日", "一", "食べて", "食べる", "あまり", "嘘。", "嘘 "})
        CHECK(!can_start_compound(dictionary, before));

    const auto compounds = [&](std::string_view before, std::string_view text){
        WordLookup found = look_up_in(dictionary, text, true);
        add_compound_readings(dictionary, before, found);
        return found.entries.empty() ? CompoundReading{} : found.entries.front().compound;
    };
    CHECK(compounds("どうにも俺はビビり", "癖があるので") == kuse);
    CHECK(compounds("俺の", "癖").empty() && compounds("", "癖").empty());
    // The dictionary has the compound: 口癖 is voiced, and so may 手癖 be
    CHECK(compounds("俺の口", "癖") == kuse && compounds("手", "癖") == kuse);
    // Looked up by its reading, so it was written as it's said
    CHECK(compounds("嘘", "くせ").empty());
}

int main(){
    const fs::path folder = fs::temp_directory_path() / std::format("kodama_dictionary_test_{}",
        std::chrono::steady_clock::now().time_since_epoch().count());
    fs::create_directories(folder);
    try {
        test_zip(folder);
        test_import(folder);
        test_old_layout(folder);
        test_lookup(folder);
        test_age();
        test_spanish(folder);
        test_english(folder);
        test_frequencies(folder);
        test_spanish_frequencies(folder);
        test_pitch_accents(folder);
        test_compound_readings(folder);
    } catch (const std::exception& e){
        std::fprintf(stderr, "Threw: %s\n", e.what());
        ++failures;
    }
    fs::remove_all(folder);
    if (failures == 0) std::puts("All dictionary tests passed");
    return failures;
}
