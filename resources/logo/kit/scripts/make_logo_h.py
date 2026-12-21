"""Write src/ui/logo.h: the small cut of the logo as an SVG string, for the main window's title bar.

    python make_logo_h.py <kit>/svg/kodama-logo-small.svg src/ui/logo.h
"""
import re, sys

src, out = sys.argv[1], sys.argv[2]
svg = open(src, encoding="utf-8").read().strip()
svg = re.sub(r"<title>.*?</title>", "", svg)   # FLTK's SVG reader has no use for it
svg = svg.replace('"', "'")                     # so it sits in a C string without escapes

header = f'''#pragma once

// Kodama's logo, the small cut: the denim acorn with its cognac cap, three
// gold leaves and shirt-white eyes, in heavy ink outlines with a thin
// shirt-white keyline, drawn to read at 16 to 32 px. Made by
// resources/logo/kit/scripts/make_logo_h.py from
// resources/logo/kit/svg/kodama-logo-small.svg, the same drawing as the app
// icon's small sizes: change it there and run that again, rather than
// editing this file.
// Load it with Fl_SVG_Image(nullptr, LOGO_SMALL), then scale() it.
inline constexpr const char* LOGO_SMALL =
    "{svg}";
'''
with open(out, "w", encoding="utf-8", newline="\n") as fh:
    fh.write(header)
print("wrote", out, len(svg), "bytes of SVG")
