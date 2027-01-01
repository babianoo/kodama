// Tests for the transcribed parts of a capture: which one is selected or
// clicked, and what the selection's edges snap to. No framework, like
// sample_ring_test.cpp.

#include <cstdio>
#include <optional>
#include <vector>

#include "core/transcribed_sections.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static TranscribedSection section(size_t begin, size_t end, const char* text){
    return {.begin = begin, .end = end, .transcript = {.text = text, .unsure = {}}};
}

static void test_adding(){
    std::vector<TranscribedSection> s;
    add_section(s, section(100, 200, "a"), 10);
    // One that overlaps, or holds it, is another
    add_section(s, section(100, 300, "ab"), 10);
    add_section(s, section(150, 200, "half a"), 10);
    CHECK(s.size() == 3);

    // The same edges, or about: in its place, and the last one now
    add_section(s, section(95, 210, "A"), 10);
    CHECK(s.size() == 3 && s.back().transcript.text == "A" && s.back().begin == 95);
    CHECK(s.front().transcript.text == "ab");
    add_section(s, section(95, 221, "longer"), 10);
    CHECK(s.size() == 4);
}

static void test_removing(){
    std::vector<TranscribedSection> s{section(100, 300, "ab"), section(100, 200, "a"), section(200, 300, "b")};
    // Only the one with those edges, or about: not the longer one it's in
    CHECK(remove_section(s, 95, 205, 10));
    CHECK(s.size() == 2 && s[0].transcript.text == "ab" && s[1].transcript.text == "b");
    CHECK(!remove_section(s, 95, 205, 10) && s.size() == 2);
    CHECK(remove_section(s, 100, 300, 10) && remove_section(s, 200, 300, 10) && s.empty());
}

static void test_finding(){
    const std::vector<TranscribedSection> s{section(100, 200, "a"), section(100, 300, "ab"), section(104, 204, "a2")};
    CHECK(section_with(s, 100, 200, 10)->transcript.text == "a");
    CHECK(section_with(s, 103, 204, 10)->transcript.text == "a2");
    CHECK(section_with(s, 90, 290, 10)->transcript.text == "ab");
    CHECK(!section_with(s, 89, 200, 10));
    CHECK(!section_with({}, 0, 0, 10));

    // Clicked: the shortest under it. The end isn't in it.
    CHECK(section_at(s, 102)->transcript.text == "a");
    CHECK(section_at(s, 150)->transcript.text == "a2");
    CHECK(section_at(s, 250)->transcript.text == "ab");
    CHECK(!section_at(s, 99) && !section_at(s, 300));
}

static void test_parts(){
    // At 100 a second: a second of silence, then one that says あ, い and う,
    // one each second, and one inside it that only has い, heard as り
    TranscribedSection all = section(100, 400, "あいう"), middle = section(200, 300, "り");
    all.transcript.times = {{3, 1.0}, {6, 2.0}, {9, 3.0}};
    middle.transcript.times = {{3, 1.0}};
    std::vector<TranscribedSection> s{all};
    const auto text = [&](size_t begin, size_t end){
        const std::optional<Transcript> part = part_of_section(s, begin, end, 10, 100);
        return part ? part->text : "(none)";
    };
    CHECK(text(200, 300) == "い" && text(185, 400) == "いう");
    // A little past its edges is still inside, much isn't
    CHECK(text(92, 200) == "あ" && text(300, 410) == "う");
    CHECK(text(89, 200) == "(none)" && text(300, 411) == "(none)" && text(150, 150) == "(none)");
    // The one on top, where the selection is inside both
    s.push_back(middle);
    CHECK(text(205, 295) == "り" && text(200, 400) == "いう");
    // Not one that doesn't know when it was said
    s.back().transcript.times.clear();
    CHECK(text(205, 295) == "い");
    s = {section(100, 400, "あいう")};
    CHECK(text(200, 300) == "(none)");
}

