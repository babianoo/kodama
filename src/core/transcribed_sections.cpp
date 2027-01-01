#include "core/transcribed_sections.h"

#include <algorithm>
#include <numeric>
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
    remove_section(sections, section.begin, section.end, slack);
    sections.push_back(std::move(section));
}

bool remove_section(std::vector<TranscribedSection>& sections, size_t begin, size_t end, size_t slack){
    const TranscribedSection* const found = section_with(sections, begin, end, slack);
    if (!found) return false;
    sections.erase(sections.begin() + (found - sections.data()));
    return true;
}

std::vector<int> section_levels(std::span<const TranscribedSection> sections){
    const auto length = [&](size_t i){ return sections[i].end - sections[i].begin; };
    // The longest first, each then on top of those before it that it
    // overlaps
    std::vector<size_t> order(sections.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::ranges::stable_sort(order, [&](size_t a, size_t b){ return length(a) > length(b); });

    std::vector<int> levels(sections.size(), 0);
    for (size_t n = 0; n < order.size(); ++n){
        const TranscribedSection& section = sections[order[n]];
        for (size_t below = 0; below < n; ++below){
            const TranscribedSection& other = sections[order[below]];
            if (other.begin < section.end && section.begin < other.end)
                levels[order[n]] = std::max(levels[order[n]], levels[order[below]] + 1);
        }
    }
    return levels;
}

const TranscribedSection* section_at(std::span<const TranscribedSection> sections, size_t sample){
    const TranscribedSection* shortest = nullptr;
    for (const TranscribedSection& section : sections){
        if (sample < section.begin || sample >= section.end) continue;
        if (!shortest || section.end - section.begin <= shortest->end - shortest->begin) shortest = &section;
    }
    return shortest;
}

std::optional<Transcript> part_of_section(std::span<const TranscribedSection> sections, size_t begin, size_t end,
                                          size_t slack, int rate){
    if (begin >= end || rate <= 0) return std::nullopt;
    const TranscribedSection* shortest = nullptr;
    for (const TranscribedSection& section : sections){
        if (section.transcript.times.empty() || begin + slack < section.begin || end > section.end + slack) continue;
        if (!shortest || section.end - section.begin <= shortest->end - shortest->begin) shortest = &section;
    }
    if (!shortest) return std::nullopt;
    const auto seconds = [&](size_t sample){
        return static_cast<double>(std::max(sample, shortest->begin) - shortest->begin) / rate;
    };
    return transcript_part(shortest->transcript, seconds(begin), seconds(end));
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
    remove(section, start, language, slack);
    kept.push_back({start + section.begin, start + section.end, language, section.transcript});
}

void SectionMemory::remove(const TranscribedSection& section, std::uint64_t start, Language language, size_t slack){
    const std::uint64_t begin = start + section.begin, end = start + section.end;
    std::erase_if(kept, [&](const Kept& k){
        return k.language == language && distance(k.begin, begin) <= slack && distance(k.end, end) <= slack;
    });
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
