#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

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

// The one sample is in, or null if there's none. The shortest if there are
// more, since a longer one still has a part of its own to click.
const TranscribedSection* section_at(std::span<const TranscribedSection> sections, size_t sample);

// The section's edge nearest to sample, if one is at most reach samples
// away; otherwise sample. The edge at except, if any, doesn't count.
size_t snapped(std::span<const TranscribedSection> sections, size_t sample, size_t reach,
               std::optional<size_t> except = {});
