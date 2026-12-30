// Tests for the transcribed parts of a capture: which one is selected or
// clicked, and what the selection's edges snap to. No framework, like
// sample_ring_test.cpp.

#include <cstdio>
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

static void test_finding(){
    const std::vector<TranscribedSection> s{section(100, 200, "a"), section(100, 300, "ab"), section(104, 204, "a2")};
    CHECK(section_with(s, 100, 200, 10)->transcript.text == "a");
    CHECK(section_with(s, 103, 204, 10)->transcript.text == "a2");
    CHECK(section_with(s, 90, 290, 10)->transcript.text == "ab");
    CHECK(!section_with(s, 89, 200, 10));
    CHECK(!section_with({}, 0, 0, 10));

    // Clicked: the shortest under it. The end isn't in it.
    CHECK(section_at(s, 102)->transcript.text == "a");
    CHECK(section_at(s, 250)->transcript.text == "ab");
    CHECK(!section_at(s, 99) && !section_at(s, 300));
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

int main(){
    test_adding();
    test_finding();
    test_snapping();
    if (failures == 0) std::puts("All transcribed section tests passed");
    return failures;
}
