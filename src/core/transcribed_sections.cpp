#include "core/transcribed_sections.h"

#include <algorithm>
#include <utility>

static std::uint64_t distance(std::uint64_t a, std::uint64_t b){
    return a > b ? a - b : b - a;
}

const TranscribedSection* section_with(std::span<const TranscribedSection> sections, size_t begin, size_t end,
                                       size_t slack){
    const TranscribedSection* closest = nullptr;
    std::uint64_t off = 0;
    for (const TranscribedSection& section : sections){
        const std::uint64_t at_begin = distance(section.begin, begin), at_end = distance(section.end, end);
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
    size_t nearest = sample;
    std::uint64_t off = reach;
    bool found = false;
    for (const TranscribedSection& section : sections){
        for (size_t edge : {section.begin, section.end}){
            if (edge == except) continue;
            const std::uint64_t d = distance(edge, sample);
            if (d > reach || (found && d >= off)) continue;
            nearest = edge;
            off = d;
            found = true;
        }
    }
    return nearest;
}

void SectionMemory::add(const TranscribedSection& section, std::uint64_t start, Language language, size_t slack){
    const std::uint64_t begin = start + section.begin, end = start + section.end;
    std::erase_if(kept, [&](const Kept& k){
        return k.language == language && distance(k.begin, begin) <= slack && distance(k.end, end) <= slack;
    });
    kept.push_back({begin, end, language, section.transcript});
}

std::vector<TranscribedSection> SectionMemory::within(std::uint64_t start, size_t length, Language language) const {
    std::vector<TranscribedSection> found;
    for (const Kept& k : kept){
        if (k.language != language || k.begin < start || k.end > start + length) continue;
        found.push_back({static_cast<size_t>(k.begin - start), static_cast<size_t>(k.end - start), k.transcript});
    }
    return found;
}

void SectionMemory::forget_before(std::uint64_t position){
    std::erase_if(kept, [position](const Kept& k){ return k.begin < position; });
}
