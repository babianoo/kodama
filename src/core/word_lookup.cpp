#include "core/word_lookup.h"

#include <algorithm>
#include <format>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

// JSON
#include <nlohmann/json.hpp>

#include "core/card_format.h"
#include "core/deinflect.h"
#include "core/dictionary.h"
#include "core/dictionary_files.h"
#include "core/frequency_list.h"
#include "core/jisho.h"
#include "core/pitch_accent.h"
#include "core/structured_content.h"
#include "core/whole_words.h"

using json = nlohmann::json;

// ---- Plain senses ----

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

// ---- Looking up ----

// A row that matched, and how well
struct Hit {
    DictionaryRow row;
    // Found from an inflection rather than as written
    bool inflected;
    // Found under a spelling that's only listed as another way to write it
    bool redirected;
    // What was looked up is its reading, not how it's written
    bool by_reading;
    // In a language looked up by whole words, how far down it goes: see
    // Place
    int place = 0;

    // Lower is better
    auto rank() const { return std::tuple(place, inflected, redirected, by_reading, -row.score, row.index); }
};

// The most entries one lookup gives. A reading like こう has hundreds of
// words; the best-known ones are what's wanted.
static constexpr size_t MAX_ENTRIES = 20;
// The most other words read the same way as the best match that a lookup
// adds after the matches
static constexpr size_t MAX_SAME_READING = 5;
// The most characters of a text tried as a word. Longer than any inflected
// word, and it keeps a whole paragraph from being looked up piece by piece.
static constexpr size_t MAX_WORD_CHARS = 24;

// The rows text is, as written or as an inflection of them
static std::vector<Hit> hits_for(const Dictionary& dictionary, std::string_view text){
    std::vector<Hit> hits;
    std::unordered_set<std::uint32_t> seen;
    for (const Deinflection& candidate : deinflect(text)){
        for (const DictionaryRow& found : dictionary.find(candidate.word)){
            // Listed under another spelling: that spelling's rows instead
            std::vector<DictionaryRow> rows;
            if (found.redirect.empty()){
                rows.push_back(found);
            } else {
                for (const DictionaryRow& target : dictionary.find(found.redirect))
                    if (target.redirect.empty() && target.term == found.redirect) rows.push_back(target);
            }
            for (const DictionaryRow& row : rows){
                // An inflection only of a word that inflects that way
                if (candidate.kinds && !(word_kinds(row.rules) & candidate.kinds)) continue;
                if (!seen.insert(row.index).second) continue;
                hits.push_back({row, candidate.kinds != 0, !found.redirect.empty(),
                                found.redirect.empty() && found.term != candidate.word});
            }
        }
    }
    return hits;
}

// ---- Whole words ----

// The most words of a selection tried as one entry, e.g. "a lo mejor"
static constexpr size_t MAX_WORDS = 6;
// How many pointers from one spelling to another are followed: cacahuates
// is under cacahuate, which is under cacahuete
static constexpr int MAX_REDIRECTS = 4;
// What wty writes between a verb and the pronouns on its end
static constexpr std::string_view COMBINED = " combined with ";

// Where a hit goes among the others: the word, then one only found with
// other capitals, then what's only a form of another word, then what's
// hardly ever meant. The ones found through a pointer to a pointer go after
// those found through one, e.g. haber before the old her (hacer) for han.
enum Place { WORD = 0, FAR_WORD = 1, OTHER_CAPITALS = 2, ONLY_A_FORM = 10, HARDLY_MEANT = 20 };

static bool has_tag(std::string_view tags, std::string_view wanted){
    while (!tags.empty()){
        const size_t space = tags.find(' ');
        if (tags.substr(0, space) == wanted) return true;
        if (space == std::string_view::npos) break;
        tags.remove_prefix(space + 1);
    }
    return false;
}

// What kind of word rules are for: "v", or "n" for a noun's "np" (plural)
// and "ns" (singular) too
static std::string_view word_class(std::string_view rules){
    const std::string_view first = rules.substr(0, rules.find(' '));
    return first == "np" || first == "ns" ? "n" : first;
}

