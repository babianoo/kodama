#pragma once

#include <cstddef>
#include <optional>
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

// When a piece of a transcript was said: its text up to end, a byte offset,
// from where the piece before it ends. until is when it had been said, in
// seconds from the start of the audio. When it began isn't known, only that
// it wasn't before the one before it was over: there may be a pause between.
struct TimedPiece {
    size_t end = 0;
    double until = 0;

    bool operator==(const TimedPiece&) const = default;
};

// What whisper made of some speech: the text, trimmed, and the words in it
// it wasn't sure of, to check by ear. Those are in order and don't overlap.
struct Transcript {
    std::string text;
    std::vector<UnsureWord> unsure;
    // When it was said, piece by piece, to show only a part of it
    // (transcript_part()). In order, and all of text, or none if that isn't
    // known, e.g. in a line stashed before this was kept.
    std::vector<TimedPiece> times = {};
};

// One token whisper wrote, as whisper.cpp gives it: a piece of text,
// maybe only part of a UTF-8 character (a kanji is often two tokens), and
// its probability, 0 to 1
struct TranscriptToken {
    std::string text;
    float p = 1;
    // When it had been said, in seconds from the start of the audio. Below 0
    // if that isn't known.
    double until = -1;
};

// Below this probability a word is unsure. Most of what whisper hears
// clearly is above 0.8; a word it guessed is often under 0.5.
inline constexpr float UNSURE_BELOW = 0.5f;

// The transcript the tokens make, one after another, with the words whose
// least likely token is below unsure_below. A word is the tokens up to a
// whole character, and in Latin script, the letters and digits that run
// on, accented ones too; so in Japanese it's usually one to a few characters. Spaces and
// punctuation at a word's edges aren't part of it, and a word that's only
// those isn't unsure. The same words are its timed pieces, if any token has a
// time.
Transcript make_transcript(std::span<const TranscriptToken> tokens, float unsure_below = UNSURE_BELOW);

// What transcript says between from and to, in seconds of its audio, for a
// selection inside it: the words at least half of which are in there, with
// their punctuation. Whisper's times and a selection made by hand are both a
// little off, so an edge close to the end of a sentence or a phrase is taken
// to be there. The text is empty if nothing was heard in that part. None if
// the transcript has no times; the part itself has none either.
std::optional<Transcript> transcript_part(const Transcript& transcript, double from, double to);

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
