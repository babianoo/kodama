#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/language.h"

// A line of a subtitle file: when it's on screen, in seconds from the
// start of the video, and what it says. Lines shown at once on screen are
// joined with '\n'; formatting (ASS's {\...} tags, SRT's <i> and such) is
// taken out.
struct SubtitleLine {
    double start = 0;
    double end = 0;
    std::string text;
};

// The lines of an .srt or .ass (or .ssa) file's text, sorted by start.
// Which one it is is told from the text, not the file's name. UTF-8, with
// or without a BOM; UTF-16 with a BOM is converted, and so is what older
// files in language are in: Shift-JIS and EUC-JP for Japanese, Windows-1252
// for Spanish. Throws if there are no lines in it, or its encoding can't be
// told.
std::vector<SubtitleLine> parse_subtitles(std::string_view file, Language language = Language::Japanese);

// The same for a file. Throws if it can't be read.
std::vector<SubtitleLine> load_subtitles(const std::filesystem::path& file, Language language);

// text without the line breaks it has for the screen, as the one sentence it
// is: with a space for each in a language that puts them between words
std::string unbroken_line(std::string_view text, Language language);

// A time in the video as it's shown, to a tenth of a second, e.g.
// "12:34.5", or "-0:03.0" before its start
std::string video_time_text(double seconds);

// The line, or the few lines in a row, of a subtitle file that say most
// nearly what a transcript does
struct SubtitleMatch {
    // Index of the first line and one past the last
    size_t begin = 0, end = 0;
    // From 0 to 1: how alike they are, punctuation, spaces and katakana
    // against hiragana aside. 1 is the same.
    double score = 0;
    // Their text, each as unbroken_line() has it, and when they start and end
    std::string text;
    double start = 0, stop = 0;
};

// The lines that are most like transcript, if any are alike enough (score
// at least min_score). Up to max_lines lines in a row are tried, since a
// transcript can span a few. A transcript can't tell apart lines that say
// the same, e.g. a short "はい": near, a time in the video, then picks the
// one closest to it among the ones that score about the same.
std::optional<SubtitleMatch> match_subtitles(const std::vector<SubtitleLine>& lines, std::string_view transcript,
                                             std::optional<double> near = {}, double min_score = 0.5,
                                             size_t max_lines = 3, Language language = Language::Japanese);

// What's compared: transcript with the spaces and punctuation taken out,
// katakana as hiragana and full-width letters and digits as ASCII ones,
// lower case, accented ones too. As code points. For the tests.
std::u32string normalized_for_match(std::string_view text);
