"""Build Kodama's logo kit from the drawing, resources/logo/source.svg.

    python build_kit.py resources/logo/source.svg resources/logo/kit/svg

It finds the drawing's parts by their ids in source.svg (path5 is the cap's shadow, ellipse18 an eye, and so on:
see the sets below), so keep those ids when editing it; Inkscape does unless an object is deleted and redrawn.

Writes into <out>:
  kodama-logo.svg            full colour master (clean: no editor data, transforms baked, 2 decimals)
  kodama-logo-flat.svg       five brand colours, no shading
  kodama-logo-on-dark.svg    full colour with a shirt-white keyline, for dark backgrounds
  kodama-logo-ink.svg        one colour, ink, real holes (transparent inside)
  kodama-logo-black.svg      one colour, black
  kodama-logo-white.svg      one colour, white, for dark backgrounds
  kodama-logo-small.svg      the small cut, for 16-32 px
"""
import math, os, sys
import svgelements as se
import pathops

SRC, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

INK, DENIM, GOLD, COGNAC, CREAM = "#1E2633", "#2E4A6B", "#D9A441", "#9A5A2E", "#F7F4EE"
DY = 7  # move the drawing down so it sits optically centred on the 256 canvas

SHADING = {"path2", "path4", "path5"}           # body shade, highlight, cap shadow
INK_COLOURS = {"#1e2633", "#7a4422"}            # outlines, midribs, streaks
LEAVES = {"path6", "path8", "path10"}
MIDRIBS = {"path7", "path9", "path11"}
STREAKS = {"path21", "path21-9", "path21-9-5", "path21-9-5-1", "path21-9-8", "path21-9-8-2", "path21-9-8-2-1"}
DOT = "ellipse19-5"


def fmt(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


# ---------- read the drawing ----------
svg = se.SVG.parse(SRC, reify=True)
shapes = []
for e in svg.elements():
    if not isinstance(e, se.Shape):
        continue
    p = se.Path(e)
    p.reify()
    shapes.append({
        "id": e.id,
        "path": p,
        "fill": None if e.fill is None or e.fill.value is None else e.fill.hex.lower()[:7],
        "stroke": None if e.stroke is None or e.stroke.value is None else e.stroke.hex.lower()[:7],
        "sw": float(e.implicit_stroke_width) if e.stroke is not None and e.stroke.value is not None else 0.0,
        "cap": e.values.get("stroke-linecap", "butt"),
        "join": e.values.get("stroke-linejoin", "miter"),
    })


def d_of(path, dy=DY):
    """Absolute path data, cubic/quad/line only, 2 decimals."""
    out = []
    for seg in path.segments():
        if isinstance(seg, se.Move):
            out.append(f"M{fmt(seg.end.x)} {fmt(seg.end.y + dy)}")
        elif isinstance(seg, se.Line):
            out.append(f"L{fmt(seg.end.x)} {fmt(seg.end.y + dy)}")
        elif isinstance(seg, se.QuadraticBezier):
            out.append(f"Q{fmt(seg.control.x)} {fmt(seg.control.y + dy)} {fmt(seg.end.x)} {fmt(seg.end.y + dy)}")
        elif isinstance(seg, se.CubicBezier):
            out.append(f"C{fmt(seg.control1.x)} {fmt(seg.control1.y + dy)} {fmt(seg.control2.x)} {fmt(seg.control2.y + dy)} {fmt(seg.end.x)} {fmt(seg.end.y + dy)}")
        elif isinstance(seg, se.Arc):
            for c in seg.as_cubic_curves():
                out.append(f"C{fmt(c.control1.x)} {fmt(c.control1.y + dy)} {fmt(c.control2.x)} {fmt(c.control2.y + dy)} {fmt(c.end.x)} {fmt(c.end.y + dy)}")
        elif isinstance(seg, se.Close):
            out.append("Z")
    return " ".join(out)


def svg_doc(body, title="Kodama logo", vb="0 0 256 256"):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}"><title>{title}</title>{body}</svg>\n'


def el(sh, fill=None, stroke=None, sw=None):
    fill = sh["fill"] if fill is None else fill
    stroke = sh["stroke"] if stroke is None else stroke
    sw = sh["sw"] if sw is None else sw
    a = [f'd="{d_of(sh["path"])}"', f'fill="{(fill or "none").upper() if fill else "none"}"']
    if stroke and stroke != "none":
        a.append(f'stroke="{stroke.upper()}" stroke-width="{fmt(sw)}"')
        if sh["cap"] != "butt":
            a.append(f'stroke-linecap="{sh["cap"]}"')
        if sh["join"] != "miter":
            a.append(f'stroke-linejoin="{sh["join"]}"')
    return f'<path {" ".join(a)}/>'


