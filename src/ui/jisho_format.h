#pragma once

#include <optional>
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
std::vector<TextSpan> format_entries(const std::vector<WordEntry>& entries,
                                     std::optional<size_t> picked = std::nullopt);
