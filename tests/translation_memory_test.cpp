// Tests for which translation there is already of a line, so it isn't sent
// again. No framework, like sample_ring_test.cpp.

#include <cstdio>
#include <string>
#include <vector>

#include "core/translation_memory.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static constexpr Language JA = Language::Japanese, ES = Language::Spanish;

static void test_which(){
    std::vector<SavedTranslation> known;
    CHECK(!find_translation(known, "猫", Api::DeepL));
    CHECK(add_translation(known, {"猫", Api::MyMemory, "cat?"}));

    // MyMemory's does while it's chosen, not for someone who wants DeepL's
    CHECK(find_translation(known, "猫", Api::MyMemory)->translation == "cat?");
    CHECK(!find_translation(known, "猫", Api::DeepL));
    CHECK(!find_translation(known, "猫。", Api::MyMemory));

    // DeepL's always does
    CHECK(add_translation(known, {"猫", Api::DeepL, "cat"}));
    CHECK(find_translation(known, "猫", Api::MyMemory)->translation == "cat");
    CHECK(find_translation(known, "猫", Api::DeepL)->translation == "cat");

    // The same again changes nothing, another replaces it
    CHECK(!add_translation(known, {"猫", Api::DeepL, "cat"}));
    CHECK(add_translation(known, {"猫", Api::DeepL, "a cat"}));
    CHECK(known.size() == 2 && find_translation(known, "猫", Api::DeepL)->translation == "a cat");
}

static void test_memory(){
    TranslationMemory memory;
    memory.add({"no", Api::MyMemory, "no"}, ES);
    CHECK(memory.find("no", ES, Api::MyMemory));
    CHECK(!memory.find("no", JA, Api::MyMemory));

    memory.add({"犬", Api::MyMemory, "dog?"}, JA);
    memory.add({"犬", Api::DeepL, "dog"}, JA);
    CHECK(memory.all_of("犬", JA).size() == 2);
    CHECK(memory.all_of("犬", ES).empty());

    // Only the newest are kept, and each language has its own
    for (size_t i = 0; i < TranslationMemory::LIMIT; ++i) memory.add({std::to_string(i), Api::DeepL, "n"}, JA);
    CHECK(!memory.find("犬", JA, Api::DeepL));
    CHECK(memory.find("0", JA, Api::DeepL) && memory.find("no", ES, Api::MyMemory));
}

int main(){
    test_which();
    test_memory();
    if (failures == 0) std::puts("All translation memory tests passed");
    return failures;
}
