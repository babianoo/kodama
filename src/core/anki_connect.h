#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Talks to Anki through the AnkiConnect add-on, which listens on
// http://127.0.0.1:8765 while Anki is open. Ported from japanese-helper's
// src/api.cpp.
//
// Each call blocks until Anki answers, which is quick since it's on this
// machine. Each throws std::runtime_error with a message fit to show the
// user: e.g. that Anki isn't open, or what AnkiConnect said went wrong.

std::vector<std::string> anki_deck_names();
// The note types, e.g. "Basic", "Japanese (recognition)"
std::vector<std::string> anki_model_names();
// The fields of note type model, in order
std::vector<std::string> anki_model_field_names(const std::string& model);

// One kind of card a note type makes, as Anki's template syntax
struct AnkiCardTemplate {
    std::string name;   // e.g. "Card 1"
    std::string front;  // e.g. "{{Front}}"
    std::string back;   // e.g. "{{FrontSide}}<hr id=answer>{{Back}}"
};

// Adds a note type with these fields, in order, styled by css. Anki
// refuses one whose name is taken.
void anki_create_model(const std::string& name, const std::vector<std::string>& fields, const std::string& css,
                       const std::vector<AnkiCardTemplate>& templates);

// Adds an empty field to note type model, at index (0 is first). Anki
// counts it as a change to the collection's structure, so its next sync
// is a one-way one.
void anki_add_model_field(const std::string& model, const std::string& field, int index);

// A note type's styling, and the kinds of card it makes
std::string anki_model_css(const std::string& model);
std::vector<AnkiCardTemplate> anki_model_templates(const std::string& model);
// Replace them. Cards already made show the change too, since Anki draws
// them from the note type each time. A template is found by its name.
void anki_update_model_css(const std::string& model, const std::string& css);
void anki_update_model_templates(const std::string& model, const std::vector<AnkiCardTemplate>& templates);

struct AnkiNote {
    std::string deck;
    std::string model;
    // Field name and its HTML
    std::vector<std::pair<std::string, std::string>> fields;
    std::vector<std::string> tags;
};

// Stores data in Anki's media folder as filename, replacing a file with
// that name, so a note can show it with [sound:filename] or
// <img src="filename">. Name it uniquely enough not to replace another
// note's.
void anki_store_media(const std::string& filename, const std::vector<std::uint8_t>& data);

// The files in Anki's media folder whose names fit pattern, in which *
// stands for anything, e.g. "_kodama_*"
std::vector<std::string> anki_media_names(const std::string& pattern);

// Thrown by anki_add_note() for a note that's a duplicate in Anki's eyes
struct AnkiDuplicateError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Adds note and returns its id. Store its files first. Anki refuses a note
// whose first field is empty. It refuses one whose first field is the same
// as another note's of that type, in any deck, with AnkiDuplicateError,
// unless allow_duplicate.
std::int64_t anki_add_note(const AnkiNote& note, bool allow_duplicate = false);

// A note in Anki's collection
struct AnkiNoteInfo {
    // Also when it was added: milliseconds since 1970
    std::int64_t id = 0;
    // Field name and its HTML, in the note type's order
    std::vector<std::pair<std::string, std::string>> fields;
    // Where its cards are, each deck once
    std::vector<std::string> decks;
};

// The notes Anki's search finds with query (anki_field_search()), oldest
// first
std::vector<AnkiNoteInfo> anki_find_notes(const std::string& query);
