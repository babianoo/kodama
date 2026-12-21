#pragma once

#include <optional>
#include <string>
#include <string_view>

// The encodings Japanese text was saved in before UTF-8
enum class OldEncoding { ShiftJis, EucJp };

// bytes, in encoding, as UTF-8. Nothing if they aren't valid in it, or the
// system can't convert it.
std::optional<std::string> from_old_encoding(std::string_view bytes, OldEncoding encoding);
