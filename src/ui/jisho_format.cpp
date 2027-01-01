#include "ui/jisho_format.h"

#include <format>
#include <string>
#include <string_view>

#include "ui/theme.h"

// Looks of the parts of a result
static const TextStyle WORD{FL_HELVETICA_BOLD, 24};
static const TextStyle READING{FL_HELVETICA, 16, DIM};
// A small denim tag on a light denim tint
static const TextStyle COMMON{FL_HELVETICA_BOLD, 11, DENIM, DENIM_TINT};
static const TextStyle NUMBER{FL_HELVETICA, 14, DIM};
static const TextStyle DEFINITION{};
static const TextStyle PART_OF_SPEECH{FL_HELVETICA_ITALIC, 12, DIM};
static const TextStyle OTHER_FORMS{FL_HELVETICA, 13, DIM};
// How the word is often read in compounds, on a line like the other forms'
static const TextStyle COMPOUND_READING{FL_HELVETICA_BOLD, 13};
static const TextStyle FREQUENCY_SOURCE{FL_HELVETICA_BOLD, 12, DENIM};
static const TextStyle FREQUENCY{FL_HELVETICA, 12, DIM};
// The heading over words read the same way as the match, or found by what
// they mean
static const TextStyle SECTION{FL_HELVETICA_BOLD, 13, DIM};
// The circles that pick an entry: 12 pixels wide, outlined in grey, and
// the picked entry's in cognac with a cognac dot: the word picked for the
// card
static const TextStyle PICK{FL_HELVETICA, 12, DIM};
static const TextStyle PICKED{FL_HELVETICA, 12, COGNAC, COGNAC};
// A non-breaking space (U+00A0), so the tag's tint reaches past its word
static constexpr const char* NBSP = "\xC2\xA0";
// Non-breaking spaces (U+00A0), which make room for a circle: a bit
// wider than it, so it doesn't touch what's beside it
static constexpr const char* PICK_ROOM = "\xC2\xA0\xC2\xA0\xC2\xA0\xC2\xA0\xC2\xA0";
// An en space (U+2002), half a mora wide: the room an odaka word's stub
// takes. Not a plain space, which a line could be wrapped at.
static constexpr const char* EN_SPACE = "\xE2\x80\x82";

static std::string join(const std::vector<std::string>& parts, std::string_view separator){
    std::string joined;
    for (size_t i = 0; i < parts.size(); ++i){
        if (i > 0) joined += separator;
        joined += parts[i];
    }
    return joined;
}

// Each mora with a line over it if it's said high and under it if low,
// then the downstep and what it's for, e.g.
//   なやむ [2]                    な low, や high, む low
//   かさかさ [1] 副  かさかさ [0] 形動
// The line covers the word alone, except after an odaka word, which ends
// in a step down to a short low stub with no kana: 橋 [2] drops after し,
// 端 [0] ends high.
std::vector<TextSpan> format_pitch(const std::string& reading, const std::vector<PitchAccent>& accents){
    std::vector<TextSpan> spans;
    const std::vector<std::string> morae = split_morae(reading);
    for (const PitchAccent& accent : accents){
        if (!spans.empty()) spans.push_back({"  ", READING});
        const std::vector<bool> high = pitch_pattern(morae.size(), accent.downstep);
        if (high.empty()){
            spans.push_back({reading, READING});
        } else {
            for (size_t m = 0; m < morae.size(); ++m){
                TextStyle style = READING;
                style.pitch = high[m] ? Pitch::High : Pitch::Low;
                spans.push_back({morae[m], style});
            }
            // Odaka: a short low stub after it, where a particle would
            // drop, so it doesn't look like heiban
            if (static_cast<size_t>(accent.downstep) == morae.size()){
                TextStyle style = READING;
                style.pitch = Pitch::Low;
                spans.push_back({EN_SPACE, style});
            }
        }
        // Non-breaking, so the downstep stays with its diagram
        std::string after = std::format("{}[{}]", NBSP, accent.downstep);
        if (!accent.parts_of_speech.empty()) after += NBSP + join(accent.parts_of_speech, "・");
        spans.push_back({std::move(after), READING});
    }
    return spans;
}

