#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/pitch_accent.h"
#include "core/word_entry.h"
#include "core/settings.h"

// What goes on a card, as the user left it in the card window
struct CardContent {
    std::string word;       // The dictionary form, e.g. 悩む
    std::string reading;    // e.g. なやむ
    // Where the reading's pitch falls, e.g. {2}: drawn on the card
    // (pitch_accent_html()). An accent past the reading's last mora, as
    // after the reading was edited, is left out.
    std::vector<PitchAccent> pitch_accents;
    // How the word is often read in compounds. Empty for none.
    CompoundReading compound{};
    // One sense a line, its glosses separated by ';', e.g.
    // "1. prey; catch; kill". A "1. " in front of a line is dropped: the
    // glossary numbers them itself. A line like "[Noun] [Suru verb]" gives
    // the parts of speech of the senses under it, up to the next such line.
    std::string meaning;
    // The meanings as a dictionary file has them, already HTML
    // (card_glossary()). When it isn't empty it goes on the card in
    // meaning's place.
    std::string glossary_html;
    std::string sentence;
    // The part of sentence to highlight, as it's written there, e.g. 悩んでた.
    // Its first place in sentence is highlighted; nothing is if it isn't
    // in it.
    std::string highlight;
    // As stored in Anki's media folder. Empty for none.
    std::string audio_file;
    std::string picture_file;
    // The word said on its own (word_audio.h), also in the media folder
    std::string word_audio_file;
};

// The card's fields as HTML, each in the field Settings > Anki says, made
// to look like the user's Yomitan cards (their template is
// "{cloze-prefix}<span style=...>{cloze-body}</span>{cloze-suffix}" on the
// front and "{expression}【{reading}】{audio} {pitch-accents}<br>
// {glossary-brief}<br>{conjugation}<br>{url}" on the back):
//
// - the sentence, with the highlight in a bigger teal span
// - the word and its reading as 悩む【なやむ】 when they share a field,
//   followed by the word's audio as [sound:...] when it's there too, like
//   the template's {audio}, and the pitch accent drawn, like its
//   {pitch-accents}
// - how it's often read in compounds, on a line of its own
//   (compound_html()), which their template has nothing like
// - the meanings as Yomitan's glossary, laid out like Jitendex's: in a
//   left-aligned "yomitan-glossary" div, the senses numbered ①②③ under
//   their parts of speech, each gloss on a line of its own, followed by
//   the template's empty {conjugation} and {url}
// - the audio as [sound:...] and the picture as <img alt="snapshot">,
//   like mpvacious adds them
//
// Parts sharing a field come in that order, each on a new line. Text is
// escaped, so <, > and & show as they are. Fields with nothing in them
// are left out.
std::vector<std::pair<std::string, std::string>> format_card(const CardContent& card, const CardTarget& target);

// reading drawn with where its pitch goes, once for each accent, as the
// app's lookups draw it: each mora in a span with a brick-red line over it
// if it's said high and under it if low, a stroke on its left where that
// changes, and after an odaka word a short low stub with no kana; then the
// downstep and what it's for, smaller, e.g. "なやむ [2]". Inline styles
// only, so it looks the same on any note type. Accents past the reading's
// last mora are left out; empty if that's all of them.
std::string pitch_accent_html(std::string_view reading, const std::vector<PitchAccent>& accents);

// How a word is often read in compounds, as a card says it: "In compounds,
// often <b>ぐせ</b>: 口癖, 女癖, 寝癖". Empty if compound is.
std::string compound_html(const CompoundReading& compound);

// A dictionary's entry for a word as the HTML a card's meaning gets, the
// way Yomitan writes it:
//   <div class="yomitan-glossary"><ol><li data-dictionary="title">
//     <span>definitions</span></li></ol><style>styles</style></div>
// definitions is render_definitions()'s HTML, and styles the dictionary's
// stylesheet from scope_styles() for the same title, which goes along so
// the entry looks right on any note type. Empty if definitions is.
std::string card_glossary(std::string_view dictionary, std::string_view definitions, std::string_view styles);

// A field's HTML as the text it shows, e.g. to quote a card that's in
// Anki already: tags dropped, <br> and each side of a <div> as a new line,
// and &amp;, &lt;, &gt;, &quot;, &#39; and &nbsp; as what they stand for.
// Lines are trimmed and empty ones left out.
std::string html_to_text(std::string_view html);
