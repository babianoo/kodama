#include "core/pitch_accent.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <system_error>

// JSON
#include <nlohmann/json.hpp>
// zlib
#include <zlib.h>

#include "core/atomic_write.h"
#include "core/config_dir.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

static constexpr char MAGIC[8] = {'K', 'P', 'I', 'T', 'C', 'H', 0, 0};
static constexpr std::uint32_t VERSION = 1;
// More than the list unpacks to, so a damaged size can't make it allocate
// gigabytes
static constexpr std::uint64_t MAX_ROWS_SIZE = 1ull << 28;
// Past any word's last mora: Kanjium's longest is 16
static constexpr int MAX_DOWNSTEP = 99;

static void put_u32(std::string& to, std::uint32_t n){
    for (int shift = 0; shift < 32; shift += 8) to += static_cast<char>(n >> shift & 0xFF);
}

static void put_u64(std::string& to, std::uint64_t n){
    for (int shift = 0; shift < 64; shift += 8) to += static_cast<char>(n >> shift & 0xFF);
}

static std::uint64_t get_le(std::string_view from, size_t at, int bytes){
    std::uint64_t n = 0;
    for (int i = 0; i < bytes; ++i) n |= static_cast<std::uint64_t>(static_cast<unsigned char>(from[at + i])) << (8 * i);
    return n;
}

// ---- UTF-8 ----

// The code point at text[at], moving at past it. A byte that doesn't start
// a whole UTF-8 sequence is taken as a code point of its own, so broken
// text still moves on.
static char32_t next_code_point(std::string_view text, size_t& at){
    const auto byte = [&](size_t i){ return static_cast<unsigned char>(text[i]); };
    const unsigned char first = byte(at);
    size_t length = first < 0x80 ? 1 : (first >> 5) == 0x6 ? 2 : (first >> 4) == 0xE ? 3 : (first >> 3) == 0x1E ? 4 : 0;
    if (length == 0 || at + length > text.size()){
        ++at;
        return first;
    }
    char32_t c = length == 1 ? first : first & (0x7F >> length);
    for (size_t i = 1; i < length; ++i){
        if ((byte(at + i) & 0xC0) != 0x80){
            ++at;
            return first;
        }
        c = c << 6 | (byte(at + i) & 0x3F);
    }
    at += length;
    return c;
}

static void append_utf8(std::string& to, char32_t c){
    if (c < 0x80){
        to += static_cast<char>(c);
    } else if (c < 0x800){
        to += static_cast<char>(0xC0 | c >> 6);
        to += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000){
        to += static_cast<char>(0xE0 | c >> 12);
        to += static_cast<char>(0x80 | (c >> 6 & 0x3F));
        to += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        to += static_cast<char>(0xF0 | c >> 18);
        to += static_cast<char>(0x80 | (c >> 12 & 0x3F));
        to += static_cast<char>(0x80 | (c >> 6 & 0x3F));
        to += static_cast<char>(0x80 | (c & 0x3F));
    }
}

// text with its katakana as hiragana, ァ to ヶ, so readings written either
// way compare the same
static std::string as_hiragana(std::string_view text){
    std::string out;
    out.reserve(text.size());
    for (size_t at = 0; at < text.size();){
        char32_t c = next_code_point(text, at);
        if (c >= 0x30A1 && c <= 0x30F6) c -= 0x60;
        append_utf8(out, c);
    }
    return out;
}

// ---- Accents as accents.txt writes them ----