def write(name, text):
    with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)


# ---------- full colour master ----------
master = "".join(el(s) for s in shapes)
write("kodama-logo.svg", svg_doc(master))

# ---------- flat: five brand colours, no shading ----------
flat = []
for s in shapes:
    if s["id"] in SHADING:
        continue
    fill, stroke = s["fill"], s["stroke"]
    if s["id"] in LEAVES: fill = GOLD
    if s["id"] in STREAKS: stroke = INK
    if s["id"] == "path18": fill = COGNAC
    flat.append(el(s, fill=fill, stroke=stroke))
write("kodama-logo-flat.svg", svg_doc("".join(flat)))


# ---------- geometry with pathops ----------
def to_pathops(path, dy=DY):
    P = pathops.Path()
    open_ = False
    for seg in path.segments():
        if isinstance(seg, se.Move):
            if open_: pass
            P.moveTo(seg.end.x, seg.end.y + dy); open_ = True
        elif isinstance(seg, se.Line):
            P.lineTo(seg.end.x, seg.end.y + dy)
        elif isinstance(seg, se.QuadraticBezier):
            P.quadTo(seg.control.x, seg.control.y + dy, seg.end.x, seg.end.y + dy)
        elif isinstance(seg, se.CubicBezier):
            P.cubicTo(seg.control1.x, seg.control1.y + dy, seg.control2.x, seg.control2.y + dy, seg.end.x, seg.end.y + dy)
        elif isinstance(seg, se.Arc):
            for c in seg.as_cubic_curves():
                P.cubicTo(c.control1.x, c.control1.y + dy, c.control2.x, c.control2.y + dy, c.end.x, c.end.y + dy)
        elif isinstance(seg, se.Close):
            P.close()
    return P


CAPS = {"butt": pathops.LineCap.BUTT_CAP, "round": pathops.LineCap.ROUND_CAP, "square": pathops.LineCap.SQUARE_CAP}
JOINS = {"miter": pathops.LineJoin.MITER_JOIN, "round": pathops.LineJoin.ROUND_JOIN, "bevel": pathops.LineJoin.BEVEL_JOIN}


def stroke_region(sh, width=None):
    P = to_pathops(sh["path"])
    P.stroke(width or sh["sw"], CAPS.get(sh["cap"], CAPS["butt"]), JOINS.get(sh["join"], JOINS["miter"]), 4)
    P.convertConicsToQuads()
    return P


def fill_region(sh):
    return to_pathops(sh["path"])


def op(a, b, kind):
    return pathops.op(a, b, kind, fix_winding=True)


U, D = pathops.PathOp.UNION, pathops.PathOp.DIFFERENCE


def pathops_d(P):
    out = []
    for verb, pts in P.segments:
        if verb == "moveTo":
            out.append(f"M{fmt(pts[0][0])} {fmt(pts[0][1])}")
        elif verb == "lineTo":
            out.append(f"L{fmt(pts[0][0])} {fmt(pts[0][1])}")
        elif verb == "curveTo":
            (a, b, c) = pts
            out.append(f"C{fmt(a[0])} {fmt(a[1])} {fmt(b[0])} {fmt(b[1])} {fmt(c[0])} {fmt(c[1])}")
        elif verb == "qCurveTo":
            # TrueType-style run of quads: implied on-curve midpoints
            ctrl = list(pts[:-1]); end = pts[-1]
            for i, c in enumerate(ctrl):
                nxt = end if i == len(ctrl) - 1 else ((c[0] + ctrl[i+1][0]) / 2, (c[1] + ctrl[i+1][1]) / 2)
                out.append(f"Q{fmt(c[0])} {fmt(c[1])} {fmt(nxt[0])} {fmt(nxt[1])}")
        elif verb in ("closePath", "endPath"):
            out.append("Z")
    return " ".join(out)


