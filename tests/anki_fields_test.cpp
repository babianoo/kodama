// Tests for guess_fields(). No framework, like sample_ring_test.cpp.

#include <cstdio>

#include "core/anki_fields.h"
#include "core/kodama_note_type.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static std::string guess(const std::vector<std::string>& fields, CardPart part){
    return guess_fields(fields)[static_cast<size_t>(part)];
}

int main(){
    // Anki's own Basic
    const std::vector<std::string> basic{"Front", "Back"};
    CHECK(guess(basic, CardPart::Word) == "Front");
    CHECK(guess(basic, CardPart::Meaning) == "Back");
    CHECK(guess(basic, CardPart::Audio).empty());
    CHECK(guess(basic, CardPart::Picture).empty());

    // Like the note types made for mining
    const std::vector<std::string> mining{"Expression", "ExpressionFurigana", "ExpressionReading",
                                          "ExpressionAudio", "MainDefinition", "Sentence",
                                          "SentenceFurigana", "SentenceAudio", "Picture"};
    CHECK(guess(mining, CardPart::Word) == "Expression");
    CHECK(guess(mining, CardPart::Reading) == "ExpressionReading");
    CHECK(guess(mining, CardPart::Meaning) == "MainDefinition");
    CHECK(guess(mining, CardPart::Sentence) == "Sentence");
    CHECK(guess(mining, CardPart::Audio) == "SentenceAudio");
    CHECK(guess(mining, CardPart::WordAudio) == "ExpressionAudio");
    CHECK(guess(mining, CardPart::Picture) == "Picture");
    CHECK(guess(basic, CardPart::WordAudio).empty());

    // One audio field is the sentence's, whatever comes first
    const std::vector<std::string> one_audio{"Word", "Audio", "Sentence"};
    CHECK(guess(one_audio, CardPart::Audio) == "Audio");
    CHECK(guess(one_audio, CardPart::WordAudio).empty());
    const std::vector<std::string> word_audio_only{"Word", "Word Audio", "Meaning"};
    CHECK(guess(word_audio_only, CardPart::WordAudio) == "Word Audio");
    CHECK(guess(word_audio_only, CardPart::Audio).empty());
    CHECK(guess(word_audio_only, CardPart::Word) == "Word");

    // Spaces and case don't matter
    const std::vector<std::string> spaced{"vocab kanji", "Vocab Reading", "Vocab English", "sentence audio", "Image"};
    CHECK(guess(spaced, CardPart::Word) == "vocab kanji");
    CHECK(guess(spaced, CardPart::Reading) == "Vocab Reading");
    CHECK(guess(spaced, CardPart::Meaning) == "Vocab English");
    CHECK(guess(spaced, CardPart::Audio) == "sentence audio");
    CHECK(guess(spaced, CardPart::Picture) == "Image");
    CHECK(guess(spaced, CardPart::Sentence).empty());

    CHECK(guess({}, CardPart::Word).empty());

    // The pitch accent's drawing, but not where a number or a kind goes,
    // like Lapis's fields
    const std::vector<std::string> pitch{"Word", "Reading", "Pitch Accent", "Meaning"};
    CHECK(guess(pitch, CardPart::PitchAccent) == "Pitch Accent");
    CHECK(guess(pitch, CardPart::Reading) == "Reading");
    CHECK(guess({"Expression", "Pitch"}, CardPart::PitchAccent) == "Pitch");
    const std::vector<std::string> lapis{"Expression", "ExpressionFurigana", "ExpressionReading", "ExpressionAudio",
                                         "MainDefinition", "Sentence", "SentenceAudio", "Picture",
                                         "PitchPosition", "PitchCategories"};
    CHECK(guess(lapis, CardPart::PitchAccent).empty());
    CHECK(guess(lapis, CardPart::Word) == "Expression");
    CHECK(guess(mining, CardPart::PitchAccent).empty());
    CHECK(guess({"Word", "Rendaku"}, CardPart::Compounds) == "Rendaku");
    CHECK(guess(lapis, CardPart::Compounds).empty() && guess(mining, CardPart::Compounds).empty());

    // The default settings fill the Kodama note type, each part in its
    // own field, as choosing it in Settings would
    const AnkiSettings defaults;
    CHECK(defaults.note_type == KODAMA_NOTE_TYPE);
    const std::vector<std::string> kodama = kodama_fields();
    for (size_t p = 0; p < CARD_PART_COUNT; ++p){
        const auto part = static_cast<CardPart>(p);
        CHECK(field_for(defaults, part) == CARD_PART_NAMES[p]);
        CHECK(guess(kodama, part) == CARD_PART_NAMES[p]);
    }
    // The word first, so it's what Anki checks for duplicates
    CHECK(kodama.front() == "Word");
    CHECK(kodama[static_cast<size_t>(CardPart::WordAudio)] == KODAMA_WORD_AUDIO_FIELD);
    CHECK(kodama[static_cast<size_t>(CardPart::PitchAccent)] == KODAMA_PITCH_ACCENT_FIELD);
    CHECK(kodama[static_cast<size_t>(CardPart::Compounds)] == KODAMA_COMPOUNDS_FIELD);

    // The search for the note a duplicate is like
    CHECK(anki_field_search("Kodama", "Word", "予備") == "\"note:Kodama\" \"Word:予備\"");
    CHECK(anki_field_search("My: Type", "Front_1", "a*b\"c\\d") ==
          "\"note:My\\: Type\" \"Front\\_1:a\\*b\\\"c\\\\d\"");

    if (failures == 0) std::puts("All anki_fields tests passed");
    return failures;
}
