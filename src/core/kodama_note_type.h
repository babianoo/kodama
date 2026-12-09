#pragma once

#include <iterator>
#include <string>
#include <vector>

#include "core/anki_fields.h"

// The app's own note type, so cards look right without the user having
// made one: the sentence on the front with the word highlighted, and the
// word, its reading, the meanings, the audio and the picture on the back,
// in big Japanese type, with the meanings styled like Jitendex's in
// Yomitan. It's the default in Settings > Anki, and is added to Anki with
// the first card that uses it.

inline constexpr const char* KODAMA_NOTE_TYPE = "Kodama";

// Its fields, in order: CARD_PART_NAMES, one for each part of a card. The
// word comes first, so it's what Anki sorts by and checks for duplicates.
inline std::vector<std::string> kodama_fields(){
    return {std::begin(CARD_PART_NAMES), std::end(CARD_PART_NAMES)};
}

// Its field for the word said on its own
inline constexpr const char* KODAMA_WORD_AUDIO_FIELD = CARD_PART_NAMES[static_cast<size_t>(CardPart::WordAudio)];

// Adds the note type to Anki unless it has one by that name. One an older
// version of the app added gets this version's styling and card template,
// but only where it's still exactly as the app made it: what the user
// changed is left as it is. Throws like anki_connect.h.
//
// One added before there was word audio doesn't get its field here:
// adding a field changes the collection's structure, which makes Anki's
// next sync a one-way one, so it's only done when the user says
// (add_kodama_word_audio_field()).
void ensure_kodama_note_type();

// Whether Anki's Kodama note type has KODAMA_WORD_AUDIO_FIELD. Throws like
// anki_connect.h, also if Anki hasn't got the note type.
bool kodama_note_type_has_word_audio();

// Adds KODAMA_WORD_AUDIO_FIELD to Anki's Kodama note type, where the app
// would have put it, and shows it on the card unless the user changed the
// template. Anki's next sync is then a one-way one, which replaces either
// this collection or the one on AnkiWeb, so ask first. Throws like
// anki_connect.h.
void add_kodama_word_audio_field();