std::optional<std::vector<PitchAccent>> parse_pitch_accents(std::string_view text){
    std::vector<PitchAccent> accents;
    std::vector<std::string> parts_of_speech;
    size_t at = 0;
    while (true){
        if (at < text.size() && text[at] == '('){
            const size_t close = text.find(')', at);
            if (close == std::string_view::npos) return std::nullopt;
            parts_of_speech.clear();
            std::string_view tags = text.substr(at + 1, close - at - 1);
            while (true){
                const size_t semicolon = tags.find(';');
                const std::string_view tag = tags.substr(0, semicolon);
                if (tag.empty() || tag.find_first_of("(),") != std::string_view::npos) return std::nullopt;
                parts_of_speech.emplace_back(tag);
                if (semicolon == std::string_view::npos) break;
                tags.remove_prefix(semicolon + 1);
            }
            at = close + 1;
        }
        int downstep = -1;
        const auto [end, error] = std::from_chars(text.data() + at, text.data() + text.size(), downstep);
        if (error != std::errc() || downstep < 0 || downstep > MAX_DOWNSTEP) return std::nullopt;
        accents.push_back({downstep, parts_of_speech});
        at = static_cast<size_t>(end - text.data());
        if (at == text.size()) return accents;
        if (text[at] != ',') return std::nullopt;
        ++at;
    }
}

// accents written back the way parse_pitch_accents() reads them, a part of
// speech only where it changes, e.g. "(名)2,(代)2,0"
static std::string format_pitch_accents(const std::vector<PitchAccent>& accents){
    std::string text;
    const std::vector<std::string>* last = nullptr;
    for (const PitchAccent& accent : accents){
        if (!text.empty()) text += ',';
        if (!accent.parts_of_speech.empty() && (!last || *last != accent.parts_of_speech)){
            text += '(';
            for (size_t i = 0; i < accent.parts_of_speech.size(); ++i){
                if (i > 0) text += ';';
                text += accent.parts_of_speech[i];
            }
            text += ')';
        }
        last = &accent.parts_of_speech;
        text += std::to_string(accent.downstep);
    }
    return text;
}

// ---- Morae ----

static bool is_small_kana(char32_t c){
    switch (c){
    // ぁぃぅぇぉ ゃゅょ ゎ, and the same in katakana
    case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049:
    case 0x3083: case 0x3085: case 0x3087: case 0x308E:
    case 0x30A1: case 0x30A3: case 0x30A5: case 0x30A7: case 0x30A9:
    case 0x30E3: case 0x30E5: case 0x30E7: case 0x30EE:
        return true;
    default:
        return false;
    }
}

std::vector<std::string> split_morae(std::string_view reading){
    std::vector<std::string> morae;
    for (size_t at = 0; at < reading.size();){
        const size_t start = at;
        const char32_t c = next_code_point(reading, at);
        // To the kana before it, unless it's the first
        if (is_small_kana(c) && !morae.empty()) morae.back() += reading.substr(start, at - start);
        else morae.emplace_back(reading.substr(start, at - start));
    }
    return morae;
}

std::vector<bool> pitch_pattern(size_t morae, int downstep){
    if (morae == 0 || downstep < 0 || static_cast<size_t>(downstep) > morae) return {};
    std::vector<bool> high(morae + 1);
    for (size_t i = 0; i <= morae; ++i){
        if (downstep == 0) high[i] = i > 0;
        else if (downstep == 1) high[i] = i == 0;
        else high[i] = i > 0 && i < static_cast<size_t>(downstep);
    }
    return high;
}

std::vector<PitchAccent> merge_pitch_accents(const std::vector<PitchAccent>& accents){
    std::vector<PitchAccent> merged;
    for (const PitchAccent& accent : accents){
        const auto same = std::ranges::find(merged, accent.downstep, &PitchAccent::downstep);
        if (same == merged.end()){
            merged.push_back(accent);
            continue;
        }
        // For any already, or now
        if (same->parts_of_speech.empty()) continue;
        if (accent.parts_of_speech.empty()){
            same->parts_of_speech.clear();
            continue;
        }
        for (const std::string& part : accent.parts_of_speech)
            if (std::ranges::find(same->parts_of_speech, part) == same->parts_of_speech.end())
                same->parts_of_speech.push_back(part);
    }
    return merged;
}

std::string marked_reading(std::string_view reading, int downstep){
    const std::vector<std::string> morae = split_morae(reading);
    if (downstep <= 0 || static_cast<size_t>(downstep) > morae.size()) return std::string(reading);
    std::string marked;
    for (size_t i = 0; i < morae.size(); ++i){
        marked += morae[i];
        if (i + 1 == static_cast<size_t>(downstep)) marked += PITCH_DROP_MARK;
    }
    return marked;
}

