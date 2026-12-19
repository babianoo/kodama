#include "core/anki_fields.h"

#include <algorithm>
#include <cctype>
#include <span>

std::string& field_for(AnkiSettings& settings, CardPart part){
    switch (part){
    case CardPart::Word: return settings.word_field;
    case CardPart::Reading: return settings.reading_field;
    case CardPart::PitchAccent: return settings.pitch_accent_field;
    case CardPart::WordAudio: return settings.word_audio_field;
    case CardPart::Meaning: return settings.meaning_field;
    case CardPart::Sentence: return settings.sentence_field;
    case CardPart::Audio: return settings.audio_field;
    case CardPart::Picture: break;
    }
    return settings.picture_field;
}

const std::string& field_for(const AnkiSettings& settings, CardPart part){
    return field_for(const_cast<AnkiSettings&>(settings), part);
}

// Lowercase, without spaces, '_' and '-', so "Sentence Audio",
// "sentence_audio" and "SentenceAudio" are all "sentenceaudio"
static std::string normalize(const std::string& name){
    std::string out;
    for (char c : name)
        if (c != ' ' && c != '_' && c != '-') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::array<std::string, CARD_PART_COUNT> guess_fields(const std::vector<std::string>& fields){
    using Keywords = std::span<const char* const>;
    // Most telling first. The pitch accent first of all, so "PitchAccent"
    // doesn't go to anything else; the word's audio before the sentence's,
    // so "ExpressionAudio" goes to it rather than to "audio"; the meaning
    // after the reading, so "ExpressionReading" goes to the reading; and
    // the word last, so "Expression" is left for it.
    static constexpr const char* PITCH_ACCENT[] = {"pitchaccent", "pitch", "accent"};
    static constexpr const char* WORD_AUDIO[] = {"wordaudio", "expressionaudio", "vocabaudio", "termaudio"};
    static constexpr const char* AUDIO[] = {"sentenceaudio", "audio", "sound"};
    static constexpr const char* PICTURE[] = {"picture", "image", "screenshot", "snapshot"};
    static constexpr const char* SENTENCE[] = {"sentence", "example", "context"};
    static constexpr const char* READING[] = {"reading", "furigana", "kana"};
    static constexpr const char* MEANING[] = {"meaning", "definition", "glossary", "english", "back"};
    static constexpr const char* WORD[] = {"word", "expression", "vocab", "kanji", "target", "front"};
    // Fields the pitch accent's drawing doesn't go in, though "pitch" is in
    // their names: a downstep's number, a kind (heiban...)
    static constexpr const char* NOT_PITCH_ACCENT[] = {"position", "categor", "number", "type"};
    struct Part {
        CardPart part;
        Keywords keywords;
        // Fields with one of these in their names aren't for it
        Keywords not_in{};
    };
    const Part order[] = {
        {CardPart::PitchAccent, PITCH_ACCENT, NOT_PITCH_ACCENT},
        {CardPart::WordAudio, WORD_AUDIO}, {CardPart::Audio, AUDIO}, {CardPart::Picture, PICTURE}, {CardPart::Sentence, SENTENCE},
        {CardPart::Reading, READING}, {CardPart::Meaning, MEANING}, {CardPart::Word, WORD},
    };

    std::vector<std::string> names;
    for (const std::string& field : fields) names.push_back(normalize(field));
    std::vector<bool> taken(fields.size(), false);

    std::array<std::string, CARD_PART_COUNT> guesses;
    for (const auto& [part, keywords, not_in] : order){
        // A field named just the keyword beats one that only has it in its
        // name: "Sentence" over "SentenceFurigana"
        bool found = false;
        for (bool exact : {true, false}){
            for (const char* keyword : keywords){
                for (size_t i = 0; i < fields.size() && !found; ++i){
                    if (taken[i]) continue;
                    if (std::ranges::any_of(not_in, [&](const char* word){ return names[i].find(word) != std::string::npos; }))
                        continue;
                    if (exact ? names[i] == keyword : names[i].find(keyword) != std::string::npos){
                        guesses[static_cast<size_t>(part)] = fields[i];
                        taken[i] = true;
                        found = true;
                    }
                }
                if (found) break;
            }
            if (found) break;
        }
    }
    return guesses;
}

// text in a quoted search term: \ and " would end or change the term,
// * and _ are wildcards, and : separates a field's name from its text
static std::string search_escape(const std::string& text){
    std::string out;
    for (char c : text){
        if (c == '\\' || c == '"' || c == '*' || c == '_' || c == ':') out += '\\';
        out += c;
    }
    return out;
}

std::string anki_field_search(const std::string& model, const std::string& field, const std::string& value){
    return "\"note:" + search_escape(model) + "\" \"" + search_escape(field) + ":" + search_escape(value) + "\"";
}
