// Tests for which word a double-click selects without a dictionary. No
// framework, like sample_ring_test.cpp.

#include <cstdio>
#include <string>
#include <string_view>

#include "core/word_at.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

// What a click on the first character of at, somewhere in text, selects
static std::string clicked(std::string_view text, std::string_view at){
    const auto [begin, end] = word_at(text, text.find(at));
    return std::string(text.substr(begin, end - begin));
}

int main(){
    const std::string_view spanish = "¿Está hecha de piedras, señor? Año 2026";
    CHECK(clicked(spanish, "Está") == "Está" && clicked(spanish, "á hecha") == "Está");
    CHECK(clicked(spanish, "dras") == "piedras" && clicked(spanish, "ñor") == "señor" && clicked(spanish, "26") == "2026");
    // Not on what's between words
    CHECK(clicked(spanish, "¿").empty() && clicked(spanish, " hecha").empty() && clicked(spanish, ", ").empty());

    // By what it's written in
    const std::string_view japanese = "天気がいい、コーヒーとらーめんを3杯ABC";
    CHECK(clicked(japanese, "気") == "天気" && clicked(japanese, "いい") == "がいい");
    CHECK(clicked(japanese, "ヒー") == "コーヒー" && clicked(japanese, "ーめん") == "とらーめんを");
    CHECK(clicked(japanese, "と") == "とらーめんを");
    CHECK(clicked(japanese, "3") == "3" && clicked(japanese, "B") == "ABC" && clicked(japanese, "、").empty());

    // In the middle of a character, at the end, and broken text
    CHECK((word_at("猫", 1) == std::pair<size_t, size_t>{0, 3}));
    CHECK((word_at("猫", 3) == std::pair<size_t, size_t>{3, 3}) && (word_at("", 0) == std::pair<size_t, size_t>{0, 0}));
    CHECK((word_at("\xE7\x8C", 0) == std::pair<size_t, size_t>{0, 0}));

    // What a dictionary splits: up to the punctuation, or so many characters
    CHECK((japanese_run_at("犬。天気がいい、", 6, 20) == std::pair<size_t, size_t>{6, 21}));
    CHECK((japanese_run_at("天気がいい", 6, 1) == std::pair<size_t, size_t>{3, 12}));
    CHECK((japanese_run_at("abc", 1, 20) == std::pair<size_t, size_t>{1, 1}));
    if (failures == 0) std::puts("All word tests passed");
    return failures;
}