// ---- Reading ----

PitchAccents::PitchAccents(const fs::path& file){
    const std::runtime_error damaged("The pitch accent file is damaged");
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error(std::format("Couldn't open {}", file.string()));
    const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (bytes.size() < 16 || std::memcmp(bytes.data(), MAGIC, sizeof(MAGIC)) != 0)
        throw std::runtime_error(std::format("{} isn't a pitch accent file", file.filename().string()));
    if (get_le(bytes, 8, 4) != VERSION)
        throw std::runtime_error(std::format("{} is a pitch accent file for another version of the app",
                                             file.filename().string()));

    const std::uint64_t meta_size = get_le(bytes, 12, 4);
    if (meta_size > bytes.size() - 16 || bytes.size() - 16 - meta_size < 8) throw damaged;
    const std::string_view meta = std::string_view(bytes).substr(16, meta_size);
    const size_t packed_at = 16 + meta_size + 8;
    const std::uint64_t raw_size = get_le(bytes, 16 + meta_size, 8);
    if (raw_size > MAX_ROWS_SIZE) throw damaged;

    try {
        const json j = json::parse(meta);
        info_.title = j.value("title", "");
        info_.revision = j.value("revision", "");
        info_.url = j.value("url", "");
        info_.attribution = j.value("attribution", "");
        info_.converted = j.value("converted", std::int64_t{0});
    } catch (const json::exception&){
        throw damaged;
    }

    rows.assign(raw_size, '\0');
    uLongf size = static_cast<uLongf>(raw_size);
    if (uncompress(reinterpret_cast<Bytef*>(rows.data()), &size, reinterpret_cast<const Bytef*>(bytes.data() + packed_at),
                   static_cast<uLong>(bytes.size() - packed_at)) != Z_OK || size != raw_size)
        throw damaged;
    if (!rows.empty() && rows.back() != '\n') throw damaged;

    for (size_t at = 0; at < rows.size(); at = rows.find('\n', at) + 1){
        // term, reading and accents: two tabs before the line ends
        const size_t end = rows.find('\n', at), first = rows.find('\t', at);
        if (first >= end || rows.find('\t', first + 1) >= end) throw damaged;
        starts.push_back(static_cast<std::uint32_t>(at));
    }
}

std::string_view PitchAccents::term_at(size_t i) const {
    const size_t at = starts[i];
    return std::string_view(rows).substr(at, rows.find('\t', at) - at);
}

std::vector<PitchAccent> PitchAccents::find(std::string_view term, std::string_view reading) const {
    if (reading.empty()) reading = term;
    const std::string wanted = as_hiragana(reading);
    // Sorted by term, so the term's rows are together
    size_t low = 0, high = starts.size();
    while (low < high){
        const size_t middle = low + (high - low) / 2;
        if (term_at(middle) < term) low = middle + 1;
        else high = middle;
    }

    std::vector<PitchAccent> found;
    for (size_t i = low; i < starts.size() && term_at(i) == term; ++i){
        const size_t reading_at = starts[i] + term.size() + 1;
        const size_t accents_at = rows.find('\t', reading_at) + 1;
        std::string_view row_reading = std::string_view(rows).substr(reading_at, accents_at - 1 - reading_at);
        if (row_reading.empty()) row_reading = term;
        if (as_hiragana(row_reading) != wanted) continue;
        const std::string_view text = std::string_view(rows).substr(accents_at, rows.find('\n', accents_at) - accents_at);
        // Checked when the file was made, so only a damaged one has none
        if (const auto accents = parse_pitch_accents(text)) found.insert(found.end(), accents->begin(), accents->end());
    }
    return found;
}

// ---- Making one ----

namespace {
struct Row {
    std::string term, reading, accents;
};
}

