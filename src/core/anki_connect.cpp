#include "core/anki_connect.h"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"
#include "core/media_encoding.h"

using json = nlohmann::json;

// 127.0.0.1 rather than localhost, which may resolve to ::1 first, where
// AnkiConnect doesn't listen
static constexpr const char* ANKI_CONNECT = "http://127.0.0.1:8765";
// The API version these calls are written for
static constexpr int VERSION = 6;
// When its answer isn't what this version of the API sends
static constexpr const char* NOT_UNDERSTOOD =
    "AnkiConnect answered in a way Kodama doesn't understand. Updating the add-on may help.";

// Thrown by request() when Anki answers that the action failed
struct AnkiSaid : std::runtime_error {
    // As AnkiConnect wrote it, e.g. "cannot create note because it is a
    // duplicate"
    std::string error;
    explicit AnkiSaid(std::string error)
        : std::runtime_error(std::format("Anki said no: {}", error)), error(std::move(error)){}
};

// Sends action with params, and returns AnkiConnect's "result"
static json request(const std::string& action, const json& params = json::object()){
    const json body = {{"action", action}, {"version", VERSION}, {"params", params}};
    std::string response;
    try {
        response = http_post(ANKI_CONNECT, body.dump(), {"Content-Type: application/json"});
    } catch (const HttpError& e){
        throw std::runtime_error(
            std::format("AnkiConnect answered with an error. Restarting Anki may help.\n\n{}", e.what()));
    } catch (const std::runtime_error&){
        // Most likely nothing listens on the port
        throw std::runtime_error("Anki isn't answering. Open it, with the AnkiConnect add-on installed, then try again.");
    }

    try {
        const json answer = json::parse(response);
        if (!answer.at("error").is_null()) throw AnkiSaid(answer.at("error").get<std::string>());
        return answer.at("result");
    } catch (const json::exception& e){
        throw std::runtime_error(std::format("{}\n\n{}", NOT_UNDERSTOOD, e.what()));
    }
}

static std::vector<std::string> strings(const json& list){
    try {
        return list.get<std::vector<std::string>>();
    } catch (const json::exception& e){
        throw std::runtime_error(std::format("{}\n\n{}", NOT_UNDERSTOOD, e.what()));
    }
}

std::vector<std::string> anki_deck_names(){
    return strings(request("deckNames"));
}

std::vector<std::string> anki_model_names(){
    return strings(request("modelNames"));
}

std::vector<std::string> anki_model_field_names(const std::string& model){
    return strings(request("modelFieldNames", {{"modelName", model}}));
}

void anki_create_model(const std::string& name, const std::vector<std::string>& fields, const std::string& css,
                       const std::vector<AnkiCardTemplate>& templates){
    json cards = json::array();
    for (const AnkiCardTemplate& t : templates) cards.push_back({{"Name", t.name}, {"Front", t.front}, {"Back", t.back}});
    request("createModel", {
        {"modelName", name},
        {"inOrderFields", fields},
        {"css", css},
        {"isCloze", false},
        {"cardTemplates", cards},
    });
}

void anki_add_model_field(const std::string& model, const std::string& field, int index){
    request("modelFieldAdd", {{"modelName", model}, {"fieldName", field}, {"index", index}});
}

std::string anki_model_css(const std::string& model){
    const json result = request("modelStyling", {{"modelName", model}});
    try {
        return result.at("css").get<std::string>();
    } catch (const json::exception& e){
        throw std::runtime_error(std::format("{}\n\n{}", NOT_UNDERSTOOD, e.what()));
    }
}

std::vector<AnkiCardTemplate> anki_model_templates(const std::string& model){
    const json result = request("modelTemplates", {{"modelName", model}});
    try {
        std::vector<AnkiCardTemplate> templates;
        for (const auto& [name, sides] : result.items())
            templates.push_back({.name = name, .front = sides.at("Front").get<std::string>(),
                                 .back = sides.at("Back").get<std::string>()});
        return templates;
    } catch (const json::exception& e){
        throw std::runtime_error(std::format("{}\n\n{}", NOT_UNDERSTOOD, e.what()));
    }
}

