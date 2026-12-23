#include "core/plain_senses.h"

#include <utility>

// JSON
#include <nlohmann/json.hpp>

using json = nlohmann::json;

// What a dictionary marked node as, e.g. "sense" for
// {"data": {"content": "sense"}}. Empty if it didn't.
static std::string marked_as(const json& node){
    if (!node.is_object()) return "";
    const auto data = node.find("data");
    if (data == node.end() || !data->is_object()) return "";
    const auto content = data->find("content");
    return content != data->end() && content->is_string() ? content->get<std::string>() : "";
}

// node's text without its markup, or the readings written over kanji
static void add_text(const json& node, std::string& text){
    if (node.is_string()){
        text += node.get_ref<const std::string&>();
    } else if (node.is_array()){
        for (const json& child : node) add_text(child, text);
    } else if (node.is_object()){
        const auto tag = node.find("tag");
        if (tag != node.end() && tag->is_string() && (*tag == "rt" || *tag == "rp")) return;
        if (const auto content = node.find("content"); content != node.end()) add_text(*content, text);
    }
}

// text with each run of spaces and line breaks as one space, and none
// around it
static std::string tidied(const std::string& text){
    std::string out;
    for (char c : text){
        const bool blank = c == ' ' || c == '\n' || c == '\t' || c == '\r';
        if (!blank) out += c;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Calls each for node's content: the one thing it holds, or each of
// several
template <typename Each>
static void for_children(const json& node, const Each& each){
    const auto content = node.find("content");
    if (content == node.end()) return;
    if (content->is_array()) for (const json& child : *content) each(child);
    else each(*content);
}

// The first thing in node marked as wanted, or nullptr
static const json* find_marked(const json& node, const std::string& wanted){
    if (node.is_array()){
        for (const json& child : node)
            if (const json* found = find_marked(child, wanted)) return found;
    } else if (node.is_object()){
        if (marked_as(node) == wanted) return &node;
        if (const auto content = node.find("content"); content != node.end()) return find_marked(*content, wanted);
    }
    return nullptr;
}

// The senses in wty's list of glosses, an item each:
//   li: a div with the tags of this gloss alone, the gloss, then examples;
//       and if it has narrower ones, a ul with an item laid out like the div
//       for each
static void add_gloss_items(const json& list, std::vector<WordSense>& senses){
    const auto add_gloss = [](const json& node, WordSense& sense, bool with_tags){
        std::string text;
        for_children(node, [&](const json& child){
            if (child.is_string()) text += child.get_ref<const std::string&>();
            else if (with_tags && marked_as(child) == "tags")
                for_children(child, [&](const json& tag){
                    // In full if it says, e.g. "intransitive verb" for "vi"
                    std::string name = tag.is_object() ? tag.value("title", "") : "";
                    if (name.empty()) add_text(tag, name);
                    if (!name.empty()) sense.parts_of_speech.push_back(std::move(name));
                });
        });
        if (!(text = tidied(text)).empty()) sense.definitions.push_back(std::move(text));
    };
    for_children(list, [&](const json& item){
        if (!item.is_object()) return;
        WordSense sense;
        for_children(item, [&](const json& part){
            if (!part.is_object()) return;
            if (part.value("tag", "") == "div") add_gloss(part, sense, true);
            else if (part.value("tag", "") == "ul")
                // Deeper ones are rare, and read the same
                for_children(part, [&](const json& narrower){
                    if (!narrower.is_object()) return;
                    if (narrower.value("tag", "") == "li") add_gloss(narrower, sense, false);
                    else for_children(narrower, [&](const json& deeper){ if (deeper.is_object()) add_gloss(deeper, sense, false); });
                });
        });
        if (!sense.definitions.empty()) senses.push_back(std::move(sense));
    });
}

// Adds the senses in node, which Jitendex lays out as
//   sense-group: part-of-speech-info..., then sense...
//   sense: glossary (a list, a gloss an item), then examples and notes
static void add_senses(const json& node, const std::vector<std::string>& parts_of_speech,
                       std::vector<WordSense>& senses){
    if (node.is_array()){
        for (const json& child : node) add_senses(child, parts_of_speech, senses);
        return;
    }
    if (!node.is_object()) return;

    const std::string mark = marked_as(node);
    if (mark == "sense-group"){
        std::vector<std::string> parts;
        for_children(node, [&](const json& child){
            if (marked_as(child) != "part-of-speech-info") return;
            std::string text;
            add_text(child, text);
            if (!(text = tidied(text)).empty()) parts.push_back(std::move(text));
        });
        for_children(node, [&](const json& child){ add_senses(child, parts, senses); });
    } else if (mark == "sense"){
        WordSense sense{.definitions = {}, .parts_of_speech = parts_of_speech};
        if (const json* glossary = find_marked(node, "glossary")){
            for_children(*glossary, [&](const json& gloss){
                std::string text;
                add_text(gloss, text);
                if (!(text = tidied(text)).empty()) sense.definitions.push_back(std::move(text));
            });
        }
        if (!sense.definitions.empty()) senses.push_back(std::move(sense));
    } else if (mark == "glosses"){
        add_gloss_items(node, senses);
    } else {
        for_children(node, [&](const json& child){ add_senses(child, parts_of_speech, senses); });
    }
}

std::vector<WordSense> plain_senses(const json& definitions){
    std::vector<WordSense> senses;
    if (!definitions.is_array()) return senses;

    // Plain definitions are the glosses of one sense
    WordSense plain;
    for (const json& definition : definitions){
        if (definition.is_string()){
            plain.definitions.push_back(definition.get<std::string>());
        } else if (definition.is_object() && definition.value("type", "") == "text"){
            plain.definitions.push_back(definition.value("text", ""));
        } else if (definition.is_object() && definition.value("type", "") == "structured-content"
                   && definition.contains("content")){
            const size_t before = senses.size();
            add_senses(definition["content"], {}, senses);
            // Not marked up the way Jitendex does it: its text, whole
            if (senses.size() == before){
                std::string text;
                add_text(definition["content"], text);
                if (!(text = tidied(text)).empty()) senses.push_back({.definitions = {std::move(text)}, .parts_of_speech = {}});
            }
        }
    }
    if (!plain.definitions.empty()) senses.insert(senses.begin(), std::move(plain));
    return senses;
}

std::string_view word_class(std::string_view rules){
    const std::string_view first = rules.substr(0, rules.find(' '));
    return first == "np" || first == "ns" ? "n" : first;
}

std::optional<std::string> only_a_form_of(std::string_view rules, const std::vector<WordSense>& senses){
    if (word_class(rules) != "v") return std::nullopt;
    std::string verb;
    for (const WordSense& sense : senses)
        for (const std::string& gloss : sense.definitions){
            const size_t combined = gloss.find(COMBINED);
            const size_t of = combined == std::string::npos ? combined : gloss.rfind(" of ", combined);
            if (of == std::string::npos) return std::nullopt;
            // Without what it means, e.g. entanar (“to settle down”)
            const std::string name = gloss.substr(of + 4, combined - of - 4);
            verb = name.substr(0, name.find(" ("));
        }
    return verb.empty() ? std::nullopt : std::optional(verb);
}