PitchImport import_pitch_accents(const fs::path& accents_txt, const fs::path& file, const PitchInfo& source){
    std::ifstream in(accents_txt, std::ios::binary);
    if (!in) throw std::runtime_error(std::format("Couldn't open {}", accents_txt.string()));
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);

    PitchImport result;
    result.info = source;
    result.info.converted = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    std::vector<Row> kept;
    for (size_t at = 0; at < text.size();){
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string_view line = std::string_view(text).substr(at, end - at);
        at = end + 1;
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty()) continue;

        const size_t first = line.find('\t'), second = line.find('\t', first + 1);
        if (first == std::string_view::npos || first == 0 || second == std::string_view::npos
            || line.find('\t', second + 1) != std::string_view::npos){
            ++result.bad_lines;
            continue;
        }
        const std::string_view term = line.substr(0, first);
        const std::string_view reading = line.substr(first + 1, second - first - 1);
        std::optional<std::vector<PitchAccent>> accents = parse_pitch_accents(line.substr(second + 1));
        if (!accents){
            ++result.bad_lines;
            continue;
        }

        // Only those that fall on or before the last mora
        const size_t morae = split_morae(reading.empty() ? term : reading).size();
        const size_t before = accents->size();
        std::erase_if(*accents, [&](const PitchAccent& accent){
            return static_cast<size_t>(accent.downstep) > morae;
        });
        result.dropped_accents += before - accents->size();
        if (accents->empty()) continue;
        kept.push_back({std::string(term), std::string(reading), format_pitch_accents(*accents)});
    }
    if (kept.empty()) throw std::runtime_error(std::format("{} has no pitch accents in it", accents_txt.string()));
    // A term's rows together, and still in the file's order
    std::ranges::stable_sort(kept, {}, &Row::term);
    result.rows = kept.size();

    std::string raw;
    for (const Row& row : kept) raw += row.term + '\t' + row.reading + '\t' + row.accents + '\n';
    if (raw.size() > MAX_ROWS_SIZE) throw std::runtime_error("The pitch accent list is too big");

    uLongf packed_size = compressBound(static_cast<uLong>(raw.size()));
    std::string packed(packed_size, '\0');
    if (compress2(reinterpret_cast<Bytef*>(packed.data()), &packed_size, reinterpret_cast<const Bytef*>(raw.data()),
                  static_cast<uLong>(raw.size()), Z_BEST_COMPRESSION) != Z_OK)
        throw std::runtime_error("Couldn't compress the pitch accents");
    packed.resize(packed_size);

    const PitchInfo& info = result.info;
    const std::string meta = json{
        {"title", info.title}, {"revision", info.revision}, {"url", info.url},
        {"attribution", info.attribution}, {"converted", info.converted},
    }.dump();
    std::string bytes(MAGIC, sizeof(MAGIC));
    put_u32(bytes, VERSION);
    put_u32(bytes, static_cast<std::uint32_t>(meta.size()));
    bytes += meta;
    put_u64(bytes, raw.size());
    bytes += packed;
    write_file_atomically(file, bytes);
    return result;
}

// ---- The app's pitch accents ----

fs::path shipped_pitch_path(){
    const fs::path program = program_dir();
    const fs::path beside = program / PITCH_FILE_NAME;
    const fs::path shared = program.parent_path() / "share" / "kodama" / PITCH_FILE_NAME;
    std::error_code error;
    if (!fs::exists(beside, error) && fs::exists(shared, error)) return shared;
    return beside;
}

std::shared_ptr<const PitchAccents> current_pitch_accents(){
    static std::mutex mutex;
    static std::shared_ptr<const PitchAccents> current;
    static bool loaded = false;
    const std::lock_guard lock(mutex);
    if (!loaded){
        loaded = true;
        try {
            const fs::path file = shipped_pitch_path();
            std::error_code error;
            if (fs::exists(file, error)) current = std::make_shared<const PitchAccents>(file);
        } catch (const std::exception&){
            // Damaged, from another version, or its folder unknown: as
            // good as not there
            current.reset();
        }
    }
    return current;
}
