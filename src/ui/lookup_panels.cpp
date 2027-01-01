#include "ui/lookup_panels.h"

#include <algorithm>
#include <exception>
#include <format>
#include <memory>
#include <thread>
#include <tuple>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include "core/deepl.h"
#include "core/dictionary.h"
#include "core/lookup_text.h"
#include "core/word_lookup.h"
#include "core/settings.h"
#include "core/translator.h"
#include "core/word_at.h"
#include "ui/card_window.h"
#include "ui/jisho_format.h"
#include "ui/smooth_scroll.h"
#include "ui/theme.h"
#include "ui/wrapped_text.h"

// Space between the text's card and the lookup's
static constexpr int GAP = 10;
// The text's width; the panel takes the rest
static constexpr int TEXT_W = 360;

// The text is what the window is for, so it's big. Notes, like what to
// press, are smaller and grey.
static const TextStyle TEXT{FL_HELVETICA, 24};
static const TextStyle NOTE{FL_HELVETICA, 14, DIM};
// Under a translation, who made it
static const TextStyle SMALL_NOTE{FL_HELVETICA, 12, DIM};
// A word in the text that may be wrong, e.g. one whisper wasn't sure it
// heard right: on a pale gold, like a highlighter's
static const TextStyle UNSURE{FL_HELVETICA, 24, INK, UNSURE_TINT};

// Each a white card, with the scrollbar inside it and the text inside its
// edge. The text's widget goes on under the scrollbar, so the picked
// entry's tint reaches the card's edge; its text stays clear of it.
static SmoothScroll* card(int x, int y, int w, int h, WrappedText*& view){
    SmoothScroll* scroll = new SmoothScroll(x, y, w, h);
    scroll->box(FL_DOWN_BOX);
    scroll->color(FL_BACKGROUND2_COLOR);
    view = new WrappedText(x + Fl::box_dx(scroll->box()), y + Fl::box_dy(scroll->box()), scroll->inner_w());
    view->right_margin(SmoothScroll::BAR_W);
    view->color(FL_BACKGROUND2_COLOR);
    scroll->end();
    return scroll;
}

LookupPanels::LookupPanels(int x, int y, int w, int h, TranslationMemory& translations) : translations(translations){
    text_scroll = card(x, y, TEXT_W, h, text_view);
    text_view->on_select([this]{ look_up_selection(); });
    text_view->on_double_click([this](size_t offset){ return select_word(offset); });

    const int panel_x = x + TEXT_W + GAP;
    lookup_scroll = card(panel_x, y, x + w - panel_x, h, lookup_view);
    lookup_view->on_link([this](int index){ pick(index); });
}

void LookupPanels::show_text(const std::string& text, std::span<const UnsureWord> unsure){
    // The text between the unsure words as it is, and those highlighted.
    // They're in order and inside it, but a bad one is skipped anyway.
    std::vector<TextSpan> spans;
    size_t at = 0;
    for (const UnsureWord& word : unsure){
        if (word.begin < at || word.begin >= word.end || word.end > text.size()) continue;
        spans.push_back({text.substr(at, word.begin - at), TEXT});
        spans.push_back({text.substr(word.begin, word.end - word.begin), UNSURE});
        at = word.end;
    }
    spans.push_back({text.substr(at), TEXT});
    set_text(spans);

    text_ = text;
    entries.clear();
    picked = 0;
    keyword.clear();
    // A lookup or translation still running is of the text there was
    ++latest;
    awaited.reset();
    if (unsure.empty()) set_panel({{"Double-click a word in the text to look it up, or drag over it.", NOTE}});
    else set_panel({{"Double-click a word in the text to look it up, or drag over it.\n\n"
                     "Not sure about the highlighted words. Give them a listen.", NOTE}});
    if (change_listener) change_listener();
}

void LookupPanels::show_note(const std::string& note){
    if (note.empty()) set_text({});
    else set_text({{note, NOTE}});
    const bool changed = !text_.empty();
    text_.clear();
    entries.clear();
    picked = 0;
    keyword.clear();
    ++latest;
    awaited.reset();
    set_panel({});
    if (changed && change_listener) change_listener();
}

void LookupPanels::set_text(const std::vector<TextSpan>& spans){
    text_scroll->scroll_to_top();
    text_view->text(spans);
    // Its scrollbar depends on the new text's height
    text_scroll->redraw();
}

