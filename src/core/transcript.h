#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// A word whisper wasn't sure it heard right: the transcript's text from
// begin up to end, as byte offsets, and how likely whisper thought it was,
// from 0 to 1: the least likely of the tokens it's made of.
struct UnsureWord {
    size_t begin = 0, end = 0;
    float p = 0;

    bool operator==(const UnsureWord&) const = default;
};

// What whisper made of some speech: the text, trimmed, and the words in it
// it wasn't sure of, to check by ear. Those are in order and don't overlap.
struct Transcript {
    std::string text;
    std::vector<UnsureWord> unsure;
};

// One token whisper wrote, as whisper.cpp gives it: a piece of text,
// maybe only part of a UTF-8 character (a kanji is often two tokens), and
// its probability, 0 to 1
struct TranscriptToken {
    std::string text;
    float p = 1;
};

// Below this probability a word is unsure. Most of what whisper hears
// clearly is above 0.8; a word it guessed is often under 0.5.
inline constexpr float UNSURE_BELOW = 0.5f;

// The transcript the tokens make, one after another, with the words whose
// least likely token is below unsure_below. A word is the tokens up to a
// whole character, and in Latin script, the letters and digits that run
// on, accented ones too; so in Japanese it's usually one to a few characters. Spaces and
// punctuation at a word's edges aren't part of it, and a word that's only
// those isn't unsure.
Transcript make_transcript(std::span<const TranscriptToken> tokens, float unsure_below = UNSURE_BELOW);

// The shortest line, in letters, that counts as repeated in
// has_invented_repeat(). What people themselves say again and again is
// mostly shorter, e.g. 逃げちゃダメだ、逃げちゃダメだ、逃げちゃダメだ.
inline constexpr size_t REPEATED_LETTERS = 10;
// More letters a second than this, in bytes of UTF-8, are too many to have
// been said with the line repeated. Bytes, since they come out alike in
// every language: a kana, a kanji and a hangul syllable are 3, and take
// about as long to say as 3 Latin letters. Read aloud in Japanese,
// Chinese, Korean or Spanish, a line is about 10 a second, so 20 when it's
// written twice; this is in the middle.
inline constexpr double REPEATED_BYTES_PER_SECOND = 15;

// Whether text, heard in that many seconds of audio, has a line in it
// twice in a row or more that was only said once, as whisper sometimes
// writes it. Told from a line that really was said twice by there being
// too much of it for the time. So one with a long silence around it can
// be missed. Spaces, punctuation and capitals don't matter.
bool has_invented_repeat(std::string_view text, double seconds);