# ---------- one colour: ink where the drawing has ink, real holes everywhere else ----------
ink = pathops.Path()
silhouette = pathops.Path()
for s in shapes:
    if s["id"] in SHADING:
        continue
    parts = pathops.Path()
    if s["fill"]:
        parts = op(parts, fill_region(s), U)
    if s["stroke"]:
        parts = op(parts, stroke_region(s), U)
    silhouette = op(silhouette, parts, U)
    ink = op(ink, parts, D)                      # whatever this shape covers is no longer ink...
    if s["id"] == DOT:                           # ...the tiny gold eye becomes a solid ink dot
        ink = op(ink, op(fill_region(s), stroke_region(s), U), U)
        continue
    if s["fill"] in INK_COLOURS:
        ink = op(ink, fill_region(s), U)
    if s["stroke"] in INK_COLOURS:
        ink = op(ink, stroke_region(s), U)       # ...except its own ink outline

mono_d = pathops_d(ink)
for name, colour in (("ink", INK), ("black", "#000000"), ("white", "#FFFFFF")):
    write(f"kodama-logo-{name}.svg", svg_doc(f'<path d="{mono_d}" fill="{colour}"/>'))

# ---------- on dark: full colour with a shirt-white keyline round the silhouette ----------
halo = pathops.Path(); halo.addPath(silhouette)
halo.stroke(9, pathops.LineCap.ROUND_CAP, pathops.LineJoin.ROUND_JOIN, 4)
halo.convertConicsToQuads()
halo = op(halo, silhouette, U)
write("kodama-logo-on-dark.svg", svg_doc(f'<path d="{pathops_d(halo)}" fill="{CREAM}"/>' + master))

# ---------- small cut, for 16-32 px ----------
# Same drawing, simplified: no shading, streaks, midribs, tiny eye or spiral; heavier outlines,
# bigger eyes; gold leaves in one colour. Cropped tight so the mark fills the icon.
by = {s["id"]: s for s in shapes}
small = []
small_sil = pathops.Path()
order = ["path1", "path3", "path6", "path8", "path10", "path12", "path18", "ellipse18", "ellipse19"]
heavier = {"path3": 13, "path6": 9, "path8": 9, "path10": 9, "path12": 12, "path18": 11, "ellipse18": 7, "ellipse19": 7}
for i in order:
    s = by[i]
    fill = s["fill"]
    if i in LEAVES: fill = GOLD
    if i == "path18": fill = COGNAC
    if i in ("ellipse18", "ellipse19"):
        # scale the eye up round its own centre
        b = s["path"].bbox(); cx, cy = (b[0] + b[2]) / 2, (b[1] + b[3]) / 2
        p = se.Path(s["path"]) * se.Matrix(f"translate({cx},{cy}) scale(1.3) translate({-cx},{-cy})")
        p.reify()
        s = dict(s, path=p)
    small.append(el(s, fill=fill, sw=heavier.get(i)))
    fp = fill_region(s) if s["fill"] else pathops.Path()
    if s["stroke"]:
        fp = op(fp, stroke_region(s, heavier.get(i)), U)
    small_sil = op(small_sil, fp, U)
# a short, thick mouth curl in place of the spiral
sp = by["path20"]["path"].bbox()
mx, my = (sp[0] + sp[2]) / 2, (sp[1] + sp[3]) / 2 + DY
curl = f"M{fmt(mx-10)} {fmt(my-6)} Q{fmt(mx-9)} {fmt(my+10)} {fmt(mx+6)} {fmt(my+6)}"
small.append(f'<path d="{curl}" fill="none" stroke="{INK}" stroke-width="14" stroke-linecap="round"/>')
small.append(f'<path d="{curl}" fill="none" stroke="{CREAM}" stroke-width="6.5" stroke-linecap="round"/>')
# a thin shirt-white keyline behind it, so it keeps its shape on dark taskbars and tabs
key = pathops.Path(); key.addPath(small_sil)
key.stroke(16, pathops.LineCap.ROUND_CAP, pathops.LineJoin.ROUND_JOIN, 4)
key.convertConicsToQuads()
key = op(key, small_sil, U)
x0, y0, x1, y1 = key.bounds
side = math.ceil(max(x1 - x0, y1 - y0) + 2)
cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
small_body = f'<path d="{pathops_d(key)}" fill="{CREAM}"/>' + "".join(small)
write("kodama-logo-small.svg", svg_doc(small_body, vb=f"{round(cx - side/2)} {round(cy - side/2)} {side} {side}"))
print("silhouette bounds", [round(v, 1) for v in silhouette.bounds])

print("kit written to", OUT)
