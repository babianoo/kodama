// Tests for recommended_model() and find_model(). No framework, like
// sample_ring_test.cpp.

#include <cstdint>
#include <cstdio>

#include "core/whisper_models.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static constexpr std::uint64_t MIB = 1ull << 20;

static void test_recommended(){
    // No GPU, an integrated one, or whisper set to run on the CPU
    CHECK(recommended_model(0).id == "small");
    // Too little to share with a desktop's programs
    CHECK(recommended_model(2048 * MIB).id == "small");
    // A 2 GB card that counts a 256 MiB window into its memory as more of it
    CHECK(recommended_model(2304 * MIB).id == "small");

    // 3 GB, also when the card reports a little less
    CHECK(recommended_model(3072 * MIB).id == "large-v3-turbo-q5_0");
    CHECK(recommended_model(2950 * MIB).id == "large-v3-turbo-q5_0");
    CHECK(recommended_model(4096 * MIB).id == "large-v3-turbo-q5_0");
    // More memory doesn't make it a bigger model
    CHECK(recommended_model(24576 * MIB).id == "large-v3-turbo-q5_0");
}

static void test_find(){
    for (const WhisperModel& model : WHISPER_MODELS) CHECK(find_model(model.id) == &model);
    CHECK(find_model("") == nullptr);
    CHECK(find_model("large-v1") == nullptr);
}

int main(){
    test_recommended();
    test_find();
    if (failures == 0) std::puts("All whisper model tests passed");
    return failures;
}
