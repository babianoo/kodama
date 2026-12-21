#pragma once

#include <string>
#include <string_view>

// text to put in a widget's label, or a dialog of fl_ask.H, so it's shown
// as it is: FLTK takes an '@' in those for the start of a symbol, e.g. an
// arrow, and leaves out what's after it. For text that isn't the app's
// own, e.g. a deck's or a file's name.
std::string label_text(std::string_view text);
