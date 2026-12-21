#pragma once

#include <string>
#include <string_view>
#include <vector>

// Translates Japanese text into English with MyMemory, which needs no key.
// It takes 500 bytes at a time, so a longer text is sent in pieces, one
// after the other. Each internet address gets a number of characters a
// day for free. Blocks until all of it is translated, so don't call it on
// the UI thread. Throws std::runtime_error with a readable message on any
// failure.
std::string mymemory_translate(std::string_view text);

// text in pieces MyMemory takes, each cut after a line break if there's
// one in reach, or else the end of a sentence, a comma or a space, and
// never inside a character. Together they're the whole text. For the
// tests.
std::vector<std::string> mymemory_pieces(std::string_view text);

// The translation in what MyMemory answered for one piece. Throws like
// mymemory_translate(), e.g. when it says the day's characters are used
// up. For the tests.
std::string parse_mymemory(std::string_view body);
