#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/language.h"

// How the cards of the app's own note types look. Anki draws a card as a
// small web page: the note type's template for that side, with the note's
// fields put in it, styled by the note type's CSS.

struct CardLook {
    std::string front, back, css;

    bool operator==(const CardLook&) const = default;
};

// The looks there are. To add one, give it a value here and a case in
// card_style.cpp's make_look(). All of them use the same fields, so going
// from one to another changes no notes and needs no one-way sync.
enum class CardStyle {
    // The first one, like the user's Yomitan cards: everything centred on a
    // plain page, one thing under another
    Classic,
    // The sentence in a box of its own, and under it one with the word, the
    // meanings, which scroll, and the picture, always the same size
    Sections,
};
inline constexpr CardStyle ALL_CARD_STYLES[] = {CardStyle::Classic, CardStyle::Sections};

// What the app's note types get
inline constexpr CardStyle CARD_STYLE = CardStyle::Sections;

// The app's font on cards, which a look's CSS takes from Anki's media
// folder. Anki syncs it to the user's other devices like any other file.
// The '_' in front tells its Check Media that the file is used, though no
// note names it.
inline constexpr const char* CARD_FONT_REGULAR = "_kodama_plex_regular.ttf";
inline constexpr const char* CARD_FONT_BOLD = "_kodama_plex_bold.ttf";

// style for language's note type, which has these fields. Anki refuses a
// template naming a field the note type hasn't got, and one added by an
// older version of the app has none for the word's audio, pitch accent
// or reading in compounds.
CardLook card_look(CardStyle style, Language language, const std::vector<std::string>& fields);

// What to change a note type that looks like now to, so its cards have
// style. nullopt if there's nothing to change.
//
// The whole look is only replaced if all of it is still as the app made it,
// in this version or an older one: the two sides and the CSS only work
// together, and what the user changed is theirs. If it isn't, but the back
// is, the back stays in its own style and only gets the fields it doesn't
// show yet.
std::optional<CardLook> updated_look(const CardLook& now, CardStyle style, Language language,
                                     const std::vector<std::string>& fields);
