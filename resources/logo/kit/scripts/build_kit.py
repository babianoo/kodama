"""Build Kodama's logo kit from its two drawings, resources/logo/source.svg and source-small.svg.

    python build_kit.py resources/logo resources/logo/kit

It tells the drawing's parts apart by their colours, and the beauty mark by its id, so keep those when editing.

Writes into <kit>/svg:
  kodama-logo.svg              the logo
  kodama-logo-night.svg        the same in the app's dark theme's denim and cognac, for dark backgrounds
  kodama-logo-ink.svg          one colour, ink, real holes (transparent inside)
  kodama-logo-black.svg        one colour, black
  kodama-logo-white.svg        one colour, white, for dark backgrounds
  kodama-logo-small.svg        the small cut, for 16-32 px
  kodama-logo-small-night.svg  the small cut for dark backgrounds
and <kit>/icons/web/kodama-logo-app-icon.svg, the logo on a rounded shirt-white tile.
"""
import os, re, sys
import svgelements as se
import pathops

LOGO, KIT = sys.argv[1], sys.argv[2]
OUT, WEB = os.path.join(KIT, "svg"), os.path.join(KIT, "icons", "web")
os.makedirs(OUT, exist_ok=True)
os.makedirs(WEB, exist_ok=True)

INK, DENIM, COGNAC, SHIRT = "#1E2633", "#2E4A6B", "#9A5A2E", "#F7F4EE"
# The dark theme's own denim and cognac, as in src/ui/theme.cpp: the day ones sink into a dark background
NIGHT = {DENIM: "#4F79A8", COGNAC: "#B87444"}
MARK = "beauty-mark"


def write(folder, name, text):
    with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)


def read(name):
    """A drawing's viewBox and its paths, without the ids and line breaks only an editor needs."""
    with open(os.path.join(LOGO, name), encoding="utf-8") as fh:
        text = fh.read()
    box = re.search(r'viewBox="([^"]*)"', text)[1]
    return box, "".join(re.sub(r' id="[^"]*"', "", p) for p in re.findall(r"<path [^>]*/>", text))


def doc(box, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{box}"><title>Kodama logo</title>{body}</svg>\n'


def night(body):
    for day, dark in NIGHT.items():
        body = body.replace(day, dark)
    return body


# ---------- in colour ----------
box, body = read("source.svg")
write(OUT, "kodama-logo.svg", doc(box, body))
write(OUT, "kodama-logo-night.svg", doc(box, night(body)))
small_box, small = read("source-small.svg")
write(OUT, "kodama-logo-small.svg", doc(small_box, small))
write(OUT, "kodama-logo-small-night.svg", doc(small_box, night(small)))

# The tile: the drawing at 0.72 of it, which also keeps the maskable icon inside its safe circle
x, y, w, h = map(float, box.split())
scale = 256 * 0.72 / w
write(WEB, "kodama-logo-app-icon.svg", doc("0 0 256 256", f'<rect width="256" height="256" rx="57.6" fill="{SHIRT}"/>'
      f'<g transform="translate(35.84 35.84) scale({scale:.4f}) translate({-x:g} {-y:g})">{body}</g>'))


# ---------- in one colour ----------
def region(path, stroke=0.0):
    p = pathops.Path()
    for seg in path.segments():
        if isinstance(seg, se.Move): p.moveTo(seg.end.x, seg.end.y)
        elif isinstance(seg, se.Line): p.lineTo(seg.end.x, seg.end.y)
        elif isinstance(seg, se.CubicBezier):
            p.cubicTo(seg.control1.x, seg.control1.y, seg.control2.x, seg.control2.y, seg.end.x, seg.end.y)
        elif isinstance(seg, se.Close): p.close()
        else: raise SystemExit(f"{type(seg).__name__} segments aren't handled: convert the part to a path")
    if stroke:
        p.stroke(stroke, pathops.LineCap.BUTT_CAP, pathops.LineJoin.ROUND_JOIN, 4)
        p.convertConicsToQuads()
    return p


def op(a, b, kind):
    return pathops.op(a, b, kind, fix_winding=True)


def data(p):
    def at(q): return " ".join(f"{v:.2f}".rstrip("0").rstrip(".") for v in q)
    out = []
    for verb, pts in p.segments:
        if verb == "moveTo": out.append("M" + at(pts[0]))
        elif verb == "lineTo": out.append("L" + at(pts[0]))
        elif verb == "curveTo": out.append("C" + " ".join(at(q) for q in pts))
        elif verb == "qCurveTo":
            # A run of quads, with the points between them left out
            for i, c in enumerate(pts[:-1]):
                n = pts[i + 1]
                out.append(f"Q{at(c)} {at(n if i == len(pts) - 2 else ((c[0] + n[0]) / 2, (c[1] + n[1]) / 2))}")
        else: out.append("Z")
    return " ".join(out)


U, D = pathops.PathOp.UNION, pathops.PathOp.DIFFERENCE
ink, light = pathops.Path(), pathops.Path()      # what shows as ink, and what shows as any other colour
for e in se.SVG.parse(os.path.join(LOGO, "source.svg"), reify=False).elements():
    if not isinstance(e, se.Path):
        continue
    fill = region(e)
    line = region(e, float(e.stroke_width)) if e.stroke.value is not None else pathops.Path()
    dark = e.id == MARK or e.fill.hex.upper()[:7] == INK     # the beauty mark has no line round it: it's a dot of ink
    whole = op(fill, line, U)
    ink, light = op(ink, whole, D), op(light, whole, D)      # each part covers what's under it
    ink = op(ink, whole if dark else line, U)
    if not dark:
        light = op(light, op(fill, line, D), U)

# On a dark background the ink is the background, so white fills everything else: the lines stay gaps, and the
# eyes stay white with dark pupils
for name, shape, colour in (("ink", ink, INK), ("black", ink, "#000000"), ("white", light, "#FFFFFF")):
    write(OUT, f"kodama-logo-{name}.svg", doc(box, f'<path d="{data(shape)}" fill="{colour}"/>'))

print("kit written to", KIT)
