"""Render the kit's PNGs and favicons with a transparent background (Inkscape), from its final SVGs."""
import os, shutil, struct, subprocess, sys
KIT = sys.argv[1]
INKSCAPE = shutil.which("inkscape") or "inkscape"
SVG, WEB = os.path.join(KIT, "svg"), os.path.join(KIT, "icons", "web")


def render(src, dst, size):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    subprocess.run([INKSCAPE, src, "--export-type=png", "--export-background-opacity=0",
                    f"--export-filename={dst}", f"--export-width={size}", f"--export-height={size}"], check=True, capture_output=True)


# transparent PNGs of every logo version
for f in sorted(os.listdir(SVG)):
    if f.endswith(".svg"):
        for size in (512, 1024):
            render(os.path.join(SVG, f), os.path.join(KIT, "png", str(size), f[:-4] + ".png"), size)

# the Linux icon as a PNG, 256 px: the AppImage's .DirIcon must be one (installer/make_appimage.sh)
render(os.path.join(SVG, "kodama-logo.svg"), os.path.join(KIT, "icons", "kodama-256.png"), 256)

# favicons: the small cut
small = os.path.join(SVG, "kodama-logo-small.svg")
shutil.copyfile(small, os.path.join(WEB, "favicon.svg"))
pngs = []
for size in (16, 32, 48):
    p = os.path.join(WEB, f"favicon-{size}.png"); render(small, p, size); pngs.append((size, open(p, "rb").read()))
head = struct.pack("<HHH", 0, 1, len(pngs)); off = 6 + 16 * len(pngs); ent = b""; data = b""
for size, png in pngs:
    ent += struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(png), off); off += len(png); data += png
open(os.path.join(WEB, "favicon.ico"), "wb").write(head + ent + data)

# rounded app tile (transparent corners)
tile = os.path.join(WEB, "kodama-logo-app-icon.svg")
render(tile, os.path.join(WEB, "icon-192.png"), 192)
render(tile, os.path.join(WEB, "icon-512.png"), 512)

# Apple touch icon and the maskable icon: a full square, which the system rounds itself
t = open(tile, encoding="utf-8").read().replace(' rx="57.6"', "")
sq = os.path.join(KIT, "_apple.svg"); open(sq, "w", encoding="utf-8").write(t)
render(sq, os.path.join(WEB, "apple-touch-icon.png"), 180); render(sq, os.path.join(WEB, "maskable-512.png"), 512); os.remove(sq)
print("rendered")