static void test_levels(){
    CHECK(section_levels({}).empty());
    // Side by side, touching or not: none is on another
    CHECK((section_levels(std::vector{section(0, 100, "a"), section(100, 200, "b"), section(300, 400, "c")})
           == std::vector<int>{0, 0, 0}));
    // A line in a longer one, and part of that line, in any order
    CHECK((section_levels(std::vector{section(20, 30, "x"), section(0, 100, "abc"), section(10, 50, "a")})
           == std::vector<int>{2, 0, 1}));
    // Two lines in one, and one over the end of another
    CHECK((section_levels(std::vector{section(0, 100, "ab"), section(0, 40, "a"), section(60, 100, "b")})
           == std::vector<int>{0, 1, 1}));
    CHECK((section_levels(std::vector{section(0, 60, "a"), section(50, 150, "b")}) == std::vector<int>{1, 0}));

    // What's on top is what a click gets
    const std::vector<TranscribedSection> same{section(0, 100, "a"), section(50, 150, "b")};
    CHECK((section_levels(same) == std::vector<int>{0, 1}) && section_at(same, 70)->transcript.text == "b");
}

static void test_snapping(){
    const std::vector<TranscribedSection> s{section(100, 200, "a"), section(210, 300, "b")};
    CHECK(snapped(s, 95, 8) == 100 && snapped(s, 108, 8) == 100);
    CHECK(snapped(s, 91, 8) == 91 && snapped(s, 109, 8) == 109);
    // Between two, the nearer one
    CHECK(snapped(s, 204, 8) == 200 && snapped(s, 207, 8) == 210);
    // Not the one it's being dragged away from, but others still
    CHECK(snapped(s, 104, 8, 100) == 104 && snapped(s, 204, 8, 200) == 210);
    CHECK(snapped(s, 200, 0) == 200 && snapped({}, 5, 8) == 5);
}

static void test_memory(){
    constexpr Language JA = Language::Japanese;
    SectionMemory memory;
    // At 1100 to 1200 of the buffer
    memory.add(section(100, 200, "a"), 1000, JA, 10);
    memory.add(section(0, 50, "es"), 1000, Language::Spanish, 10);

    // A capture taken later has it further back
    std::vector<TranscribedSection> later = memory.within(1080, 1000, JA);
    CHECK(later.size() == 1 && later[0].begin == 20 && later[0].end == 120 && later[0].transcript.text == "a");
    // Not one that has only part of it, on either side
    CHECK(memory.within(1101, 1000, JA).empty());
    CHECK(memory.within(1000, 199, JA).empty());
    CHECK(memory.within(1000, 200, JA).size() == 1);
    CHECK(memory.within(1000, 1000, Language::Spanish).size() == 1);

    // Transcribed again from the later one
    memory.add(section(20, 121, "A"), 1080, JA, 10);
    later = memory.within(1000, 1000, JA);
    CHECK(later.size() == 1 && later[0].transcript.text == "A");

    // Deleted in another capture, which has it elsewhere. One in another
    // language there stays.
    memory.add(section(300, 400, "b"), 1000, JA, 10);
    memory.add(section(300, 400, "es b"), 1000, Language::Spanish, 10);
    memory.remove(section(195, 300, "b"), 1100, JA, 10);
    later = memory.within(1000, 1000, JA);
    CHECK(later.size() == 1 && later[0].transcript.text == "A");
    CHECK(memory.within(1300, 1000, Language::Spanish).size() == 1);
    memory.remove(section(300, 400, "es b"), 1000, Language::Spanish, 10);

    // Gone with its sound
    memory.forget_before(1100);
    CHECK(memory.within(1000, 1000, JA).size() == 1 && memory.within(1000, 1000, Language::Spanish).empty());
    memory.forget_before(1101);
    CHECK(memory.within(1000, 1000, JA).empty());
}

int main(){
    test_adding();
    test_removing();
    test_memory();
    test_finding();
    test_parts();
    test_levels();
    test_snapping();
    if (failures == 0) std::puts("All transcribed section tests passed");
    return failures;
}
