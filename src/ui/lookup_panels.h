#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/api.h"
#include "core/language.h"
#include "core/transcript.h"
#include "core/word_entry.h"

// Only pointers to these are stored here, so the full headers are
// included in lookup_panels.cpp instead.
class SmoothScroll;
class WrappedText;
struct CardDraft;
struct Settings;
struct TextSpan;
struct Translator;

// The bottom half of each of the capture window's halves: the text on the
// left, big, and a panel on the right. Selecting part of the text with the
// mouse looks it up in the dictionary (look_up_word()), in the panel;
// translate() shows the whole text's translation there instead, and
// so does auto_translate() for new text, if the settings say so. The audio
// half's text is whisper's transcript, the screen half's what was read on
// the screen. Each has its own.
//
// Not a widget: it adds its widgets to the window being built, and the
// window deletes them. UI thread only, like them.
class LookupPanels {
public:
    // Adds the widgets to the current group, filling x, y, w, h
    LookupPanels(int x, int y, int w, int h);

    // Its threads hold a pointer to it. One per window.
    LookupPanels(const LookupPanels&) = delete;
    LookupPanels& operator=(const LookupPanels&) = delete;

    // The language of the text shown from now on: what it's looked up and
    // translated from. A lookup still running ends in the one it started in.
    void language(Language language){ language_ = language; }

    // Shows text, with a hint to select a word in the panel. The unsure
    // words in it, e.g. ones whisper wasn't sure it heard right, are
    // highlighted, and the hint says why.
    void show_text(const std::string& text, std::span<const UnsureWord> unsure = {});
    // Shows note small and grey in the text's place, e.g. what to do or
    // what's happening, and empties the panel. There's no text then.
    void show_note(const std::string& note);
    // Empties both
    void clear(){ show_note(""); }

    // The text shown, empty while a note is
    const std::string& text() const { return text_; }

    // Translates the text into the panel, with the service the settings
    // choose. Says in a dialog if that's DeepL and there's no key for it.
    // Does nothing without text.
    void translate(const Settings& settings);
    // The same for text that was just shown, if settings say to translate
    // it without being asked (translates_by_itself())
    void auto_translate(const Settings& settings);

    // A card's text: the sentence, and the word looked up last with what
    // the dictionary said of it: the entry picked in the panel
    void fill(CardDraft& draft) const;

    // Called when text() changes
    void on_change(std::function<void()> listener){ change_listener = std::move(listener); }

private:
    // What a lookup thread hands back to the UI thread
    struct LookupResult {
        LookupPanels* panels;
        unsigned id;
        // What was selected, and the part of it the entries are for
        std::string keyword;
        std::string matched{};
        std::vector<WordEntry> entries{};
        std::string error{};    // Non-empty if it failed
    };
    // What a translation thread hands back to the UI thread
    struct TranslationResult {
        LookupPanels* panels;
        unsigned id;
        // Who translated it
        Api service;
        std::string translation{};
        std::string error{};    // Non-empty if it failed
    };

    // Created with new in the constructor and added to the current group,
    // which deletes them. Each WrappedText is its SmoothScroll's only
    // child.
    SmoothScroll* text_scroll = nullptr;
    WrappedText* text_view = nullptr;
    SmoothScroll* lookup_scroll = nullptr;
    WrappedText* lookup_view = nullptr;

    std::string text_;
    Language language_ = Language::Japanese;
    // The entries of the last lookup, if any, the one a card gets, picked
    // with the circle before it (the first, until another is picked), and what
    // was looked up
    std::vector<WordEntry> entries;
    size_t picked = 0;
    std::string keyword;
    // Bumped on every lookup and translation, which share the panel, and
    // when the text changes. Only the latest one's result is shown.
    unsigned latest = 0;

    std::function<void()> change_listener;

    // Run on the UI thread, called by Fl::awake() from a lookup or
    // translation thread
    static void on_lookup_done(void* data);
    static void on_translation_done(void* data);

    void set_text(const std::vector<TextSpan>& spans);
    void set_panel(const std::vector<TextSpan>& spans);
    // Looks up what's selected in the text, if it's worth it
    void look_up_selection();
    // Makes entries[index] the one a card gets, and shows it's picked
    void pick(int index);
    // Translates the text into the panel with translator, which is ready()
    void start_translation(Translator translator);
};
