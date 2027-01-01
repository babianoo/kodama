#pragma once

#include <span>
#include <string>
#include <vector>

#include "core/anki_fields.h"

// The app's own note type, so cards look right without the user having
// made one: the sentence on the front with the word highlighted, and the
// sentence, the word, its reading, the meanings, the audio and the picture
// on the back. card_style.h has how they look. It's the default in Settings > Anki, and is added to Anki with
// the first card that uses it.
//
// Each language has one of its own (LanguageInfo::note_type), with only the
// fields its cards have, in type that suits it. This is the Japanese one's
// name.

inline constexpr const char* KODAMA_NOTE_TYPE = language_info(Language::Japanese).note_type;

// Its fields, in order: CARD_PART_NAMES, one for each part a card in
// language has. The word comes first, so it's what Anki sorts by and checks
// for duplicates.
inline std::vector<std::string> kodama_fields(Language language = Language::Japanese){
    std::vector<std::string> fields;
    for (size_t i = 0; i < CARD_PART_COUNT; ++i)
        if (has_card_part(language, static_cast<CardPart>(i))) fields.push_back(CARD_PART_NAMES[i]);
    return fields;
}

// Its field for part
inline constexpr const char* kodama_field(CardPart part){
    return CARD_PART_NAMES[static_cast<size_t>(part)];
}
// Its field for the word said on its own
inline constexpr const char* KODAMA_WORD_AUDIO_FIELD = kodama_field(CardPart::WordAudio);
// Its field for the reading drawn with its pitch
inline constexpr const char* KODAMA_PITCH_ACCENT_FIELD = kodama_field(CardPart::PitchAccent);
// Its field for how the word is often read in compounds
inline constexpr const char* KODAMA_COMPOUNDS_FIELD = kodama_field(CardPart::Compounds);

// Adds language's note type to Anki unless it has one by that name, and the
// app's font for its cards. One an older version of the app added gets this
// version's look, but only where it's still exactly as the app made it: what
// the user changed is left as it is (updated_look()). Throws like
// anki_connect.h, but not for the font.
//
// One added before there was word audio, pitch accent or readings in
// compounds doesn't get their fields here: adding a field changes the collection's structure, which
// makes Anki's next sync a one-way one, so it's only done when the user
// says (add_kodama_fields()).
void ensure_kodama_note_type(Language language);

// Those of parts whose field Anki's Japanese Kodama note type hasn't got, in the
// order given: it was added before the app had them. Throws like
// anki_connect.h, also if Anki hasn't got the note type.
std::vector<CardPart> missing_kodama_fields(std::span<const CardPart> parts);

// Adds the fields of parts to Anki's Japanese Kodama note type, each where the app
// would have put it, and shows them on the card unless the user changed
// the template. Anki's next sync is then a one-way one, which replaces
// either this collection or the one on AnkiWeb, so ask first. Throws like
// anki_connect.h.
void add_kodama_fields(std::span<const CardPart> parts);