// The verb a row is only a form of with pronouns on it, e.g. ayudar for
// ayúdame's "second-person singular imperative of ayudar combined with me".
// Nothing if any of its senses says more than that.
static std::optional<std::string> only_a_form_of(const Dictionary& dictionary, const DictionaryRow& row){
    if (word_class(row.rules) != "v") return std::nullopt;
    std::string verb;
    for (const WordSense& sense : plain_senses(dictionary.definitions(row)))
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

// Whether a row is for the name of a letter, or a word nobody uses any more
static bool hardly_meant(const Dictionary& dictionary, const DictionaryRow& row){
    if (has_tag(row.tags, "char") || has_tag(row.tags, "obs") || has_tag(row.tags, "arch")) return true;
    // Letters are nouns too, the shortest there are: "de", "ese"
    if (row.term.size() > 4 || word_class(row.rules) != "n") return false;
    const std::vector<WordSense> senses = plain_senses(dictionary.definitions(row));
    return !senses.empty() && std::ranges::all_of(senses, [](const WordSense& sense){
        return sense.definitions.front().find("name of the Latin") != std::string::npos;
    });
}

// Adds the rows listed as word to hits, or for one that points at another
// spelling, that one's. place is where they go at best; wanted the kind of
// word they have to be, if there are any of that kind.
static void add_whole_word(const Dictionary& dictionary, std::string_view word, int place, std::string_view wanted,
                           int redirects, std::unordered_set<std::uint32_t>& seen, std::vector<Hit>& hits){
    std::vector<DictionaryRow> rows = dictionary.find(word);
    const auto other_kind = [&](const DictionaryRow& row){ return row.term != word || word_class(row.rules) != wanted; };
    if (!wanted.empty() && !std::ranges::all_of(rows, other_kind)) std::erase_if(rows, other_kind);

    for (const DictionaryRow& row : rows){
        if (!seen.insert(row.index).second) continue;
        if (!row.redirect.empty()){
            // "decir combined with indirect object me and direct object lo"
            const std::string_view target = row.redirect.substr(0, row.redirect.find(COMBINED));
            if (redirects < MAX_REDIRECTS)
                add_whole_word(dictionary, target, place, word_class(row.rules), redirects + 1, seen, hits);
            continue;
        }
        Hit hit{row, false, redirects > 0, false, place + (redirects > 1 ? FAR_WORD : WORD)};
        if (const std::optional<std::string> verb = only_a_form_of(dictionary, row)){
            hit.place = ONLY_A_FORM;
            if (redirects < MAX_REDIRECTS) add_whole_word(dictionary, *verb, place, "v", redirects + 1, seen, hits);
        } else if (hardly_meant(dictionary, row)){
            hit.place = HARDLY_MEANT;
        }
        hits.push_back(hit);
    }
}

// The rows a whole word, or a few, are in language, whatever its capitals
static std::vector<Hit> whole_word_hits(const Dictionary& dictionary, std::string_view text, Language language){
    std::vector<Hit> hits;
    std::unordered_set<std::uint32_t> seen;
    const std::string word = as_headword(text);
    add_whole_word(dictionary, word, WORD, "", 0, seen, hits);
    add_whole_word(dictionary, capitalized(word), OTHER_CAPITALS, "", 0, seen, hits);
    // E.g. ONU
    add_whole_word(dictionary, text, OTHER_CAPITALS, "", 0, seen, hits);
    if (!hits.empty()) return hits;

    // An abbreviation, whose dot was taken off with the punctuation: Sr.
    add_whole_word(dictionary, word + '.', WORD, "", 0, seen, hits);
    add_whole_word(dictionary, capitalized(word) + '.', OTHER_CAPITALS, "", 0, seen, hits);
    if (!hits.empty()) return hits;

    // What it could be a form of that the dictionary doesn't list
    switch (language){
    case Language::Japanese: break;
    case Language::Spanish:
        for (const std::string& verb : spanish_without_pronouns(word)){
            add_whole_word(dictionary, verb, WORD, "v", 0, seen, hits);
            std::erase_if(hits, [](const Hit& hit){ return word_class(hit.row.rules) != "v"; });
            if (!hits.empty()) break;
        }
        break;
    }
    return hits;
}

// What row's tags stand for, for the start of each sense's parts of speech
static std::vector<std::string> tag_names(const DictionaryInfo& info, std::string_view tags){
    std::vector<std::string> names;
    while (!tags.empty()){
        const size_t space = tags.find(' ');
        const std::string tag(tags.substr(0, space));
        const auto found = info.tag_names.find(tag);
        if (!tag.empty()) names.push_back(found == info.tag_names.end() ? tag : found->second);
        if (space == std::string_view::npos) break;
        tags.remove_prefix(space + 1);
    }
    return names;
}

// ---- Entries ----

// The hits as entries: the rows of one word together, best first, at most
// max of them
static std::vector<WordEntry> entries_of(const Dictionary& dictionary, std::vector<Hit> hits, size_t max,
                                         Language language = Language::Japanese){
    std::ranges::sort(hits, {}, &Hit::rank);

    // Rows with the same sequence number are spellings of one word. One
    // without a number is a word of its own.
    std::vector<std::vector<Hit>> words;
    std::unordered_map<int, size_t> word_of;
    for (const Hit& hit : hits){
        const auto found = hit.row.sequence > 0 ? word_of.find(hit.row.sequence) : word_of.end();
        if (found != word_of.end()){
            words[found->second].push_back(hit);
            continue;
        }
        if (words.size() == max) continue;
        if (hit.row.sequence > 0) word_of[hit.row.sequence] = words.size();
        words.push_back({hit});
    }

    // Written the way it's read, and tagged with its part of speech
    const bool whole_words = language_info(language).spaces;
    const DictionaryInfo& info = dictionary.info();
    const std::string styles = scope_styles(info.styles, info.title);
    std::vector<WordEntry> entries;
    for (const std::vector<Hit>& word : words){
        WordEntry entry;
        // wty's title is only its file's name
        entry.source = whole_words ? std::format("{}, {} {}", language_info(language).lookup_name, info.title, info.revision)
                                   : info.title;
        for (const Hit& hit : word){
            const DictionaryRow& row = hit.row;
            // Written in kana, a word only has a reading
            const bool kana = row.reading.empty() || row.reading == row.term;
            WordForm form = whole_words ? WordForm{.word = std::string(row.term), .reading = {}}
                          : WordForm{.word = kana ? "" : std::string(row.term), .reading = std::string(kana ? row.term : row.reading)};
            const bool listed = std::ranges::any_of(entry.forms, [&](const WordForm& f){
                return f.word == form.word && f.reading == form.reading;
            });
            if (!listed) entry.forms.push_back(std::move(form));
            // Jitendex's mark for a common word
            entry.is_common = entry.is_common || row.tags.find("★") != std::string_view::npos;
        }
        // Every spelling of a word has the same definitions
        const json definitions = dictionary.definitions(word.front().row);
        entry.senses = plain_senses(definitions);
        if (whole_words){
            const std::vector<std::string> names = tag_names(info, word.front().row.tags);
            for (WordSense& sense : entry.senses){
                // Not "verb" beside its own "intransitive verb"
                std::vector<std::string> parts;
                for (const std::string& name : names)
                    if (std::ranges::none_of(sense.parts_of_speech, [&](const std::string& own){ return own.ends_with(name); }))
                        parts.push_back(name);
                sense.parts_of_speech.insert(sense.parts_of_speech.begin(), parts.begin(), parts.end());
            }
        }
        entry.glossary_html = card_glossary(info.title, render_definitions(definitions), styles);
        entries.push_back(std::move(entry));
    }
    return entries;
}

// The other words read the same way as the best of hits (sorted, best
// first), e.g. 溜める and 矯める for 貯める: JMdict has them as words of
// their own, so they're not among a kanji spelling's hits. None when the
// best was found by its reading, or is written in kana: those hits
// already have every word read that way.
static std::vector<Hit> same_reading_hits(const Dictionary& dictionary, const std::vector<Hit>& hits){
    std::vector<Hit> others;
    if (hits.empty()) return others;
    const Hit& best = hits.front();
    if (best.by_reading || best.row.reading.empty()) return others;
    const std::string_view reading = best.row.reading;

    std::unordered_set<int> sequences;
    std::unordered_set<std::uint32_t> indexes;
    for (const Hit& hit : hits){
        if (hit.row.sequence > 0) sequences.insert(hit.row.sequence);
        indexes.insert(hit.row.index);
    }
    for (const DictionaryRow& row : dictionary.find(reading)){
        if (!row.redirect.empty()) continue;
        // Read that way, or written in kana that way
        if (row.reading != reading && !(row.reading.empty() && row.term == reading)) continue;
        // Another spelling of a word that matched, or the row itself
        if (row.sequence > 0 && sequences.contains(row.sequence)) continue;
        if (indexes.contains(row.index)) continue;
        others.push_back({row, false, false, true});
    }
    return others;
}

// Where each character of text ends, up to MAX_WORD_CHARS of them
static std::vector<size_t> character_ends(std::string_view text){
    std::vector<size_t> ends;
    for (size_t at = 1; at <= text.size() && ends.size() < MAX_WORD_CHARS; ++at){
        // Not in the middle of a UTF-8 character: its later bytes are 10xxxxxx
        if (at == text.size() || (static_cast<unsigned char>(text[at]) & 0xC0) != 0x80) ends.push_back(at);
    }
    return ends;
}

WordLookup look_up_in(const Dictionary& dictionary, std::string_view text, bool from_start, Language language){
    if (text.empty()) return {};
    if (language_info(language).spaces){
        std::vector<size_t> ends = from_start ? whole_word_ends(text, MAX_WORDS) : std::vector<size_t>{text.size()};
        // Longest first
        std::ranges::reverse(ends);
        for (size_t end : ends){
            std::vector<Hit> hits = whole_word_hits(dictionary, text.substr(0, end), language);
            if (hits.empty()) continue;
            return {.entries = entries_of(dictionary, std::move(hits), MAX_ENTRIES, language),
                    .matched = std::string(text.substr(0, end))};
        }
        return {};
    }
    std::vector<size_t> ends = from_start ? character_ends(text) : std::vector<size_t>{text.size()};
    // Longest first
    std::ranges::reverse(ends);
    for (size_t end : ends){
        std::vector<Hit> hits = hits_for(dictionary, text.substr(0, end));
        if (hits.empty()) continue;
        std::ranges::sort(hits, {}, &Hit::rank);
        std::vector<Hit> others = same_reading_hits(dictionary, hits);
        std::vector<WordEntry> entries = entries_of(dictionary, std::move(hits), MAX_ENTRIES);
        for (WordEntry& entry : entries_of(dictionary, std::move(others), MAX_SAME_READING)){
            entry.same_reading = true;
            entries.push_back(std::move(entry));
        }
        return {.entries = std::move(entries), .matched = std::string(text.substr(0, end))};
    }
    return {};
}

// ---- The app's dictionary ----

static std::mutex current_mutex;
static std::shared_ptr<const Dictionary> current;
// Which language's current is, as the files are now, even if that's none.
// Nothing until one is asked for, and after an update.
static std::optional<Language> current_language;

std::shared_ptr<const Dictionary> current_dictionary(Language language){
    const std::lock_guard lock(current_mutex);
    if (current_language != language){
        // Let go of first, so two are never in memory for long
        current.reset();
        current = open_installed_dictionary(language);
        current_language = language;
    }
    return current;
}

void reload_dictionary(){
    const std::lock_guard lock(current_mutex);
    current.reset();
    current_language.reset();
}

void add_frequencies(const FrequencyList& list, std::vector<WordEntry>& entries){
    for (WordEntry& entry : entries){
        if (entry.forms.empty()) continue;
        const WordForm& main = entry.forms.front();
        // A word written in kana is its own reading
        entry.frequencies = list.find(main.word.empty() ? main.reading : main.word, main.reading);
        if (!entry.frequencies.empty()) entry.frequency_source = list.info().title;
    }
}

void add_pitch_accents(const PitchAccents& list, std::vector<WordEntry>& entries){
    for (WordEntry& entry : entries){
        if (entry.forms.empty()) continue;
        const std::string& reading = entry.forms.front().reading;
        // The first spelling the list has, of those read that way: it may
        // know the word by another than the dictionary's first
        for (const WordForm& form : entry.forms){
            if (form.reading != reading) continue;
            // A word written in kana is its own reading
            const std::vector<PitchAccent> accents = list.find(form.word.empty() ? form.reading : form.word, reading);
            if (accents.empty()) continue;
            entry.pitch_accents = merge_pitch_accents(accents);
            entry.pitch_source = list.info().title;
            break;
        }
    }
}

WordLookup look_up_word(std::string_view text, bool from_start, Language language){
    const std::shared_ptr<const Dictionary> dictionary = current_dictionary(language);
    if (language != Language::Japanese){
        // jisho.org would answer with Japanese words, and the frequencies
        // and pitch accents are of Japanese ones
        const char* const name = language_info(language).name;
        if (!dictionary)
            throw std::runtime_error(std::format("The {} dictionary isn't on this computer yet. Settings > Sources "
                                                 "shows how its download is going, and can start it again.", name));
        return look_up_in(*dictionary, text, from_start, language);
    }

    WordLookup found;
    if (dictionary) found = look_up_in(*dictionary, text, from_start);
    if (found.entries.empty()){
        found = {.entries = jisho_search(text), .matched = {}};
        if (!found.entries.empty()) found.matched = text;
    }
    if (const std::shared_ptr<const FrequencyList> list = current_frequencies()) add_frequencies(*list, found.entries);
    if (const std::shared_ptr<const PitchAccents> list = current_pitch_accents()) add_pitch_accents(*list, found.entries);
    return found;
}
