#pragma once

#include <optional>
#include <string>
#include <string_view>

// The encodings text was saved in before UTF-8: Japanese's, and Western
// Europe's (Windows-1252, which has all of ISO 8859-1's letters)
enum class OldEncoding { ShiftJis, EucJp, Windows1252 };

// bytes, in encoding, as UTF-8. Nothing if they aren't valid in it, or the
// system can't convert it.
std::optional<std::string> from_old_encoding(std::string_view bytes, OldEncoding encoding);
