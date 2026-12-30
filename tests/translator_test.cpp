// Tests for who translates a line, by what the settings say. Nothing is
// sent. No framework, like sample_ring_test.cpp.

#include <cstdio>
#include <cstdlib>

#include "core/settings.h"
#include "core/translator.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

int main(){
    // At first: MyMemory, ready without a key, but only when asked
    Settings s;
    CHECK(line_translator(s).service == Api::MyMemory && line_translator(s).ready());
    CHECK(!translates_by_itself(s));
    s.api.auto_translate_mymemory = true;
    CHECK(translates_by_itself(s));
    s.api.mymemory_email = "me@example.com";
    CHECK(line_translator(s).mymemory_email == "me@example.com");

    // A key alone doesn't change who does
    s.api.deepl_key = "key";
    CHECK(line_translator(s).service == Api::MyMemory);

    // DeepL has its own answer to whether it does by itself
    s.api.line_translator = Api::DeepL;
    CHECK(line_translator(s).service == Api::DeepL && line_translator(s).deepl_key == "key" && line_translator(s).ready());
    s.api.auto_translate_mymemory = false;
    CHECK(translates_by_itself(s));
    s.api.auto_translate = false;
    CHECK(!translates_by_itself(s));

    // Without a key it can't
    if (!std::getenv("DEEPL_API_KEY")){
        s.api.deepl_key.clear();
        s.api.auto_translate = true;
        CHECK(!line_translator(s).ready());
        CHECK(!translates_by_itself(s));
    }
    if (failures == 0) std::puts("All translator tests passed");
    return failures;
}
