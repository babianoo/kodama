#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/language.h"
#include "core/transcript.h"

// Part of a capture's audio that was transcribed, and what it says, so it
// isn't transcribed again: highlighted on the waveform, where clicking it
// or selecting it brings the text back.
struct TranscribedSection {
    // Samples of the audio, begin up to end
    size_t begin = 0, end = 0;
    Transcript transcript;
};

// Adds section to sections, which are in the order they were transcribed
// in, the last one last. It takes the place of one with the same edges,
// give or take slack samples, e.g. transcribed again with another model.
// Any other it overlaps stays: one may be a line of a longer one.
void add_section(std::vector<TranscribedSection>& sections, TranscribedSection section, size_t slack);

// The one with these edges, give or take slack samples, or null if there's
// none. The closest if there are more.
const TranscribedSection* section_with(std::span<const TranscribedSection> sections, size_t begin, size_t end,
                                       size_t slack);

// Takes the one section_with() finds out of sections, e.g. because the user
// deleted it. Returns whether there was one.
bool remove_section(std::vector<TranscribedSection>& sections, size_t begin, size_t end, size_t slack);

// How many others each of sections is drawn on top of, by its index: 0 for
// one on its own, 1 for a line inside a longer one, and so on. The shorter
// of two that overlap is always the higher one, so each can be seen.
std::vector<int> section_levels(std::span<const TranscribedSection> sections);

// The one sample is in, or null if there's none. If there are more, the one
// on top (section_levels()): the shortest, and of two as long the later one.
const TranscribedSection* section_at(std::span<const TranscribedSection> sections, size_t sample);

// What's said from begin up to end, which are inside a section, give or take
// slack samples, of audio with rate of them a second: transcript_part() of
// it. Of the shortest, if it's inside more, since that's the one on top. Its
// text is empty if nothing was heard there. None if it isn't inside one, or
// only in ones that don't know when their words were said.
std::optional<Transcript> part_of_section(std::span<const TranscribedSection> sections, size_t begin, size_t end,
                                          size_t slack, int rate);

// The section's edge nearest to sample, if one is at most reach samples
// away; otherwise sample. The edge at except, if any, doesn't count.
size_t snapped(std::span<const TranscribedSection> sections, size_t sample, size_t reach,
               std::optional<size_t> except = {});

// The sections of what's still in the rolling buffer, so a line that's been
// transcribed is highlighted in the next capture it's in too. In memory
// only, and forgotten with the sound they're of. Where they are is their
// position in the buffer (AudioBuffer::position()).
//
// UI thread only, like the capture window that fills it.
class SectionMemory {
public:
    // Keeps section, of a capture in language whose first sample is at
    // position start. slack is as in add_section().
    void add(const TranscribedSection& section, std::uint64_t start, Language language, size_t slack);
    // Forgets section, which was deleted in such a capture, so the next one
    // doesn't have it either
    void remove(const TranscribedSection& section, std::uint64_t start, Language language, size_t slack);
    // Those in language that are wholly in a capture that's length samples
    // from position start, with their edges in it. One that's cut off would
    // say more than is heard.
    std::vector<TranscribedSection> within(std::uint64_t start, size_t length, Language language) const;
    // Forgets those that start before position
    void forget_before(std::uint64_t position);
    void clear(){ kept.clear(); }

private:
    struct Kept {
        std::uint64_t begin, end;
        Language language;
        Transcript transcript;
    };
    // The last one transcribed last
    std::vector<Kept> kept;
};
