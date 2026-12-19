// Makes the pitch accent file the app ships with from Kanjium's
// accents.txt (src/core/pitch_accent.h says what's in both):
//
//   make_pitch_accents accents.txt pitch_accents.kpitch <Kanjium commit>
//
// Run by the build (see CMakeLists.txt), and by hand to try a file out.

#include <cstdio>
#include <exception>

#include "core/pitch_accent.h"

int main(int argc, char** argv){
    if (argc != 4){
        std::fprintf(stderr, "Usage: %s <accents.txt> <output file> <Kanjium commit>\n", argv[0]);
        return 2;
    }
    try {
        // As Kanjium's README asks to be credited
        const PitchInfo source{
            .title = "Kanjium",
            .revision = argv[3],
            .url = "https://github.com/mifunetoshiro/kanjium",
            .attribution = "The pitch accent notation, verb particle data, phonetics, homonyms and other additions "
                           "or modifications to EDICT, KANJIDIC or KRADFILE were provided by Uros O. through his "
                           "free database.",
        };
        const PitchImport result = import_pitch_accents(argv[1], argv[2], source);
        // Read back, to be sure it opens
        const PitchAccents accents(argv[2]);
        std::printf("Kanjium %s: %zu rows (%zu lines not understood, %zu accents past the word's end dropped)\n",
                    argv[3], accents.size(), result.bad_lines, result.dropped_accents);
    } catch (const std::exception& e){
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    return 0;
}
