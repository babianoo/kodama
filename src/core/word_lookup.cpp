#include "core/word_lookup.h"

#include <algorithm>
#include <cmath>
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
#include "core/compound_reading.h"
#include "core/deinflect.h"
#include "core/dictionary.h"
#include "core/dictionary_files.h"
#include "core/english_index.h"
#include "core/frequency_list.h"
#include "core/jisho.h"
#include "core/pitch_accent.h"
#include "core/plain_senses.h"
#include "core/structured_content.h"
#include "core/whole_words.h"
#include "core/word_at.h"

using json = nlohmann::json;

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
        if (const std::optional<std::string> verb = only_a_form_of(row.rules, plain_senses(dictionary.definitions(row)))){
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

// The most words that mean an English one a lookup gives, and the most after
// words of the language written the same, which are likelier to be wanted
static constexpr size_t MAX_BY_MEANING = 10;
static constexpr size_t MAX_BY_MEANING_AFTER = 5;

// Puts matches in order by how common each word is: that, how far down its
// entry the meaning is, whether it's the word's biggest entry (the greeting
// ave shares its rank with the bird), and tags like slang. A word the list
// hasn't got counts as rarer than any it has, but not an expression: it has
// hardly any of those, however common. The weights were picked on 218
// everyday English words, which 196 then give an expected word for first; of
// 86 others, 74 do, and 63 in the dictionary file's own order.
static void sort_by_frequency(std::vector<EnglishMatch>& matches, const FrequencyList& frequencies){
    static constexpr int NOT_LISTED = 60000, EXPRESSION_NOT_LISTED = 10000;
    std::vector<std::pair<double, EnglishMatch>> scored;
    for (const EnglishMatch& match : matches){
        const bool expression = match.row.term.find(' ') != std::string_view::npos;
        const int rank = frequencies.rank(match.row.term).value_or(expression ? EXPRESSION_NOT_LISTED : NOT_LISTED);
        scored.emplace_back(match.position + 0.5 * std::log2(rank) + (match.main_entry ? 0 : 1)
                            + (is_uncommon(match.row.tags) ? 1.5 : 0), match);
    }
    std::ranges::stable_sort(scored, {}, [](const auto& entry){ return std::pair(entry.first, entry.second.row.index); });
    for (size_t i = 0; i < matches.size(); ++i) matches[i] = scored[i].second;
}

// The rows that have the English text as a meaning, without the ones already
// in shown: the likeliest ones first, going by frequencies if there's a
// list and otherwise by the dictionary file's order, but those of one
// word after each other, as a noun and a verb written the same can both mean
// it
static std::vector<Hit> english_hits(const Dictionary& dictionary, std::string_view text, const std::vector<Hit>& shown,
                                     const FrequencyList* frequencies){
    const size_t max = shown.empty() ? MAX_BY_MEANING : MAX_BY_MEANING_AFTER;
    std::vector<Hit> hits;
    std::unordered_map<std::string_view, int> place_of;
    std::vector<EnglishMatch> matches = dictionary.find_english(english_phrase(text));
    if (frequencies) sort_by_frequency(matches, *frequencies);
    for (const EnglishMatch& match : matches){
        if (hits.size() == max) break;
        const DictionaryRow& row = match.row;
        if (std::ranges::any_of(shown, [&](const Hit& hit){ return hit.row.index == row.index; })) continue;
        const int place = place_of.try_emplace(row.term, static_cast<int>(place_of.size())).first->second;
        hits.push_back({row, false, false, false, place});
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

WordLookup look_up_in(const Dictionary& dictionary, std::string_view text, bool from_start, Language language,
                      const FrequencyList* frequencies){
    if (text.empty()) return {};
    if (language_info(language).spaces){
        if (!from_start){
            std::vector<Hit> hits = whole_word_hits(dictionary, text, language);
            std::vector<Hit> meaning = english_hits(dictionary, text, hits, frequencies);
            if (hits.empty() && meaning.empty())
                return {.entries = {}, .matched = {}, .english_unknown = !dictionary.has_english()};
            std::vector<WordEntry> entries = entries_of(dictionary, std::move(hits), MAX_ENTRIES, language);
            for (WordEntry& entry : entries_of(dictionary, std::move(meaning), MAX_BY_MEANING, language)){
                entry.by_meaning = true;
                entries.push_back(std::move(entry));
            }
            return {.entries = std::move(entries), .matched = std::string(text)};
        }
        std::vector<size_t> ends = whole_word_ends(text, MAX_WORDS);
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

// ---- The words of a sentence ----

// How far around a character the sentence is split, in characters, and the
// longest word tried, with its ending
static constexpr size_t SPLIT_CHARS = 20, SPLIT_WORD_CHARS = 12;

// How unlikely word, chars characters long, is to be one word of a
// sentence; nothing if the dictionary hasn't got it. The numbers were picked
// by looking at how they split the lines of an anime episode.
static std::optional<int> word_cost(const Dictionary& dictionary, std::string_view word, size_t chars){
    // Each word costs, so the fewest that make the sentence win
    static constexpr int WORD_COST = 100, UNCOMMON = 15, INFLECTED = 10, KANA_FOR_KANJI = 45, LONE_KANA = 90;
    static constexpr std::string_view PARTICLES = "はがをにでともへのやかねよなぞぜわさ";

    const std::vector<Hit> hits = hits_for(dictionary, word);
    if (hits.empty()) return std::nullopt;
    const bool particle = chars == 1 && PARTICLES.find(word) != std::string_view::npos;
    if (particle) return WORD_COST;
    int best = 1 << 20;
    for (const Hit& hit : hits){
        int cost = WORD_COST;
        if (hit.row.tags.find("★") == std::string_view::npos) cost += UNCOMMON;
        if (hit.inflected) cost += INFLECTED;
        if (hit.by_reading) cost += KANA_FOR_KANJI;
        best = std::min(best, cost);
    }
    // One kana on its own is hardly ever a word, though the dictionary has
    // some for each
    const bool kana = word.size() == 3 && word >= "ぁ" && word <= "ヿ";
    return best + (kana ? LONE_KANA : 0);
}

std::pair<size_t, size_t> word_in_sentence(const Dictionary& dictionary, std::string_view text, size_t offset){
    // A character that's in no word, e.g. of a name. More than any two
    // words, so it's the last resort.
    static constexpr int UNKNOWN = 260;

    const auto [run_begin, run_end] = japanese_run_at(text, offset, SPLIT_CHARS);
    if (run_begin == run_end) return {run_begin, run_begin};
    const std::string_view run = text.substr(run_begin, run_end - run_begin);
    // Where each character starts, and the end
    std::vector<size_t> at;
    for (size_t i = 0; i < run.size(); ++i)
        if ((static_cast<unsigned char>(run[i]) & 0xC0) != 0x80) at.push_back(i);
    at.push_back(run.size());
    const size_t count = at.size() - 1;

    // The cheapest way to split what's before each character, and where the
    // last word of that starts
    std::vector<int> cost(count + 1, 1 << 28);
    std::vector<size_t> from(count + 1, 0);
    cost[0] = 0;
    const auto offer = [&](size_t begin, size_t end, int word){
        if (cost[begin] + word >= cost[end]) return;
        cost[end] = cost[begin] + word;
        from[end] = begin;
    };
    for (size_t begin = 0; begin < count; ++begin){
        // A name in katakana is one word, even if the dictionary hasn't got it
        const auto [word_begin, word_end] = word_at(run, at[begin]);
        const std::string_view same = run.substr(word_begin, word_end - word_begin);
        if (word_begin == at[begin] && same >= "ァ" && same < "ヿ")
            offer(begin, static_cast<size_t>(std::ranges::lower_bound(at, word_end) - at.begin()), UNKNOWN);
        offer(begin, begin + 1, UNKNOWN);
        for (size_t end = begin + 1; end <= std::min(count, begin + SPLIT_WORD_CHARS); ++end)
            if (const std::optional<int> word = word_cost(dictionary, run.substr(at[begin], at[end] - at[begin]), end - begin))
                offer(begin, end, *word);
    }

    // Back from the end to the word offset is in
    size_t end = count;
    while (from[end] > 0 && run_begin + at[from[end]] > offset) end = from[end];
    return {run_begin + at[from[end]], run_begin + at[end]};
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

WordLookup look_up_word(std::string_view text, bool from_start, Language language, std::string_view before){
    const std::shared_ptr<const Dictionary> dictionary = current_dictionary(language);
    const std::shared_ptr<const FrequencyList> frequencies = current_frequencies(language);
    if (language != Language::Japanese){
        // jisho.org would answer with Japanese words, and the pitch accents
        // are of Japanese ones
        const char* const name = language_info(language).name;
        if (!dictionary)
            throw std::runtime_error(std::format("The {} dictionary isn't on this computer yet. Settings > Sources "
                                                 "shows how its download is going, and can start it again.", name));
        WordLookup found = look_up_in(*dictionary, text, from_start, language, frequencies.get());
        if (frequencies) add_frequencies(*frequencies, found.entries);
        return found;
    }

    WordLookup found;
    if (dictionary){
        found = look_up_in(*dictionary, text, from_start);
        add_compound_readings(*dictionary, before, found);
    }
    if (found.entries.empty()){
        found = {.entries = jisho_search(text), .matched = {}};
        if (!found.entries.empty()) found.matched = text;
    }
    if (frequencies) add_frequencies(*frequencies, found.entries);
    if (const std::shared_ptr<const PitchAccents> list = current_pitch_accents()) add_pitch_accents(*list, found.entries);
    return found;
}
