#pragma once

#include <string>
#include <vector>

#include "core/pitch_accent.h"

// A word as a dictionary has it, whichever one it came from: jisho.org
// (jisho.h) or the dictionary file on this computer (word_lookup.h).

// One way of writing the word, e.g. 兄弟 / きょうだい.
// word is empty for kana-only words, which only have a reading.
struct WordForm {
    std::string word;
    std::string reading;
};

// One meaning, e.g. "brothers and sisters; siblings" [Noun]
struct WordSense {
    std::vector<std::string> definitions;
    std::vector<std::string> parts_of_speech;
};

// How a word is often read as the end of a compound, when its first sound
// is voiced there (rendaku): ぐせ for 癖, as in 口癖, 女癖 and 寝癖.
// compound_reading.h finds it.
struct CompoundReading {
    // Empty if there's nothing to say
    std::string reading{};
    // Words that have it, the best-known first
    std::vector<std::string> examples{};

    bool empty() const { return reading.empty(); }
    bool operator==(const CompoundReading&) const = default;
};

// One dictionary word. A search returns several of these, best match first,
// e.g. きょうだい gives 兄弟, 強大, 鏡台...
struct WordEntry {
    std::vector<WordForm> forms;
    std::vector<WordSense> senses;
    bool is_common = false;
    // Where it's from: "jisho.org", or the dictionary file's title, e.g.
    // "Jitendex.org [2026-10-03]"
    std::string source;
    // From a dictionary file only: its whole entry as the HTML a card's
    // meaning gets (card_glossary()), with what the plain senses above
    // leave out, like example sentences and where they're from. Empty
    // from jisho.org.
    std::string glossary_html;
    // How common its first form is, from the frequency list
    // (frequency_list.h) if one is installed: the list's name, e.g.
    // "JPDBv2㋕", and what it has for the form, e.g. {"312", "19896㋕"}, or
    // "Subtitles" and {"111"} for a Spanish one.
    // Both empty if there's no list or it doesn't have the word.
    std::string frequency_source;
    std::vector<std::string> frequencies;
    // Where its first form's pitch falls, from the pitch accents
    // (pitch_accent.h) if the app has them: their name, "Kanjium", and the
    // accents for that form's reading, merged (merge_pitch_accents()).
    // Both empty if there are none or they don't have the word.
    std::string pitch_source;
    std::vector<PitchAccent> pitch_accents;
    // How its first form is often read in compounds, if it was looked up
    // where it may be the end of one, e.g. 癖 in ビビり癖
    // (add_compound_readings()). Empty otherwise.
    CompoundReading compound;
    // Not a match for what was looked up, but another word read the same
    // way as the best match, e.g. 溜める after 貯める. Listed after the
    // matches, under their own heading.
    bool same_reading = false;
    // Not a word that was looked up either, but one that means it: what was
    // looked up is English, e.g. casa for "house". Listed after the matches,
    // under a heading of their own.
    bool by_meaning = false;
};
