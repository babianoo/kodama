#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/word_entry.h"
#include "ui/wrapped_text.h"

// A lookup's results as styled text for a WrappedText, a bit like
// jisho.org: each word big and bold with its reading in grey, then its
// numbered meanings, then its other forms; and last, small, which
// dictionary they're from. Shown by the main window and the capture
// window.
//
// With picked, the index of the entry a card is made of, each entry starts
// with a small circle that picks it: a link whose number is the entry's
// index. The picked one's circle has a cognac dot, and the entry is tinted.
//
// by_meaning is the heading over the entries found by what they mean
// (WordEntry::by_meaning), if there are any.
std::vector<TextSpan> format_entries(const std::vector<WordEntry>& entries,
                                     std::optional<size_t> picked = std::nullopt, const std::string& by_meaning = {});

// reading drawn with where its pitch goes, as format_entries() shows it,
// once for each accent: a line over the high morae and under the low ones
// (TextStyle::pitch), a short low stub after an odaka word, then the
// downstep and what it's for, e.g. "なやむ [2]", grey. Empty if there are
// no accents.
std::vector<TextSpan> format_pitch(const std::string& reading, const std::vector<PitchAccent>& accents);