void LookupPanels::set_panel(const std::vector<TextSpan>& spans){
    lookup_scroll->scroll_to_top();
    lookup_view->text(spans);
    lookup_scroll->redraw();
}

bool LookupPanels::select_word(size_t offset){
    if (text_.empty() || language_ != Language::Japanese) return false;
    const auto [run_begin, run_end] = japanese_run_at(text_, offset, 0);
    if (run_begin == run_end) return false;

    // Like a lookup: opening the dictionary takes a moment the first time
    const unsigned id = ++latest_word;
    std::thread([this, id, offset, text = text_]{
        auto* result = new WordResult{.panels = this, .id = id, .text = text};
        std::tie(result->begin, result->end) = word_at(text, offset);
        try {
            if (const std::shared_ptr<const Dictionary> dictionary = current_dictionary(Language::Japanese))
                std::tie(result->begin, result->end) = word_in_sentence(*dictionary, text, offset);
        } catch (const std::exception&){
            // Then the guess without one will do. Looking it up says why.
        }
        Fl::awake(on_word_found, result);
    }).detach();
    return true;
}

void LookupPanels::on_word_found(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<WordResult> result(static_cast<WordResult*>(data));
    LookupPanels* self = result->panels;
    // Another was double-clicked since, or the text changed
    if (result->id != self->latest_word || result->text != self->text_) return;
    self->text_view->select(result->begin, result->end);
    self->look_up_selection();
}

void LookupPanels::look_up_selection(){
    const std::string raw = text_view->selected_text();
    const std::string selected = lookup_text(raw);
    // Nothing worth a search, or a note selected
    if (selected.empty() || text_.empty()) return;
    // What's right before it, which says whether it's the end of a compound
    const std::string before = text_.substr(0, text_view->selection().first + raw.find(selected));

    const unsigned id = ++latest;
    awaited.reset();
    set_panel({{std::format("Looking up {}...", selected), NOTE}});

    // Like the main window's searches: opening the dictionary takes a
    // moment the first time, and a request to jisho.org can take seconds,
    // so it's done on a thread that only hands its result back. Nothing
    // waits for it.
    std::thread([this, id, selected, before, language = language_]{
        auto* result = new LookupResult{.panels = this, .id = id, .keyword = selected};
        try {
            // A selection often takes in the particle after the word, so
            // its start is enough
            WordLookup found = look_up_word(selected, true, language, before);
            result->entries = std::move(found.entries);
            result->matched = std::move(found.matched);
        } catch (const std::exception& e){
            result->error = e.what();
        }
        Fl::awake(on_lookup_done, result);
    }).detach();
}

void LookupPanels::on_lookup_done(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<LookupResult> result(static_cast<LookupResult*>(data));
    LookupPanels* self = result->panels;
    // A newer lookup started since, or the text changed
    if (result->id != self->latest) return;

    // What a card highlights in the sentence: the word, not the particle
    // selected with it
    self->keyword = result->matched.empty() ? result->keyword : result->matched;
    self->entries = std::move(result->entries);
    self->picked = 0;

    if (!result->error.empty())
        self->set_panel({{std::format("Couldn't look up {}.\n\n{}", result->keyword, result->error), NOTE}});
    else if (self->entries.empty())
        self->set_panel({{std::format("Nothing found for {}. Try selecting {}, or the word's dictionary form.",
                                      result->keyword, language_info(self->language_).spaces ? "the whole word" : "less"), NOTE}});
    else self->set_panel(format_entries(self->entries, self->picked));
}

void LookupPanels::pick(int index){
    if (index < 0 || static_cast<size_t>(index) >= entries.size()) return;
    picked = static_cast<size_t>(index);
    // Not set_panel(): the panel stays scrolled where it is, at the button
    // just clicked. The entries don't change height.
    lookup_view->text(format_entries(entries, picked));
    lookup_scroll->redraw();
}

void LookupPanels::translate(const Settings& settings){
    if (text_.empty()) return;

    Translator translator = line_translator(settings);
    // Works without a key too
    if (show_known_translation(translator.service)) return;
    if (!translator.ready()){
        // Modal: waits for OK before returning
        fl_alert("%s", DEEPL_NO_KEY);
        return;
    }
    start_translation(std::move(translator));
}

void LookupPanels::auto_translate(const Settings& settings){
    if (text_.empty()) return;
    Translator translator = line_translator(settings);
    if (show_known_translation(translator.service)) return;
    if (translates_by_itself(settings)) start_translation(std::move(translator));
}