void anki_update_model_css(const std::string& model, const std::string& css){
    request("updateModelStyling", {{"model", {{"name", model}, {"css", css}}}});
}

void anki_update_model_templates(const std::string& model, const std::vector<AnkiCardTemplate>& templates){
    json cards = json::object();
    for (const AnkiCardTemplate& t : templates) cards[t.name] = {{"Front", t.front}, {"Back", t.back}};
    request("updateModelTemplates", {{"model", {{"name", model}, {"templates", cards}}}});
}

void anki_store_media(const std::string& filename, const std::vector<std::uint8_t>& data){
    request("storeMediaFile", {{"filename", filename}, {"data", base64_encode(data)}});
}

std::vector<std::string> anki_media_names(const std::string& pattern){
    return strings(request("getMediaFilesNames", {{"pattern", pattern}}));
}

std::int64_t anki_add_note(const AnkiNote& note, bool allow_duplicate){
    json fields = json::object();
    for (const auto& [name, value] : note.fields) fields[name] = value;

    const json params = {{"note", {
        {"deckName", note.deck},
        {"modelName", note.model},
        {"fields", fields},
        {"tags", note.tags},
        // Anki's own check, which says so instead of adding it again. It
        // looks in the whole collection, as Anki's own Add window does.
        {"options", {{"allowDuplicate", allow_duplicate}}},
    }}};

    json result;
    try {
        result = request("addNote", params);
    } catch (const AnkiSaid& e){
        // "cannot create note because it is a duplicate"
        if (e.error.find("duplicate") != std::string::npos) throw AnkiDuplicateError(e.what());
        throw;
    }
    if (!result.is_number_integer()) throw std::runtime_error("Anki didn't add the card, and didn't say why.");
    return result.get<std::int64_t>();
}

std::vector<AnkiNoteInfo> anki_find_notes(const std::string& query){
    const json ids = request("findNotes", {{"query", query}});
    if (!ids.is_array() || ids.empty()) return {};
    const json notes = request("notesInfo", {{"notes", ids}});

    try {
        std::vector<AnkiNoteInfo> found;
        json card_ids = json::array();
        for (const json& note : notes){
            // An id that's gone since findNotes comes back as {}
            if (!note.contains("noteId")) continue;
            AnkiNoteInfo info{.id = note.at("noteId").get<std::int64_t>(), .fields = {}, .decks = {}};
            // An object, so in no order: each says where it is
            std::vector<std::pair<int, std::pair<std::string, std::string>>> fields;
            for (const auto& [name, field] : note.at("fields").items())
                fields.push_back({field.at("order").get<int>(), {name, field.at("value").get<std::string>()}});
            std::ranges::sort(fields, {}, &decltype(fields)::value_type::first);
            for (auto& [order, field] : fields) info.fields.push_back(std::move(field));
            for (const json& card : note.at("cards")) card_ids.push_back(card);
            found.push_back(std::move(info));
        }

        if (!card_ids.empty()){
            for (const json& card : request("cardsInfo", {{"cards", card_ids}})){
                if (!card.contains("note")) continue;
                const auto note_id = card.at("note").get<std::int64_t>();
                const auto deck = card.at("deckName").get<std::string>();
                for (AnkiNoteInfo& info : found)
                    if (info.id == note_id && std::ranges::find(info.decks, deck) == info.decks.end())
                        info.decks.push_back(deck);
            }
        }
        std::ranges::sort(found, {}, &AnkiNoteInfo::id);
        return found;
    } catch (const json::exception& e){
        throw std::runtime_error(std::format("{}\n\n{}", NOT_UNDERSTOOD, e.what()));
    }
}
