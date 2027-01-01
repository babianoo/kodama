#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "core/language.h"
#include "core/settings.h"

// The parts of a card the app fills in, in the order Settings lists them.
// PitchAccent is the reading drawn with where its pitch goes
// (pitch_accent.h); Compounds is how the word is often read in compounds
// (compound_reading.h), when that's worth saying; WordAudio is the word said on its own (word_audio.h);
// Audio is the sentence's.
enum class CardPart { Word, Reading, PitchAccent, Compounds, WordAudio, Meaning, Sentence, Audio, Picture };
inline constexpr size_t CARD_PART_COUNT = 9;
// Indexed by CardPart, as they're shown to the user
inline constexpr const char* CARD_PART_NAMES[] = {"Word", "Reading", "Pitch accent", "Compounds", "Word audio",
                                                  "Meaning", "Sentence", "Audio", "Picture"};

// Whether cards in language have part. Only Japanese has readings, pitch
// accents, readings in compounds and somewhere to get a word's audio from.
bool has_card_part(Language language, CardPart part);

// The setting saying which field part goes in
std::string& field_for(CardTarget& target, CardPart part);
const std::string& field_for(const CardTarget& target, CardPart part);

// For each part, indexed by CardPart, the field of a note type with these
// fields that's most likely meant for it, going by the names: e.g.
// "Expression" for the word, "SentenceAudio" for the audio. Empty for a
// part none fits. No field is given to two parts. The pitch accent isn't
// given a field that's for its downstep's number or its kind, like
// Lapis's "PitchPosition" and "PitchCategories": they'd take the drawing
// for something else.
std::array<std::string, CARD_PART_COUNT> guess_fields(const std::vector<std::string>& fields);

// Anki's search for the notes of note type model whose field is value, as
// it's written in the field, e.g. "note:Kodama" "Word:予備". What has a
// meaning in a search, like * and ", is escaped, so it's taken as it is.
std::string anki_field_search(const std::string& model, const std::string& field, const std::string& value);
