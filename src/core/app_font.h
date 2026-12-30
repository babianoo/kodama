#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

// The app's font, IBM Plex Sans JP (SIL Open Font License,
// resources/fonts/OFL.txt), which its windows and its Anki cards use
enum class AppFont { Regular, Bold };

// The font file's bytes, about 2.4 MB. On Windows it's built into the .exe
// (resources/kodama.rc); elsewhere it's app_font_path()'s. Empty if it isn't
// there.
std::vector<std::uint8_t> app_font(AppFont font);

#ifndef _WIN32
// Where the file is: in fonts/ next to the program, as the build leaves it,
// or, installed the Unix way with the program in bin, in share/kodama/fonts
// beside that. Throws std::runtime_error if the program's folder can't be
// found.
std::filesystem::path app_font_path(AppFont font);
#endif
