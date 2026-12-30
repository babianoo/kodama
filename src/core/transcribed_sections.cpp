#include "core/transcribed_sections.h"

#include <algorithm>
#include <utility>

static size_t distance(size_t a, size_t b){
    return a > b ? a - b : b - a;
}

const TranscribedSection* section_with(std::span<const TranscribedSection> sections, size_t begin, size_t end,
                                       size_t slack){
    const TranscribedSection* closest = nullptr;
    size_t off = 0;
    for (const TranscribedSection& section : sections){
        const size_t at_begin = distance(section.begin, begin), at_end = distance(section.end, end);
        if (at_begin > slack || at_end > slack) continue;
        if (closest && at_begin + at_end >= off) continue;
        closest = &section;
        off = at_begin + at_end;
    }
    return closest;
}

void add_section(std::vector<TranscribedSection>& sections, TranscribedSection section, size_t slack){
    if (const TranscribedSection* same = section_with(sections, section.begin, section.end, slack))
        sections.erase(sections.begin() + (same - sections.data()));
    sections.push_back(std::move(section));
}

const TranscribedSection* section_at(std::span<const TranscribedSection> sections, size_t sample){
    const TranscribedSection* shortest = nullptr;
    for (const TranscribedSection& section : sections){
        if (sample < section.begin || sample >= section.end) continue;
        if (!shortest || section.end - section.begin < shortest->end - shortest->begin) shortest = &section;
    }
    return shortest;
}

size_t snapped(std::span<const TranscribedSection> sections, size_t sample, size_t reach, std::optional<size_t> except){
    size_t nearest = sample, off = reach;
    bool found = false;
    for (const TranscribedSection& section : sections){
        for (size_t edge : {section.begin, section.end}){
            if (edge == except) continue;
            const size_t d = distance(edge, sample);
            if (d > reach || (found && d >= off)) continue;
            nearest = edge;
            off = d;
            found = true;
        }
    }
    return nearest;
}
