"""Write src/ui/logo.h: the small cut of the logo as SVG strings, for the main window's title bar.

    python make_logo_h.py <kit>/svg/kodama-logo-small.svg <kit>/svg/kodama-logo-small-night.svg src/ui/logo.h
"""
import re, sys

day, night, out = sys.argv[1:4]


def as_string(path):
    with open(path, encoding="utf-8") as fh:
        svg = fh.read().strip()
    svg = re.sub(r"<title>.*?</title>", "", svg)   # FLTK's SVG reader has no use for it
    return svg.replace('"', "'")                    # so it sits in a C string without escapes


header = f'''#pragma once

// Kodama's logo, the small cut: the denim acorn with its cognac cap pulled
// down, looking sideways, in heavy ink outlines, drawn to read at 16 to
// 32 px. Made by
// resources/logo/kit/scripts/make_logo_h.py from
// resources/logo/kit/svg/kodama-logo-small.svg and
// kodama-logo-small-night.svg, the same drawing as the app icon's small
// sizes: change it there and run that again, rather than editing this file.
// Load it with Fl_SVG_Image(nullptr, LOGO_SMALL), then scale() it.
inline constexpr const char* LOGO_SMALL =
    "{as_string(day)}";
// For the dark theme, in its lighter denim and cognac
inline constexpr const char* LOGO_SMALL_NIGHT =
    "{as_string(night)}";
'''
with open(out, "w", encoding="utf-8", newline="\n") as fh:
    fh.write(header)
print("wrote", out)
