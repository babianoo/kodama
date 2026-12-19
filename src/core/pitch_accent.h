#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Where a word's pitch drops, from Kanjium's list of pitch accents
// (github.com/mifunetoshiro/kanjium, data/source_files/raw/accents.txt,
// CC BY-SA 4.0), which the app ships with, converted at build time
// (tools/make_pitch_accents.cpp).
//
// An accent is the mora after which the pitch falls, its downstep:
//   0  heiban: low, then high to the end and on into a particle after it
//      (さかな [0]: さ low, かな high, が high)
//   1  atamadaka: high on the first mora, low from the second
//   n  nakadaka (n < morae) or odaka (n == morae): low on the first, high
//      up to the nth, low after it, and a particle after it low too
//
// accents.txt has a line a word: the word, its reading (empty when the
// word is kana), and its accents, e.g.
//   悩む	なやむ	2
//   １０月	じゅうがつ	4,0
//   かさかさ		(副)1,(形動)0
// A part of speech in brackets is for the accents after it, up to the next
// one: "(名)2,(代)2,0" is 2 as a noun, 2 or 0 as a pronoun. Several are
// separated by ';', e.g. "(名;形動)0".
//
// The file the app reads is that, sorted:
//   "KPITCH\0\0", u32 version, u32 size of the metadata, the metadata as
//   JSON (a PitchInfo's fields), u64 size of the rows unpacked, then the
//   rows deflated with zlib: one per line, "term\treading\taccents\n",
//   sorted by term and otherwise in accents.txt's order, with accents
//   written as accents.txt has them. reading is empty for a kana word.
// About 1 MB, read whole when it's opened.

struct PitchAccent {
    // The mora after which the pitch falls, 0 for none
    int downstep = 0;
    // What the word is when it's said this way, as accents.txt writes it,
    // e.g. {"副"} or {"名", "形動"}. Empty for any.
    std::vector<std::string> parts_of_speech;

    bool operator==(const PitchAccent&) const = default;
};

struct PitchInfo {
    // e.g. "Kanjium", what's credited for the accents
    std::string title;
    // Kanjium's commit the list is from
    std::string revision;
    std::string url;
    std::string attribution;
    // When the file was made, in seconds since 1970
    std::int64_t converted = 0;
};

class PitchAccents {
public:
    // Reads the file. Throws std::runtime_error if it can't be read or
    // isn't a pitch accent file of this version.
    explicit PitchAccents(const std::filesystem::path& file);

    PitchAccents(const PitchAccents&) = delete;
    PitchAccents& operator=(const PitchAccents&) = delete;

    const PitchInfo& info() const { return info_; }
    // How many rows: words, with a row for each of their readings
    size_t size() const { return starts.size(); }

    // term's accents when read as reading, in the list's order, e.g. {2}
    // for 悩む / なやむ. A word written in kana is its own reading, so
    // reading can be empty for one. Katakana and hiragana count as the
    // same, since the list writes some readings in each (さんディー for
    // ３Ｄ). Empty if the list doesn't have it. Safe from any thread.
    std::vector<PitchAccent> find(std::string_view term, std::string_view reading) const;

private:
    PitchInfo info_;
    std::string rows;
    // Where each row starts in rows
    std::vector<std::uint32_t> starts;

    std::string_view term_at(size_t i) const;
};

// Accents as accents.txt writes them, e.g. "(名)2,(代)2,0". nullopt if
// they aren't written that way, or there are none.
std::optional<std::vector<PitchAccent>> parse_pitch_accents(std::string_view text);

// How many accents a conversion kept and dropped
struct PitchImport {
    PitchInfo info;
    size_t rows = 0;
    // Lines that aren't word, reading and accents as above
    size_t bad_lines = 0;
    // Accents past the word's last mora, which can't be drawn
    size_t dropped_accents = 0;
};

// Makes a pitch accent file from Kanjium's accents.txt, with source's
// title, revision, url and attribution, replacing file in one step
// (write_file_atomically()). Throws std::runtime_error if accents_txt
// can't be read or has no accents in it, or file can't be written.
PitchImport import_pitch_accents(const std::filesystem::path& accents_txt, const std::filesystem::path& file,
                                 const PitchInfo& source);

// ---- Morae ----

// A reading's morae, e.g. {"しゅ", "っ", "ちょ", "う"} for しゅっちょう: a
// small ゃゅょぁぃぅぇぉゎ (or its katakana) belongs to the kana before it,
// so ディー is {"ディ", "ー"}, while っ, ん and ー are morae of their own.
// Anything else, kana or not, is a mora a code point.
std::vector<std::string> split_morae(std::string_view reading);

// Whether each mora of a word of morae morae is said high with this
// downstep, and last, one more for a particle after it, e.g. for 3 morae:
//   0  {L, H, H, H}      1  {H, L, L, L}
//   2  {L, H, L, L}      3  {L, H, H, L}
// Empty if downstep is below 0 or past the last mora, or morae is 0.
std::vector<bool> pitch_pattern(size_t morae, int downstep);

// accents with those of the same downstep made one, in the order each
// downstep first comes, their parts of speech together; one with none
// stays with none, as it's for any. So "(名)2,(代)2,0" is 2 as a noun or
// pronoun, then 0 as a pronoun.
std::vector<PitchAccent> merge_pitch_accents(const std::vector<PitchAccent>& accents);

// Where reading's pitch falls, as Japanese dictionaries mark it: a ＼
// after the mora it falls after, e.g. なや＼む for 2 and は＼し for 1.
// reading as it is for 0, or for a downstep past its last mora.
inline constexpr const char* PITCH_DROP_MARK = "＼";
std::string marked_reading(std::string_view reading, int downstep);

// ---- The app's pitch accents ----

inline constexpr const char* PITCH_FILE_NAME = "pitch_accents.kpitch";

// The one shipped with the app: next to the program, or, installed the
// Unix way with the program in bin, in share/kodama beside that. The first
// of those there is, or the first if there's neither. Throws
// std::runtime_error if the program's folder can't be found.
std::filesystem::path shipped_pitch_path();

// The shipped list, opened the first time it's asked for. nullptr if
// there's none or it can't be read: words are then shown without their
// accents. Safe from any thread.
std::shared_ptr<const PitchAccents> current_pitch_accents();