void LookupPanels::show_known_translation(const Settings& settings){
    if (!text_.empty()) show_known_translation(line_translator(settings).service);
}

bool LookupPanels::show_known_translation(Api service){
    const SavedTranslation* known = translations.find(text_, language_, service);
    if (!known) return false;
    show_translation(*known);
    // It may be from before the line was opened from the stash, e.g. from
    // the same line on another screenshot
    if (keep) keep(*known);
    return true;
}

void LookupPanels::show_translation(const SavedTranslation& saved){
    // Takes the panel's place from a lookup still running
    ++latest;
    awaited.reset();
    std::vector<TextSpan> spans{{saved.translation}};
    // So nobody judges DeepL by it
    if (saved.service == Api::MyMemory) spans.push_back({"\n\nTranslated by MyMemory", SMALL_NOTE});
    set_panel(spans);
}

void LookupPanels::start_translation(Translator translator){
    // Takes the panel's place from a lookup still running. The word
    // looked up is still what a card gets.
    ++latest;
    awaited = translator.service;
    set_panel({{"Translating...", NOTE}});

    // Sent already, e.g. Translate pressed again after looking a word up:
    // its answer is shown when it comes
    const std::pair<Language, SavedTranslation> job{language_, {text_, translator.service, ""}};
    if (std::ranges::find(running, job) != running.end()) return;
    running.push_back(job);

    // Like a lookup: on a thread that only hands its result back. It gets
    // copies, since the text and the settings may change while it runs.
    auto* result = new TranslationResult{.panels = this, .saved = job.second, .language = language_, .keep = keep};
    std::thread([result, translator = std::move(translator)]{
        try {
            result->saved.translation = translate_with(translator, result->saved.text, result->language);
        } catch (const std::exception& e){
            result->error = e.what();
        }
        Fl::awake(on_translation_done, result);
    }).detach();
}

void LookupPanels::on_translation_done(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<TranslationResult> result(static_cast<TranslationResult*>(data));
    LookupPanels* self = result->panels;
    const SavedTranslation& saved = result->saved;
    std::erase_if(self->running, [&](const auto& job){
        return job.first == result->language && job.second.text == saved.text && job.second.service == saved.service;
    });

    // Kept even if a lookup started since or the text changed: it counted
    // towards the quota
    if (result->error.empty()){
        self->translations.add(saved, result->language);
        if (result->keep) result->keep(saved);
    }

    if (self->awaited != saved.service || self->text_ != saved.text || self->language_ != result->language) return;
    if (!result->error.empty()){
        self->awaited.reset();
        self->set_panel({{std::format("Couldn't translate it.\n\n{}", result->error), NOTE}});
        return;
    }
    self->show_translation(saved);
    // Another line with the same text may have been opened meanwhile
    if (self->keep) self->keep(saved);
}

// A dictionary entry's meanings as the card window shows them and
// format_card() reads them: one numbered line each, under a line with
// their parts of speech, e.g.
//   [Noun]
//   1. prey; catch; kill; game
static std::string meanings(const WordEntry& entry){
    std::string text;
    // The last line of them written. A sense that names none has the ones
    // before it.
    std::string tags;
    int n = 1;
    for (const WordSense& sense : entry.senses){
        std::string line;
        for (const std::string& part : sense.parts_of_speech){
            if (!line.empty()) line += ' ';
            line += '[' + part + ']';
        }
        if (!line.empty() && line != tags){
            tags = line;
            text += line + '\n';
        }
        text += std::format("{}. ", n++);
        for (size_t i = 0; i < sense.definitions.size(); ++i){
            if (i > 0) text += "; ";
            text += sense.definitions[i];
        }
        text += '\n';
    }
    if (!text.empty()) text.pop_back();
    return text;
}

void LookupPanels::fill(CardDraft& draft) const {
    draft.language = language_;
    draft.sentence = text_;
    // What was selected to look up, as it's written in the text
    draft.highlight = keyword;
    if (picked < entries.size() && !entries[picked].forms.empty()){
        const WordEntry& entry = entries[picked];
        // Kana-only words have just the reading, which then is the word
        const WordForm& form = entry.forms.front();
        draft.word = form.word.empty() ? form.reading : form.word;
        draft.reading = form.reading;
        draft.pitch_accents = entry.pitch_accents;
        draft.compound = entry.compound;
        draft.meaning = meanings(entry);
        draft.glossary_html = entry.glossary_html;
    }
}
