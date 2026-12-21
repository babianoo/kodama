#include "ui/label_text.h"

std::string label_text(std::string_view text){
    std::string label;
    label.reserve(text.size());
    for (char c : text){
        label += c;
        // "@@" is FLTK's way to write one
        if (c == '@') label += '@';
    }
    return label;
}