// The results, styled a bit like jisho.org:
//
//   兄弟  きょうだい [1]  [common]  JPDBv2㋕ <rank>   (big bold word, grey reading)
//       In compounds, often ぐせ: 口癖, 寝癖   (only for a word like 癖)
//       1. brothers and sisters; siblings  Noun
//       Other forms: 兄弟 (けいてい)
//
// and after them, under "Same reading: きょうだい", other words read the
// same way, each with only its first sense. The reading is drawn with its
// pitch (format_pitch()) when the pitch accents have the word; a word
// written in kana gets that after it, in the reading's place.
std::vector<TextSpan> format_entries(const std::vector<WordEntry>& entries, std::optional<size_t> picked,
                                     const std::string& by_meaning){
    std::vector<TextSpan> spans;
    bool headed = false, meaning_headed = false;
    for (size_t i = 0; i < entries.size(); ++i){
        const WordEntry& entry = entries[i];
        const bool is_picked = picked == i;
        const bool compact = entry.same_reading;
        if (compact && !headed && !entry.forms.empty()){
            spans.push_back({"Same reading: " + entry.forms.front().reading + '\n', SECTION});
            headed = true;
        }
        if (entry.by_meaning && !meaning_headed && !by_meaning.empty()){
            spans.push_back({by_meaning + '\n', SECTION});
            meaning_headed = true;
        }
        // Each part of the entry, tinted if it's the picked one
        auto add = [&](std::string text, TextStyle style = {}, int link = -1){
            if (is_picked) style.band = PICKED_TINT;
            spans.push_back({std::move(text), style, link});
        };

        if (picked){
            add(PICK_ROOM, is_picked ? PICKED : PICK, static_cast<int>(i));
            add(" ");
        }
        if (!entry.forms.empty()){
            // Kana-only words have just the reading, which then is the word
            const WordForm& main = entry.forms.front();
            const std::vector<TextSpan> pitch = format_pitch(main.reading, entry.pitch_accents);
            add(main.word.empty() ? main.reading : main.word, WORD);
            if (!pitch.empty()){
                add("  ", READING);
                for (const TextSpan& span : pitch) add(span.text, span.style);
            } else if (!main.word.empty() && !main.reading.empty()){
                add("  " + main.reading, READING);
            }
        }
        if (entry.is_common){
            add("  ");
            add(std::format("{}common{}", NBSP, NBSP), COMMON);
        }
        // As Yomitan shows it: JPDBv2㋕ 312, 19896㋕
        if (!entry.frequencies.empty()){
            add("  " + entry.frequency_source + " ", FREQUENCY_SOURCE);
            add(join(entry.frequencies, ", "), FREQUENCY);
        }
        add("\n");
        if (!entry.compound.empty()){
            add("    In compounds, often ", OTHER_FORMS);
            add(entry.compound.reading, COMPOUND_READING);
            add(": " + join(entry.compound.examples, ", ") + '\n', OTHER_FORMS);
        }

        int n = 1;
        for (const WordSense& sense : entry.senses){
            add(std::format("    {}. ", n++), NUMBER);
            add(join(sense.definitions, "; "), DEFINITION);
            // Compact: the first sense alone, and that there are more
            if (compact){
                add(entry.senses.size() > 1 ? " …\n" : "\n", DEFINITION);
                break;
            }
            if (!sense.parts_of_speech.empty())
                add("  " + join(sense.parts_of_speech, ", "), PART_OF_SPEECH);
            add("\n");
        }

        if (!compact && entry.forms.size() > 1){
            std::vector<std::string> others;
            for (size_t f = 1; f < entry.forms.size(); ++f){
                const WordForm& form = entry.forms[f];
                if (form.word.empty()) others.push_back(form.reading);
                else if (form.reading.empty()) others.push_back(form.word);
                else others.push_back(std::format("{} ({})", form.word, form.reading));
            }
            add("    Other forms: " + join(others, ", ") + '\n', OTHER_FORMS);
        }
        // The blank line between entries isn't tinted
        spans.push_back({"\n"});
    }

    // Credit where the definitions are from: the dictionary's licence
    // asks for it, and it tells a result from the file on this computer
    // from one fetched from jisho.org
    std::string source;
    for (const WordEntry& entry : entries){
        if (entry.source.empty() || source.find(entry.source) != std::string::npos) continue;
        if (!source.empty()) source += ", ";
        source += entry.source;
    }
    if (!source.empty()) spans.push_back({"From " + source + '\n', OTHER_FORMS});
    return spans;
}
